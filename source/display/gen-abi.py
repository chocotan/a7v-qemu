#!/usr/bin/env python3
"""Generate fixed M5 display ABI pins. Reads original ELFs; writes display-build only."""
import hashlib
import importlib.util
import json
from pathlib import Path
import sys

PROJECT=Path(__file__).resolve().parents[2]
BUILD=PROJECT/'runtime/research/display-build'
ROOT=PROJECT/'runtime/prepared/root/usr/lib'
spec=importlib.util.spec_from_file_location('ui_elf',PROJECT/'source/ui/gen-abi.py')
module=importlib.util.module_from_spec(spec); spec.loader.exec_module(module)

def generate():
    manifest=json.loads(Path(__file__).with_name('abi.json').read_text())
    out=['/* Generated only after fixed SHA, RX PT_LOAD and original-byte checks. */']
    app_sha=hashlib.sha256((ROOT/'appFw.so').read_bytes()).hexdigest()
    if app_sha!='23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472':
        raise ValueError('original appFw identity mismatch')
    receipt={'vm_started':False,'appFw_sha256':app_sha,'libraries':{},'patches':manifest['patches']}
    for index,name in enumerate(('libObj.so','dataflowInfraFramework.so','libosal_uipc.so')):
        s=manifest[name]; im=module.Elf(ROOT/name,s)
        assert im.symbols[s['anchor']]==int(s['anchor_va'],0)
        rx=[p for p in im.loads if p[1]&1]; assert len(rx)==1 and rx[0][2]==0 and rx[0][3]==0
        if 'alignment_padding' in s:
            padding=s['alignment_padding']; begin=int(padding['begin'],0); end=int(padding['end'],0)
            expected=[tuple(int(v,0) if isinstance(v,str) else v for v in row) for row in padding['pt_loads']]
            assert im.loads==expected and len(im.loads)==2 and all(p[7]==0x10000 for p in im.loads)
            assert padding['page_bytes']==4096 and begin==(rx[0][3]+rx[0][6]+4095)&~4095
            assert end==min(p[3] for p in im.loads if not p[1]&1)&~4095 and end-begin>=4096
            assert all(not (begin<p[3]+p[6] and p[3]<end) for p in im.loads)
            assert padding['maximum_borrowed_pages']==(1 if index==0 else 0)
            assert padding['borrow_enabled']==(index==0)
            label=('OBJ','DF')[index]
            out.extend([f'#define DISPLAY_{label}_PADDING_BEGIN {begin:#x}',f'#define DISPLAY_{label}_PADDING_END {end:#x}'])
            receipt.setdefault('alignment_padding',{})[name]=dict(padding,all_PT_LOAD_excluded=True,
                runtime_required='fixed-SHA/RX/inode/device/private-file-offset/PROT_NONE; snapshot actual page; never munmap borrowed reservation')
        out.append(f'static const struct ui_pin display_pins_{index}[]={{')
        for va,raw in s['pins'].items():
            data=bytes.fromhex(raw); assert im.read(int(va,0),len(data))==data
            out.append('{'+f'{va},{len(data)},"'+''.join('\\x'+raw[i:i+2] for i in range(0,len(raw),2))+'"},')
        out+=['};',f'static const struct ui_spec display_spec_{index}={{"{name}","{s["sha256"]}",{s["size"]},"{s["anchor"]}",{s["anchor_va"]},{rx[0][5]},display_pins_{index},sizeof display_pins_{index}/sizeof *display_pins_{index},0,0}};']
        if index==1:
            lazy=int(s['lazy_plt'],0)
            for import_name,slot in s['lazy_imports'].items():
                va=int(slot,0)
                assert im.relocs[va][0]==1026 and im.relocs[va][2]==import_name
                assert int.from_bytes(im.read(va,8),'little')==lazy
            out.append(f'#define DISPLAY_DF_LAZY_PLT {lazy:#x}')
            receipt['dataflow_lazy_imports']={'plt':lazy,'slots':s['lazy_imports']}
            rel=im.relocs[0x59ea8]; vt=(rel[1] if rel[0]==1027 else rel[3])+16
            out.append(f'#define DISPLAY_MSG_VPTR {vt:#x}')
        if index==2:
            for n in ('osal_snd_msg','osal_free_msg','osal_msg_size','osal_get_msg_src',
                      'osal_rcv_msg_tmo','osal_stat_msgq','osal_valloc_msg_wait','osal_set_msg_src'):
                out.append(f'#define DISPLAY_{n.upper()} {im.symbols[n]:#x}')
        receipt['libraries'][name]={'sha256':s['sha256'],'size':s['size'],'pins':len(s['pins'])}
    BUILD.mkdir(parents=True,exist_ok=True)
    (BUILD/'display-abi-generated.h').write_text('\n'.join(out)+'\n')
    (BUILD/'abi-validation.json').write_text(json.dumps(receipt,indent=2)+'\n')
    print(json.dumps(receipt,indent=2))
if __name__=='__main__':generate()
