"""Ask a running game to enter UF2 and install a local game on macOS."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import time

VOLUMES = Path('/Volumes')
ROOT = Path(__file__).resolve().parent.parent
DEVICE = 'cafe:40f1'
APP = 0x08010000


def require(condition, message):
    if not condition:
        raise ValueError(message)


def validate(data):
    require(0 < len(data) <= 512*256 and len(data) % 512 == 0, 'UF2 长度错误')
    for n in range(len(data)//512):
        offset = n*512
        require(struct.unpack_from('<8I', data, offset) == (
            0x0A324655, 0x9E5D5157, 0x2000, APP+n*256,
            256, n, len(data)//512, 0x57755a57
        ) and struct.unpack_from('<I', data, offset+508)[0] == 0x0AB16F30,
                f'UF2 第 {n} 块不符合本机应用区格式')
    sp, pc = struct.unpack_from('<II', data, 32)
    require(sp == 0x20017ff8 and pc & 1 and APP < pc < APP+len(data)//2,
            '复位向量错误')


def dfu(*args):
    proc = subprocess.run(['dfu-util', '-d', DEVICE, *args],
                          capture_output=True, text=True, timeout=10)
    if proc.returncode:
        raise ValueError(proc.stdout + proc.stderr)
    return proc.stdout + proc.stderr


def runtime():
    output = dfu('-l')
    devices = [line for line in output.splitlines() if 'Found Runtime:' in line]
    if not devices:
        return None
    require(len(devices) == 1, '请只连接一台游戏机')
    serial = re.search(r'serial="(MBX-[0-9A-F]{24})"', devices[0])
    require(serial and 'name="MeowBit XUEERSI UF2"' in devices[0],
            'USB 更新接口不匹配，未发送复位请求')
    return serial[1]


def volume():
    disks = [p for p in VOLUMES.glob('ARCADE-F4*') if p.is_mount()]
    require(len(disks) <= 1, '存在多个下载盘')
    if not disks:
        return None
    disk = disks[0]
    info = (disk/'INFO_UF2.TXT').read_text().splitlines()
    require('Board-ID: XUEERSI-MEOWBIT' in info and
            'Model: Kittenbot / MeowBit XUEERSI' in info, '下载盘板型不符')
    return disk


def wait_for(test, message, seconds=16):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        time.sleep(0.4)
        result = test()
        if result:
            return result
    raise ValueError(message)


def check_current(disk, expected):
    validate(expected)
    with (disk/'CURRENT.UF2').open('rb') as f:
        f.seek(256*512)
        current = f.read(len(expected))
    require(len(current) == len(expected) and all(
        current[i+32:i+288] == expected[i+32:i+288]
        for i in range(0, len(expected), 512)), '现有固件与预期不符，停止写入')
    print('应用区读回匹配', len(expected)//2, '字节')


def install(game, expect):
    data = (ROOT/(game+'.uf2')).read_bytes()
    validate(data)
    print(game, hashlib.sha256(data).hexdigest(), flush=True)
    disk = volume()
    serial = runtime()
    require(not (disk and serial), '同时存在下载盘和运行中的游戏机，无法唯一识别')
    if not disk:
        require(serial, '未找到游戏机。确认 USB 连接，旧版固件需先进入下载模式。')
        print('请求进入下载模式', serial, flush=True)
        dfu('-S', serial, '-e')
        disk = wait_for(volume, '未检测到下载盘，未写入')
    if expect:
        check_current(disk, expect.read_bytes())
    require(volume() == disk, '下载盘已改变')
    with (disk/(game.upper()+'.UF2')).open('xb', buffering=0) as f:
        require(f.write(data) == len(data), 'UF2 写入不完整')
        os.fsync(f.fileno())
    print('写入并同步', len(data), '字节，等待游戏启动', flush=True)
    wait_for(lambda: not disk.is_mount(), '下载盘未退出，请检查设备')
    after = wait_for(runtime, '已写入，未确认 USB 更新接口重新上线')
    require(not serial or serial == after, '重启后设备序列号不一致')
    print('游戏 USB 更新接口已上线', after)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('game', choices=['Arcade', 'Snake', 'QuickPaw', 'PawDrop', 'Video', 'SDVideo'])
    parser.add_argument('--expect', type=Path, help='写入前比对本机应用区与指定的旧游戏')
    args = parser.parse_args()
    try:
        install(args.game, args.expect)
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        raise SystemExit(str(exc))
