"""Test the single-key fallback without a USB host or a real reset."""
import struct

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_SP

from flash import validate, ROOT


def check(game):
    uf2 = (ROOT / (game + '.uf2')).read_bytes()
    validate(uf2)
    image = b''.join(uf2[i+32:i+288] for i in range(0, len(uf2), 512))
    sp, pc = struct.unpack_from('<II', image)
    cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    cpu.mem_map(0x08010000, 65536)
    cpu.mem_write(0x08010000, image)
    cpu.mem_map(0x20000000, 96*1024)
    cpu.mem_write(0x20000000, b'\xa5'*(96*1024))
    cpu.mem_map(0x40000000, 0x24000)
    cpu.mem_map(0xe000e000, 4096)
    cpu.reg_write(UC_ARM_REG_SP, sp)

    def write(address, value):
        cpu.mem_write(address, struct.pack('<I', value))

    write(0x40003808, 3)
    for address in (0x40020010, 0x40020410, 0x40020810):
        write(address, 0xffff)

    clock = 0
    resets = []

    def tick(cpu, access, address, size, value, user):
        nonlocal clock
        clock += 1
        write(address, clock)
        # A short press followed by a release must not accumulate.
        if game == 'Arcade':
            # Enter Snake first so Down is handled by the game title.
            write(0x40020410, 0xfdff if 1250 <= clock < 1280 else 0xffff)
        down = 1500 <= clock < 3400 or clock >= 3600
        write(0x40020010, 0xffdf if down else 0xffff)

    def reset(cpu, access, address, size, value, user):
        assert value == 0x05fa0004
        assert cpu.mem_read(0x40002850, 4) == struct.pack('<I', 0x63617e6e)
        assert 6200 <= clock < 6250, clock
        resets.append(clock)
        cpu.emu_stop()

    cpu.hook_add(UC_HOOK_MEM_READ, tick, begin=0x40000024, end=0x40000024)
    cpu.hook_add(UC_HOOK_MEM_WRITE, reset, begin=0xe000ed0c, end=0xe000ed0c)
    cpu.emu_start(pc, 0x08020000, count=12000000)
    assert len(resets) == 1
    print(game, 'Down hold and UF2 reset signature passed')


for game in ('Snake', 'QuickPaw', 'PawDrop', 'Arcade'):
    check(game)
