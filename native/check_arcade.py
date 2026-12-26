"""Check menu navigation and in-game exits against the combined Thumb image."""
from pathlib import Path
import struct
from check_sound import watch_pwm, check_pwm
import subprocess
import sys

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_SP
from flash import ROOT, validate

uf2=(ROOT/'Arcade.uf2').read_bytes()
validate(uf2)
data=b''.join(uf2[i+32:i+288] for i in range(0,len(uf2),512))
assert data.startswith(Path('arcade.bin').read_bytes())
sp,pc=struct.unpack_from('<II',data)
cpu=Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
cpu.mem_map(0x08010000,65536)
cpu.mem_write(0x08010000,data)
cpu.mem_map(0x20000000,96*1024)
cpu.mem_write(0x20000000,b'\xa5'*(96*1024))
cpu.mem_map(0x40000000,0x24000)
cpu.mem_write(0x40003808,struct.pack('<I',3))
cpu.reg_write(UC_ARM_REG_SP,sp)
sym={r.split()[-1]:int(r.split()[0],16) for r in
     subprocess.check_output(['arm-none-eabi-nm','arcade.elf'],text=True).splitlines() if r.split()[1] in ('b','B')}


def register(address):
    return struct.unpack('<I',cpu.mem_read(address,4))[0]


def word(name):
    return register(sym[name])


# Screen expected after the previous event, then key to send. B+ means hold
# beyond the pause frame until after the menu has actually appeared.
steps=[
    ('M0','U'), ('M4','R'), ('M0','A'), ('S0','A'), ('S1','B'),
    ('S2','B'), ('S1','B+'), ('S2',''), ('M0','D'), ('M1','A'),
    ('D0','A'), ('D1','B'), ('D2','B'), ('D1','B+'), ('D2',''),
    ('M1','R'), ('M2','A'), ('P0','A'), ('P1','B'), ('M2','L'),
    ('M1','A'), ('D0','B'), ('M1','U'), ('M0','A'), ('S0','B'),
    ('M0','L'), ('M4','L'), ('M3','L'), ('M2','A'), ('P0','B'), ('M2','D'), ('M3','D'), ('M4','D'),
    ('M0','A'), ('S0','A'), ('S1','B'), ('S2','A'),
    ('M0','D'), ('M1','A'), ('D0','A'), ('D1','B'), ('D2','A'),
    ('M1','U'), ('M0','A'), ('S0','A'), ('S1',''), ('S3','B'),
    ('M0','D'), ('M1','A'), ('D0','A'), ('D1','U'), ('D3','B'),
    ('M1','D'), ('M2','A'), ('P0','A'), ('P1',''), ('P2','A'), ('P3','B'),
    ('M2','D'), ('M3','A'), ('F0','B'), ('M3','A'), ('F0','A'),
    ('F1','B'), ('F2','B'), ('F1','B'), ('F2','A'), ('M3','D'), ('M4','D'), ('M0','')
]
# Replay the same controls with sound on, muted, then restored. In between,
# long-press B in the menu to verify LCD recovery does not change the setting.
run=steps[:-1]
steps=run+[('M0','B')]+run+[('M0','B+'),('M0','B')]+steps
mute_start=len(run)+1
mute_end=2*mute_start+1
sounds=[950,950,1800,850,2450]
clock=begin=end=0
key=''
frames={}
count=0
wire=bytearray()
window=bytes.fromhex('2a 0000 007f 2b 0000 009f 2c')
writing=False


def tick(cpu,access,address,size,value,user):
    global clock
    clock+=1
    assert clock<68000,(count,clock)
    cpu.mem_write(0x40000024,struct.pack('<I',clock))
    down=key if begin<=clock<end else ''
    for gpio,pins in [(0x40020010,{'L':7,'D':5,'U':6}), (0x40020410,{'R':2,'A':9}),
                      (0x40020810,{'B':3})]:
        levels=sum(1<<pin for name,pin in pins.items() if name!=down)
        cpu.mem_write(gpio,struct.pack('<I',levels))


def spi(cpu,access,address,size,value,user):
    global begin,end,key,count,writing
    assert size==1
    wire.append(value)
    if not writing:
        assert len(wire)<100
        if wire.endswith(window):
            writing=True
            wire.clear()
        return
    if len(wire)<40960:
        return
    buf=cpu.mem_read(sym['frame'],40960)
    buf[::2],buf[1::2]=buf[1::2],buf[::2]
    assert wire==buf,('display drift',count)
    name,action=steps[count]
    muted=mute_start<=count<mute_end
    if muted:
        assert not register(0x40023840)&4 and not register(0x4000083c)
        assert not word('pending_sfx') and not word('active_sfx')
        assert len(periods)==len(sounds), ('unexpected sound in mute mode',count)

    if name in ('S2','D2','F2'):
        assert not register(0x4000083c) and not word('pending_sfx') and not word('active_sfx')
    if name[0]=='M':
        assert word('selected')==int(name[1])
        # Toggle track and thumb positions must agree with the audio state.
        def pixel(x):
            return struct.unpack_from('>H',wire,2*(x*128+118))[0]
        assert (pixel(121),pixel(137))==((0x1087,0xfc31) if muted else (0x47d7,0x1087))
        if action=='B+':
            writing=False  # expect an explicit new address window next
        assert not register(0x40023840)&4 and not register(0x4000083c)
        assert struct.unpack_from('>H',wire,2*(38*128+26+19*int(name[1])))[0] == (0x47d7,0xff0a,0x563f,0xfc31,0x37f2)[int(name[1])]
    elif name[0]=='S':
        assert word('state')==int(name[1])
    elif name[0]=='D':
        assert word('mode')==int(name[1])
    elif name[0]=='F':
        assert word('scene')==int(name[1])
        assert word('selected')==3
        if not muted:
            assert register(0x40023840)&4 and register(0x40000828)==15
            assert register(0x40000820)==256 and register(0x4000081c)==0x68
            assert (register(0x40020400)>>16)&3==2 and register(0x40020424)&15==2
    else:
        colors={'P0':0x563f,'P1':0xf9c9,'P2':0x37f2,'P3':0x37f2}
        assert struct.unpack_from('>H',wire,2*(10*128+82))[0]==colors[name]
        if name=='P3':
            assert struct.unpack_from('>H',wire,2*(23*128+10))[0]==0xfe04
    keyframe=name+'-off' if muted and name.startswith('M') else name
    if keyframe in frames and name[0]=='M':
        assert wire==frames[keyframe]
    # Put each game one move from losing for the last two return paths.
    if name=='S1' and not action:
        cpu.mem_write(sym['body'],bytes([18]))
    if name=='D1' and action=='U':
        cpu.mem_write(sym['pile']+2*11,bytes([1]*10))
        cpu.mem_write(sym['next'],struct.pack('<I',2))
    frames[keyframe]=bytes(wire)
    wire.clear()
    count+=1
    if action:
        begin=max(end,clock)+(5 if name=='F1' else 100)
        key=action[0]
        end=begin+(1400 if '+' in action else 30)
    if count==len(steps):
        cpu.emu_stop()


cpu.hook_add(UC_HOOK_MEM_READ,tick,begin=0x40000024,end=0x40000024)
# Quick Paw's release loop can read GPIO repeatedly between two timer reads.
def poll_a(cpu,access,address,size,value,user):
    if count and steps[count-1][0][0]=='P':
        tick(cpu,access,address,size,value,user)


cpu.hook_add(UC_HOOK_MEM_READ,poll_a,begin=0x40020410,end=0x40020410)
cpu.hook_add(UC_HOOK_MEM_WRITE,spi,begin=0x4000380c,end=0x4000380c)
periods=watch_pwm(cpu)
cpu.emu_start(pc,0x08020000,count=360000000)
check_pwm(periods,sounds*2)
assert count==len(steps)
print('Arcade:',count,'full frames, all 4 directions, 39 game visits, on/off/on, LCD refresh, pause, exit and wrap passed')
if len(sys.argv)>1:
    for name,frame in frames.items():
        (Path(sys.argv[1])/(name+'.rgb565')).write_bytes(frame)
