"""Run after make with uv run --with unicorn --python 3.12 python check_snake.py."""
import struct
from check_sound import watch_pwm, check_pwm
import subprocess
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_SP

uf2 = Path('../Snake.uf2').read_bytes()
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
assert bytes(image).startswith(Path('snake.bin').read_bytes())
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
symbols = {row.split()[-1]:int(row.split()[0],16) for row in
           subprocess.check_output(['arm-none-eabi-nm','snake.elf'],text=True).splitlines()}
def word(name):
    return struct.unpack('<I', machine.mem_read(symbols[name], 4))[0]
def put(name, value):
    machine.mem_write(symbols[name], struct.pack('<I', value))
def cells():
    return list(machine.mem_read(symbols['body'], word('length')))

# Exercise the real D-pad pin map. A press is held for 14 simulated ms.
EXTRA_PAUSES = 50
clock = epoch = 0
history = []
events = []
wire = bytearray()
writes = []
expected = []
def draw(cpu, pc, size, user):
    global epoch, events
    if history:
        writes.append(bytes(wire))
        wire.clear()
        # Cortex-M stores RGB565 little-endian. SPI sends its high byte first.
        raw = cpu.mem_read(symbols['frame'], 40960)
        raw[::2],raw[1::2] = raw[1::2],raw[::2]
        expected.append(raw)
    epoch = clock
    state = word('state')
    pos = cells() if state else []
    history.append((state, pos))
    n = len(history)
    events = []
    if 2 <= n < 2 + 2*EXTRA_PAUSES:
        assert state == (1 if n%2==0 else 2)
        events = [(95,'B')]
        return
    if n > 1:
        n -= 2*EXTRA_PAUSES
    if n == 1:
        assert state == 0
        events = [(90,'A')]
    elif n == 2:
        assert state == 1 and pos == [120,119,118,117]
        events = [(120,'B')]
    elif n == 3:
        assert state == 2
        events = [(600,'B')]
    elif n == 4:
        assert state == 1 and pos == history[1][1]
        events = [(105,'L')]  # ignore reversal
    elif n == 9:
        assert pos == [125,124,123,122,121] and word('best') == 1
        food = cpu.mem_read(symbols['food'],1)[0]
        assert food not in pos and food < 247
        cpu.mem_write(symbols['food'],b'\x00')
        events = [(80,'U'),(150,'L')]
    elif n == 10:
        assert pos[0] == 106
    elif n == 11:
        assert pos[0] == 105
        events = [(110,'D')]
    elif n == 12:
        assert state == 3  # ran into the body
        events = [(180,'A')]
    elif n == 13:
        assert pos == history[1][1] and word('best') == 1
        events = [(100,'U')]
    elif n == 20:
        assert state == 3 and pos[0] == 6  # top wall
        events = [(140,'A')]
    elif n == 21:
        assert state == 1
        # The last empty cell is directly in front of the snake.
        put('length',246)
        cpu.mem_write(symbols['body'],bytes(range(1,247)))
        put('direction',2)
        cpu.mem_write(symbols['food'],bytes([0]))
    elif n == 22:
        assert state == 4 and len(set(pos)) == 247 and word('best') == 243
        events = [(120,'A')]
    elif n == 23:
        assert state == 1 and len(pos) == 4
        cpu.emu_stop()

def tick(cpu, access, addr, size, value, user):
    global clock
    clock += 1
    cpu.mem_write(addr,struct.pack('<I',clock))
    keys = {key for start,key in events if start <= clock-epoch < start+14}
    for gpio,keymap in [(0x40020010,{'L':7,'D':5,'U':6}), (0x40020410,{'A':9,'R':2}),
                        (0x40020810,{'B':3})]:
        levels = sum(1<<bit for key,bit in keymap.items() if key not in keys)
        cpu.mem_write(gpio,struct.pack('<I',levels))

def spi(cpu, access, addr, size, value, user):
    assert size == 1
    wire.append(value)
machine.hook_add(UC_HOOK_CODE, draw, begin=symbols['draw'], end=symbols['draw'])
machine.hook_add(UC_HOOK_MEM_READ, tick, begin=0x40000024, end=0x40000024)
machine.hook_add(UC_HOOK_MEM_WRITE, spi, begin=0x4000380c, end=0x4000380c)
periods=watch_pwm(machine)
machine.emu_start(entry, base+len(image), count=600000000)
check_pwm(periods,[910,950,950,660])
# One window at startup, then exactly one uninterrupted RGB565 frame per
# draw, even across pause, restart, changes of direction and score updates.
window = bytes.fromhex('2a 0000 007f 2b 0000 009f 2c')
init, first = writes[0].split(window)
assert bytes.fromhex('36 40') in init
frames = [first] + writes[1:]
assert len(frames)==22+2*EXTRA_PAUSES
for i, data in enumerate(frames):
    assert len(data)==40960, (i,len(data))
    assert data==expected[i], ('SPI bytes differ from framebuffer',i)
# The fixed score row and board must survive repeat pause/resume exactly.
for i in range(1, 3+2*EXTRA_PAUSES):
    assert frames[i] == frames[1 if i%2 else 2]
frames = frames[:1] + frames[1+2*EXTRA_PAUSES:]
assert frames[1]==frames[3] and frames[1]!=frames[2]
def pixel(i,x,y):
    return struct.unpack_from('>H',frames[i],(128*x+y)*2)[0]
assert pixel(1,95,72)==0xfa48 and pixel(8,95,72)==0xaff0
for i in range(1,len(frames)):
    for x in range(3,157):
        assert pixel(i,x,19)==pixel(i,x,124)==0x2430
    for y in range(19,125):
        assert pixel(i,3,y)==pixel(i,156,y)==0x2430
print('Snake:',len(writes),'frames including', EXTRA_PAUSES,'extra pause/resume cycles passed')
print('Verified 40960 bytes per frame, fixed borders, growth, turns, collision, retry and win')
