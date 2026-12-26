"""Convert a local movie to the sector-aligned MeowBit MBV2 format."""
import argparse
from collections.abc import Iterator
from contextlib import contextmanager
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from typing import BinaryIO

VIDEO_BYTES = 160 * 128 * 2
SAMPLES = 16000 // 8
RECORD = VIDEO_BYTES + 2048
HEADER = struct.Struct('<4s5I')


@contextmanager
def new_movie(target: Path) -> Iterator[BinaryIO]:
    # Exclusive creation also works on FAT32. Never remove a pre-existing
    # file or a replacement that appeared while conversion was running.
    out = target.open('xb')
    created = os.fstat(out.fileno())
    try:
        with out:
            yield out
    except BaseException:
        try:
            if os.path.samestat(created, target.lstat()):
                target.unlink()
        except FileNotFoundError:
            pass
        raise


def convert(source: Path, target: Path) -> None:
    common = ['ffmpeg', '-nostdin', '-v', 'error', '-i', str(source.resolve(strict=True))]
    video = ('fps=8:start_time=0,scale=160:128:force_original_aspect_ratio=decrease:'
             'reset_sar=1:flags=area,format=rgb24,pad=160:128:(ow-iw)/2:(oh-ih)/2,'
             'transpose=cclock_flip')
    # Keep the original time line. Limit bass and lift dialogue for the small buzzer.
    audio = ('aresample=16000:async=1:first_pts=0,highpass=f=220,'
             'acompressor=threshold=0.08:ratio=3:attack=8:release=150:makeup=2')
    if target.exists():
        raise FileExistsError(target)
    with tempfile.TemporaryFile() as pcm:
        subprocess.run(common + ['-map', '0:a:0', '-ac', '1', '-af', audio,
                                 '-ar', '16000', '-f', 'u8', 'pipe:1'], stdout=pcm, check=True)
        samples = pcm.tell()
        print('PCM samples:', samples, flush=True)
        pcm.seek(0)
        cmd = common + ['-map', '0:v:0', '-vf', video, '-pix_fmt', 'rgb565be',
                        '-f', 'rawvideo', 'pipe:1']
        with new_movie(target) as out, subprocess.Popen(cmd, stdout=subprocess.PIPE) as decoder:
            count = 0
            try:
                out.write(bytes(512))
                while pixels := decoder.stdout.read(VIDEO_BYTES):
                    if len(pixels) != VIDEO_BYTES or out.tell() + RECORD >= 2**32:
                        raise ValueError('Incomplete frame or FAT32 size limit reached')
                    out.write(pcm.read(SAMPLES).ljust(2048, b'\x80'))
                    out.write(pixels)
                    count += 1
                    if count % 4000 == 0:
                        print(count, 'frames', flush=True)
                if decoder.wait() or not count or abs(count * SAMPLES - samples) > 2 * SAMPLES:
                    raise ValueError('Decode failed or audio/video durations differ')
                out.seek(0)
                out.write(HEADER.pack(b'MBV2', 160, 128, 8, 16000, count))
            finally:
                if decoder.poll() is None:
                    decoder.kill()
        print(count, 'frames,', count / 8, 'seconds,', 512 + count * RECORD, 'bytes')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('target', type=Path)
    args = parser.parse_args()
    convert(args.source, args.target)
