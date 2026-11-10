import functools
import operator
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from a7m5_wbi import HEADER, SECTION, Snapshot, metadata


def sample(second_address=0x200002000):
    header = HEADER.pack(b'WBI2', 0, 2, 9, 0x200200000, 0x20060224,
                         512, 1024, 0, 0, 0xf0f0f0f, 8192)
    records = []
    for address in (0x200000000, second_address):
        fields = (address, 8, 0xf0f0f0f, 0, 4096, 0xffffff8000000000)
        check = functools.reduce(operator.xor, fields, 0xf0f0f0f)
        records.append(SECTION.pack(*fields, check, 0))
    return header.ljust(512, b'\0') + bytes(1024) + b''.join(records)


class WbiTests(unittest.TestCase):
    def test_sector_padding_and_metadata(self):
        result = metadata(sample())
        self.assertEqual([row['file_offset'] for row in result['sections']], [512, 1024])
        self.assertEqual(result['snapshot_bytes'], 8192)
        self.assertEqual(result['flags'], 9)

    def test_corruption_and_unknown_layout_rejected(self):
        broken = bytearray(sample())
        broken[1536 + 48] ^= 1
        flags = bytearray(sample())
        struct.pack_into('<Q', flags, 16, 1)
        for data in (sample()[:80], sample()[:-1], broken, flags, sample(0x200000000)):
            with self.subTest(length=len(data)), self.assertRaises(ValueError):
                metadata(data)

    def test_unknown_memory_is_not_filled(self):
        rows = [{'physical': 0x2000, 'bytes': 4}, {'physical': 0x2004, 'bytes': 4},
                {'physical': 0x2010, 'bytes': 4}]
        memory = Snapshot(rows, [b'ABCD', b'EFGH', b'IJKL'])
        self.assertEqual(memory.read(0x2001, 6), b'BCDEFG')
        for address, size in ((0x1fff, 1), (0x2007, 2), (0x2008, 1), (0x2000, -1)):
            with self.subTest(address=address), self.assertRaises(ValueError):
                memory.read(address, size)


if __name__ == '__main__':
    unittest.main()
