#!/usr/bin/env python3
"""One isolated A7M5 guest, with serial evidence and QMP-only shutdown."""
from contextlib import ExitStack
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import socket
import stat
import struct
import subprocess
import tempfile
import time

from a7m5_assets import ROOT, PREPARED, digest, verify_prepared

QEMU = ROOT / 'runtime/qemu/build/qemu-system-aarch64'
DTC = ROOT / 'runtime/tools/dtc'
# Original CPU0 entry replaces x0 with Image base minus 64 KiB.
DTB_ADDR = 0x2001F0000
KERNEL_ADDR = 0x200200000
INITRD_ADDR = 0x280000000
ENTRY_ADDR = 0x200100000
APP_INITRD_ADDR = 0x2B0000000
LCD_RANGE = (0x2F0000000, 0x2F0800000)
FUNCTIONAL_DMM_RANGE = (0x23F500000, 0x245000000)
FUNCTIONAL_DMM_TOKEN = 'memrsv=%#x@%#x:uc' % (FUNCTIONAL_DMM_RANGE[1] - FUNCTIONAL_DMM_RANGE[0], FUNCTIONAL_DMM_RANGE[0])
VIRTUAL_GPE_RAM_RANGE = (0x3FE000000, 0x3FF000000)
VIRTUAL_GPE_RAM_TOKEN = 'a7m5_virtual_gpe_ram=0x1000000@0x3fe000000'
UI_CACHE_RANGE = (0x2E0000000, 0x2E1000000)
UI_CACHE_TOKEN = 'memrsv=0x1000000@0x2e0000000:uc'
MP_RESOURCE_ADDR = 0x2F1000000
MP_RESOURCE_BYTES = 0x201B00
MP_RESOURCE_SPAN = 0x240000
REMOTE_BOARD_ADDR = MP_RESOURCE_ADDR + 0x220000
REMOTE_BOARD_BYTES = 0x20000
MP_RESOURCE_SHA256 = '17a961b44de3b815a5207331535e873c1f2b5705ffe3cde16b2fed77d4df6a6f'
MP_RESOURCE_TOKEN = 'memrsv=%#x@%#x:uc' % (MP_RESOURCE_SPAN, MP_RESOURCE_ADDR)
MPR_BACKING_RANGES = ((0x2F2000000, 0x2F2001000),
                      (0x2F2010000, 0x2F2014000),
                      (0x250000000, 0x270000000))
MPR_LOGICAL_WINDOW = (0x640000000, 0x660000000)
# Cold Init budget only; unknown allocation replies must not be synthesized.
MPR_RESOURCE_VALUES = {0xfa0072: MPR_BACKING_RANGES[0][0], 0xfa0089: 0x1000,
                       0xfa019a: MPR_BACKING_RANGES[1][0], 0xfa019b: 0x1000,
                       0xfa01c8: 0x1000, 0xfa01cb: 0x1000, 0xfa01ce: 0x1000}
# Names resolved from this exact main Image, not the older A7C2 kernel.
BLACKLIST = (
    '__boottime___udif_init_gpio3', '__boottime___udif_init_gpioint3',
    '__boottime___udif_init_cpuint3', '__boottime_errind_init6',
    '__boottime___udif_init_udif_wdt6', '__boottime___udif_init_udif_hwtimer6',
    '__boottime___udif_init_udif_cxpcie6', '__boottime___udif_init_pcidma7',
    '__boottime___udif_init_cxdma7', '__boottime___udif_init_udif_fusb_otg6',
    '__boottime_sony_usb_init7', '__boottime_cxd_pm_init7',
)


def entry_stub():
    # ARM64 boot protocol: x0=DTB, x1/x2/x3=0, then branch to the unmodified Image.
    return struct.pack('<8I2Q', 0x58000100, 0xaa1f03e1, 0xaa1f03e2, 0xaa1f03e3,
                       0x580000c4, 0xd61f0080, 0xd503201f, 0xd503201f,
                       DTB_ADDR, KERNEL_ADDR)


def verify_build(qemu, dtc):
    receipt = json.loads((ROOT / 'runtime/qemu/build-receipt.json').read_text())
    manifest = json.loads((ROOT / 'source/manifest.json').read_text())
    patch_hash = digest(ROOT / 'source/qemu-a7m5.patch')
    if (receipt.get('patch_sha256') != patch_hash
            or manifest.get('patch_sha256') != patch_hash
            or receipt.get('archive_sha256') != manifest.get('archive_sha256')
            or receipt.get('qemu_sha256') != digest(qemu)
            or receipt.get('dtc_sha256') != digest(dtc)):
        raise ValueError('QEMU build identity changed; rebuild with ./build-qemu.sh')
    return receipt


def app_reservations(text, initrd_size):
    tokens = []
    for token in text.split():
        if not token.startswith('memrsv='):
            continue
        match = re.fullmatch(r'memrsv=(0x[0-9a-fA-F]+)@(0x[0-9a-fA-F]+)(?::(?:uc|ex))?', token)
        if not match:
            raise ValueError('unsupported original workspace reservation: ' + token)
        size, start = (int(value, 16) for value in match.groups())
        if not size or start < 0x200000000 or start + size > 0x300000000:
            raise ValueError('original workspace outside modeled DDR: ' + token)
        for addr, length in ((KERNEL_ADDR, 0xaf0000), (APP_INITRD_ADDR, initrd_size)):
            if start < addr + length and addr < start + size:
                raise ValueError('original workspace overlaps boot input: ' + token)
        tokens.append(token)
    if not tokens:
        raise ValueError('original workspace reservations missing')
    return tokens


def lcd_reservation(tokens, initrd_size):
    begin, end = LCD_RANGE
    if not (0x200000000 <= begin < end <= 0x300000000) or begin % 4096 or end % 4096:
        raise ValueError('invalid virtual LCD RAM range')
    spans = [(KERNEL_ADDR, KERNEL_ADDR + 0xaf0000),
             (APP_INITRD_ADDR, APP_INITRD_ADDR + initrd_size)]
    for token in tokens:
        size, address = token.removeprefix('memrsv=').split('@')
        start = int(address.split(':')[0], 16)
        spans.append((start, start + int(size, 16)))
    if any(begin < stop and start < end for start, stop in spans):
        raise ValueError('virtual LCD overlaps boot input or original reservation')
    return 'memrsv=%#x@%#x:uc' % (end - begin, begin)


def cache_reservation(tokens,initrd_size):
    begin,end=UI_CACHE_RANGE
    if not 0x200000000<=begin<end<=0x300000000 or begin%4096 or end%4096:
        raise ValueError('invalid virtual UI cache backing')
    spans=[(KERNEL_ADDR,KERNEL_ADDR+0xaf0000),(APP_INITRD_ADDR,APP_INITRD_ADDR+initrd_size),
           LCD_RANGE,(MP_RESOURCE_ADDR,MP_RESOURCE_ADDR+MP_RESOURCE_SPAN),*MPR_BACKING_RANGES]
    for token in tokens:
        match=re.fullmatch(r'memrsv=(0x[0-9a-fA-F]+)@(0x[0-9a-fA-F]+)(?::(?:uc|ex))?',token)
        if not match:raise ValueError('invalid original UI cache reservation input')
        size,start=(int(value,16) for value in match.groups());spans.append((start,start+size))
    if any(begin<stop and start<end for start,stop in spans):
        raise ValueError('virtual UI cache overlaps original/virtual resource or initrd')
    return UI_CACHE_TOKEN


def mpr_reservations(tokens, initrd_size):
    spans = [(KERNEL_ADDR, KERNEL_ADDR + 0xaf0000),
             (APP_INITRD_ADDR, APP_INITRD_ADDR + initrd_size), LCD_RANGE]
    for token in tokens:
        match = re.fullmatch(r'memrsv=(0x[0-9a-fA-F]+)@(0x[0-9a-fA-F]+)(?::(?:uc|ex))?', token)
        if not match:
            raise ValueError('invalid reservation in MPR profile')
        length, begin = (int(x, 16) for x in match.groups())
        spans.append((begin, begin + length))
    if len(tokens) + len(MPR_BACKING_RANGES) > 32:
        raise ValueError('MPR profile exceeds original reservation capacity')
    result = []
    for begin, end in MPR_BACKING_RANGES:
        if not 0x200000000 <= begin < end <= 0x300000000 or begin % 4096 or end % 4096:
            raise ValueError('invalid typed MPR DDR backing')
        if any(begin < stop and start < end for start, stop in spans):
            raise ValueError('typed MPR backing overlaps boot input or reservation')
        spans.append((begin, end))
        result.append('memrsv=%#x@%#x:uc' % (end - begin, begin))
    return result


def bootargs(size, app=False, display=False, functional_dmm=False, mp_resources=False, mpr_memory=False, dmm_audio=False):
    if (display or functional_dmm or mp_resources or mpr_memory or dmm_audio) and not app:
        raise ValueError('functional resources require original AP memory profile')
    blacklist = [name for name in BLACKLIST if not (app and name == '__boottime___udif_init_udif_hwtimer6')]
    value = ('console=ttyS0,115200 earlycon=uart8250,mmio32,0x09000000 '
             'loglevel=8 ignore_loglevel nokaslr root=/dev/ram0 rdinit=/init '
             'ramdisk_size=%d initcall_debug panic=0 maxcpus=%d initcall_blacklist='
             % ((size + 1023) // 1024, 2 if app else 1) + ','.join(blacklist))
    if app:
        text = (PREPARED / 'originals/p1/boot/kemco.txt').read_text()
        tokens = app_reservations(text, size)
        if functional_dmm:
            start, stop = FUNCTIONAL_DMM_RANGE
            for token in tokens:
                match = re.fullmatch(r'memrsv=(0x[0-9a-fA-F]+)@(0x[0-9a-fA-F]+)(?::(?:uc|ex))?', token)
                length, address = (int(x, 16) for x in match.groups())
                if start < address + length and address < stop:
                    raise ValueError('functional DMM range overlaps original reservation')
            if not 0x200000000 <= start < stop <= APP_INITRD_ADDR:
                raise ValueError('functional DMM range overlaps boot input or leaves RAM')
            tokens.append(FUNCTIONAL_DMM_TOKEN)
            tokens.append(cache_reservation(tokens,size))
        if mp_resources:
            if not APP_INITRD_ADDR + size <= MP_RESOURCE_ADDR < MP_RESOURCE_ADDR + MP_RESOURCE_SPAN <= 0x300000000:
                raise ValueError('MP resource overlaps initrd or leaves RAM')
            for token in tokens:
                match = re.fullmatch(r'memrsv=(0x[0-9a-fA-F]+)@(0x[0-9a-fA-F]+)(?::(?:uc|ex))?', token)
                length, address = (int(x, 16) for x in match.groups())
                if MP_RESOURCE_ADDR < address + length and address < MP_RESOURCE_ADDR + MP_RESOURCE_SPAN:
                    raise ValueError('MP resource overlaps another reservation')
            tokens.append(MP_RESOURCE_TOKEN)
        if display:
            tokens.append(lcd_reservation(tokens, size))
        if mpr_memory:
            tokens.extend(mpr_reservations(tokens, size))
        value += ' ' + ' '.join(tokens)
        if functional_dmm:
            value += ' ' + VIRTUAL_GPE_RAM_TOKEN
    return value


def dts_text(cmdline, size, app=False):
    address = APP_INITRD_ADDR if app else INITRD_ADDR
    text = '''/dts-v1/;
/ {
    compatible = "linux,dummy-virt";
    model = "A7M5 isolated QEMU bring-up";
    #address-cells = <2>;
    #size-cells = <2>;
    interrupt-parent = <1>;
    emmc0 {
        compatible = "f_sdh30,sdhci";
        status = "okay";
    };
    sony-iomem {
        device_type = "iomap";
        physaddr = <0 0xf0000000>;
        virt = <0xffffffff 0xf0000000>;
        size = <0 0x0d000000>;
        memtype = <4>;
    };
    sony-sram1 {
        device_type = "iomap";
        physaddr = <0 0xfd000000>;
        virt = <0xffffffff 0xc0000000>;
        size = <0 0x10000>;
        memtype = <2>;
    };
    sony-sram2 {
        device_type = "iomap";
        physaddr = <3 0xfe000000>;
        virt = <0xffffffff 0xfe000000>;
        size = <0 0x1000000>;
        memtype = <2>;
    };
    sony-sram3 {
        device_type = "iomap";
        physaddr = <7 0xfe000000>;
        virt = <0xffffffff 0xe0000000>;
        size = <0 0x1000000>;
        memtype = <2>;
    };
    memory@200000000 {
        device_type = "memory";
        reg = <2 0 1 0>;
    };
    cpus {
        #address-cells = <1>;
        #size-cells = <0>;
        cpu@0 { device_type = "cpu"; compatible = "arm,cortex-a53"; reg = <0>; };
    };
    intc@8000000 {
        compatible = "arm,gic-v3";
        #interrupt-cells = <3>;
        #address-cells = <2>;
        #size-cells = <2>;
        ranges;
        interrupt-controller;
        #redistributor-regions = <1>;
        reg = <0 0x08000000 0 0x10000 0 0x080a0000 0 0xf60000>;
        interrupts = <1 9 4>;
        phandle = <1>;
    };
    timer {
        compatible = "arm,armv8-timer";
        interrupts = <1 13 4 1 14 4 1 11 4 1 10 4>;
        always-on;
    };
    uart-clock {
        compatible = "fixed-clock";
        #clock-cells = <0>;
        clock-frequency = <24000000>;
        phandle = <2>;
    };
    uart-reset@fc5e1400 {
        compatible = "scu,lin-reset";
        reg = <0 0xfc5e1400 0 0x300>;
        #reset-cells = <1>;
        phandle = <3>;
    };
    serial@9000000 {
        compatible = "snps,dw-apb-uart";
        snps,uart-16550-compatible;
        fifo-size = <16>;
        resets = <3 4 3 5>;
        reset-names = "preset", "s_rst";
        reg = <0 0x09000000 0 0x1000>;
        reg-shift = <2>;
        reg-io-width = <4>;
        clock-frequency = <24000000>;
        clocks = <2 2>;
        clock-names = "baudclk", "apb_pclk";
        interrupts = <0 1 4>;
        status = "okay";
    };
    aliases { serial0 = "/serial@9000000"; };
    chosen {
        stdout-path = "serial0:115200n8";
        bootargs = "CMDLINE";
        linux,initrd-start = <STARTHI STARTLO>;
        linux,initrd-end = <ENDHI ENDLO>;
    };
};
'''.replace('CMDLINE', cmdline).replace('STARTHI', hex(address >> 32)).replace('STARTLO', hex(address & 0xffffffff)).replace('ENDHI', hex((address + size) >> 32)).replace('ENDLO', hex((address + size) & 0xffffffff))
    if app:
        text = text.replace('cpu@0 { device_type = "cpu"; compatible = "arm,cortex-a53"; reg = <0>; };',
                            'cpu@0 { device_type = "cpu"; compatible = "arm,cortex-a53"; reg = <0>; enable-method = "psci"; };\n'
                            '        cpu@1 { device_type = "cpu"; compatible = "arm,cortex-a53"; reg = <1>; enable-method = "psci"; };')
        text = text.replace('    uart-clock {',
                            '    psci { compatible = "arm,psci-0.2"; method = "hvc"; };\n    uart-clock {')
    if VIRTUAL_GPE_RAM_TOKEN in cmdline.split():
        text = text.replace('    sony-sram2 {', '    sony-sram2 {\n        a7m5,virtual-backing;')
    return text


def sd_storage_budget(image_bytes, minimal=False):
    overhead = (1 << 30) if minimal else (4 << 30) + (512 << 20) + (12 << 30)
    return (64 << 30) + overhead + image_bytes


def command_line(qemu, kernel, initrd, dtb, qmp, entry, app=False, mp_file=None, gpe_ram=False, sd_card=None):
    if gpe_ram and not app:
        raise ValueError('virtual GPE RAM requires the original AP functional profile')
    machine = 'virt,a7m5=on,secure=off,gic-version=3'
    if gpe_ram:
        machine += ',a7m5-gpe-ram=on'
    args = [str(qemu), '-machine', machine,
            '-accel', 'tcg', '-cpu', 'cortex-a53', '-smp', '2' if app else '1', '-m', '4096',
            '-nodefaults', '-display', 'none', '-monitor', 'none',
            '-serial', 'stdio', '-nic', 'none', '-no-reboot',
            '-qmp', 'unix:' + str(qmp) + ',server=on,wait=off',
            '-device', 'loader,file=%s,addr=%#x,force-raw=on' % (entry, ENTRY_ADDR),
            '-device', 'loader,file=%s,addr=%#x,force-raw=on' % (dtb, DTB_ADDR),
            '-device', 'loader,file=%s,addr=%#x,force-raw=on' % (kernel, KERNEL_ADDR),
            '-device', 'loader,file=%s,addr=%#x,force-raw=on' % (initrd, APP_INITRD_ADDR if app else INITRD_ADDR),
            '-device', 'loader,addr=%#x,cpu-num=0' % ENTRY_ADDR]
    if mp_file is not None:
        args += ['-device', 'loader,file=%s,addr=%#x,force-raw=on' % (mp_file, MP_RESOURCE_ADDR)]
    if sd_card is not None:
        # IF_SD unit 0 is the internal eMMC; unit 1 is the removable mmc0 card.
        args += ['-drive', 'if=sd,format=raw,file=%s,id=sd0,unit=1' % sd_card,
                 '-d', 'guest_errors,unimp', '-D', str(Path(sd_card).parent / 'qemu.log'),
                 '-trace', 'enable=sdhci_access', '-trace', 'enable=sdhci_send_command',
                 '-trace', 'enable=sdhci_error']
    return args


def remove_qmp_directory(directory):
    paths = [directory / name for name in ('sock', 'gdb.sock') if (directory / name).exists()]
    registered = {line.split()[-1] for line in Path('/proc/net/unix').read_text().splitlines()[1:]}
    for path in paths:
        info = path.lstat()
        if not stat.S_ISSOCK(info.st_mode) or info.st_uid != os.getuid():
            raise RuntimeError('refusing changed control socket: ' + str(path))
        if str(path) in registered:
            raise RuntimeError('control socket still registered after owner close: ' + str(path))
    for path in paths:
        path.unlink()
    directory.rmdir()


class Guest:
    def __init__(self, run_dir, qemu=QEMU, dtc=DTC, app=False, display=False, functional_dmm=False, mp_resources=False, mpr_memory=False, dmm_audio=False, expected_dtb=None, initrd_image=None, sd_image=None, minimal_sd=False):
        self.manifest = verify_prepared()
        if not qemu.is_file() or not dtc.is_file():
            raise RuntimeError('run ./build-qemu.sh first (QEMU and dtc required)')
        self.build = verify_build(qemu, dtc)
        self.dir = Path(run_dir).resolve()
        self.dir.mkdir(parents=True, exist_ok=False)
        sd_value = sd_image or os.environ.get('A7M5_SD_IMAGE')
        sd_card = None
        if sd_value:
            sd_source = Path(sd_value)
            if sd_source.is_symlink():
                raise ValueError('SD input must not be a symlink')
            sd_source = sd_source.resolve()
            if (not sd_source.is_file() or not sd_source.is_relative_to((ROOT / 'runtime').resolve())
                    or not sd_source.stat().st_size or sd_source.stat().st_size % 512):
                raise ValueError('SD input must be a nonempty 512-byte-aligned regular file under runtime')
            budget = sd_storage_budget(sd_source.stat().st_size, minimal=minimal_sd)
            if shutil.disk_usage(self.dir).free < budget:
                raise ValueError('storage budget refused for isolated SD run')
            sd_card = self.dir / 'sd-card.img'
            subprocess.run(['cp', '--reflink=auto', '--sparse=always', '--',
                            str(sd_source), str(sd_card)], check=True)
            if digest(sd_card) != digest(sd_source):
                raise ValueError('SD copy readback digest mismatch')
        initrd = Path(initrd_image).resolve() if initrd_image is not None else PREPARED / 'root.cpio'
        if not initrd.is_file() or (initrd_image is not None and not initrd.resolve().is_relative_to((ROOT/'runtime').resolve())):
            raise ValueError('initramfs must be a regular experiment file under runtime')
        kernel = PREPARED / 'imports/dev/vmlinux.bin'
        args = bootargs(initrd.stat().st_size, app=app, display=display, functional_dmm=functional_dmm,
                        mp_resources=mp_resources, mpr_memory=mpr_memory, dmm_audio=dmm_audio)
        mp_file = PREPARED / 'root/system/mpImages.dat' if mp_resources else None
        if mp_file is not None and (mp_file.stat().st_size != MP_RESOURCE_BYTES or digest(mp_file) != MP_RESOURCE_SHA256):
            raise ValueError('original MP CPIR resource identity mismatch')
        source = self.dir / 'board.dts'
        source.write_text(dts_text(args, initrd.stat().st_size, app=app))
        dtb = self.dir / 'board.dtb'
        subprocess.run([str(dtc), '-q', '-I', 'dts', '-O', 'dtb', '-o', str(dtb), str(source)], check=True)
        if expected_dtb is not None and digest(dtb) != digest(expected_dtb):
            raise ValueError('actual launch DTB differs from the content-gated DTB')
        self.resources = ExitStack()
        self.closed = False
        try:
            socket_root = Path('/run/user') / str(os.getuid())
            if not socket_root.is_dir() or socket_root.is_symlink() or socket_root.stat().st_uid != os.getuid():
                raise RuntimeError('owned /run/user directory required for short QMP sockets')
            self.qmp_dir = Path(tempfile.mkdtemp(prefix='m5-q-', dir=socket_root))
            self.resources.callback(remove_qmp_directory, self.qmp_dir)
            self.qmp_path = self.qmp_dir / 'sock'
            self.console = self.dir / 'console.log'
            self.log = self.resources.enter_context(self.console.open('wb'))
            entry = self.dir / 'entry.bin'
            entry.write_bytes(entry_stub())
            argv = command_line(qemu.resolve(), kernel, initrd, dtb, self.qmp_path, entry,
                                app=app, mp_file=mp_file, gpe_ram=functional_dmm, sd_card=sd_card)
            env = {key: value for key, value in os.environ.items() if not key.startswith('QEMU_SONY_')}
            self.launch = {'argv': argv, 'qemu_sha256': digest(qemu),
                           'firmware_sha256': self.manifest['firmware_sha256'],
                           'build_patch_sha256': self.build['patch_sha256'],
                           'kernel_sha256': digest(kernel), 'dtb_sha256': digest(dtb),
                           'initrd_sha256': digest(initrd), 'initrd_path': str(initrd),
                           'profile': ('original-ap-functional-lcd-v1' if display else
                                       'original-ap-memory-v1' if app else 'isolated-ram-root-v1'),
                           'lcd_range': LCD_RANGE if display else None,
                           'functional_dmm_range': FUNCTIONAL_DMM_RANGE if functional_dmm else None,
                           'UI_cache_RAM': {'range':UI_CACHE_RANGE,'profile':'virtual-ui-cache16-v1',
                                            'original_AP_properties':['0xfa0191','0xfa0192'],
                                            'not_Sony_data':True,'original_arena_table_modified':False} if functional_dmm else None,
                           'virtual_gpe_ram': {'range': VIRTUAL_GPE_RAM_RANGE,
                                               'profile': 'virtual-gpe-ram-v1',
                                               'not_Sony_data': True,
                                               'physical_Sony_SRAM_verified': False} if functional_dmm else None,
                           'dmm_audio': {'storage': 'alloc_pages_exact-kernel-owned',
                                         'physical_base': None,
                                         'profile': 'functional-audio-unit063a-v1',
                                         'dma_codec_playback_verified': False} if dmm_audio else None,
                           'mpr_memory': {'backing_ranges': MPR_BACKING_RANGES,
                                          'logical_window': MPR_LOGICAL_WINDOW,
                                          'phase': 'cold-init-only-no-buffer-allocation'} if mpr_memory else None,
                           'mp_resource': {'physical': MP_RESOURCE_ADDR, 'bytes': MP_RESOURCE_BYTES,
                                           'sha256': MP_RESOURCE_SHA256, 'path': str(mp_file)} if mp_resources else None}
            self.proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=self.log,
                                         stderr=subprocess.STDOUT, cwd=self.dir, env=env)
            self.resources.callback(self.proc.stdin.close)
            if sd_card is not None:
                self.launch['virtual_sd'] = {'source': str(sd_source), 'source_sha256': digest(sd_source),
                                             'run_copy': str(sd_card), 'run_copy_sha256': digest(sd_card),
                                             'bytes': sd_card.stat().st_size, 'controller': 'mmc0',
                                             'physical_base': 0xf0cd8000, 'intid': 243,
                                             'physical_device': False}
            self.launch['pid'] = self.proc.pid
            (self.dir / 'launch.json').write_text(json.dumps(self.launch, indent=2) + '\n')
        except BaseException:
            if hasattr(self, 'proc'):
                self.close()
            else:
                self.resources.close()
            raise

    def wait_ready(self, timeout):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            blob = self.console.read_bytes()
            if self.proc.poll() is not None:
                raise RuntimeError('QEMU exited before guest init; see ' + str(self.console))
            if b'Kernel panic' in blob or b'Entering exception monitor.' in blob:
                raise RuntimeError('original kernel panic/exception monitor; see ' + str(self.console))
            if b'\nA7M5_GUEST_READY\r\n' in blob or b'\nA7M5_GUEST_READY\n' in blob:
                return
            time.sleep(0.1)
        raise TimeoutError('guest ready timeout; see ' + str(self.console))

    def run(self, command, timeout):
        if getattr(self, 'serial_boundary_uncertain', False):
            raise RuntimeError('serial boundary uncertain; refusing another guest command')
        token = 'A7M5_DONE_' + secrets.token_hex(12)
        start = self.console.stat().st_size
        # Quoted heredoc keeps host/user shell syntax out of the framing protocol.
        delimiter = 'A7M5_SCRIPT_' + secrets.token_hex(12)
        wire = "/bin/sh <<'" + delimiter + "'\n" + command.rstrip() + '\n' + delimiter
        wire += "\nrc=$?; echo; echo '" + token + "':$rc\n"
        encoded = wire.encode('ascii')
        self.serial_boundary_uncertain = True
        self.proc.stdin.write(encoded)
        self.proc.stdin.flush()
        pattern = re.compile(rb'(?:^|\n)' + token.encode() + rb':([0-9]+)\r?\n')
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = self.console.read_bytes()[start:]
            match = pattern.search(data)
            if self.proc.poll() is not None:
                raise RuntimeError('QEMU exited during command')
            if match:
                self.serial_boundary_uncertain = False
                return data, int(match[1])
            time.sleep(0.05)
        raise TimeoutError('serial command timeout')

    def qmp(self, execute, arguments=None):
        if not hasattr(self, 'stream'):
            deadline = time.monotonic() + 10
            while not self.qmp_path.exists():
                if self.proc.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError('QMP socket unavailable')
                time.sleep(0.05)
            self.sock = self.resources.enter_context(socket.socket(socket.AF_UNIX, socket.SOCK_STREAM))
            self.sock.settimeout(15)
            self.sock.connect(str(self.qmp_path))
            self.stream = self.resources.enter_context(self.sock.makefile('rwb'))
            greeting = json.loads(self.stream.readline())
            if 'QMP' not in greeting:
                raise RuntimeError('invalid QMP greeting')
            self.qmp('qmp_capabilities')
        ident = secrets.token_hex(8)
        message = {'execute': execute, 'id': ident}
        if arguments is not None:
            message['arguments'] = arguments
        self.stream.write((json.dumps(message) + '\n').encode())
        self.stream.flush()
        while True:
            line = self.stream.readline()
            if not line:
                raise RuntimeError('QMP closed before reply')
            reply = json.loads(line)
            if reply.get('id') == ident:
                if 'error' in reply:
                    raise RuntimeError('QMP error: ' + str(reply['error']))
                return reply['return']

    def diagnose(self):
        if self.proc.poll() is not None:
            return
        data = {'status': self.qmp('query-status')}
        self.qmp('stop')
        data['registers'] = self.qmp('human-monitor-command', {'command-line': 'info registers'})
        data['entry_registers'] = self.qmp('human-monitor-command', {'command-line': 'xp /12wx 0xf4100000'})
        (self.dir / 'failure-cpu.json').write_text(json.dumps(data, indent=2) + '\n')

    def close(self):
        if self.closed:
            return
        result = {'pid': self.proc.pid, 'vm_signals_sent': [], 'qmp_quit': False}
        try:
            if self.proc.poll() is None:
                self.qmp('quit')
                result['qmp_quit'] = True
            result['returncode'] = self.proc.wait(timeout=20)
            result['exited'] = True
            self.closed = True
            if result['returncode'] != 0:
                raise RuntimeError('QEMU exited abnormally: rc=%d' % result['returncode'])
        except Exception as error:
            result['error'] = str(error)
            result['exited'] = self.proc.poll() is not None
            self.closed = result['exited']
            if self.closed:
                result['returncode'] = self.proc.wait(timeout=0)
            if not result['exited']:
                raise RuntimeError('normal QMP shutdown failed; owner retained: pid=%d' % self.proc.pid) from error
            raise
        finally:
            try:
                (self.dir / 'shutdown.json').write_text(json.dumps(result, indent=2) + '\n')
            finally:
                if self.closed:
                    self.resources.close()
