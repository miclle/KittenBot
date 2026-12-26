"""Exercise MBV2 output and failure cleanup with short FFmpeg fixtures."""
from pathlib import Path
import subprocess
import tempfile
import unittest

from convert_sd import HEADER, RECORD, convert, new_movie


class ConversionTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.target = self.root / 'MARS.MBV'

    def movie(self, seconds):
        source = self.root / f'audio-{seconds}.mkv'
        subprocess.run(['ffmpeg', '-nostdin', '-v', 'error',
                        '-f', 'lavfi', '-i', 'color=c=blue:s=160x128:r=8:d=1',
                        '-f', 'lavfi', '-i', f'anullsrc=r=16000:cl=mono:d={seconds}',
                        '-c:v', 'ffv1', '-c:a', 'pcm_s16le', str(source)], check=True)
        return source

    def test_duration_mismatch_then_retry(self):
        with self.assertRaisesRegex(ValueError, 'durations differ'):
            convert(self.movie(2), self.target)
        self.assertFalse(self.target.exists())
        source = self.movie(1)
        convert(source, self.target)
        result = self.target.read_bytes()
        self.assertEqual(HEADER.unpack_from(result), (b'MBV2', 160, 128, 8, 16000, 8))
        self.assertEqual(len(result), 512 + 8 * RECORD)
        with self.assertRaises(FileExistsError):
            convert(source, self.target)
        self.assertEqual(self.target.read_bytes(), result)

    def test_interrupt(self):
        with self.assertRaises(KeyboardInterrupt):
            with new_movie(self.target) as out:
                out.write(bytes(512))
                raise KeyboardInterrupt
        self.assertFalse(self.target.exists())

    def test_replacement_survives_error(self):
        with self.assertRaisesRegex(OSError, 'write failed'):
            with new_movie(self.target):
                self.target.rename(self.root / 'partial')
                self.target.write_bytes(b'replacement')
                raise OSError('write failed')
        self.assertEqual(self.target.read_bytes(), b'replacement')


if __name__ == '__main__':
    unittest.main()
