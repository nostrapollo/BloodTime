// Out-of-tree Blood backend for the nRF52832. Only transfer scalar SSA code
// between data layouts. The Wasm runtime and its address spaces stay behind.
#include <llvm/IR/Constants.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/IR/Verifier.h>
#include <llvm/IRReader/IRReader.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/SourceMgr.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/ToolOutputFile.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Transforms/Utils/Cloning.h>

#include "scanline.h"
#include <llvm/Transforms/Scalar.h>
#include <llvm/Transforms/InstCombine/InstCombine.h>
using namespace llvm;

static bool scalar(Type *type) {
    return type->isIntegerTy() && type->getIntegerBitWidth() <= 32;
}

static bool portable(const Instruction &inst) {
    switch (inst.getOpcode()) {
    case Instruction::Ret:
    case Instruction::Br:
    case Instruction::Switch:
    case Instruction::PHI:
    case Instruction::Select:
    case Instruction::Freeze:
    case Instruction::ICmp:
    case Instruction::ZExt:
    case Instruction::SExt:
    case Instruction::Trunc:
        break;
    default:
        if (!inst.isBinaryOp())
            return false;
    }
    if (!inst.getType()->isVoidTy() && !scalar(inst.getType()))
        return false;
    for (const Value *value : inst.operands()) {
        if (isa<BasicBlock>(value))
            continue;
        // Even an integer constant expression can hide ptrtoint or a global.
        if (!scalar(value->getType()) ||
            (isa<Constant>(value) && !isa<ConstantInt>(value)))
            return false;
    }
    return true;
}

static bool lower(Function *src, StringRef name, Module &out) {
    if (!src || src->isDeclaration() || src->getCallingConv() != CallingConv::C ||
        !src->hasFnAttribute("wasm-export-name") ||
        src->getFnAttribute("wasm-export-name").getValueAsString() != name ||
        src->isVarArg() || !src->getReturnType()->isIntegerTy(32) ||
        !all_of(src->args(), [](Argument &a) { return a.getType()->isIntegerTy(32); })) {
        errs() << name << ": expected an exported i32 function with only i32 arguments\n";
        return false;
    }
    for (auto &inst : instructions(src)) {
        if (!portable(inst)) {
            errs() << name << ": unsupported instruction in freestanding code: " << inst << "\n";
            return false;
        }
    }

    auto *dst = Function::Create(src->getFunctionType(), Function::ExternalLinkage, name, out);
    ValueToValueMapTy map;
    for (auto &arg : src->args())
        map[&arg] = dst->getArg(arg.getArgNo());
    SmallVector<ReturnInst *, 4> returns;
    CloneFunctionInto(dst, src, map, CloneFunctionChangeType::DifferentModule, returns);
    // Drop Wasm CPU, feature, export and ABI attributes copied by LLVM.
    dst->setAttributes(AttributeList());
    dst->addFnAttr(Attribute::NoUnwind);
    dst->addFnAttr(Attribute::OptimizeForSize);
    dst->addFnAttr(Attribute::MinSize);
    return true;
}

int main(int argc, char **argv) {
    if (argc < 4) {
        errs() << "usage: bloodtime INPUT.bc OUTPUT.o (EXPORT... | --scanline)\n";
        return 2;
    }
    LLVMContext ctx;
    SMDiagnostic diagnostic;
    auto input = parseIRFile(argv[1], diagnostic, ctx);
    if (!input) {
        diagnostic.print(argv[0], errs());
        return 1;
    }
    if (input->getTargetTriple() != "wasm32-unknown-unknown" ||
        verifyModule(*input, &errs())) {
        errs() << "expected verified wasm32-unknown-unknown LLVM IR\n";
        return 1;
    }

    LLVMInitializeARMTargetInfo();
    LLVMInitializeARMTarget();
    LLVMInitializeARMTargetMC();
    LLVMInitializeARMAsmPrinter();
    const char *triple = "thumbv7em-none-unknown-eabihf";
    std::string error;
    auto *target = TargetRegistry::lookupTarget(triple, error);
    if (!target) {
        errs() << error << "\n";
        return 1;
    }
    TargetOptions options;
    options.FloatABIType = FloatABI::Hard;
    options.FunctionSections = true;
    std::unique_ptr<TargetMachine> cpu(target->createTargetMachine(
        triple, "cortex-m4", "+thumb-mode,+vfp4d16sp,+strict-align", options, Reloc::Static));
    Module out("BloodTime", ctx);
    out.setTargetTriple(triple);
    out.setDataLayout(cpu->createDataLayout());
    if (argc == 4 && StringRef(argv[3]) == "--scanline") {
        if (!scanline::lower(*input, out)) {
            errs() << "expected a freestanding BloodTime row kernel\n";
            return 1;
        }
        legacy::PassManager opt;
        opt.add(createInstructionCombiningPass());
        opt.add(createCFGSimplificationPass());
        opt.add(createInstructionCombiningPass());
        opt.run(out);
    } else {
        for (int i = 3; i < argc; ++i) {
            if (out.getFunction(argv[i])) {
                errs() << argv[i] << ": duplicate export\n";
                return 1;
            }
            if (!lower(input->getFunction(argv[i]), argv[i], out))
                return 1;
        }
    }
    if (verifyModule(out, &errs()))
        return 1;

    std::error_code ec;
    ToolOutputFile obj(argv[2], ec, sys::fs::OF_None);
    if (ec) {
        errs() << ec.message() << "\n";
        return 1;
    }
    legacy::PassManager passes;
    if (cpu->addPassesToEmitFile(passes, obj.os(), nullptr, CGFT_ObjectFile))
        return 1;
    passes.run(out);
    obj.keep();
}
