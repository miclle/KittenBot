"""Drive the game's 50 ms simulation in the actual Arcade ARM image."""
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS
from unicorn.arm_const import UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_R0
from flash import ROOT, validate

uf2=(ROOT/'Arcade.uf2').read_bytes()
validate(uf2)
data=b''.join(uf2[i+32:i+288] for i in range(0,len(uf2),512))
assert data.startswith(Path('arcade.bin').read_bytes())
sym={r.split()[-1]:int(r.split()[0],16) for r in
     subprocess.check_output(['arm-none-eabi-nm','arcade.elf'],text=True).splitlines()}
cpu=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
cpu.mem_map(0x08010000,65536)
cpu.mem_write(0x08010000,data)
cpu.mem_map(0x20000000,96*1024)
cpu.mem_map(0x40000000,0x24000)
cpu.mem_write(0x40003808,struct.pack('<I',3))
cpu.mem_write(0x40020810,struct.pack('<I',8))
cpu.mem_write(0x40020010,struct.pack('<I',0xffff))
cpu.mem_write(0x40020410,struct.pack('<I',0xffff))
base=sym['sky']
# The state starts with nine unsigned counters, player and pickup, then 8 drones.
def state():
    return struct.unpack('<13I',cpu.mem_read(base,52))


def call(fn,keys=0):
    cpu.reg_write(UC_ARM_REG_SP,0x20017ff8)
    cpu.reg_write(UC_ARM_REG_LR,0x0801fffd)
    cpu.reg_write(UC_ARM_REG_R0,keys)
    cpu.emu_start(sym[fn]|1,0x0801fffc,count=4000000)
    assert cpu.reg_read(UC_ARM_REG_SP)==0x20017ff8


def start():
    call('silence')
    cpu.mem_write(base,bytes(52+8*24+42*12+6*12+8))
    cpu.mem_write(base,struct.pack('<13I',0,1,0,0,3,0,0,0,0,80,107,0,0))
    cpu.mem_write(sym['scene'],struct.pack('<I',1))
    call('simulate',16)


def scene():
    return cpu.mem_read(sym['scene'],1)[0]


def snapshot(name):
    if len(sys.argv)>1:
        call('render')
        raw=cpu.mem_read(sym['frame'],40960)
        raw[::2],raw[1::2]=raw[1::2],raw[::2]
        (Path(sys.argv[1])/(name+'.rgb565')).write_bytes(raw)


# Measure real movement and projectile spacing in the compiled image.
bolts=base+52+8*24
shots=bolts+24*12


def bullet_y(pool,slot=0):
    return struct.unpack('<i',cpu.mem_read(pool+12*slot+4,4))[0]


def word(address):
    return struct.unpack('<I',cpu.mem_read(address,4))[0]


def pwm(ms):
    cpu.mem_write(0x40000024,struct.pack('<I',ms))
    call('scan_sky')
    period=word(0x4000082c)+1
    width=word(0x4000083c)
    if not word(0x40000800)&1:
        assert not width
        return 0
    assert 0 < width <= period*12//100
    return 1000000//period


start()
assert 2400<pwm(0)<2500 and 1100<pwm(24)<1300 and pwm(26)==0
assert pwm(32)==0
assert bullet_y(bolts)==94
for tick in range(1,9):
    call('simulate',16|2|4)
    assert state()[9:11]==(80+4*tick,107-4*tick)
    assert bullet_y(bolts)==94-7*tick
    assert sum(bullet_y(bolts,i)>0 for i in range(24))==1+tick//3
call('simulate',16|2|4)
assert state()[8]==1 and state()[3]==100  # First bolt struck the centered drone.
# The fourth volley and first hit coincide. Both effects must play once.
assert word(sym['pending_sfx'])==3
assert 850<pwm(450)<950 and pwm(501)<500 and pwm(506)==0
assert pwm(511)==0 and pwm(512)>2400 and pwm(538)==0
assert pwm(550)==0 and not word(sym['pending_sfx'])
print('Fire/hit PWM, overlapping events and automatic silence passed')
print('50 ms steps: 4 px movement, 7 px bolts, one volley every 3 steps')
# A hit on an armored drone sounds even when it survives.
start()
cpu.mem_write(base+52+12,struct.pack('<I',2))
call('silence')
for _ in range(9):
    call('simulate')
assert state()[8]==0 and word(sym['pending_sfx'])==2
# Opposing shots passing through each other between ticks must disappear.
start()
cpu.mem_write(shots,struct.pack('<3i',80,87,0))
call('simulate')
assert bullet_y(bolts)==bullet_y(shots)==0
assert word(sym['pending_sfx'])==1  # Intercepting a shot is not a drone hit.
start()
for _ in range(50):
    call('simulate',1|4)
assert state()[9:11]==(9,50)
for _ in range(50):
    call('simulate',2|8)
assert state()[9:11]==(150,117)
start()
for tick in range(1800):
    call('simulate')
    if scene()!=1: break
assert scene()==3 and state()[4]==0
print('Idle pilot lost at',state()[0])
start()
waves=set()
powered=False
for tick in range(2000):
    t,w,age,points,lives,cd,shield,power,kills,x,y,cx,cy=state()
    if w not in waves:
        print('Wave',w,'at',t,'lives',lives,'score',points)
        waves.add(w)
    target=80
    if w<4:
        enemies=[struct.unpack('<6i',cpu.mem_read(base+52+24*i,24)) for i in range(8)]
        live=[e for e in enemies if e[3] and e[1]<y-8]
        if live:
            target=max(live,key=lambda d:d[1])[0]
        if cy and cy<y+7:
            target=cx
    else:
        phase=(age+9)%212
        target=80+phase if phase<53 else (186-phase if phase<159 else phase-132)
        if age==45: snapshot('Boss')
    if power and not powered:
        powered=True
        print('Power-up at',t)
    if t==96: snapshot('Battle')
    if power==121: snapshot('Triple')
    call('silence')  # Inspect only this step's events, including the final boss hit.
    call('simulate',16 | (1 if target<x-1 else 2 if target>x+1 else 0))
    if scene()!=1: break
print('Final',scene(),state())
assert waves=={1,2,3,4} and powered
assert scene()==4 and state()[3]>=1000
assert word(sym['pending_sfx'])&2
snapshot('Victory')
