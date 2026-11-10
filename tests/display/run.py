#!/usr/bin/env python3
"""One concentrated host/build validation; no VM, only display-build outputs."""
import ctypes
from io import BytesIO
import importlib.util
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time

PROJECT=Path(__file__).resolve().parents[2]
BUILD=PROJECT/'runtime/research/display-build'
UI=PROJECT/'source/ui'; DISPLAY=PROJECT/'source/display'
UI_SRC=[UI/n for n in ('backend.c','gpe-raster.c','gpe-sprite.c','resource-lz.c','worker-queue.c','native.c','firmware-abi.c','sha256.c')]+[PROJECT/'source/native/sony-lz77.c']
DISPLAY_SRC=[DISPLAY/n for n in ('core.c','lcd.c','frame_consumer.c','mp-frame.c','abi.c','native.c')]

def main():
    run_dir=BUILD/('host-'+str(time.time_ns())); run_dir.mkdir(parents=True)
    result={'passed':False,'vm_started':False,'original_AP_consumption':False,'original_LCD_verified':False,
            'main_menu_screenshots':False,'commands':[],'run_directory':str(run_dir.relative_to(PROJECT))}
    env=dict(os.environ,TMPDIR=str(run_dir),PYTHONDONTWRITEBYTECODE='1',ASAN_OPTIONS='detect_leaks=1:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1')
    def command(name,args):
        args=[str(x) for x in args]; start=time.monotonic()
        r=subprocess.run(args,capture_output=True,text=True,env=env)
        (run_dir/(name+'.log')).write_text(r.stdout+r.stderr)
        result['commands'].append({'name':name,'argv':args,'returncode':r.returncode,'seconds':time.monotonic()-start,'stdout':r.stdout,'stderr':r.stderr})
        if r.returncode: raise RuntimeError(f'{name}: rc={r.returncode}; {run_dir/(name+".log")}')
        return r.stdout
    try:
        command('abi-display',['python3',DISPLAY/'gen-abi.py'])
        command('abi-ui',['python3',UI/'gen-abi.py','--header',BUILD/'ui/abi-generated.h','--receipt',BUILD/'ui/abi-validation.json'])
        flags=['-std=c11','-O2','-g','-Wall','-Wextra','-Werror','-fPIC','-pthread','-I'+str(DISPLAY),'-I'+str(UI),'-I'+str(BUILD),'-I'+str(BUILD/'ui')]
        for config,extra in [('optimized',[]),('sanitized',['-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'])]:
            cases={
                'display':([PROJECT/'tests/display/test-display.c',PROJECT/'tests/display/host-veneers.c',*DISPLAY_SRC,*UI_SRC],['-Wl,--wrap=mprotect']),
                'copy':([PROJECT/'tests/display/test-copy.c',DISPLAY/'frame_consumer.c'],[]),
                'native-handoff':([PROJECT/'tests/display/test-native-handoff.c',PROJECT/'tests/display/host-veneers.c',*[p for p in DISPLAY_SRC if p.name!='native.c'],*UI_SRC],[]),
                'mp-native':([PROJECT/'tests/display/test-mp-native.c',PROJECT/'tests/display/host-veneers.c',*[p for p in DISPLAY_SRC if p.name!='native.c'],*UI_SRC],[]),
                'gpe-bridge':([PROJECT/'tests/ui/test-display-bridge.c',*[p for p in UI_SRC if p.name!='native.c']],[]),
                'gpe-regression':([PROJECT/'tests/ui/test-backend.c',*UI_SRC],[]),
            }
            for name,(sources,link) in cases.items():
                binary=run_dir/(name+'-'+config)
                command('compile-'+name+'-'+config,['cc',*flags,*extra,*sources,*link,'-ldl','-o',binary])
                case_dir=run_dir/(name+'-'+config+'-data')
                if name=='display': case_dir.mkdir()
                output=command('run-'+name+'-'+config,[binary,case_dir] if name=='display' else [binary])
                result[name+'-'+config]=output.strip()
        spec=importlib.util.spec_from_file_location('lcd_reader',DISPLAY/'read_lcd.py')
        reader=importlib.util.module_from_spec(spec); spec.loader.exec_module(reader)
        from PIL import Image
        fixture=run_dir/'display-optimized-data/host-lcd-region.bin'
        metadata,pixels=reader.read_lcd(fixture,0x400040000)
        image_bytes=reader.png(metadata,pixels)
        image=Image.open(BytesIO(image_bytes)); image.load()
        assert image.size==(3,3) and image.mode=='RGBA'
        expected=bytes((i*37+9)%256 for i in range(24))
        assert pixels==expected
        expected_rgba=[]
        for y in range(3):
            for x in range(3):
                p=int.from_bytes(expected[(y*4+x)*2:(y*4+x+1)*2],'little')
                expected_rgba.append(tuple((p>>shift&15)*17 for shift in (12,8,4,0)))
        assert [image.getpixel((x,y)) for y in range(3) for x in range(3)]==expected_rgba
        (run_dir/'host-lcd-fixture.png').write_bytes(image_bytes)
        negative_png=0
        for offset in (8,52,72,4096):
            bad=bytearray(fixture.read_bytes()); bad[offset]^=1
            corrupt=run_dir/'host-lcd-corrupt.bin'; corrupt.write_bytes(bad)
            try: reader.read_lcd(corrupt,0x400040000)
            except ValueError: negative_png+=1
            else: raise AssertionError('bad native LCD metadata/pixels accepted')
        corrupt.unlink()
        assert negative_png==4
        result['independent_PNG']={'host_fixture_only':True,'pixels':9,'negative_cases':negative_png,'metadata':metadata}
        library=run_dir/'libdisplay-host.so'
        command('host-library',['cc',*flags,'-shared',PROJECT/'tests/display/host-veneers.c',*DISPLAY_SRC,*UI_SRC,'-ldl','-Wl,-z,defs','-o',library])
        lib=ctypes.CDLL(str(library)); verify=lib.display_verify_file
        verify.argtypes=[ctypes.c_char_p,ctypes.c_uint]; verify.restype=ctypes.c_int
        guard_count=0
        for kind,name in enumerate(('libObj.so','dataflowInfraFramework.so','libosal_uipc.so')):
            path=PROJECT/'runtime/prepared/root/usr/lib'/name
            assert verify(os.fsencode(path),kind)==0; guard_count+=1
            assert verify(os.fsencode(path),(kind+1)%3)==5; guard_count+=1
            raw=bytearray(path.read_bytes()); raw[len(raw)//2]^=1
            corrupt=run_dir/(name+'.corrupt'); corrupt.write_bytes(raw)
            assert verify(os.fsencode(corrupt),kind)==5; guard_count+=1; corrupt.unlink()
        result['original_file_guards']=guard_count
        command('aarch64-build',['make','-C',DISPLAY,'all'])
        from elftools.elf.elffile import ELFFile
        for name in ('liba7m5-display.so','liba7m5-ui.so'):
            path=BUILD/name
            with path.open('rb') as stream:
                elf=ELFFile(stream); assert elf['e_machine']=='EM_AARCH64' and elf['e_type']=='ET_DYN'
                assert not any(s['p_type']=='PT_LOAD' and s['p_flags']&3==3 for s in elf.iter_segments())
            versions=command('versions-'+name,['readelf','-W','-V',path])
            needed=command('needed-'+name,['readelf','-W','-d',path])
            for major,minor in re.findall(r'GLIBC_(\d+)\.(\d+)',versions): assert (int(major),int(minor))<=(2,31)
            assert 'TEXTREL' not in needed
            result[name]={'bytes':path.stat().st_size,'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'original_glibc_max':'2.31'}
        result['passed']=True
    except Exception as e:
        result['error']=repr(e); raise
    finally:
        sources=[*DISPLAY.glob('*'),UI/'backend.h',UI/'native.c',PROJECT/'tests/ui/test-display-bridge.c',*Path(__file__).parent.glob('*')]
        result['sources']={str(p.relative_to(PROJECT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in sources if p.is_file()}
        (run_dir/'validation.json').write_text(json.dumps(result,indent=2)+'\n')
        (BUILD/'validation.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({k:v for k,v in result.items() if k not in ('commands','sources')},indent=2))
if __name__=='__main__':main()
