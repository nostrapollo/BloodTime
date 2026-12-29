// A separate, opt-in lowering for the trusted BloodTime row kernel. The
// general countdown backend still rejects pointers and runtime calls.
#pragma once
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/Transforms/Utils/Cloning.h>

namespace scanline {
using namespace llvm;

static bool isTrap(StringRef name) {
    return name == "__blood_trap_assertion_failed_id" ||
           name == "__blood_trap_bounds_check_id" ||
           name == "__blood_trap_integer_overflow_id";
}

static bool supportedIntrinsic(Intrinsic::ID id) {
    switch (id) {
    case Intrinsic::abs:
    case Intrinsic::experimental_noalias_scope_decl:
    case Intrinsic::umin:
    case Intrinsic::umax:
    case Intrinsic::smin:
    case Intrinsic::smax:
    case Intrinsic::uadd_with_overflow:
    case Intrinsic::usub_sat:
    case Intrinsic::usub_with_overflow:
    case Intrinsic::umul_with_overflow:
        return true;
    default:
        return false;
    }
}

// Inline the private, acyclic integer helpers so a failed Blood assertion,
// arithmetic check or bounds check returns 0 from the whole row. The caller
// blanks that span. Keep the guards themselves and never import Wasm TLS.
static bool flatten(Function &f) {
    for (unsigned round = 0; round < 12; ++round) {
        SmallVector<CallInst *, 32> calls;
        for (auto &inst : instructions(f)) {
            auto *call = dyn_cast<CallInst>(&inst);
            if (!call) continue;
            auto *callee = call->getCalledFunction();
            if (!callee) return false;
            if (supportedIntrinsic(callee->getIntrinsicID())) continue;
            if (isTrap(callee->getName())) {
                if (!isa<UnreachableInst>(call->getNextNode())) return false;
            } else if (!callee->hasLocalLinkage() || callee->isDeclaration() ||
                       !callee->getName().starts_with("blood$watch_")) {
                errs() << "unsupported dependency: " << callee->getName() << "\n";
                return false;
            }
            calls.push_back(call);
        }
        if (calls.empty()) return true;
        if (calls.size() > 256) return false;
        for (auto *call : calls) {
            if (isTrap(call->getCalledFunction()->getName())) {
                IRBuilder<> builder(call);
                builder.CreateRet(builder.getInt32(0));
                call->getNextNode()->eraseFromParent();
                call->eraseFromParent();
            } else {
                InlineFunctionInfo info;
                if (!InlineFunction(*call, info).isSuccess()) return false;
            }
        }
    }
    return false;
}

static bool lower(Module &input, Module &out) {
    auto *f = input.getFunction("bloodtime_row");
    if (!f || f->isDeclaration() || f->isVarArg() || f->arg_size() != 16 ||
        f->getCallingConv() != CallingConv::C || !f->getReturnType()->isIntegerTy(32) ||
        !f->hasFnAttribute("wasm-export-name") ||
        f->getFnAttribute("wasm-export-name").getValueAsString() != "bloodtime_row") return false;
    for (auto &arg : f->args()) {
        unsigned i = arg.getArgNo();
        if (i < 8 && i % 2 == 0) {
            if (!arg.getType()->isPointerTy() || arg.getType()->getPointerAddressSpace()) return false;
        } else if (!arg.getType()->isIntegerTy(32)) return false;
    }
    if (!flatten(*f)) return false;
    ValueToValueMapTy map;
    for (auto &inst : instructions(f)) {
        if (auto *call = dyn_cast<CallInst>(&inst)) {
            auto *fn = call->getCalledFunction();
            if (!fn || !supportedIntrinsic(fn->getIntrinsicID())) return false;
            map[fn] = out.getOrInsertFunction(fn->getName(), fn->getFunctionType()).getCallee();
            continue;
        }
        // Only simple integer and byte/halfword slice operations. No Wasm
        // globals, heap, stack allocations, target-specific calls or SIMD.
        if (auto *gep = dyn_cast<GetElementPtrInst>(&inst)) {
            auto *t = gep->getSourceElementType();
            if (!t->isIntegerTy(8) && !t->isIntegerTy(16)) return false;
        } else if (auto *load = dyn_cast<LoadInst>(&inst)) {
            if (!load->isSimple() || !load->getType()->isIntegerTy(8)) return false;
        } else if (auto *store = dyn_cast<StoreInst>(&inst)) {
            auto *t = store->getValueOperand()->getType();
            if (!store->isSimple() || (!t->isIntegerTy(8) && !t->isIntegerTy(16))) return false;
        } else if (!inst.isBinaryOp() && !isa<ReturnInst, BranchInst, SwitchInst, PHINode,
                       SelectInst, FreezeInst, ICmpInst, ZExtInst, SExtInst, TruncInst,
                       ExtractValueInst, PtrToIntInst>(inst)) {
            errs() << "unsupported row instruction: " << inst << "\n";
            return false;
        }
        for (auto &operand : inst.operands()) {
            if (isa<Constant>(operand) && !isa<ConstantInt, ConstantPointerNull>(operand))
                return false;
            if (operand->getType()->isVectorTy() || operand->getType()->isFloatingPointTy())
                return false;
        }
    }
    auto *dst = Function::Create(f->getFunctionType(), Function::ExternalLinkage, f->getName(), out);
    for (auto &arg : f->args()) map[&arg] = dst->getArg(arg.getArgNo());
    SmallVector<ReturnInst *, 4> returns;
    CloneFunctionInto(dst, f, map, CloneFunctionChangeType::DifferentModule, returns);
    dst->setAttributes(AttributeList());
    dst->addFnAttr(Attribute::NoUnwind);
    dst->addFnAttr(Attribute::OptimizeForSize);
    return true;
}
} // namespace scanline
