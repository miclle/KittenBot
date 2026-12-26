"""Exercise the UF2 receiver with actual decoded frames, without a USB device."""
from pathlib import Path
import struct
import subprocess

from unicorn import UC_ARCH_ARM, UC_MODE_MCLASS, UC_MODE_THUMB, Uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_SP

import flash
from video import decode


base = flash.APP
firmware = Path('../Video.uf2').read_bytes()
flash.validate(firmware)
image = b''.join(firmware[i+32:i+288] for i in range(0, len(firmware), 512))
assert image.startswith(Path('video.bin').read_bytes())
symbols = subprocess.check_output(['arm-none-eabi-nm', 'video.elf'], text=True)
addr = {line.split()[2]: int(line.split()[0], 16) for line in symbols.splitlines()
        if len(line.split()) == 3}
clip = Path('clip.bin').read_bytes()
offset = addr['clip'] - base
assert len(clip) == 46656 and image[offset:offset+len(clip)] == clip
cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
cpu.mem_map(base, 65536)
cpu.mem_write(base, image)
cpu.mem_map(0x20000000, 96 * 1024)
cpu.mem_map(0x40000000, 4096)
cpu.reg_write(UC_ARM_REG_SP, 0x20017ff8)


def send(packet: bytes) -> None:
    buf = 0x20016000
    cpu.mem_write(buf, packet)
    cpu.reg_write(UC_ARM_REG_R0, 0)
    cpu.reg_write(UC_ARM_REG_R1, buf)
    cpu.reg_write(UC_ARM_REG_R2, len(packet))
    cpu.reg_write(UC_ARM_REG_LR, base | 1)
    cpu.emu_start(addr['tud_vendor_rx_cb'] | 1, base, count=10000)


def ready() -> bool:
    return bool(cpu.mem_read(addr['complete'], 1)[0])


frames = list(decode(Path('../Orbit.mp4'), 8))
assert len(frames) == len(set(frames)) == 18
header = struct.pack('<4sI', b'MBV1', 99)
send(bytes(64))
assert not ready()
send(header)
send(frames[0][:64])
send(b'bad')
assert not ready() and not cpu.mem_read(addr['receiving'], 1)[0]
send(header)
send(frames[0][:64])
send(header)
for i in range(0, 40960, 64):
    assert not ready()
    send(frames[1][i:i+64])
assert ready()
send(bytes(64))
assert cpu.mem_read(addr['sequence'], 4) == header[4:]
assert cpu.mem_read(addr['frame'], 40960) == frames[1]
print('UF2, embedded loop, interrupted/restarted frames and 40960 RGB565 bytes verified')
