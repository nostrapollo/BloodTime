"""Exercise the real Cortex-M4 scanline code from either test or firmware ELF."""
import struct
import subprocess
import sys
from pathlib import Path
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_MCLASS, UC_MODE_THUMB, UC_PROT_READ, UC_PROT_EXEC
from unicorn.arm_const import (UC_CPU_ARM_CORTEX_M4, UC_ARM_REG_LR, UC_ARM_REG_PC,
                               UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3,
                               UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7,
                               UC_ARM_REG_R8, UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11,
                               UC_ARM_REG_SP)

RAM = 0x20000000
SP = RAM + 65536 - 48
OUT, TEXT, SCRATCH = RAM + 0x9000, RAM + 0xa000, RAM + 0xb000
RETURN = 0x7f000
SAVED = (UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7,
         UC_ARM_REG_R8, UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11)


class Display:
    def __init__(self, path):
        cpu = self.cpu = Uc(UC_ARCH_ARM, UC_MODE_MCLASS | UC_MODE_THUMB)
        cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
        cpu.mem_map(0, 512 * 1024)
        cpu.mem_map(RAM, 64 * 1024)
        with open(path, 'rb') as stream:
            image = ELFFile(stream)
            for segment in image.iter_segments():
                if segment['p_type'] == 'PT_LOAD' and segment['p_filesz']:
                    cpu.mem_write(segment['p_vaddr'], segment.data())
            symbols = image.get_section_by_name('.symtab')
            self.fn = symbols.get_symbol_by_name('bloodtime_row')[0]['st_value']
            self.atlas = symbols.get_symbol_by_name('bloodtime_atlas_data')[0]['st_value']
        assert self.fn & 1 and self.fn < 0x80000 and self.atlas + 36500 <= 0x80000
        cpu.mem_protect(0, 512 * 1024, UC_PROT_READ | UC_PROT_EXEC)
        self.data = bytes(cpu.mem_read(self.atlas, 36500))
        assert self.data == Path('build/atlas.bin').read_bytes()
        for i, reg in enumerate(SAVED):
            cpu.reg_write(reg, 0x43210000 + i)

    def span(self, params, y, x=0, width=240, valid=True, scratch=19):
        title, *args = params
        cpu = self.cpu
        cpu.mem_write(OUT - 8, b'\xaa' * 496)
        cpu.mem_write(SCRATCH - 8, b'\xcc' * 35)
        cpu.mem_write(TEXT, title.encode() + b'\0')
        cpu.mem_write(SP - 512, b'\xbb' * 512)
        cpu.mem_write(SP, struct.pack('<11Ii', TEXT, len(title), SCRATCH, scratch,
                                      y * 256 + x, *args))
        for reg, val in [(UC_ARM_REG_SP, SP), (UC_ARM_REG_LR, RETURN | 1),
                         (UC_ARM_REG_R0, OUT), (UC_ARM_REG_R1, width),
                         (UC_ARM_REG_R2, self.atlas), (UC_ARM_REG_R3, len(self.data))]:
            cpu.reg_write(reg, val)
        cpu.emu_start(self.fn, RETURN, count=100000)
        assert cpu.reg_read(UC_ARM_REG_PC) == RETURN
        assert cpu.reg_read(UC_ARM_REG_SP) == SP
        assert cpu.reg_read(UC_ARM_REG_R0) == int(valid), (params, x, y, width)
        for i, reg in enumerate(SAVED):
            assert cpu.reg_read(reg) == 0x43210000 + i
        assert cpu.mem_read(SP - 512, 256) == b'\xbb' * 256
        assert cpu.mem_read(OUT - 8, 8) == b'\xaa' * 8
        used = width * 2 if valid else 0
        assert cpu.mem_read(OUT + used, 488 - used) == b'\xaa' * (488 - used)
        assert cpu.mem_read(SCRATCH - 8, 8) == cpu.mem_read(SCRATCH + 19, 8) == b'\xcc' * 8
        return bytes(cpu.mem_read(OUT, used))

    def render(self, params):
        return b''.join(self.span(params, y) for y in range(240))


def main():
    screen = Display(sys.argv[1])
    first = ('Standup', 45240, 20261229, 100, 1005, 76, 0, 0)
    cases = [first, (*first[:6], 1090, 0),
             ('', 0, 20240229, 0, 0, 0xff42, 2280, -150),
             ('Lunch & Learn', 86399, 20301231, 300, 300, 0xf0f, 0xffffffff, 0),
             ('', 25680, 20261229, 0, 0, 0x68050, 540, -150),
             ('A very long event name beyond the screen', 33420, 20270101, 0, 0xffffffff, 100, 110, 0)]
    frames = []
    for case in cases:
        actual = screen.render(case)
        native = subprocess.check_output(['build/reference', *map(str, case)], input=screen.data)
        assert actual == native and len(actual) == 115200
        for y in (0, 10, 48, 76, 90, 165, 200, 239):
            for x, width in ((0, 1), (39, 153), (207, 33)):
                offset = 2 * (240 * y + x)
                assert screen.span(case, y, x, width) == actual[offset:offset + 2 * width]
        frames.append(actual)
    assert frames[0][:54*480] == frames[1][:54*480]
    assert frames[0][80*480:150*480] != frames[1][80*480:150*480]
    assert frames[0][150*480:] == frames[1][150*480:]
    assert any(frames[0][160*480:174*480]) and any(frames[0][197*480:211*480])
    screen.span(first, 240, valid=False)
    screen.span(first, 0, 239, 2, valid=False)
    screen.span(first, 0, valid=False, scratch=18)
    screen.span((first[0], 86400, *first[2:]), 0, valid=False)
    print('PASS: Cortex-M4 scanlines match 6 native frames, clipped spans and guard checks')


if __name__ == '__main__':
    main()
