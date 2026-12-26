"""Decode a local video with FFmpeg for the MeowBit USB player."""
import argparse
import errno
from contextlib import closing, contextmanager
from pathlib import Path
import re
import sys
import secrets
import struct
import subprocess
import time
from collections.abc import Iterator
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from usb.core import Device


def decode(path: Path, fps: int, start: float = 0, duration: float | None = None,
           *, small: bool = False) -> Iterator[bytes]:
    width, height, fmt, channels = (80, 64, 'rgb24', 3) if small else (160, 128, 'rgb565be', 2)
    size = width * height * channels
    # Transpose to the panel's column-major order, without mirroring.
    filters = (f'fps={fps},scale={width}:{height}:force_original_aspect_ratio=decrease:'
               f'reset_sar=1:flags=area,pad={width}:{height}:(ow-iw)/2:(oh-ih)/2,'
               'transpose=cclock_flip')
    cmd = ['ffmpeg', '-nostdin', '-v', 'error', '-ss', str(start), '-i',
           str(path.resolve(strict=True)), '-map', '0:v:0', '-an', '-vf', filters]
    if duration is not None:
        cmd += ['-t', str(duration)]
    cmd += ['-pix_fmt', fmt, '-f', 'rawvideo', 'pipe:1']
    with subprocess.Popen(cmd, stdout=subprocess.PIPE) as proc:
        try:
            while data := proc.stdout.read(size):
                if len(data) != size:
                    raise ValueError('FFmpeg 输出的画面不完整')
                yield data
            if proc.wait():
                raise ValueError('FFmpeg 解码失败')
        finally:
            if proc.poll() is None:
                proc.kill()


def pack(source: Path, output: Path) -> None:
    from PIL import Image

    clip = bytearray()
    for data in decode(source, 8, duration=2.25, small=True):
        image = Image.frombytes('RGB', (64, 80), data).quantize(colors=16)
        palette = bytes(image.getpalette()).ljust(48, b'\0')
        for r, g, b in struct.iter_unpack('BBB', palette[:48]):
            clip.extend(struct.pack('>H', (r >> 3) << 11 | (g >> 2) << 5 | b >> 3))
        px = image.tobytes()
        clip.extend(a | b << 4 for a, b in zip(px[::2], px[1::2]))
    if len(clip) != 18 * (32 + 2560):
        raise ValueError('内置短片需要 18 帧，至少 2.25 秒')
    output.write_bytes(clip)


def send_frame(dev: 'Device', pixels: bytes, token: int, index: int) -> int:
    import usb.util

    for attempt in range(3):
        token = (token + 1) & 0xffffffff
        header = struct.pack('<4sI', b'MBV1', token)
        phase = '帧头'
        try:
            if dev.write(1, header, 2000) != len(header):
                raise OSError(errno.EIO, '短写')
            phase = '画面'
            # Keep each bulk transfer short and aligned to 64-byte packets.
            for offset in range(0, len(pixels), 8192):
                chunk = pixels[offset:offset + 8192]
                if dev.write(1, chunk, 2000) != len(chunk):
                    raise OSError(errno.EIO, '短写')
            phase = '回执'
            for _ in range(3):  # discard stale replies after an interrupted run
                reply = bytes(dev.read(129, 64, 2000))
                if len(reply) == 8 and reply[:4] == header[4:]:
                    return token
            raise OSError(errno.EIO, '帧编号不匹配')
        except OSError as exc:
            reason = f'第 {index + 1} 帧 USB {phase}传输失败，{exc}'
            if attempt == 2 or exc.errno not in (None, errno.EIO, errno.ETIMEDOUT, errno.EPIPE):
                raise ValueError(reason) from exc
            print(f'{reason}，重试 {attempt + 1}/2', file=sys.stderr)
            usb.util.dispose_resources(dev)
            time.sleep(0.05)
            usb.util.claim_interface(dev, 1)
    raise AssertionError('unreachable')


@contextmanager
def device(*, streaming: bool = False) -> Iterator['Device']:
    import usb.backend.libusb1
    import usb.core
    import usb.util

    backend = usb.backend.libusb1.get_backend()
    if not backend:
        backend = usb.backend.libusb1.get_backend(
            find_library=lambda _: '/opt/homebrew/lib/libusb-1.0.dylib')
    if not backend:
        raise ValueError('需要 libusb，请执行 brew install libusb')
    devices = list(usb.core.find(find_all=True, idVendor=0xcafe, idProduct=0x40f1,
                                 backend=backend))
    if len(devices) != 1:
        raise ValueError('请只连接一台喵比特')
    dev = devices[0]
    try:
        if (dev.product != 'MeowBit XUEERSI UF2' or
                not re.fullmatch(r'MBX-[0-9A-F]{24}', dev.serial_number or '')):
            raise ValueError('未识别到喵比特视频设备')
        interface = next((i for i in dev.get_active_configuration()
                          if i.bInterfaceNumber == 1 and i.bInterfaceClass == 255
                          and {ep.bEndpointAddress for ep in i} == {1, 129}), None)
        if interface is None or interface.bInterfaceProtocol not in (0, 1):
            raise ValueError('未找到兼容的视频接口，请确认固件版本')
        if streaming and interface.bInterfaceProtocol == 1:
            raise ValueError('Arcade 合集不支持 USB 推流，请使用 Video.uf2 或 SDVideo.uf2')
        usb.util.claim_interface(dev, 1)
        yield dev
    finally:
        usb.util.dispose_resources(dev)


def status() -> None:
    states = ('open', 'playing', 'paused', 'end', 'no card', 'no file', 'bad file',
              'read error', 'audio error', 'USB', 'arcade')
    with device() as dev:
        dev.write(1, b'STAT', 2000)
        reply = bytes(dev.read(129, 64, 3000))
        if len(reply) not in (32, 36, 48):
            raise ValueError('需要 SDVideo 或 Arcade 固件')
        state, index, total, shown, late, remaining, duty, muted = struct.unpack_from('<8I', reply)
        volume = int.from_bytes(reply[32:36], 'little') if len(reply) >= 36 else 1
        panel = ''
        if len(reply) == 48:
            lcd, readable, resets = struct.unpack_from('<3I', reply, 36)
            panel = f' lcd={lcd:04x} readable={readable} resets={resets}'
        print(f'{states[state]}  {index}/{total}  {index/8:.2f}s  shown={shown}  late={late}  '
              f'audio_dma={remaining}  pwm={duty}  muted={muted}  volume={volume}{panel}')


def play(source: Path, fps: int, start: float, duration: float | None, audio: bool) -> None:
    player = None
    try:
        with device(streaming=True) as dev, closing(decode(source, fps, start, duration)) as frames:
            first = None
            count = skipped = 0
            token = secrets.randbits(32)
            for index, pixels in enumerate(frames):
                if first is None:
                    if audio:
                        player = subprocess.Popen([
                            'ffplay', '-v', 'error', '-nodisp', '-vn', '-autoexit',
                            '-ss', str(start), str(source.resolve(strict=True))
                        ], stdin=subprocess.DEVNULL)
                    first = time.monotonic()
                if player and player.poll() not in (None, 0):
                    print('Mac 音轨播放失败，继续发送画面', file=sys.stderr)
                    player = None
                delay = first + index / fps - time.monotonic()
                if delay <= -1 / fps:
                    skipped += 1
                    continue
                if delay > 0:
                    time.sleep(delay)
                token = send_frame(dev, pixels, token, index)
                count += 1
                if count == 1 or count % (fps * 10) == 0:
                    print(f'{start + index / fps:.2f}s  已确认 {count} 帧，跳过 {skipped} 帧',
                          flush=True)
            if not count:
                raise ValueError('指定时段没有视频帧')
            elapsed = time.monotonic() - first
            print(f'写屏完成 {count} 帧，跳过 {skipped} 帧，用时 {elapsed:.2f}s，'
                  f'平均 {count / elapsed:.2f} fps')
    finally:
        if player and player.poll() is None:
            player.terminate()
            try:
                player.wait(timeout=2)
            except subprocess.TimeoutExpired:
                player.kill()
                player.wait()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('status')
    build = commands.add_parser('pack')
    build.add_argument('source', type=Path)
    build.add_argument('output', type=Path)
    stream = commands.add_parser('play')
    stream.add_argument('source', type=Path)
    stream.add_argument('--fps', type=int, choices=range(1, 25), default=8)
    stream.add_argument('--audio', action='store_true', help='在 Mac 上播放音轨')
    stream.add_argument('--start', type=float, default=0, help='起点（秒）')
    stream.add_argument('--duration', type=float, help='播放时长（秒）')
    args = parser.parse_args()
    try:
        if args.command == 'pack':
            pack(args.source, args.output)
        elif args.command == 'status':
            status()
        else:
            play(args.source, args.fps, args.start, args.duration, args.audio)
    except (OSError, ValueError) as error:
        raise SystemExit(str(error))
    except KeyboardInterrupt:
        raise SystemExit(130)
