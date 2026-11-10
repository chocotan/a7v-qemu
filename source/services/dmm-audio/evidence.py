#!/usr/bin/env python3
"""Read-only original table/window verification; writes only the caller's own result file."""
import hashlib
import json
from pathlib import Path
import struct

ROOT=Path(__file__).resolve().parents[3]
EVIDENCE=ROOT/'runtime/research/cp-dmm-unit063a'


def check(value,message):
    if not value:
        raise ValueError(message)


def sha(path):
    h=hashlib.sha256()
    with Path(path).open('rb') as f:
        for block in iter(lambda:f.read(1024*1024),b''):
            h.update(block)
    return h.hexdigest()


def verify(assets,p1_asset,transfer_assets=()):
    loaded={}
    for relative,_,expected in assets:
        path=ROOT/relative
        check(sha(path)==expected,'original asset '+relative)
        loaded[relative]=path.read_bytes()
    check(sha(ROOT/p1_asset[0])==p1_asset[1],'independent P1 config')
    loaded[p1_asset[0]]=(ROOT/p1_asset[0]).read_bytes()
    windows={}
    old=json.loads((EVIDENCE/'windows.json').read_text())
    for name,r in old.items():
        raw=loaded[r['asset']]
        offset=int(r['file_offset'],16)
        data=raw[offset:offset+int(r['end'],16)-int(r['start'],16)]
        check(data.hex()==r['hex'] and hashlib.sha256(data).hexdigest()==r['sha256'],'original primary window '+name)
        windows['primary:'+name]=r['sha256']
    records={}
    for p in sorted((EVIDENCE/'consumer').glob('*.json')):
        if not p.name.startswith(('app-','obj-','mpr-','cp-')):
            continue
        r=json.loads(p.read_text())
        if not isinstance(r,dict) or 'instructions' not in r:
            continue
        data=loaded[r['asset']][r['file_offset']:r['file_offset']+int(r['end'],16)-int(r['start'],16)]
        check(data.hex()==r['hex'] and hashlib.sha256(data).hexdigest()==r['sha256'],'original consumer window '+p.name)
        records[p.stem]=r
        windows['consumer:'+p.stem]=r['sha256']
    check(len(records)==37,'exact 37 original consumer windows required')
    pins=[
        ('app-195e710',0x195e84c,'bl #0x3a5fc84'),
        ('app-195e710',0x195e864,'bl #0x3a5fc84'),
        ('app-195fbf0',0x195fd4c,'bl #0x3a5fc84'),
        ('app-195fbf0',0x195fd64,'bl #0x3a5fc84'),
        ('app-3ad1320',0x3ad1700,'mov w2, #1'),
        ('app-3ad1320',0x3ad1718,'bl #0x3ad1120'),
        ('app-3ad1e00',0x3ad1f70,'bl #0x17c60c0'),
        ('app-195f660',0x195f6b0,'ldr w0, [x20, #0x18]'),
        ('app-195f660',0x195f6b8,'ldr w0, [x20, #0x1c]'),
        ('app-3aa1328',0x3aa1504,'bl #0x17c45d0'),
        ('app-3b14688',0x3b14724,'ubfiz x2, x3, #1, #7'),
        ('app-3b14688',0x3b14740,'mov x1, #0x320'),
        ('cp-b8f6af0',0xb8f6c06,'ldrd r2, r3, [r6, #-0x8]'),
        ('cp-b8f6af0',0xb8f6c16,'strd r1, r3, [r0, #0x10]'),
        ('cp-b8f6af0',0xb8f6c2e,'ldrh r1, [r6, #-0xa]'),
        ('cp-b8f6af0',0xb8f6c40,'str r1, [r0, #0xc]'),
        ('cp-b8f6af0',0xb8f6c6e,'strh r6, [r5]'),
        ('cp-b8f6af0',0xb8f6c78,'strh.w r6, [r4, r0, lsl #1]'),
        ('cp-b8f6edc',0xb8f70ec,'ldm r2, {r0, r1, r2}'),
        ('cp-b8f6edc',0xb8f70ee,'adds r2, r2, r0'),
        ('cp-b8f6edc',0xb8f70f2,'adc r3, r1, #0'),
        ('cp-b8f6edc',0xb8f713c,'ldrh.w r0, [sl, #4]'),
        ('cp-b8f6edc',0xb8f7144,'lsl.w sb, r1, r0'),
        ('cp-b8f6edc',0xb8f7180,'and.w r0, r0, sb'),
        ('cp-b8f6edc',0xb8f718e,'ldr.w r0, [sl, #0xc]'),
        ('cp-b8f6edc',0xb8f7192,'str.w sb, [r5, #0x10]'),
        ('cp-b8f6edc',0xb8f7198,'str r0, [r5, #0x14]'),
        ('cp-b8f6edc',0xb8f71c0,'str r3, [r5, #8]'),
        ('cp-b8f6edc',0xb8f71ca,'str r0, [r5, #0xc]'),
    ]
    pinned=[]
    for name,va,asm in pins:
        instruction=next(i for i in records[name]['instructions'] if int(i['va'],16)==va)
        check(instruction['asm']==asm,'machine instruction '+hex(va))
        pinned.append({'window':name,**instruction})
    output=old['cp-b8f968e']
    for va,asm in [(0xb8f975c,'ldrd r4, r5, [r3, #0x10]'),
                   (0xb8f9760,'ldrd lr, ip, [r3, #8]'),
                   (0xb8f9764,'adds.w r4, r4, lr'),
                   (0xb8f9768,'str r5, [r2, #8]'),
                   (0xb8f976a,'adc r3, ip, #0'),
                   (0xb8f976e,'strd r4, r3, [r2]')]:
        instruction=next(i for i in output['instructions'] if int(i['va'],16)==va)
        check(instruction['asm']==asm,'extent output '+hex(va))
        pinned.append({'window':'primary:cp-b8f968e',**instruction})
    cp=loaded['runtime/prepared/root/cp/DmmCfg.bin']
    check(struct.unpack_from('<IHHIII',cp,0x8c)==(0x22000000,20,2,0x21,0x10d00000,1),'root21 record')
    check(struct.unpack_from('<4I',cp,0xa464)==(0x63a,0,0x700,0xffffffff),'nonrecursive API063a map')
    check(cp[0x152c+16:0x152c+80]==bytes([1])*64,'all 64 original mode limits')
    for offset in [0x1ae0,0x1af4]:
        check(struct.unpack_from('<IHHIII',cp,offset)==(0,8,0,0x700,0x200300,0x10f),'original 0700 candidate')
    p1=loaded[p1_asset[0]]
    check(struct.unpack_from('<4I',p1,0xed3c)==(0x63a,0,0x700,0xffffffff),'P1 API063a selects extent0700')
    check(struct.unpack_from('<4I',p1,0xe77c)==(0x4bd,0,0x63a,0xffffffff),'P1 API04bd selects extent063a')
    for offset in [0x14b4,0x14c8]:
        check(struct.unpack_from('<IHHIII',p1,offset)==(0,8,0,0x700,0x200300,0x10f),'P1 API063a full original extent')
    for offset in range(0x25bc,0x2670+1,20):
        check(struct.unpack_from('<IHHIII',p1,offset)==(0,12,0,0x63a,0x10000,0x10f),'P1 separate API04bd candidate')
    root=(2<<32)|0x22000000
    check(root==0x222000000,'original root21 physical candidate')
    check(0x200000000+0x100000000<0x3ff000000,'entire functional 4GiB DDR fits original ICDT DDR class')
    public=json.loads((ROOT/'runtime/research/cp-public-interface/evidence.json').read_text())
    native={}
    for key in ['kernel:register_unregister','kernel:send','kernel:sync_send','kernel:allocate',
                'kernel:free','kernel:receive','kernel:metadata','kernel:ioctl_send','pub:transport_wrappers_registration']:
        r=public['windows'][key]
        asset=public['assets'][key.split(':')[0]]
        check(sha(ROOT/asset['path'])==asset['sha256'],'original public asset '+key)
        with (ROOT/asset['path']).open('rb') as f:
            f.seek(r['file_offset']); data=f.read(r['end']-r['start'])
        check(hashlib.sha256(data).hexdigest()==r['sha256'],'original public ABI '+key)
        native[key]=r['sha256']
    transfer_pins=[]
    for relative,digest in transfer_assets:
        check(sha(ROOT/relative)==digest,'native transfer asset '+relative)
        name='transfer-library.json' if relative.endswith('.so') else 'icdt-text.json'
        r=json.loads((ROOT/'runtime/research/dmm-audio-impl'/name).read_text())
        check(r['asset']==relative and r['asset_sha256']==digest,'native transfer window identity')
        with (ROOT/relative).open('rb') as stream:
            stream.seek(r['file_offset'])
            data=stream.read(int(r['end'],16)-int(r['start'],16))
        check(data.hex()==r['hex'] and hashlib.sha256(data).hexdigest()==r['sha256'],'native transfer raw window')
        windows['transfer:'+name]=r['sha256']
        cases=[(0xb18,'mov w1, #0'),(0xa08,'mov w0, #0x746'),(0xa10,'movk w0, #0x282, lsl #16'),
               (0xa40,'str w21, [x19, #0x2c]'),(0xa8c,'str wzr, [x19, #0x2c]')] if name.startswith('transfer-') else [
            (0x178,'ubfx x20, x19, #0xf, #1'),(0x1a8,'movk w0, #0x8061, lsl #16'),
            (0x1ac,'movk w20, #0x9061, lsl #16'),(0x1b0,'csel w20, w20, w0, ne'),
            (0x1dc,'mov w1, #0x2a'),(0x1ec,'str w19, [x2, #8]'),(0x258,'mov w1, #0x802a'),
            (0x270,'ldrh w1, [x0, #8]'),(0x290,'ldr x3, [x1]'),(0x29c,'ldur w3, [x1, #-8]'),
            (0x38,'sub w3, w4, w3'),(0x3c,'cmp w3, w1'),(0x40,'b.lo #0x48'),
            (0x1184,'bl #0'),(0x1198,'bl #0'),
            (0x1400,'mov x0, #-0x200000000'),(0x1408,'mov x1, #0x1ff000000'),
            (0x183c,'mov x0, #0x400000000'),(0x1840,'add x6, x6, x0')]
        for va,asm in cases:
            instruction=next(i for i in r['instructions'] if int(i['va'],16)==va)
            check(instruction['asm']==asm,'native transfer machine pin '+hex(va))
            transfer_pins.append({'window':name,**instruction})
    return {'assets':{p:hashlib.sha256(b).hexdigest() for p,b in loaded.items()},
            'transfer_assets':dict(transfer_assets),'transfer_machine_pins':transfer_pins,
            'native_icdt_resolver_source_verified':bool(transfer_assets),
            'native_icdt_dma_execution_implemented':False,
            'native_cp_transfer_address_class':'reply DDR 0x200000000..0x3ff000000, CP-side DMA +0x400000000',
            'native_api063a_original_source_bytes':0x200300,
            'native_api04bd_separate_extent_bytes':0x10000,
            'native_api063a_static_whole_transfer_span_sufficient':True,
            'actual_pcm16_L_observed':False,
            'primary_windows':len(old),'consumer_windows':len(records),'window_hashes':windows,
            'instruction_pins':pinned,'native_public_window_hashes':native,
            'cp_dmm_address_formula':'root low32/high16 + aligned byte offset; no logical remap in open output',
            'root21_record':{'physical_candidate':hex(root),'bytes':hex(0x10d00000),'end':hex(root+0x10d00000)},
            'alignment_bytes':256,'cold_selector':0,'functional_mode':0,
            'wire_bytes':0x200300,'extra_pcm_bytes':256,'owned_slot_bytes':0x201000,
            'functional_backing':'alloc_pages_exact owned contiguous pages; runtime base',
            'functional_ddr_range':[hex(0x200000000),hex(0x300000000)],
            'functional_placement_restricted_to_original_root21':False,
            'functional_placement_is_original_cp_cursor':False,
            'native_cp_runtime_config_observed':False,'native_cp_sound_address_class_verified':False,
            'native_interchip_handle_resolver_verified':False,'native_ap_runtime_span_observed':False,
            'complete_native_raw40_observed':False,'vm_started':False,'all_checks_passed':True}
