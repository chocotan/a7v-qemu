#!/usr/bin/env python3
"""Focused padding/rollback regression; no VM and no unchanged 1.1M GPE run."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time

PROJECT=Path(__file__).resolve().parents[2]
BUILD=PROJECT/'runtime/research/display-build'
DISPLAY=PROJECT/'source/display'; UI=PROJECT/'source/ui'

def main():
    run=BUILD/('padding-'+str(time.time_ns())); run.mkdir(parents=True)
    result={'passed':False,'vm_started':False,'original_AP_consumption':False,'original_LCD_verified':False,
            'scope':'explicit original libObj padding borrow and recovery; free-gap and parent lazy guard regression',
            'run_directory':str(run.relative_to(PROJECT)),'commands':[]}
    unchanged=[DISPLAY/'core.c',DISPLAY/'lcd.c',DISPLAY/'frame_consumer.c',UI/'native.c',UI/'backend.h',BUILD/'liba7m5-ui.so']
    before={str(p.relative_to(PROJECT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in unchanged}
    def command(name,args):
        args=[str(a) for a in args]
        env=dict(os.environ,TMPDIR=str(run),PYTHONDONTWRITEBYTECODE='1',ASAN_OPTIONS='detect_leaks=1:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1')
        out=subprocess.run(args,capture_output=True,text=True,env=env)
        (run/(name+'.log')).write_text(out.stdout+out.stderr)
        result['commands'].append({'name':name,'argv':args,'returncode':out.returncode,'stdout':out.stdout,'stderr':out.stderr})
        if out.returncode: raise RuntimeError(f'{name}: {out.returncode}; {run/(name+".log")}')
        return out.stdout
    try:
        command('abi',['python3',DISPLAY/'gen-abi.py'])
        flags=['-std=c11','-O2','-g','-Wall','-Wextra','-Werror','-fPIC','-pthread','-I'+str(DISPLAY),'-I'+str(UI),'-I'+str(BUILD),'-I'+str(BUILD/'ui')]
        shared=[DISPLAY/'abi.c',UI/'firmware-abi.c',UI/'sha256.c']
        ui_sources=[UI/n for n in ('backend.c','gpe-raster.c','gpe-sprite.c','resource-lz.c','worker-queue.c','native.c','firmware-abi.c','sha256.c')]+[PROJECT/'source/native/sony-lz77.c']
        for config,extra in [('O2',[]),('ASan-UBSan',['-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'])]:
            cases={
                'padding':([PROJECT/'tests/display/test-padding.c',*shared],['-Wl,--wrap=mprotect,--wrap=munmap,--wrap=close,--wrap=fstat']),
                'free-gap-display':([PROJECT/'tests/display/test-display.c',DISPLAY/'core.c',DISPLAY/'lcd.c',*shared],['-Wl,--wrap=mprotect']),
                'parent-native-lazy':([PROJECT/'tests/display/test-native-handoff.c',PROJECT/'tests/display/host-veneers.c',DISPLAY/'core.c',DISPLAY/'lcd.c',DISPLAY/'frame_consumer.c',DISPLAY/'abi.c',*ui_sources],[]),
            }
            for label,(sources,link) in cases.items():
                binary=run/(label+'-'+config)
                command('compile-'+label+'-'+config,['cc',*flags,*extra,*sources,*link,'-ldl','-o',binary])
                if label=='padding':args=[binary,PROJECT/'runtime/prepared/root/usr/lib/libObj.so']
                elif label=='free-gap-display':
                    data=run/(label+'-'+config+'-data');data.mkdir();args=[binary,data]
                else:args=[binary]
                result[label+'-'+config]=command('run-'+label+'-'+config,args).strip()
        command('AArch64-build',['make','-C',DISPLAY,'all'])
        path=BUILD/'liba7m5-display.so'
        versions=command('AArch64-versions',['readelf','-W','-V',path])
        dynamic=command('AArch64-dynamic',['readelf','-W','-d',path])
        for major,minor in re.findall(r'GLIBC_(\d+)\.(\d+)',versions):assert (int(major),int(minor))<=(2,31)
        assert 'TEXTREL' not in dynamic
        from elftools.elf.elffile import ELFFile
        with path.open('rb') as f:
            elf=ELFFile(f);assert elf['e_machine']=='EM_AARCH64'
            assert not any(p['p_type']=='PT_LOAD' and p['p_flags']&3==3 for p in elf.iter_segments())
        result['DSO']={'path':str(path.relative_to(PROJECT)),'bytes':path.stat().st_size,'sha256':hashlib.sha256(path.read_bytes()).hexdigest()}
        result['unchanged']={str(p.relative_to(PROJECT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in unchanged}
        assert before==result['unchanged']
        result['passed']=True
    except Exception as e:
        result['error']=repr(e);raise
    finally:
        result['source_sha256']={str(p.relative_to(PROJECT)):hashlib.sha256(p.read_bytes()).hexdigest()
            for p in [*DISPLAY.glob('*'),*Path(__file__).parent.glob('*')] if p.is_file()}
        (run/'validation.json').write_text(json.dumps(result,indent=2)+'\n')
        (BUILD/'padding-validation.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({k:v for k,v in result.items() if k not in ('source_sha256','commands')},indent=2))
if __name__=='__main__':main()
