#!/usr/bin/env python3
"""Concentrated host-only UI checks. All binary/log/fixture output stays in ui-build."""
import ctypes
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import time

PROJECT = Path(__file__).resolve().parents[2]
SOURCE = PROJECT/'source/ui'
BUILD = PROJECT/'runtime/research/ui-build'
ROOT = PROJECT/'runtime/prepared/root'
SOURCES = [SOURCE/n for n in ('backend.c','gpe-raster.c','gpe-sprite.c','resource-lz.c','worker-queue.c','native.c','firmware-abi.c','sha256.c')]
SOURCES += [PROJECT/'source/native/sony-lz77.c']

def main():
    BUILD.mkdir(parents=True, exist_ok=True)
    run_dir=BUILD/('host-'+str(time.time_ns()))
    run_dir.mkdir()
    result = {'scope':'original ELF guards and host backend only','passed':False,'vm_started':False,
              'original_ap_pixels_verified':False,'original_completion_consumed':False,'lcd_verified':False,'commands':[]}
    def command(name, argv, env=None):
        run_env=dict(os.environ,TMPDIR=str(run_dir))
        if env is not None: run_env.update(env)
        run = subprocess.run([str(a) for a in argv], capture_output=True, text=True, env=run_env)
        (run_dir/(name+'.log')).write_text(run.stdout+run.stderr)
        result['commands'].append({'name':name,'argv':[str(a) for a in argv], 'returncode':run.returncode,'stdout':run.stdout,'stderr':run.stderr})
        if run.returncode:
            raise RuntimeError(f'{name} failed: {run.returncode}; see {run_dir/(name+".log")}')
        return run
    try:
        cc = shlex.split(os.environ.get('CC','cc'))
        flags = ['-std=c11','-O2','-g','-Wall','-Wextra','-Werror','-fPIC','-pthread','-I'+str(SOURCE),'-I'+str(BUILD)]
        for label, extra in [('host',[]),('sanitized',['-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'])]:
            binary=run_dir/('test-ui-'+label)
            command('compile-'+label,[*cc,*flags,*extra,PROJECT/'tests/ui/test-backend.c',*SOURCES,'-ldl','-o',binary])
            env=dict(os.environ,ASAN_OPTIONS='detect_leaks=1:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
            run=command('run-'+label,[binary],env)
            result[label+'_assertions']=int(re.search(r'assertions=(\d+)',run.stdout)[1])
        lib=run_dir/'liba7m5-ui-host.so'
        command('compile-host-library',[*cc,*flags,'-shared',*SOURCES,'-ldl','-Wl,-z,defs,-z,now','-o',lib])
        host=ctypes.CDLL(str(lib))
        host.ui_sha256.argtypes=[ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p]
        vectors=0
        for size in (0,1,3,55,56,63,64,65,119,120,127,128,129,1000000):
            data=bytes((i*17+size)%256 for i in range(size))
            out=ctypes.create_string_buffer(32)
            host.ui_sha256(data,len(data),out)
            assert out.raw==hashlib.sha256(data).digest()
            vectors+=1
        host.a7m5_ui_verify_file.argtypes=[ctypes.c_char_p,ctypes.c_uint]
        host.a7m5_ui_verify_file.restype=ctypes.c_int
        for kind, name in enumerate(('libgpe.so','libObj.so','libosal_uipc.so')):
            path=ROOT/'usr/lib'/name
            assert host.a7m5_ui_verify_file(os.fsencode(path),kind)==0
            assert host.a7m5_ui_verify_file(os.fsencode(path),(kind+1)%3)==5
            data=bytearray(path.read_bytes())
            for at in (0,len(data)//2,len(data)-1):
                data[at]^=1
                fixture=run_dir/(name+'.corrupt')
                fixture.write_bytes(data)
                assert host.a7m5_ui_verify_file(os.fsencode(fixture),kind)==5
                data[at]^=1
            fixture.unlink()
        spec=importlib.util.spec_from_file_location('ui_abi_generator',SOURCE/'gen-abi.py')
        module=importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
        abi,images,pins=module.verify(ROOT)
        for name,image in images.items():
            assert hashlib.sha256(image.raw).hexdigest()==abi[name]['sha256']
        # A known old library and a non-file-backed VA must fail the same version boundary.
        old=PROJECT.parent/'a7m4-qemu/runtime/analysis/menu-root/usr/lib/libgpe.so'
        try:
            module.Elf(old,abi['libgpe.so'])
        except ValueError:
            pass
        else:
            raise AssertionError('old M4 ELF accepted')
        try:
            images['libObj.so'].read(0x7fff000000000000,4)
        except ValueError:
            pass
        else:
            raise AssertionError('non-file-backed VA accepted')
        result.update({'sha256_vectors':vectors,'file_guard_positive':3,'file_guard_negative':12,
                       'abi_guard':pins,'passed':True})
    except Exception as exc:
        result['error']=repr(exc)
        raise
    finally:
        result['source_sha256']={str(p.relative_to(PROJECT)):hashlib.sha256(p.read_bytes()).hexdigest()
                                 for p in [*SOURCES,*SOURCE.glob('*.h'),SOURCE/'abi.json',SOURCE/'gen-abi.py',SOURCE/'Makefile',Path(__file__)]}
        result['run_directory']=str(run_dir.relative_to(PROJECT))
        (run_dir/'test-results.json').write_text(json.dumps(result,indent=2)+'\n')
        (BUILD/'test-results.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({k:result[k] for k in ('passed','host_assertions','sanitized_assertions','sha256_vectors','file_guard_positive','file_guard_negative','vm_started')},indent=2))
if __name__=='__main__':
    main()
