"""Exercise menu -> SD -> game -> SD in the actual Arcade image."""
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import (Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS,
                     UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE)
from unicorn.arm_const import (UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC,
                               UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2)
from flash import APP, ROOT, validate

packed = (ROOT/'Arcade.uf2').read_bytes()
validate(packed)
image = b''.join(packed[i+32:i+288] for i in range(0, len(packed), 512))
assert image.startswith(Path('arcade.bin').read_bytes())
symbols = subprocess.check_output(['arm-none-eabi-nm', 'arcade.elf'], text=True)
addr = {name: int(a, 16) for a, kind, name in (line.split() for line in symbols.splitlines())
        if name != 'state' or kind == 'd'}  # Snake's state is in BSS
cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
cpu.mem_map(APP, 65536)
cpu.mem_write(APP, image)
cpu.mem_map(0x20000000, 96*1024)
cpu.mem_map(0x40000000, 0x27000)
sp, entry = struct.unpack_from('<II', image)
cpu.reg_write(UC_ARM_REG_SP, sp)
source = open(sys.argv[1], 'rb') if len(sys.argv)>1 else None
count = 500
if source:
    header = source.read(24)
    count, extra = divmod(source.seek(0, 2)-512, 43008)
    if (count < 1 or extra or
            header != struct.pack('<4s5I', b'MBV2', 160, 128, 8, 16000, count)):
        raise SystemExit('需要完整的 MBV2 文件，文件头和实际帧数必须一致')
card = False
clock = 0
boundary = 0
half = 0
frames = []
packet = None
menu_wire = bytearray()
menu_reads = []
reset_pulses = 0


def put(a, value):
    cpu.mem_write(a, struct.pack('<I', value))


def get(a):
    return int.from_bytes(cpu.mem_read(a, 4), 'little')


def content(offset, size):
    if source:
        source.seek(offset)
        return source.read(size)
    if offset == 0:
        return struct.pack('<4s5I', b'MBV2', 160, 128, 8, 16000, count).ljust(512, b'\0')
    return bytes([offset//43008 % 256])*size


def mock(machine, pc, size, user):
    result = 1
    if pc == addr['update_init']:
        put(0x40023800, 1 << 25)  # USB PLL ready
    elif pc == addr['lcd_read']:
        reg = cpu.reg_read(UC_ARM_REG_R0)
        result = {10: 0x9c, 11: 0x40}[reg]
        if get(addr['state']) == 10 and menu_reads:
            result = menu_reads.pop(0)
    elif pc == addr['card_init']:
        put(0x40023844, 1 << 11)
        result = int(card)
    elif pc == addr['movie_open']:
        result = 1+count*84
    elif pc == addr['movie_read']:
        sector, n, buf = (cpu.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2))
        assert sector+n <= 1+count*84
        cpu.mem_write(buf, content(sector*512, n*512))
    cpu.reg_write(UC_ARM_REG_R0, result)
    cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))


# Each pass through update_poll represents one millisecond, including
# wait_ms, menu scans, paused playback and no-card/error screens.
def tick(machine, pc, size, user):
    global clock, boundary, half, packet
    if packet is not None:
        # Deliver a short vendor packet at the next USB poll.
        buf = 0x20016000
        cpu.mem_write(buf, packet)
        cpu.reg_write(UC_ARM_REG_R0, 0)
        cpu.reg_write(UC_ARM_REG_R1, buf)
        cpu.reg_write(UC_ARM_REG_R2, len(packet))
        cpu.reg_write(UC_ARM_REG_PC, addr['tud_vendor_rx_cb'] | 1)
        packet = None
        return
    if clock >= until:
        cpu.emu_stop()
        return
    clock += 1
    put(0x40000024, clock)
    if get(0x40000400) and clock >= boundary:
        put(0x40026000, 1 << (20+half))
        half ^= 1
        boundary += 125


def write(machine, access, a, size, value, user):
    global boundary, half, reset_pulses
    if a == 0x40020418 and value & (1 << 26):  # PB10 low resets the LCD
        reset_pulses += 1
    elif a == 0x4000380c and get(addr['state']) == 10:
        menu_wire.append(value)
    elif a == 0x40000400 and value:
        boundary, half = clock+125, 0
    elif a == 0x40026008:
        put(0x40026000, get(0x40026000) & ~value)
    elif a == 0x40003804 and value == 2:
        assert get(0x40000028) == 47999 and get(0x40023808)&15 == 10
        frames.append(bytes(cpu.mem_read(addr['frame'], 40960)))


def cfg(machine, access, a, size, value, user):
    bits = get(a)
    put(a, (bits & ~12) | ((bits & 3) << 2))


cpu.hook_add(UC_HOOK_CODE, tick, begin=addr['update_poll'], end=addr['update_poll'])
for fn in ('update_init', 'lcd_read', 'card_init', 'movie_open', 'movie_read'):
    cpu.hook_add(UC_HOOK_CODE, mock, begin=addr[fn], end=addr[fn])
for reg in (0x40000400, 0x40026008, 0x40003804, 0x40020418, 0x4000380c):
    cpu.hook_add(UC_HOOK_MEM_WRITE, write, begin=reg, end=reg)
cpu.hook_add(UC_HOOK_MEM_READ, cfg, begin=0x40023808, end=0x40023808)
put(0x40003808, 3)
put(0x40026004, 32)


def run(ms, key=''):
    global until, entry
    until = clock + ms
    put(0x40020010, 0xffff ^ {'U':64, 'D':32}.get(key, 0))
    put(0x40020410, 0xffff ^ {'A':512, 'R':4}.get(key, 0))
    put(0x40020810, 0xffff ^ (8 if key=='B' else 0))
    cpu.emu_start(entry | 1, APP+65536, count=12000000)
    entry = cpu.reg_read(UC_ARM_REG_PC)
    assert clock == until, (hex(entry), clock, until)


def tap(key, wait=110):
    run(35, key)
    run(wait)


def back(failures=0):
    # Only fail readback after the player has stopped. One transient bad
    # sample must not reset a working LCD. Two consecutive failures should.
    menu_reads[:] = [0x08, 0x00]*failures
    menu_wire.clear()
    before = reset_pulses
    run(1200, 'B')
    run(1100)
    assert reset_pulses-before == int(failures >= 2), (failures, reset_pulses-before)
    assert not menu_reads
    expected = 0x0800 if failures > 2 else 0x9c40
    assert get(addr['lcd_state']) == expected
    assert cpu.mem_read(addr['readable'], 1)[0] == (expected == 0x9c40)
    pixels = cpu.mem_read(addr['frame'], 40960)
    pixels[::2], pixels[1::2] = pixels[1::2], pixels[::2]
    assert menu_wire.endswith(bytes.fromhex('2a 0000 007f 2b 0000 009f 2c') + pixels)
    assert pixels[2*(38*128+102):2*(38*128+102)+2] == b'\x37\xf2'
    assert get(addr['selected']) == 4 and get(addr['state']) == 10
    assert get(0x40000028) == 15999 and not get(0x40023808)&0x1cff
    assert not get(0x40026040)&1 and not get(0x40000400) and not get(0x40000800)
    assert not get(0x40023840)&6 and not get(0x40023844)&(1 << 11)
    assert not get(0x40003800)&(1 << 15) and not get(0x4000083c)


run(1200)
# Short clips may end before the simulated key sequence completes.
bookmark = count-1 if count <= 300 else 20
packet = struct.pack('<4sIII', b'RESM', bookmark, count, 2)
run(50)
assert get(addr['state']) == 10 and get(addr['position']) == bookmark
packet = struct.pack('<4sIII', b'RESM', count, count, 1)
run(50)
assert get(addr['position']) == bookmark and get(addr['volume']) == 2
tap('U')
tap('A', 1200)
assert get(addr['state']) == 4 and len(frames) == 1  # no card
back()
card = True
if count <= 300:
    tap('A', 1300)
    assert frames[1] == content(512+bookmark*43008+2048, 40960)
    assert get(addr['state']) == 3  # END
    first = len(frames)
    tap('A')
    assert frames[first] == content(512+2048, 40960)
    back()
    print(f'MBV2: {count} frames, last frame and replay passed. Using synthetic data for seek tests.')
    source.close()
    source = None
    count = 500
    packet = struct.pack('<4sIII', b'RESM', 20, count, 2)
    run(50)
first = len(frames)
tap('A', 1220)
assert get(addr['state']) == 1 and get(0x40000820) == 256
assert frames[first] == content(512+20*43008+2048, 40960)
packet = struct.pack('<4sI', b'MBV1', 123)
run(80)
assert get(addr['state']) == 1  # USB streaming cannot take over the menu build
tap('R')
tap('D')
assert get(addr['volume']) == 3
tap('B')
assert not get(0x40000820)
tap('A')
saved = get(addr['position'])
assert saved >= 240 and get(addr['state']) == 2
back(failures=1)
tap('R')
tap('A')
assert get(addr['selected']) == 0 and get(0x40000828) == 15
assert get(0x40000820) == 256  # local movie mute did not silence Snake
tap('B', 180)
tap('U')
first = len(frames)
tap('A', 1260)
assert frames[first] == content(512+saved*43008+2048, 40960)
assert get(addr['volume']) == 3 and get(0x40000820) == 256
back(failures=2)
tap('B')  # menu mute applies on entry
tap('A', 1220)
assert get(addr['state']) == 1 and not get(0x40000820)
back(failures=3)
packet = struct.pack('<4sIII', b'RESM', 50, count+1, 3)
run(50)
first = len(frames)
tap('A', 1220)
assert frames[first] == content(512+2048, 40960)  # different movie length
back()
if source:
    source.close()
print('Arcade SD: no card, seek, volume, mute, pause, exit, Snake, resume and clock cleanup passed')
