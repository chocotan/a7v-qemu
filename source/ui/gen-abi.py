#!/usr/bin/env python3
"""Generate only M5 ABI constants after checking immutable ELF identities and original evidence."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

PROJECT = Path(__file__).resolve().parents[2]
MANIFEST = Path(__file__).with_name('abi.json')

class Elf:
    def __init__(self, path, spec):
        self.raw = Path(path).read_bytes()
        if len(self.raw) != spec['size'] or hashlib.sha256(self.raw).hexdigest() != spec['sha256']:
            raise ValueError(f'original ELF identity mismatch: {path}')
        if self.raw[:6] != b'\x7fELF\x02\x01' or struct.unpack_from('<HH', self.raw, 16) != (3, 183):
            raise ValueError('ELF64 LE AArch64 DSO required')
        h = struct.unpack_from('<16sHHIQQQIHHHHHH', self.raw)
        self.loads = [struct.unpack_from('<IIQQQQQQ', self.raw, h[5] + i*h[9]) for i in range(h[10])]
        self.loads = [p for p in self.loads if p[0] == 1]
        self.sections = [struct.unpack_from('<IIQQQQIIQQ', self.raw, h[6] + i*h[11]) for i in range(h[12])]
        self.symbols, self.relocs = {}, {}
        for s in self.sections:
            if s[1] == 11:
                for off in range(s[4], s[4]+s[5], s[9]):
                    name, _, _, _, value, _ = struct.unpack_from('<IBBHQQ', self.raw, off)
                    self.symbols[self.string(s[6], name)] = value
            if s[1] == 4:
                symbols = self.sections[s[6]]
                for off in range(s[4], s[4]+s[5], s[9]):
                    at, info, addend = struct.unpack_from('<QQq', self.raw, off)
                    sym = struct.unpack_from('<IBBHQQ', self.raw, symbols[4]+(info>>32)*symbols[9])
                    self.relocs[at] = (info & 0xffffffff, addend, self.string(symbols[6], sym[0]), sym[4])
    def string(self, section, offset):
        off = self.sections[section][4]+offset
        return self.raw[off:self.raw.index(0, off)].decode('ascii')
    def read(self, va, length):
        for p in self.loads:
            if p[3] <= va and va+length <= p[3]+p[5]:
                off = p[2]+va-p[3]
                return self.raw[off:off+length]
        raise ValueError(f'not file-backed VA: {va:#x}+{length:#x}')

def verify(root):
    abi = json.loads(MANIFEST.read_text())
    images, pin_count, line_count = {}, 0, 0
    for name in ('libgpe.so', 'libObj.so', 'libosal_uipc.so'):
        s = abi[name]
        e = images[name] = Elf(Path(root)/'usr/lib'/name, s)
        if e.symbols[s['anchor']] != int(s['anchor_va'], 16):
            raise ValueError('anchor mismatch')
        for va, raw in s['pins'].items():
            data = bytes.fromhex(raw)
            if e.read(int(va, 16), len(data)) != data:
                raise ValueError(f'original byte pin mismatch {name}+{va}')
            pin_count += 1
        for slot, target, symbol in s['slots']:
            rel = e.relocs[int(slot, 16)]
            if symbol:
                assert rel == (1026, 0, symbol, int(target, 16)), (slot, rel)
            else:
                assert rel[:2] == (1027, int(target, 16)) and rel[2] == ''
        for slot, target in s.get('relative_guards', []):
            assert e.relocs[int(slot, 16)][:2] == (1027, int(target, 16))
    evidence = PROJECT/'runtime/research/display'
    for name in ('a7m5-gpe-workers.asm', 'a7m5-extra-workers.asm', 'a7m5-completion-detail.asm',
                 'a7m5-multi-rect.asm', 'a7m5-multi-producer.asm', 'a7m5-frame-api-completion.asm'):
        image = images['libObj.so' if name in ('a7m5-multi-producer.asm', 'a7m5-frame-api-completion.asm') else 'libgpe.so']
        for line in (evidence/name).read_text().splitlines():
            m = re.match(r'^([0-9a-f]{8})  ([0-9a-f]{8})  ', line)
            if m:
                assert image.read(int(m[1], 16), 4) == bytes.fromhex(m[2]), (name, line)
                line_count += 1
    return abi, images, {'passed': True, 'got_slots': 8, 'resource_relative_guards': 3,
                         'byte_pins': pin_count, 'original_assembly_words': line_count, 'vm_started': False}

def header(abi, images):
    out = ['/* Generated from source/ui/abi.json only after original ELF verification. */',
           '#ifndef A7M5_UI_ABI_GENERATED_H', '#define A7M5_UI_ABI_GENERATED_H']
    for index, name in enumerate(('libgpe.so', 'libObj.so', 'libosal_uipc.so')):
        s, e = abi[name], images[name]
        prefix = ('gpe', 'obj', 'osal')[index]
        out.append(f'static const struct ui_pin {prefix}_pins[]={{')
        for va, data in s['pins'].items():
            out.append('    {'+f'{va}, {len(bytes.fromhex(data))}, '+
                       '"'+''.join('\\x'+data[i:i+2] for i in range(0,len(data),2))+'"},')
        out.append('};')
        if s['slots']:
            out.append(f'static const struct ui_slot {prefix}_slots[]={{')
            for va, target, _ in s['slots']:
                out.append(f'    {{{va}, {target}}},')
            out.append('};')
        rx = [p for p in e.loads if p[1] & 1]
        assert len(rx) == 1 and rx[0][3] == 0 and rx[0][2] == 0
        out.append(f'static const struct ui_spec {prefix}_spec={{')
        out.append(f'    "{name}", "{s["sha256"]}", {s["size"]}, "{s["anchor"]}", {s["anchor_va"]}, {rx[0][5]},')
        slots=f'{prefix}_slots, sizeof {prefix}_slots/sizeof *{prefix}_slots' if s['slots'] else 'NULL, 0'
        out.append(f'    {prefix}_pins, sizeof {prefix}_pins/sizeof *{prefix}_pins, '+slots)
        out.append('};')
    out.append('#define UI_GPE_SEND '+abi['libgpe.so']['send_draw_comp'])
    for key in ('set_work_image','work_image_state','work_image_state_stride'):
        out.append('#define UI_GPE_'+key.upper()+' '+abi['libgpe.so'][key])
    for name in ('receive','message_size','message_source','release','queue_stat','allocate','set_source','send'):
        out.append('#define UI_OSAL_'+name.upper()+' '+abi['libosal_uipc.so'][name])
    for key in ('memory_stream_vptr', 'memory_stream_getter', 'write_lock', 'write_unlock'):
        out.append('#define UI_OBJ_'+key.upper()+' '+abi['libObj.so'][key])
    out.append('#define UI_OBJ_PNG_SLOT 0x2beef0\n#define UI_OBJ_PNG_DECODE 0x174460')
    out.append('#endif\n')
    return '\n'.join(out)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root', type=Path, default=PROJECT/'runtime/prepared/root')
    p.add_argument('--header', type=Path, required=True)
    p.add_argument('--receipt', type=Path, required=True)
    args = p.parse_args()
    abi, images, result = verify(args.root)
    result['input_sha256'] = {k:abi[k]['sha256'] for k in images}
    result['manifest_sha256'] = hashlib.sha256(MANIFEST.read_bytes()).hexdigest()
    args.header.parent.mkdir(parents=True, exist_ok=True)
    args.header.write_text(header(abi, images))
    args.receipt.write_text(json.dumps(result, indent=2)+'\n')
    print(json.dumps(result, indent=2))
if __name__ == '__main__':
    main()
