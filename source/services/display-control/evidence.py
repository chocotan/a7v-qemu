#!/usr/bin/env python3
"""Fixed M5 assets and bounded original windows. Offline only; writes delegated research output."""
import hashlib
import json
from pathlib import Path
import struct
from capstone import Cs, CS_ARCH_ARM64, CS_ARCH_ARM, CS_MODE_LITTLE_ENDIAN, CS_MODE_THUMB
from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / 'runtime/research/display-control-impl'
ASSETS = (
    ('runtime/imports/dev/vmlinux.bin', '/system/vmlinux.bin', 'b907775b223736b15350436cf06abcec33ef2579d57b4ab10493721657e293e3'),
    ('runtime/original-usr/kmod/osal_uipc.ko', '/usr/kmod/osal_uipc.ko', '0fcc08d7043599458a1c59ab850a44950ed7ed215c83ef071ef971293c6765f0'),
    ('runtime/original-usr/lib/libosal_uipc.so', '/usr/lib/libosal_uipc.so', 'a50fbb0540ba093f2df266289aa13a3caec77323887e24eb74f634c42880977d'),
    ('runtime/original-usr/lib/appFw.so', '/usr/lib/appFw.so', '23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472'),
    ('runtime/prepared/root/cp/cpapp-b.bin', '/cp/cpapp-b.bin', 'c9d3a351f761ca1e99f8b2262a96eec61fe2635ac9fd0bee499417f84f92ac99'),
)
REUSED = ('vdf_panel_out', 'vdf_panel_reverse', 'vdf_brightness_lcd', 'vdf_brightness_dim',
          'vdf_monitor_lut', 'boot_service_3a75518', 'boot_service_3a7524c', 'boot_service_3a752c4',
          'boot_service_3a7533c', 'boot_service_3a75464', 'boot_service_3a755ac',
          'bb_sync_transport', 'bb_async_default', 'bb_async_vdf')
APP_WINDOWS = (
    ('temporary-source-create', 0x28a43f4, 0x28a4464),
    ('temporary-source-release', 0x3a71110, 0x3a71124),
    ('main-source-initialize', 0x3a72958, 0x3a72994),
    ('main-source-create-helper', 0x3b18a94, 0x3b18aec),
    ('boot-osd-values', 0x35d8ba0, 0x35d8d00),
    ('device-info-query-and-decode', 0x3a75c74, 0x3a75d48),
    ('device-info-named-aspect-consumer', 0x365e118, 0x365e550),
    ('OSD-0154-original-mask-producer', 0x3a74e7c, 0x3a74f74),
    ('panel-brightness-slope-producer', 0x3a7434c, 0x3a74404),
    ('main-notification-gate-producer', 0x3a7ba18, 0x3a7ba90),
    ('control041d-original-producer', 0x3a7b808, 0x3a7b8a0),
    ('panel-output-full-domain-producer', 0x3a7d8a8, 0x3a7daa0),
    ('mode0145-original-producer', 0x3a72ca4, 0x3a72df0),
    ('adf-path0301-original-producer', 0x3a7eea8, 0x3a7f244),
    ('control0170-original-producer', 0x3a778e4, 0x3a779b4),
    ('control0110-original-producer', 0x3a73618, 0x3a7372c),
    ('color014e-original-producer', 0x3a73ab0, 0x3a73cd8),
    ('control015d-original-producer', 0x3a74a24, 0x3a74abc),
    ('YUV-read-start013e-original-producer', 0x3a73844, 0x3a738e8),
    ('scoped-source-original-send', 0x3a718c8, 0x3a719c0),
)
CP_WINDOWS = (
    ('reply-source-lookup', 0xb11338c, 0xb1133c4),
    ('lcd-completion', 0xb113bdc, 0xb113c40),
    ('reverse-completion', 0xb113e64, 0xb113ec8),
    ('lut-completion', 0xb115698, 0xb1156de),
    ('boot-setting-completion', 0xb11576a, 0xb1157b0),
    ('completion-delivery', 0xb114782, 0xb11483e),
    ('device-info-query-reply18', 0xae41e44, 0xae41fa0),
    ('device-info-lower-producer', 0xb166574, 0xb1665ee),
    ('device-info-aspect-sources', 0xb12ece8, 0xb12ed0e),
    ('panel-selection-full-u32-writer', 0xb111fde, 0xb1121f2),
    ('OSD-0154-normalize-and-lower-request', 0xb1176fa, 0xb11777a),
    ('OSD-original-request-free', 0xae402d0, 0xae402f8),
    ('OSD-lower-typed-consumer', 0xb16ae82, 0xb16af68),
    ('OSD-owned-32bit-getter-setter', 0xb18b90a, 0xb18b930),
    ('panel-slope-lower-converter', 0xb116ad4, 0xb116b5a),
    ('panel-slope-typed-setter', 0xb16847e, 0xb168530),
    ('panel-slope-resource-getter-setter', 0xb18ba5a, 0xb18ba8e),
    ('YUV-layout-lower-converter', 0xae42840, 0xae42ba8),
    ('YUV-layout-accept-and-forward32', 0xb16b524, 0xb16b672),
    ('YUV-layout-device-state-consumer', 0xb17a396, 0xb17a4c6),
    ('YUV-layout-resource-getters-setters', 0xb18c0da, 0xb18c1c8),
    ('panel-slope-result-reply', 0xb1148ca, 0xb114910),
    ('YUV-layout-result-reply', 0xb11502c, 0xb115072),
    ('notification-gate-and1500', 0xb1113a6, 0xb111456),
    ('notification-reply-publisher', 0xb1106a0, 0xb1107b8),
    ('notification-gate-owned-root', 0xb1127cc, 0xb1127d6),
    ('notification-post-enable-empty-leaf', 0xb11caea, 0xb11caec),
    ('YUV-layout-options-conversion24', 0xb117efe, 0xb118174),
    ('YUV-layout-options-validator', 0xb16b676, 0xb16b95e),
    ('YUV-layout-options-doublebank', 0xb1662b0, 0xb166550),
    ('YUV-layout-options-device-consumer', 0xb17a934, 0xb17a976),
    ('YUV-layout-options-owned-cache', 0xb18c210, 0xb18c230),
    ('control041d-original-deserializer', 0xb112492, 0xb1124b2),
    ('control041d-original-reply', 0xb115b9a, 0xb115be0),
    ('control041d-command-table', 0xb9e06ec, 0xb9e06f4),
    ('control041d-event55-consumer', 0xae3faba, 0xae3fac8),
    ('mode0145-original-typed-converter', 0xae42fc8, 0xae430d8),
    ('mode0145-original-result-reply', 0xb11583c, 0xb115896),
    ('mode0145-original-result-forward', 0xae404d2, 0xae404fc),
    ('adf-path0301-original-lower-converter', 0xae42058, 0xae42258),
    ('adf-path0301-original-byte-state', 0xb10d684, 0xb10d690),
    ('adf-path0301-original-result-reply', 0xb115a3c, 0xb115a88),
    ('control0170-original-deserializer', 0xb11274a, 0xb11276a),
    ('control0170-original-result-reply', 0xb115ccc, 0xb115d12),
    ('control0110-original-deserializer', 0xb110e5e, 0xb110e7c),
    ('control0110-original-result-reply', 0xb1133f8, 0xb11348a),
    ('color014e-original-lower-converter', 0xb11748a, 0xb117612),
    ('color014e-original-result-reply', 0xb11560c, 0xb115652),
    ('control015d-original-lower-converter', 0xb1179cc, 0xb117a66),
    ('control015d-original-result-reply', 0xb1156de, 0xb115724),
    ('YUV-read-start013e-original-lower', 0xb117218, 0xb117260),
    ('YUV-read-start013e-original-result', 0xb114d98, 0xb114dde),
)
FAILED_DISPLAY_CONTRACTS = (
    (0x14b,176,0x3a72b78,0x3a72ca4,0xb11551a,0xb115560),
    (0x16a,10,0x3a73230,0x3a73388,0xb11596a,0xb1159b0),
    (0x16b,12,0x3a73390,0x3a734b4,0xb1159b0,0xb1159f6),
    (0x16c,12,0x3a734b4,0x3a73610,0xb1159f6,0xb115a3c),
    (0x15f,10,0x3a745bc,0x3a746d4,0xb115724,0xb11576a),
    (0x11f,16,0x3a7501c,0x3a750c8,0xb113a64,0xb113ac2),
    (0x120,14,0x3a750c8,0x3a75170,0xb113ac2,0xb113b20),
    (0x164,10,0x3a75d48,0x3a75de0,0xb114480,0xb1144c6),
    (0x11e,50,0x3a77134,0x3a77310,0xb113546,0xb113590),
    (0x159,10,0x3a77314,0x3a773ac,0xb115652,0xb115698),
    (0x111,36,0x3a773ac,0x3a775c4,0xb1134e8,0xb113546),
    (0x15e,14,0x3a775c4,0x3a776bc,0xb1142dc,0xb114322),
    (0x161,36,0x3a776c4,0x3a777dc,0xb1143ae,0xb1143f4),
    (0x404,12,0x3a7b008,0x3a7b0b0,0xb1136aa,0xb113708),
    (0x409,12,0x3a7b0b0,0x3a7b158,0xb113822,0xb113880),
    (0x401,10,0x3a7b158,0x3a7b230,0xb1135ee,0xb11364c),
    (0x402,10,0x3a7b230,0x3a7b300,0xb11364c,0xb1136aa),
    (0x400,10,0x3a7b300,0x3a7b3d0,0xb113590,0xb1135ee),
    (0x408,10,0x3a7b3d0,0x3a7b4a4,0xb1137c4,0xb113822),
    (0x405,14,0x3a7b4a4,0x3a7b610,0xb113708,0xb113766),
    (0x406,10,0x3a7b618,0x3a7b6fc,0xb113766,0xb1137c4),
    (0x40a,10,0x3a7b70c,0x3a7b7f0,0xb113880,0xb1138de),
    (0x41e,10,0x3a7b8a0,0x3a7b9a0,0xb115be0,0xb115c26),
    (0x131,16,0x3a7bd38,0x3a7be28,0xb114322,0xb114368),
    (0x15a,12,0x3a7be38,0x3a7bef4,0xb114368,0xb1143ae),
    (0x128,20,0x3a7c4c4,0x3a7c744,0xb1140f2,0xb114136),
    (0x169,12,0x3a7cfa0,0x3a7d0e4,0xb1157b0,0xb1157f6),
    (0x135,24,0x3a7df30,0x3a7e0b0,0xb114552,0xb114598),
)
APP_WINDOWS += tuple(('failed-display-%04x-producer'%c,a,b) for c,n,a,b,x,y in FAILED_DISPLAY_CONTRACTS)
CP_WINDOWS += tuple(('failed-display-%04x-result'%c,x,y) for c,n,a,b,x,y in FAILED_DISPLAY_CONTRACTS)
SOFTWARE_FIELD_HANDLERS = (
    (0x11f,0xb111868,0xb1118c4),(0x120,0xb1118c4,0xb111918),
    (0x164,0xb11240e,0xb11242e),(0x111,0xb111918,0xb1119aa),
    (0x15e,0xb11221c,0xb112264),(0x161,0xb1122ea,0xb112362),
    (0x404,0xb111524,0xb111580),(0x409,0xb1116c0,0xb11171c),
    (0x401,0xb11149c,0xb1114de),(0x408,0xb11167e,0xb1116c0),
    (0x405,0xb111580,0xb111632),(0x406,0xb111632,0xb11167e),
    (0x40a,0xb11171c,0xb11175e),(0x41e,0xb1124e2,0xb112502),
    (0x131,0xb112264,0xb1122ac),(0x15a,0xb1122ac,0xb1122ea),
    (0x128,0xb111ecc,0xb111f1e),(0x169,0xb112522,0xb112562),
)
CP_WINDOWS += tuple(('owned-display-%04x-handler'%c,a,b) for c,a,b in SOFTWARE_FIELD_HANDLERS)
PINS = {
    'app': {0x3a758bc:'812ba0f2', 0x3a75558:'002ca0f2', 0x3a7556c:'e0630079',
            0x3a75aac:'8103c0f2', 0x3a7da10:'06d0ff97', 0x3a722f8:'324f7597',
            0x3a72324:'c34e7597', 0x3a72344:'0b567597', 0x3a72974:'48980294',
            0x28a4440:'a002002a', 0x3a71ad8:'3a517597', 0x3a72970:'42601d91',
            0x3a7b82c:'00004039', 0x3a7b848:'a183a0f2', 0x3a7b86c:'47daff97',
            0x3a72cd0:'a128a0f2', 0x3a72cd8:'4101c0f2', 0x3a72d2c:'e0e88052',
            0x3a72d38:'84018052', 0x3a72d3c:'42018052',
            0x3a7ef14:'2060a0f2', 0x3a7ef1c:'8001c0f2', 0x3a7791c:'012ea0f2', 0x3a73648:'0122a0f2', 0x3a73aec:'c129a0f2',
            0x3a73c38:'02028052', 0x3a73c40:'84018052',
            0x3a74a64:'a12ba0f2', 0x3a74a2c:'42018052', 0x3a74a28:'84018052', 0x3a738ac:'c027a0f2',
            0x3a7195c:'810240b9', 0x3a738b8:'63a01d91'},       
    'cp': {0xb113c22:'c1f21a10', 0xb113eaa:'c1f21910', 0xb1156c0:'c1f25c10',
           0xb115792:'c1f26010', 0xb1147d4:'40f24771', 0xb114808:'82f352f5',
           0xb114814:'83f3ebf2', 0xb112002:'417a', 0xb112008:'c4f8cc14',
           0xae41e52:'1221', 0xae41e72:'c1f26511',
           0xb112496:'027a', 0xb1124a4:'c0f8f424', 0xb115bc2:'c1f21d40',
           0xb115bd4:'fef7d5fd', 0xb11203e:'017d', 0xb11204e:'c4f8e414',
           0xae42fd6:'2389', 0xae43010:'0120', 0xae43090:'adf82000',
           0xb115864:'c1f24510', 0xb11585e:'0395',
           0xb115a64:'c1f20130', 0xb10d68c:'0870',
           0xb11274e:'027a', 0xb11275c:'c0f8c424', 0xb115cf4:'c1f27010',
           0xb110e62:'027a', 0xb110e70:'0266', 0xb11346c:'c1f21010',
           0xb115634:'c1f24e10', 0xb1174d6:'01f06f01', 0xb1175f4:'1022',
           0xb115706:'c1f25d10', 0xb1179d6:'237a', 0xb117a24:'8df81040',
           0xb117258:'4ff0ff30', 0xb114dc0:'c1f23e10'},       
}


def check(ok, message):
    if not ok:
        raise ValueError(message)


def sha(path):
    digest = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda: stream.read(1024*1024), b''):
            digest.update(block)
    return digest.hexdigest()


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2)+'\n')


def guard_assets(root=ROOT):
    result = {}
    for relative, guest, digest in ASSETS:
        path = root / relative
        check(path.is_file() and not path.is_symlink() and sha(path)==digest, 'original identity '+relative)
        result[relative] = {'guest_path':guest, 'bytes':path.stat().st_size, 'sha256':digest}
    return result


def verify_window(raw, offset, expected_hex, digest):
    expected = bytes.fromhex(expected_hex)
    check(raw[offset:offset+len(expected)]==expected and hashlib.sha256(expected).hexdigest()==digest,
          'original window '+hex(offset))


def collect(out=OUT):
    fixed = guard_assets()
    preflight = ROOT / 'runtime/research/ui-batch-preflight/evidence.json'
    ledger = ROOT / 'runtime/research/ui-batch-preflight/batch-coverage.json'
    evidence = json.loads(preflight.read_text())
    coverage = json.loads(ledger.read_text())
    app = (ROOT/ASSETS[3][0]).read_bytes()
    cp = (ROOT/ASSETS[4][0]).read_bytes()
    windows = []
    for w in evidence['windows']:
        if w['name'] in REUSED:
            check(w['input']=='app', 'M5 sender asset')
            verify_window(app,int(w['file_offset'],16),w['raw_hex'],w['sha256'])
            windows.append({k:w[k] for k in ('name','input','start','end','file_offset','raw_hex','sha256')})
    check(len(windows)==len(REUSED), 'all preflight sender and transport windows')
    for kind, raw, base, specs in [('app',app,0,APP_WINDOWS),('cp',cp,0xae00000,CP_WINDOWS)]:
        for name,a,b in specs:
            data = raw[a-base:b-base]
            check(len(data)==b-a, 'bounded original window')
            windows.append({'name':name,'input':kind,'start':hex(a),'end':hex(b),'file_offset':hex(a-base),
                            'raw_hex':data.hex(),'sha256':hashlib.sha256(data).hexdigest()})
        for at,wanted in PINS[kind].items():
            check(raw[at-base:at-base+len(bytes.fromhex(wanted))].hex()==wanted,'machine pin '+kind+':'+hex(at))
    check(app[0x3a7da80:0x3a7da90].hex()=='602640b91f08007121ffff54f9ffff17' and
          app[0x3a7da70:0x3a7da74].hex()=='e0530139',
          'original panel inputword9==2 stored at requestbyte20')
    check(cp[0xb9e06ec-0xae00000:0xb9e06f4-0xae00000].hex()=='1d0400009324110b',
          'original041d dispatch table to b112492 Thumb')
    tables = {}
    for name,at,base,n in [('lcd',0x5052ee0,0x3a73d54,5),('lut',0x5053504,0x3a758f0,6),
                           ('reverse',0x5053644,0x3a75adc,6)]:
        data=app[at:at+n]
        tables[name]={'file_offset':hex(at),'raw_hex':data.hex(),
                      'targets':[hex(base+struct.unpack('b',bytes([x]))[0]*4) for x in data]}
    mode_table=app[0x50527b0:0x50527c0]
    check(mode_table.hex()=='00090909290934090900090909093400', 'original0145 input selector table')
    tables['mode0145']={'file_offset':'0x50527b0','raw_hex':mode_table.hex(),
                       'admitted_wire_modes':[0,1], 'physical_apply_verified':False}
    check(tables['lcd']['raw_hex']=='001517192f' and tables['lut']['raw_hex']=='001517191b02' and
          tables['reverse']['raw_hex']=='00181d202226', 'M5 switch tables')
    with (ROOT/ASSETS[1][0]).open('rb') as stream:
        elf=ELFFile(stream); text_section=elf.get_section_by_name('.text'); data_section=elf.get_section_by_name('.data')
        symbols=elf.get_section_by_name('.symtab')
        range_data=data_section.data()[0x580:0x5a0]
        check(struct.unpack_from('<II',range_data,16)==(0x6000,0x1000),'original native dynamic queue range')
        rels=[]
        for rel in elf.get_section_by_name('.rela.text').iter_relocations():
            if rel['r_offset'] in (0x5e20,0x5e24):
                symbol=symbols.get_symbol(rel['r_info_sym'])
                target=elf.get_section(symbol['st_shndx']).name
                check(target=='.data' and rel['r_addend']==0x500,'native dynamic range relocation')
                rels.append({'site':hex(rel['r_offset']),'type':rel['r_info_type'],'section':target,'addend':hex(rel['r_addend'])})
        check(len(rels)==2,'both native allocator data references')
        a,b=0x5e14,0x5e70; data=text_section.data()[a:b]
        windows.append({'name':'kernel-dynamic-source-pool-select','input':'kernel','start':hex(a),'end':hex(b),
                        'file_offset':hex(text_section['sh_offset']+a),'raw_hex':data.hex(),'sha256':hashlib.sha256(data).hexdigest()})
        range_record={'section':'.data','offset':'0x580','file_offset':hex(data_section['sh_offset']+0x580),
                      'raw_hex':range_data.hex(),'sha256':hashlib.sha256(range_data).hexdigest(),'references':rels,
                      'selector':'flags2a &4==0 selects data500+80; start+10=6000, count+14=1000'}
    console_info=coverage['v38_console']; console=ROOT/console_info['path']
    check(sha(console)==console_info['sha256'],'original namespace runtime anchor')
    anchors=[{'line':i,'text':line} for i,line in enumerate(console.read_text(errors='replace').splitlines(),1)
             if 'M5_CP_CAPID_REQUEST seq=9 ' in line and 'qid=0x909a015a source=0x81cf6147' in line]
    check(len(anchors)==1,'one original M5 im namespace anchor')
    text=[]
    for w in windows:
        md=Cs(CS_ARCH_ARM,CS_MODE_THUMB) if w['input']=='cp' else Cs(CS_ARCH_ARM64,CS_MODE_LITTLE_ENDIAN)
        text.append(w['name']+' '+w['input']+' '+w['start'])
        for i in md.disasm(bytes.fromhex(w['raw_hex']),int(w['start'],16)):
            text.append(f'{i.address:08x} {i.bytes.hex()} {i.mnemonic} {i.op_str}')
        text.append('')
    out.mkdir(parents=True,exist_ok=True)
    (out/'original-windows.asm').write_text('\n'.join(text)+'\n')
    with (ROOT/ASSETS[3][0]).open('rb') as stream:
        symbols=ELFFile(stream).get_section_by_name('.dynsym')
        imports=sorted(s.name for s in symbols.iter_symbols() if s['st_shndx']=='SHN_UNDEF' and
                       (s.name.startswith('osal_') or s.name=='memcpy'))
    result={'fixed_assets':fixed,'preflight_sha256':sha(preflight),'coverage_sha256':sha(ledger),
            'E-imports':{'app':imports,'cp':'Raw original Thumb image; no ELF import table'},
            'windows':windows,'machine_pins':{k:{hex(a):v for a,v in p.items()} for k,p in PINS.items()},
            'switch_tables':tables,'lut_input_to_wire':[1,2,4,3,5,0],
            'reverse_input_to_wire':[[0,0,0],[0,1,1],[1,1,0],[0,1,0],[1,0,1],[0,0,1]],
            'coverage_rows':[r for r in coverage['rows'] if r['id'].startswith('display-')],
            'source_contract':'original dynamic_id(0x2a,osal_subsystem_id()&ffff,&qid); M5 im namespace 81cf, dynamic slots6000..6fff. No fixed slot.',
            'source_runtime_anchor':{'path':console_info['path'],'sha256':console_info['sha256'],'records':anchors},
            'native_source_range':range_record,
            'device_info':{'query_command':'0x0165','request_bytes':8,'reply_bytes':18,
                'reply_header_hex':'0d20651112000180','fields':['panel_horizontal_u16','panel_vertical_u16',
                    'evf_horizontal_u16','evf_vertical_u16','panel_aspect_u8','evf_aspect_u8'],
                'wire_aspect':{'0':'NONE','1':'4:3','2':'16:9','3':'3:2'},
                'source_policy':'explicit owned virtual geometry/aspect; no inferred Sony fresh values or readiness',
                'original_frame_geometry_verified':False},
            'queue_generation_pin':False,'native_AP_consumed':False,'vm_started':False}
    save(out/'original-contract.json',result)
    return fixed


if __name__=='__main__':
    collect()
    print('DISPLAY_CONTROL_ORIGINAL_CONTRACT_PASS')
