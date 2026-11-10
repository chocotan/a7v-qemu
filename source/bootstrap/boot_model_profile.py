"""Generate boot observer pins and its projection from the authoritative service core."""
import hashlib
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[2]


def write_boot_model_profile(directory):
    core_path = ROOT / 'source/services/boot-factor/core.c'
    core = core_path.read_text()
    reader = core[core.index('static bf_u32 le32('):core.index('static void store32(')]
    projector = core[core.index('bf_u32 bf_project_domains('):core.index('int bf_model_matches(')]
    projector = projector.replace('bf_u32 bf_project_domains(', 'static bf_u32 boot_model_project(', 1)
    projection = (reader + projector).replace('le32(', 'boot_model_le32(')
    app_path = ROOT / 'runtime/prepared/root/usr/lib/appFw.so'
    app = app_path.read_bytes()
    sha = hashlib.sha256(app).hexdigest()
    assert sha == '23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472'
    assert app[:6] == b'\x7fELF\x02\x01' and struct.unpack_from('<HH', app, 16) == (3, 183)
    phoff = struct.unpack_from('<Q', app, 32)[0]
    phsize, phcount = struct.unpack_from('<HH', app, 54)
    assert phsize == 56 and phcount == 7
    loads = [p for i in range(phcount)
             if (p := struct.unpack_from('<IIQQQQQQ', app, phoff + i * phsize))[0] == 1]
    assert len(loads) == 2
    rx, rw = loads
    assert rx[1] == 5 and rx[2] == rx[3] == 0 and rx[5] == rx[6]
    assert rw[1] == 6 and rw[3] + rw[5] < 0x935a3c8 < rw[3] + rw[6] - 32
    pins = [(0, 0x1ec), (0x3b1cf58, 0x36c), (0x297a690, 0x98), (0x2ca257c, 12)]
    assert app[0x3b1cfc4:0x3b1cfc8] == bytes.fromhex('f7a87297')
    header = [f'/* Generated from appFw SHA256 {sha}; core SHA256 {hashlib.sha256(core.encode()).hexdigest()}. */',
              f'#define MODEL_APP_FILE_BYTES {len(app)}',
              f'#define MODEL_APP_RX_BYTES UINT64_C({rx[5]:#x})',
              f'#define MODEL_APP_BSS_BEGIN UINT64_C({(rw[3] + rw[5] + 4095) & ~4095:#x})',
              f'#define MODEL_APP_RW_END UINT64_C({rw[3] + rw[6]:#x})',
              'static const struct model_pin model_pins[] = {']
    for va, size in pins:
        assert size <= 1024 and va + size <= rx[5]
        data = ''.join(f'\\x{byte:02x}' for byte in app[va:va + size])
        header.append(f'    {{{va:#x}, {size}, (const unsigned char *)"{data}"}},')
    header += ['};', projection]
    path = directory / 'boot-model-profile.h'
    path.write_text('\n'.join(header) + '\n')
    return {'path': str(path), 'appFw_sha256': sha, 'appFw_bytes': len(app),
            'core_sha256': hashlib.sha256(core_path.read_bytes()).hexdigest(),
            'pins': [{'va': hex(va), 'bytes': size} for va, size in pins],
            'generated_sha256': hashlib.sha256(path.read_bytes()).hexdigest()}
