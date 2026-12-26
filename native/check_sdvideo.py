"""Exercise the compiled FAT32 reader, frame scheduling and audio buffer in Unicorn."""
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_MODE_MCLASS, UC_MODE_THUMB
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0,
                               UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_SP)
import flash

base = flash.APP
uf2 = Path('../SDVideo.uf2').read_bytes()
flash.validate(uf2)
image = b''.join(uf2[i+32:i+288] for i in range(0, len(uf2), 512))
assert image.startswith(Path('sdvideo.bin').read_bytes())
symbols = subprocess.check_output(['arm-none-eabi-nm', 'sdvideo.elf'], text=True)
addr = {s[2]: int(s[0], 16) for line in symbols.splitlines() if len(s := line.split()) == 3}
cpu = Uc(UC_ARCH_ARM, UC_MODE_MCLASS | UC_MODE_THUMB)
cpu.mem_map(base, 65536)
cpu.mem_write(base, image)
cpu.mem_map(0x20000000, 96*1024)
cpu.mem_map(0x40000000, 0x27000)
cpu.reg_write(UC_ARM_REG_SP, 0x20017ff8)


def put(a, x):
    cpu.mem_write(a, struct.pack('<I', x))


def get(a):
    return int.from_bytes(cpu.mem_read(a, 4), 'little')


# Give every other FAT cluster to the movie, so a contiguous-only reader fails.
source = open(sys.argv[1], 'rb') if len(sys.argv) > 1 else None
count = (source.seek(0, 2)-512)//43008 if source else 300
assert count > 242
sectors = 1 + count*84
start, fat_size, spc = 8192, 4096, 64
fat = start+32
data = fat+fat_size*2
mbr = bytearray(512)
mbr[450] = 12
struct.pack_into('<I', mbr, 454, start)
boot = bytearray(512)
struct.pack_into('<HBHB', boot, 11, 512, spc, 32, 2)
struct.pack_into('<III', boot, 32, 30000000, fat_size, 0)
struct.pack_into('<I', boot, 44, 2)
mbr[510:] = boot[510:] = b'\x55\xaa'
root = bytearray(512)
root[:11] = b'MARS    MBV'
struct.pack_into('<HI', root, 26, 4, sectors*512)


invalid_header = False


def content(offset, size):
    if not offset and invalid_header:
        return bytes(size)
    if source:
        source.seek(offset)
        return source.read(size)
    if not offset:
        return struct.pack('<4s5I', b'MBV2', 160, 128, 8, 16000, count).ljust(512, b'\0')
    return bytes((i//512+i) & 255 for i in range(offset, offset+size))


def read_sector(lba, n):
    if lba in (0, start, data):
        return bytes({0: mbr, start: boot, data: root}[lba])
    if fat <= lba < fat+fat_size:
        first = (lba-fat)*128
        return struct.pack('<128I', *range(first+2, first+130))
    cluster, off = divmod(lba-data, spc)
    assert cluster >= 2 and cluster % 2 == 0 and off+n <= spc
    return content(((cluster//2-1)*spc+off)*512, n*512)


def clear_dma(cpu, access, address, size, value, user):
    put(0x40026000, get(0x40026000) & ~value)


cpu.hook_add(UC_HOOK_MEM_WRITE, clear_dma, begin=0x40026008, end=0x40026008)
sent = []
commands = bytearray()
selected = False
initializing = False
# Model a completed SPI transfer, while observing the real firmware's
# command bytes, chip-select edges and DMA length on every display call.
put(0x40003808, 2)
put(0x40026004, 1 << 5)


def panel(machine, access, addr_written, size, value, user):
    global selected
    if addr_written == 0x40020418:
        if value & (1 << 12):
            selected = False
        if value & (1 << 28):
            selected = True
    elif addr_written == 0x4000380c:
        assert selected and size == 1
        commands.append(value)
    elif addr_written == 0x40003804 and value == 2:
        assert selected and get(0x40026074) == 40960
        if initializing:
            assert commands.endswith(bytes.fromhex('36 40 b1 00 06 03 13 29 2a 0000 007f 2b 0000 009f 2c'))
        else:
            assert commands in (b'\x2c', bytes.fromhex('13 20 29 2c'))
        commands.clear()
        sent.append(bytes(cpu.mem_read(addr['frame'], 40960)))


for port in (0x40020418, 0x4000380c, 0x40003804):
    cpu.hook_add(UC_HOOK_MEM_WRITE, panel, begin=port, end=port)


# Return the display status one bit at a time, only after SDA is released.
responses = []
mode = 0x9c
power_reads = 0


def read_command(machine, pc, size, user):
    global power_reads
    assert not responses and not selected
    reg = cpu.reg_read(UC_ARM_REG_R0)
    if reg == 10:
        power_reads += 1
    value = {10: mode, 11: 0x40}[reg]
    responses.extend((value >> bit) & 1 for bit in range(7, -1, -1))


def read_pin(machine, access, address, size, value, user):
    if responses:
        assert selected and (get(0x40020400) >> 30) == 0
        put(address, 0x7fff | (responses.pop(0) << 15))


cpu.hook_add(UC_HOOK_CODE, read_command, begin=addr['lcd_read'], end=addr['lcd_read'])
cpu.hook_add(UC_HOOK_MEM_READ, read_pin, begin=0x40020410, end=0x40020410)


during_setup = []


def packet_args(packet):
    buf = 0x20016000
    cpu.mem_write(buf, packet)
    cpu.reg_write(UC_ARM_REG_R0, 0)
    cpu.reg_write(UC_ARM_REG_R1, buf)
    cpu.reg_write(UC_ARM_REG_R2, len(packet))


def mock(machine, pc, size, user):
    if pc == addr['wait_ms'] and during_setup:
        # Run the real USB callback and return to the caller of wait_ms.
        packet_args(during_setup.pop(0))
        cpu.reg_write(UC_ARM_REG_PC, addr['tud_vendor_rx_cb'] | 1)
        return
    if pc == addr['card_read']:
        assert not selected
        lba, n, dest = (cpu.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2))
        buf = read_sector(lba, n)
        assert len(buf) == 512*n and dest % 4 == 0
        cpu.mem_write(dest, buf)
    cpu.reg_write(UC_ARM_REG_R0, 1)
    cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))


for name in ('card_init', 'card_read', 'pcm_test', 'wait_ms'):
    cpu.hook_add(UC_HOOK_CODE, mock, begin=addr[name], end=addr[name])


def poll(ms, key=0, flags=0, b=False, down=False):
    put(0x40000024, ms)
    put(0x40020410, 0xffffffff ^ key)
    put(0x40020010, 0xffffffdf if down else 0xffffffff)
    put(0x40020810, 0xfffffff7 if b else 0xffffffff)
    put(0x40026000, flags)
    cpu.reg_write(UC_ARM_REG_R0, addr['frame'])
    cpu.reg_write(UC_ARM_REG_LR, base | 1)
    cpu.emu_start(addr['player_poll'] | 1, base, count=5000000)
    assert cpu.reg_read(UC_ARM_REG_PC) == base and not selected


def verify(index, half, level=2, overlay=False):
    record = content(512+index*43008, 43008)
    if overlay:
        assert sent[-1] != record[2048:]
        for x in range(160):
            start = 256*x
            end = start+256
            if 54 <= x < 106:
                assert sent[-1][start:start+224] == record[2048+start:2048+start+224]
                start += 252
            assert sent[-1][start:end] == record[2048+start:2048+end]
        for i in range(3):
            offset = ((80+i*8)*128 + 122)*2
            assert sent[-1][offset:offset+2] == (b'\x37\xf2' if i < level else b'\x42\x08')
    else:
        assert sent[-1] == record[2048:]
    samples = cpu.mem_read(addr['samples']+4000*half, 4000)
    expected = []
    for i, sample in enumerate(record[:2000]):
        v = sample-128
        if i >= 4:
            v += (level-1)*(sample-record[i-4])
        expected.append(225+int(225*v/((10, 6, 4)[level-1]+abs(v))))
    assert min(expected) >= 0 and max(expected) <= 450
    assert samples == struct.pack('<2000H', *expected)


cpu.reg_write(UC_ARM_REG_LR, base | 1)
cpu.emu_start(addr['player_init'] | 1, base, count=10000)
assert get(addr['volume']) == 2
initializing = True
cpu.reg_write(UC_ARM_REG_LR, base | 1)
cpu.reg_write(UC_ARM_REG_R0, 1)
cpu.emu_start(addr['panel_reset'] | 1, base, count=2000000)
assert cpu.reg_read(UC_ARM_REG_PC) == base and len(sent) == 1 and not selected
initializing = False
assert power_reads == 2 and get(addr['lcd_state']) == 0x9c40
# A corrupt header must render both F and L in the two-times scaled title.
invalid_header = True
poll(100)
assert get(addr['state']) == 6
for letter, glyph in ((4, [127, 9, 9, 9, 1]), (6, [127, 64, 64, 64, 64])):
    for column, bits in enumerate(glyph):
        x = 33 + 12*letter + 2*column
        for row in range(7):
            off = (128*x + 43 + 2*row)*2
            assert (sent[-1][off:off+2] == b'\xff\xff') == bool(bits & (1 << row))
invalid_header = False
poll(180, key=512)
verify(0, 0)
poll(225, flags=1 << 20)
verify(1, 1)
poll(350, flags=1 << 21)
verify(2, 0)
poll(400, key=512)
assert get(addr['state']) == 2 and not get(0x40000800)
poll(510)
poll(620, key=512)
verify(2, 0)
poll(630)
poll(710, key=4)
verify(242, 0)
poll(850, flags=1 << 20)
verify(243, 1)
poll(900, b=True)
assert not get(0x40000820) and get(0x40000400) == 1
poll(910)
poll(975, flags=1 << 21, b=True)
assert get(0x40000820) == 256
verify(244, 0)
# Jump across the 2 GiB byte boundary on a full-length movie.
if count > 52001:
    put(addr['position'], 52000)
    poll(1040)
    poll(1100, key=512)
    poll(1150)
    poll(1200, key=512)
    verify(52000, 0)
# Check cycling during pause, a held button, and the actual audio and overlay on resume.
now = 1300 if count > 52001 else 1075
poll(now-25)
poll(now, key=512)
assert get(addr['state']) == 2
poll(now+10, down=True)
poll(now+1200)
assert get(addr['volume']) == 2
now += 1300
for level in (3, 1, 2):
    poll(now, down=True)
    poll(now+50)
    assert get(addr['volume']) == level
    index = get(addr['position'])
    poll(now+100, key=512)
    verify(index, 0, level)
    poll(now+225, flags=1 << 20)
    verify(index+1, 1, level, overlay=True)
    poll(now+250, key=512)
    now += 400
# Replay the overlay until it clears, then compare every pixel across
# audio buffer flips. No new window or MADCTL command is allowed.
index = get(addr['position'])
poll(now, key=0)
poll(now+100, key=512)
verify(index, 0)
for step in range(1, min(241, count-index)):
    poll(now+100+125*step, flags=1 << (20+(step-1)%2))
    verify(index+step, step%2, overlay=step<=7)
print('Fixed window and overlay boundaries checked across', len(sent), 'transfers')


# Resume after an update, then inject two consecutive sleep-in responses.
def resume(frame, level):
    for reg, value in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2), (frame, count, level)):
        cpu.reg_write(reg, value)
    cpu.reg_write(UC_ARM_REG_LR, base | 1)
    cpu.emu_start(addr['player_resume'] | 1, base, count=10000)


before = get(addr['position'])
resume(count, 3)
assert get(addr['position']) == before
resume(10, 3)
now += 40000
poll(now)
verify(10, 0, 3)
# A single bad sample followed by a good one must not reset the display.
mode = 8
for step in range(1, 17):
    poll(now+125*step, flags=1 << (20+(step-1)%2))
    if get(addr['bad_reads']):
        mode = 0x9c
assert get(addr['bad_reads']) == 0 and get(addr['recoveries']) == 0
verify(26, 0, 3)
mode = 8
for step in range(17, 33):
    initializing = get(addr['bad_reads']) == 1 and get(addr['shown']) % 8 == 0
    poll(now+125*step, flags=1 << (20+(step-1)%2))
    if initializing:
        assert get(addr['recoveries']) == 1
        assert get(addr['position']) == 10+step
        verify(10+step, 0, 3)
        break
    assert get(addr['recoveries']) == 0
else:
    raise AssertionError('missing panel recovery')
assert not cpu.mem_read(addr['readable'], 1)[0]
# A panel that no longer responds after setup must not stall the movie.
initializing = False
previous_reads = power_reads
for offset in range(1, 25):
    poll(now+125*(step+offset), flags=1 << (20+(offset-1)%2))
    verify(10+step+offset, offset%2, 3)
assert power_reads == previous_reads and get(addr['recoveries']) == 1
print('Panel readback, bounded recovery and resume verified')


def receive(packet):
    packet_args(packet)
    cpu.reg_write(UC_ARM_REG_LR, base | 1)
    cpu.emu_start(addr['tud_vendor_rx_cb'] | 1, base, count=10000)
    assert cpu.reg_read(UC_ARM_REG_PC) == base


# The first or last pixel packet can arrive while panel setup services USB.
pixels = bytes(range(256))*160
mode = 0x9c
for length in (64, len(pixels)):
    header = struct.pack('<4sI', b'MBV1', length)
    if length == 64:
        during_setup.append(header)
    else:
        receive(header)
        for i in range(0, length-64, 64):
            receive(pixels[i:i+64])
    during_setup.append(pixels[length-64:length])
    initializing = True
    previous_count = len(sent)
    commands.clear()
    cpu.reg_write(UC_ARM_REG_R0, 1)
    cpu.reg_write(UC_ARM_REG_LR, base | 1)
    cpu.emu_start(addr['panel_reset'] | 1, base, count=2000000)
    assert cpu.reg_read(UC_ARM_REG_PC) == base and not during_setup
    assert cpu.mem_read(addr['frame'], length) == pixels[:length]
    assert len(sent) == previous_count and not selected
    assert get(addr['sequence']) == length
    assert bool(cpu.mem_read(addr['complete'], 1)[0]) == (length == len(pixels))
print('BAD FILE glyphs and partial/full USB frames during panel setup verified')
if source:
    source.close()
print('UF2, FAT32, frames, PCM halves, pause/resume, seek, mute and three volume levels passed')
