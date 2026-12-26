"""Check host capability selection against the shipped USB descriptors, offline."""
from pathlib import Path
import struct
from types import SimpleNamespace
from unittest.mock import MagicMock, patch

import usb.backend.libusb1
import usb.core
import usb.util

from flash import ROOT, validate
import video


def device_for(name):
    packed = (ROOT / (name + '.uf2')).read_bytes()
    validate(packed)
    image = b''.join(packed[i+32:i+288] for i in range(0, len(packed), 512))
    prefix = bytes.fromhex('09 04 01 00 02 ff 00')
    assert image.count(prefix) == 1
    offset = image.index(prefix)
    interface = MagicMock(bInterfaceNumber=1, bInterfaceClass=255,
                          bInterfaceProtocol=image[offset+7])
    endpoints = []
    for pos in (offset+9, offset+16):
        assert image[pos:pos+2] == b'\x07\x05'
        endpoints.append(SimpleNamespace(bEndpointAddress=image[pos+2]))
    interface.__iter__.return_value = endpoints
    dev = MagicMock(product='MeowBit XUEERSI UF2', serial_number='MBX-'+'0'*24)
    dev.get_active_configuration.return_value = [interface]
    return dev


with patch.object(usb.backend.libusb1, 'get_backend'), patch.object(usb.core, 'find') as find, \
        patch.object(usb.util, 'claim_interface') as claim, patch.object(usb.util, 'dispose_resources'):
    arcade = device_for('Arcade')
    find.return_value = [arcade]
    with patch.object(video, 'decode') as decode, patch.object(video.subprocess, 'Popen') as start:
        try:
            video.play(Path('unused.mp4'), 8, 0, None, True)
        except ValueError as error:
            assert 'Arcade' in str(error)
        else:
            raise AssertionError('Arcade accepted a stream')
        decode.assert_not_called()
        start.assert_not_called()
        claim.assert_not_called()
        arcade.write.assert_not_called()
    arcade.read.return_value = struct.pack('<12I', 10, *([0]*11))
    video.status()
    arcade.write.assert_called_once_with(1, b'STAT', 2000)
    for name in ('Video', 'SDVideo'):
        find.return_value = [device_for(name)]
        with video.device(streaming=True) as dev:
            claim.assert_called_with(dev, 1)
print('Arcade blocks streaming before decode and accepts STAT. Video and SDVideo accept streams.')
