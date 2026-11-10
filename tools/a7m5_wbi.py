#!/usr/bin/env python3
"""Read the supplied M5 WBI2/LZ77 image; unknown physical gaps stay unknown."""
import bisect
import ctypes
import functools
import hashlib
import json
import operator
from pathlib import Path
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
HEADER = struct.Struct('<4sI10Q')
SECTION = struct.Struct('<8Q')
SOURCE_SHA = 'bac110d0f567c79cbc9b81457926faebe240a2c3d549e56d0ee945bb1b5d91eb'


def metadata(data):
    if len(data) < HEADER.size:
        raise ValueError('truncated WBI2 header')
    magic, pad, count, flags, resume, version, sector, real, ks, kl, kc, original = HEADER.unpack_from(data)
    if magic != b'WBI2' or pad or flags != 9 or sector != 512:
        raise ValueError('expected M5 WBI2 with WBI_COMPRESS|WBI_LZ77_COMPRESS')
    end = sector + real
    if not 0 < count <= 65536 or end + count * SECTION.size > len(data) or original > 1 << 30:
        raise ValueError('invalid WBI2 extents')
    rows, offset = [], sector
    for i in range(count):
        fields = SECTION.unpack_from(data, end + i * SECTION.size)
        addr, rlen, checksum, flag, olen, virtual, check, reserved = fields
        if functools.reduce(operator.xor, fields[:6], 0x0f0f0f0f) != check:
            raise ValueError('WBI2 metadata checksum: ' + str(i))
        if flag & ~1 or not olen or olen % 4096 or addr % 4096 or olen > 0x2000000:
            raise ValueError('unsupported WBI2 section: ' + str(i))
        if flag & 1:
            if rlen:
                raise ValueError('zero section has compressed data')
        elif not 0 < rlen <= 0x1000000:
            raise ValueError('compressed section size outside bound')
        if offset + rlen > end:
            raise ValueError('compressed data overlaps metadata')
        rows.append({'index': i, 'physical': addr, 'virtual': virtual, 'bytes': olen,
                     'file_offset': offset, 'compressed_bytes': rlen, 'zero_filled': bool(flag & 1)})
        offset += (rlen + sector - 1) & ~(sector - 1)
    if offset != end or sum(r['bytes'] for r in rows) != original:
        raise ValueError('WBI2 data totals disagree')
    ordered = sorted(rows, key=lambda row: row['physical'])
    for left, right in zip(ordered, ordered[1:]):
        if left['physical'] + left['bytes'] > right['physical']:
            raise ValueError('WBI2 physical sections overlap')
    return {'flags': flags, 'sector_bytes': sector, 'resume': resume, 'device_version': version,
            'stored_data_bytes': real, 'snapshot_bytes': original,
            'trailing_bytes': len(data) - end - count * SECTION.size, 'sections': rows}


class Snapshot:
    def __init__(self, rows, contents):
        self.sections = sorted(zip(rows, contents), key=lambda item: item[0]['physical'])
        self.starts = [item[0]['physical'] for item in self.sections]

    def read(self, address, size):
        if size < 0 or size > 0x4000000:
            raise ValueError('snapshot read outside bound')
        result = bytearray()
        while size:
            index = bisect.bisect_right(self.starts, address) - 1
            if index < 0:
                raise ValueError('snapshot read touches unknown physical memory')
            row, data = self.sections[index]
            start = address - row['physical']
            if start >= row['bytes']:
                raise ValueError('snapshot read touches unknown physical memory')
            count = min(size, row['bytes'] - start)
            result.extend(data[start:start + count])
            address += count
            size -= count
        return bytes(result)


def decode(path, destination):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != SOURCE_SHA:
        raise ValueError('WBI image identity differs from supplied M5 archive')
    report = metadata(data)
    destination.mkdir(parents=True, exist_ok=False)
    helper = destination / 'sony-lz77.so'
    subprocess.run(['cc', '-std=c11', '-O2', '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror',
                    str(ROOT / 'source/native/sony-lz77.c'), '-o', str(helper)], check=True)
    lib = ctypes.CDLL(str(helper.resolve()))
    lib.sony_lz77_decode.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_void_p, ctypes.c_ulong]
    lib.sony_lz77_decode.restype = ctypes.c_int
    contents, candidates = [], []
    for row in report['sections']:
        if row['zero_filled']:
            decoded = bytes(row['bytes'])
        else:
            off = row['file_offset']
            source = ctypes.create_string_buffer(data[off:off + row['compressed_bytes']])
            output = ctypes.create_string_buffer(row['bytes'])
            rc = lib.sony_lz77_decode(source, row['compressed_bytes'], output, row['bytes'])
            if rc:
                raise ValueError('LZ77 exact-length decode failed: section %d rc=%d' % (row['index'], rc))
            decoded = output.raw
        row['sha256'] = hashlib.sha256(decoded).hexdigest()
        row['decoded_file'] = 'section-%04d.bin' % row['index']
        (destination / row['decoded_file']).write_bytes(decoded)
        contents.append(decoded)
        start = 0
        while True:
            pos = decoded.find(b'BK4\0', start)
            if pos < 0:
                break
            start = pos + 4
            if pos >= 12 and decoded[pos - 8:pos - 4] == b'\xaa' * 4:
                candidates.append({'physical': row['physical'] + pos - 12,
                                   'section': row['index'], 'offset': pos - 12})
    snapshot = Snapshot(report['sections'], contents)
    for candidate in candidates:
        header = snapshot.read(candidate['physical'], 256)
        candidate['header_hex'] = header.hex()
        candidate['header_sha256'] = hashlib.sha256(header).hexdigest()
        candidate['u32'] = list(struct.unpack('<64I', header))
    report.update(source_sha256=SOURCE_SHA, source=str(path), backup_header_candidates=candidates,
                  all_sections_decoded=True, unknown_gaps_are_not_zero=True,
                  guest_restored=False, original_ap_verified=False)
    (destination / 'layout.json').write_text(json.dumps(report, indent=2) + '\n')
    return report


if __name__ == '__main__':
    report = decode(ROOT / 'runtime/prepared/imports/dev/nflasha5',
                    ROOT / 'runtime/research/wbi/decoded')
    print(json.dumps({key: value for key, value in report.items() if key != 'sections'}, indent=2))
