"""Pack and validate only Meowbit F401 application blocks."""
from pathlib import Path
import struct
import sys

app = 0x08010000
data = Path(sys.argv[1]).read_bytes()
stack, entry = struct.unpack_from('<II', data)
assert stack == 0x20017ff8 and entry & 1 and app < entry < app + len(data)
assert 0 < len(data) <= 65536
data += bytes([255]) * (-len(data) % 256)
blocks = len(data) // 256
out = bytearray()
for i in range(blocks):
    pos = i * 256
    out += struct.pack('<8I', 0x0A324655, 0x9E5D5157, 0x2000, app + pos,
                       256, i, blocks, 0x57755a57)
    out += data[pos:pos+256] + bytes(220) + struct.pack('<I', 0x0AB16F30)
Path(sys.argv[2]).write_bytes(out)
print(blocks, 'blocks, reset vector', hex(entry))
