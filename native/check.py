"""Run after make with uv run --with unicorn --python 3.12 python check.py."""
import struct
from check_sound import watch_pwm, check_pwm
import subprocess
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_SP, UC_ARM_REG_R0, UC_ARM_REG_R2

uf2 = Path('../QuickPaw.uf2').read_bytes()
assert len(uf2) % 512 == 0
base = 0x08010000
image = bytearray()
for offset in range(0, len(uf2), 512):
    m0, m1, flags, dest, size, seq, count, family = struct.unpack_from('<8I', uf2, offset)
    assert (m0, m1, flags, family) == (0x0A324655, 0x9E5D5157, 0x2000, 0x57755a57)
    assert size == 256 and seq == offset//512 and count == len(uf2)//512
    assert base <= dest == base + seq*size < base + 65536
    assert struct.unpack_from('<I', uf2, offset+508)[0] == 0x0AB16F30
    image.extend(uf2[offset+32:offset+32+size])
assert bytes(image).startswith(Path('game.bin').read_bytes())
sp, entry = struct.unpack_from('<II', image)
assert entry & 1 and base <= entry < base+len(image) and sp == 0x20017ff8
machine = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
machine.mem_map(base, 65536)
machine.mem_write(base, bytes(image))
machine.mem_map(0x20000000, 96*1024)
machine.mem_map(0x40000000, 0x24000)
machine.reg_write(UC_ARM_REG_SP, sp)
# Simulate SPI2 idle with TXE/RXNE set, and button B released.
machine.mem_write(0x40003808, struct.pack('<I', 3))
machine.mem_write(0x40020810, struct.pack('<I', 8))
clock = turn = epoch = 0
history = []
state = ''
def card(cpu, pc, size, user):
    global state, turn, epoch
    state = bytes(cpu.mem_read(cpu.reg_read(UC_ARM_REG_R0), 10)).split(b'\0')[0].decode()
    epoch = clock
    level = cpu.reg_read(UC_ARM_REG_R2)
    history.append((state, level))
    if state == 'PRESS A':
        turn += 1
        if turn == 8:
            cpu.emu_stop()

def inputs(cpu, access, addr, size, value, user):
    global clock
    clock += 1
    d = clock-epoch
    down = ((state == 'PRESS A' and d > 50) or
            (state == 'WAIT' and (d < 60 or (turn == 1 and d > 250))) or
            (state == 'GO!' and turn != 2 and d > 220))
    cpu.mem_write(addr, struct.pack('<I', clock if addr == 0x40000024 else (0 if down else 512)))

symbols = subprocess.check_output(['arm-none-eabi-nm','game.elf'], text=True).splitlines()
location = next(int(row.split()[0],16) for row in symbols if row.endswith(' card'))
machine.hook_add(UC_HOOK_CODE, card, begin=location, end=location)
for address in (0x40000024,0x40020410):
    machine.hook_add(UC_HOOK_MEM_READ, inputs, begin=address, end=address)
# Check the bytes sent to the LCD, including the last 32 displayed columns.
wire = bytearray()
def spi(cpu, access, addr, size, value, user):
    assert size == 1
    wire.append(value)

machine.hook_add(UC_HOOK_MEM_WRITE, spi, begin=0x4000380c, end=0x4000380c)
periods=watch_pwm(machine)
machine.emu_start(entry, base+len(image), count=150000000)
check_pwm(periods,[540,1800,970]+[1800,850]*4+[1800,660])
window = bytes.fromhex('2a 0000 007f 2b 0000 009f 2c')
start = wire.index(window)
assert bytes.fromhex('36 40') in wire[:start]
frames = wire[start:].split(window)[1:]
assert len(frames) == len(history)-1
for frame in frames:
    assert len(frame) == 160*128*2
    def pixel(x, y):
        return struct.unpack_from('>H', frame, (x*128+y)*2)[0]
    assert all(pixel(x,y) == 0xffff for x in range(160) for y in (0,127))
    assert all(pixel(x,y) == 0xffff for x in (0,159) for y in range(128))
    assert pixel(155, 63) == 0x0870 and pixel(131,10) in (0x3188, 0xfe04)
    assert pixel(61,45) == pixel(93,45) == 0xffff
print('Full LCD frames checked:', len(frames))
print(history)
assert [p for p in history if p[0] not in ('PRESS A','WAIT','GO!')] == [
    ('EARLY',0), ('SLOW',0), ('YES!',1), ('YES!',2), ('YES!',3), ('YES!',4), ('WIN!',5)]
assert history[-1] == ('PRESS A',0)
