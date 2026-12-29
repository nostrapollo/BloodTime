#!/usr/bin/env python3
"""Small, peripheral-free Cortex-M4 test for the linked meeting_minutes()."""

from __future__ import annotations

import argparse
import random
import sys
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import (UC_ARCH_ARM, UC_MODE_MCLASS, UC_MODE_THUMB,
                     Uc, UcError)
from unicorn.arm_const import (UC_CPU_ARM_CORTEX_M4, UC_ARM_REG_PC, UC_ARM_REG_LR, UC_ARM_REG_R0,
                               UC_ARM_REG_R1, UC_ARM_REG_R4, UC_ARM_REG_R5,
                               UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8,
                               UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11,
                               UC_ARM_REG_SP)


# These are deliberately fixed rather than inferred from the ELF: they model
# the nRF52832 flash and SRAM windows used by the port.
ROM_BASE, ROM_SIZE = 0x00000000, 0x00080000
RAM_BASE, RAM_SIZE = 0x20000000, 0x00010000
RETURN_PC = 0x0007F000
INSTRUCTION_LIMIT = 1_000
CALLEE_SAVED = (UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7,
                UC_ARM_REG_R8, UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11)


def load_elf(uc: Uc, path: Path) -> int:
    """Map the fixed windows, load PT_LOAD segments, and return the symbol."""
    with path.open("rb") as stream:
        elf = ELFFile(stream)
        if elf.get_machine_arch() != "ARM":
            raise ValueError("ELF is not ARM")
        uc.mem_map(ROM_BASE, ROM_SIZE)
        uc.mem_map(RAM_BASE, RAM_SIZE)
        for segment in elf.iter_segments():
            if segment["p_type"] != "PT_LOAD":
                continue
            address = segment["p_vaddr"]
            end = address + segment["p_memsz"]
            in_rom = ROM_BASE <= address and end <= ROM_BASE + ROM_SIZE
            in_ram = RAM_BASE <= address and end <= RAM_BASE + RAM_SIZE
            if not (in_rom or in_ram):
                raise ValueError(f"load segment outside fixed memory: 0x{address:x}-0x{end:x}")
            if segment["p_filesz"]:
                uc.mem_write(address, segment.data())

        symbols = elf.get_section_by_name(".symtab")
        if symbols is None:
            raise ValueError("ELF has no .symtab; cannot find meeting_minutes")
        for name in ("meeting_minutes", "from_cpp"):
            matches = symbols.get_symbol_by_name(name)
            if not matches or not matches[0]["st_value"] & 1:
                raise ValueError(f"missing Thumb function: {name}")
        return symbols.get_symbol_by_name("from_cpp")[0]["st_value"]


def expected(now: int, start: int) -> int:
    if start <= now:
        return 0
    # Keeping delta in Python's unbounded integer domain models the required
    # overflow-safe Blood implementation (no (delta + 59) uint32_t wraparound).
    return ((start - now) + 59) // 60


def run_case(uc: Uc, entry: int, now: int, start: int) -> None:
    sp = RAM_BASE + RAM_SIZE - 16
    seeds = {reg: 0xA4000000 + index * 0x01010101
             for index, reg in enumerate(CALLEE_SAVED)}
    for reg, value in seeds.items():
        uc.reg_write(reg, value)
    uc.reg_write(UC_ARM_REG_SP, sp)
    uc.reg_write(UC_ARM_REG_R0, now)
    uc.reg_write(UC_ARM_REG_R1, start)
    uc.reg_write(UC_ARM_REG_LR, RETURN_PC | 1)

    try:
        uc.emu_start(entry, RETURN_PC, count=INSTRUCTION_LIMIT)
    except UcError as exc:
        raise AssertionError(f"emulation fault for ({now}, {start}): {exc}") from exc
    if uc.reg_read(UC_ARM_REG_PC) != RETURN_PC:
        raise AssertionError(f"did not return via LR for ({now}, {start})")
    result = uc.reg_read(UC_ARM_REG_R0)
    if result != expected(now, start):
        raise AssertionError(f"({now}, {start}) returned {result}, expected {expected(now, start)}")
    if uc.reg_read(UC_ARM_REG_SP) != sp:
        raise AssertionError(f"({now}, {start}) did not preserve SP")
    for reg, value in seeds.items():
        if uc.reg_read(reg) != value:
            raise AssertionError(f"({now}, {start}) clobbered callee-saved register {reg}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path, help="linked ARM ELF containing meeting_minutes")
    parser.add_argument("--random", type=int, default=128, metavar="N",
                        help="number of deterministic random cases (default: 128)")
    args = parser.parse_args()
    if args.random < 0:
        parser.error("--random must be non-negative")

    cases = [(0, 0), (1, 1), (0, 1), (0, 59), (0, 60), (0, 61),
             (59, 60), (60, 61), (100, 99), (0xFFFFFFFF, 0),
             (0, 0xFFFFFFFF), (0xFFFFFFC0, 0xFFFFFFFF)]
    rng = random.Random(0xB100D)
    cases.extend((rng.getrandbits(32), rng.getrandbits(32)) for _ in range(args.random))
    try:
        uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
        entry = load_elf(uc, args.elf)
        for now, start in cases:
            run_case(uc, entry, now, start)
    except (AssertionError, OSError, UcError, ValueError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1
    print(f"PASS: meeting_minutes ({len(cases)} cases)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
