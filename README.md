# PineTime Blood

[![Cortex-M4F tests](https://github.com/nostrapollo/pinetime-blood/actions/workflows/port.yml/badge.svg?branch=main)](https://github.com/nostrapollo/pinetime-blood/actions/workflows/port.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Can a function written in [Blood](https://github.com/anomalyco/blood) run on a
[PineTime](https://pine64.org/documentation/PineTime/) smartwatch? This experiment
compiles a meeting countdown into **32 bytes of native Thumb-2 instructions**
and calls it from C++ on an emulated Cortex-M4. The ARM object has no unresolved
symbols and needs no Blood or WebAssembly runtime.

> [!WARNING]
> **Emulation only.** The test ELF has no reset handler, vector table or
> bootloader header. Do not flash it to a watch.

## A minute on the wrist

A meeting starts in 61 seconds. The watch should show two minutes, then one
minute a second later. Here is the [Blood function](firmware/meeting.blood)
that makes that decision.

```rust
@export("meeting_minutes")
pub fn meeting_minutes(now: u32, start: u32) -> u32 {
    if start <= now { return 0 }
    let seconds = start - now
    let extra: u32 = if seconds % 60 == 0 { 0 } else { 1 }
    seconds / 60 + extra
}
```

Both arguments are Unix timestamps in seconds. Dividing before rounding up
keeps the calculation valid even when the difference is `UINT32_MAX`.
The [C header](include/watch.h) exposes the same function to firmware.

```cpp
#include "watch.h"

uint32_t minutes = meeting_minutes(1'800'000'000, 1'800'000'061); // 2
```

## Run it

Use **Debian 12 on x86-64** with a Haswell-class or newer CPU. No watch,
debug probe or Nordic SDK is required. The [CI workflow](.github/workflows/port.yml)
runs this build in a Debian container.

```sh
sudo apt-get update
sudo apt-get install ca-certificates curl git make g++ binutils clang-16 lld-16 llvm-16-dev python3-venv
git clone https://github.com/nostrapollo/pinetime-blood.git
cd pinetime-blood

./compiler/get-blood
python3 -m venv .venv
.venv/bin/pip install -r tests/requirements.txt
export PATH="$PWD/.venv/bin:$PWD/.toolchain/blood/bin:/usr/lib/llvm-16/bin:$PATH"
make test
```

The [installer](compiler/get-blood) verifies the SHA-256 of the
[Blood 0.0.26 release](https://github.com/anomalyco/blood/releases/tag/v0.0.26)
and unpacks it under `.toolchain/`. In a new shell, repeat the `export PATH`
line from the repository root. A successful run ends with these two results.

```text
PASS: meeting_minutes (2060 cases)
PASS: 6 invalid export requests rejected without emitting an object
```

| Command | What to look for |
| --- | --- |
| `make` | The relocatable ARM object in `build/watch.o` |
| `make inspect` | ARMv7E-M, Thumb-2, hard-float ABI attributes and the disassembly |
| `make test` | Blood checks, C++ linkage, emulated execution and rejection tests |
| `make clean` | Removes generated build files and keeps the toolchain |

## How it works

Blood 0.0.26 has a 32-bit WebAssembly target, but no PineTime target. This
project uses the LLVM bitcode from that build before it becomes WebAssembly.

```text
meeting.blood  →  Blood + LLVM 16  →  watch.bc
                                         │
                              validate and copy exports
                                         │
                                         ▼
C++ caller  +  watch.o  ←  LLVM ARM backend
     │
     └─→  test.elf  →  Unicorn Cortex-M4
```

1. The [linker hook](compiler/capture-lto) saves optimized LLVM bitcode after
   full link-time optimization. This gives LLVM a chance to inline helpers and
   remove unreachable runtime calls.
2. The [compiler pass](compiler/port.cpp) checks each requested export and
   copies its instructions into a new module with the nRF52832's ARM data
   layout. LLVM emits Cortex-M4F machine code. The build checks for unresolved
   symbols.
3. The [emulator](tests/emulate.py) enters through a [C++ caller](tests/caller.cpp)
   with 512 KiB of flash and 64 KiB of SRAM mapped. It checks the return value,
   stack pointer, return address and callee-saved registers over 12 boundary
   cases and 2,048 repeatable random inputs.

## Where the boundary is

The pass accepts C exports with 32-bit integer parameters and a 32-bit integer
result. Inside the function it supports scalar integer operations up to 32 bits
and control flow. Memory access, remaining calls (including overflow handlers),
pointers, vectors and floating-point operations in the optimized IR fail the check.
Optimization can erase source types, so review the Blood signature and C
declaration together.

To try another function, add an `@export` in [firmware](firmware), allow its
symbol in [package.blood](firmware/package.blood), and add its name to
`EXPORTS` in the [Makefile](Makefile). Give it a C declaration and an
emulated test. If the backend rejects it, inspect `build/watch.bc` with
`llvm-dis build/watch.bc -o -` and add a small regression case to
[tests/reject.py](tests/reject.py) before extending the pass.

The next hardware milestone is to link the object into an isolated
[InfiniTime](https://github.com/InfiniTimeOrg/InfiniTime) build and compare the
flash and RAM map with stock firmware. The emulator does not model Nordic
peripherals, power use or boot behavior.

## License

[MIT](LICENSE). This is an independent experiment. Blood, InfiniTime and the
build tools retain their respective licenses.
