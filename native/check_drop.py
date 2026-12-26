"""Exercise Paw Drop's ARM binary, including the actual SPI byte stream."""
from pathlib import Path
import struct
from check_sound import watch_pwm, check_pwm
import subprocess
import sys

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_SP
from flash import validate, ROOT

uf2 = (ROOT/'PawDrop.uf2').read_bytes()
validate(uf2)
image = b''.join(uf2[i+32:i+288] for i in range(0,len(uf2),512))
assert image.startswith(Path('pawdrop.bin').read_bytes())
base = 0x08010000
sp, entry = struct.unpack_from('<II', image)
cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
cpu.mem_map(base,65536)
cpu.mem_write(base,image)
cpu.mem_map(0x20000000,96*1024)
cpu.mem_map(0x40000000,0x24000)
cpu.reg_write(UC_ARM_REG_SP,sp)
cpu.mem_write(0x40003808,struct.pack('<I',3))
symbols = {r.split()[-1]:int(r.split()[0],16) for r in
           subprocess.check_output(['arm-none-eabi-nm','pawdrop.elf'],text=True).splitlines()}


def word(name):
    return struct.unpack('<I',cpu.mem_read(symbols[name],4))[0]


def put(name,value):
    cpu.mem_write(symbols[name],struct.pack('<I',value))


clock = epoch = frame = 0
wire = bytearray()
frames = []
# Start, move, rotate, soft drop, pause and resume, then force test boards.
keys = ['A','L','A','D','B','B','R','U','U','U','B','B','L','U','A','']


def tick(cpu,access,address,size,value,user):
    global clock
    clock+=1
    delay = 1300 if frame==6 else 105
    key = keys[frame-1] if frame and delay<=clock-epoch<delay+18 else ''
    for gpio,pins in [(0x40020010,{'L':7,'D':5,'U':6}),(0x40020410,{'R':2,'A':9}),
                      (0x40020810,{'B':3})]:
        level = sum(1<<bit for k,bit in pins.items() if key!=k)
        cpu.mem_write(gpio,struct.pack('<I',level))
    cpu.mem_write(address,struct.pack('<I',clock))


def spi(cpu,access,address,size,value,user):
    assert size==1
    wire.append(value)


def draw(cpu,pc,size,user):
    global frame,epoch
    if frame:
        if frame==1:
            window=bytes.fromhex('2a 0000 007f 2b 0000 009f 2c')
            init,data=bytes(wire).split(window)
            assert bytes.fromhex('36 40') in init
        else:
            data=bytes(wire)
        raw=cpu.mem_read(symbols['frame'],40960)
        raw[::2],raw[1::2]=raw[1::2],raw[::2]
        assert len(data)==40960 and data==raw
        frames.append(data)
        wire.clear()
    frame+=1
    epoch=clock
    state=word('mode')
    print(frame,state,word('px'),word('py'),word('kind'),word('score'),word('rows'))
    if frame==1:
        assert state==0
    elif frame==2:
        assert state==1 and word('px')==4
    elif frame==3:
        assert word('px')==3
    elif frame==4:
        assert cpu.mem_read(symbols['piece'],2)==bytes([3,1])
    elif frame==5:
        assert word('py')==1
    elif frame in (6,12):
        assert state==2
    elif frame in (7,13):
        assert state==1
    elif frame==8:
        assert word('px')==4
        # Bottom two rows match the rotated corner, with a marker above.
        put('rows',2)
        grid=bytearray(165)
        grid[132]=5
        grid[143:]=bytes([1]*22)
        grid[147]=grid[148]=grid[158]=0
        cpu.mem_write(symbols['pile'],bytes(grid))
    elif frame==9:
        assert word('rows')==4 and word('score')==401 and word('next')==8
        assert cpu.mem_read(symbols['pile'],165)==bytes(154)+bytes([5])+bytes(10)
    elif frame==10:
        assert word('kind')==8
        grid=bytearray(165)
        grid[147:150]=grid[158:161]=bytes([2]*3)
        cpu.mem_write(symbols['pile'],bytes(grid))
    elif frame==11:
        assert word('score')==433 and not any(cpu.mem_read(symbols['pile'],165))
    elif frame==14:
        # Hard drop into an obstructed spawn, then retry.
        cpu.mem_write(symbols['pile']+11*3,bytes([1]*11))
        cpu.mem_write(symbols['pile']+11*3,b'\0')
        cpu.mem_write(symbols['pile']+6,bytes([1]))
        put('next',2)
    elif frame==15:
        assert state==3
    elif frame==16:
        assert state==1 and word('best')==434 and word('score')==0
        assert not any(cpu.mem_read(symbols['pile'],165))
    elif frame==17:
        assert state==1 and word('py')==1
        cpu.emu_stop()


cpu.hook_add(UC_HOOK_CODE,draw,begin=symbols['draw'],end=symbols['draw'])
cpu.hook_add(UC_HOOK_MEM_READ,tick,begin=0x40000024,end=0x40000024)
cpu.hook_add(UC_HOOK_MEM_WRITE,spi,begin=0x4000380c,end=0x4000380c)
periods=watch_pwm(cpu)
cpu.emu_start(entry,base+len(image),count=70000000)
check_pwm(periods,[1350,800,620,2200,950])
assert len(frames)==16 and frames[4]==frames[6] and frames[10]==frames[12]
print('Paw Drop: 16 full frames, controls, gravity, pause, 2 rows, star, game over and retry passed')
if len(sys.argv)>1:
    for i,data in enumerate(frames):
        (Path(sys.argv[1])/f'drop-{i+1}.rgb565').write_bytes(data)
