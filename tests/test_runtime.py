#!/usr/bin/env python3
"""Small host regression for import boundaries and ARM64 launch protocol."""
from contextlib import ExitStack
import gzip
import io
import json
import os
from pathlib import Path
import socket
import struct
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from a7m5_assets import FIRMWARE_SHA256, PARTITIONS, build_cpio, digest, extract_partitions, verify_prepared
from a7m5_vm import (DTB_ADDR, KERNEL_ADDR, INITRD_ADDR, APP_INITRD_ADDR, ENTRY_ADDR, LCD_RANGE, Guest, app_reservations, bootargs, lcd_reservation,
                    MP_RESOURCE_ADDR, MP_RESOURCE_TOKEN, MPR_BACKING_RANGES, MPR_RESOURCE_VALUES, mpr_reservations,
                    VIRTUAL_GPE_RAM_RANGE, VIRTUAL_GPE_RAM_TOKEN,
                    command_line, dts_text, entry_stub, verify_build, remove_qmp_directory)


def member(name, kind=tarfile.REGTYPE):
    item = tarfile.TarInfo(name)
    item.type = kind
    return item


class ImportTests(unittest.TestCase):
    def test_partitions_are_selected_and_expanded(self):
        with tempfile.TemporaryDirectory() as tmp:
            archive, out = Path(tmp) / 'firmware.tar', Path(tmp) / 'parts'
            payloads = {path: name.encode() for name, path, _ in PARTITIONS}
            with tarfile.open(archive, 'w') as tar:
                for name, path, compressed in PARTITIONS:
                    data = gzip.compress(payloads[path]) if compressed else payloads[path]
                    info = member(path)
                    info.size = len(data)
                    tar.addfile(info, io.BytesIO(data))
            extract_partitions(archive, out)
            for name, path, _ in PARTITIONS:
                self.assertEqual((out / name).read_bytes(), payloads[path])
            incomplete = Path(tmp) / 'incomplete.tar'
            with tarfile.open(incomplete, 'w') as tar:
                info = member(PARTITIONS[0][1])
                info.size = 1
                tar.addfile(info, io.BytesIO(b'x'))
            with self.assertRaisesRegex(ValueError, 'missing firmware partition'):
                extract_partitions(incomplete, Path(tmp) / 'other')

    def test_cpio_has_real_initial_devices(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / 'root'
            (root / 'dev').mkdir(parents=True)
            output = Path(tmp) / 'root.cpio'
            build_cpio(root, output)
            data, offset, entries = output.read_bytes(), 0, {}
            while True:
                self.assertEqual(data[offset:offset + 6], b'070701')
                values = [int(data[offset + 6 + i * 8:offset + 14 + i * 8], 16) for i in range(13)]
                start = offset + 110
                name = data[start:start + values[11] - 1].decode()
                entries[name] = values
                offset = (start + values[11] + 3) & ~3
                offset = (offset + values[6] + 3) & ~3
                if name == 'TRAILER!!!':
                    break
            for name, major, minor in (('dev/console', 5, 1), ('dev/null', 1, 3), ('dev/ttyS0', 4, 64)):
                self.assertEqual(entries[name][1] & 0o170000, 0o020000)
                self.assertEqual(entries[name][9:11], [major, minor])

    def test_launch_asset_tampering(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            asset = root / 'kernel'
            asset.write_bytes(b'original')
            payload = {'schema': 1, 'rootfs_recipe': 3, 'firmware_sha256': FIRMWARE_SHA256,
                       'boot_assets': [{'path': 'kernel', 'size': 8, 'sha256': digest(asset)}]}
            (root / 'manifest.json').write_text(json.dumps(payload))
            verify_prepared(root)
            asset.write_bytes(b'modified')
            with self.assertRaises(ValueError):
                verify_prepared(root)
            payload['boot_assets'][0]['path'] = '../outside'
            (root / 'manifest.json').write_text(json.dumps(payload))
            with self.assertRaises(ValueError):
                verify_prepared(root)


class LaunchTests(unittest.TestCase):
    def test_build_identity_guard(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'runtime/qemu').mkdir(parents=True)
            (root / 'source').mkdir()
            qemu, dtc = root / 'qemu', root / 'dtc'
            qemu.write_bytes(b'qemu')
            dtc.write_bytes(b'dtc')
            patch_file = root / 'source/qemu-a7m5.patch'
            patch_file.write_bytes(b'patch')
            receipt = {'archive_sha256': 'archive', 'patch_sha256': digest(patch_file),
                       'qemu_sha256': digest(qemu), 'dtc_sha256': digest(dtc)}
            (root / 'source/manifest.json').write_text(json.dumps(receipt))
            (root / 'runtime/qemu/build-receipt.json').write_text(json.dumps(receipt))
            with patch('a7m5_vm.ROOT', root):
                verify_build(qemu, dtc)
                qemu.write_bytes(b'changed')
                with self.assertRaises(ValueError):
                    verify_build(qemu, dtc)

    def test_app_workspace_overlap_is_rejected(self):
        self.assertEqual(app_reservations('kemco\nmemrsv=0x1000@0x283700000:uc\n*', 547634688),
                         ['memrsv=0x1000@0x283700000:uc'])
        for text in ('memrsv=0x1000@0x2b0000000', 'memrsv=0x1000@0x200200000',
                     'memrsv=0x1000@0x310000000', 'memrsv=unknown', 'kemco\n*'):
            with self.subTest(text=text), self.assertRaises(ValueError):
                app_reservations(text, 547634688)

    def test_lcd_reservation_is_explicit_and_disjoint(self):
        size = 547634688
        token = lcd_reservation(['memrsv=0x1000@0x283700000:uc'], size)
        self.assertEqual(token, 'memrsv=0x800000@0x2f0000000:uc')
        for tokens, length in [(['memrsv=0x1000@0x2f0000000:uc'], size),
                               ([], LCD_RANGE[0] - APP_INITRD_ADDR + 4096)]:
            with self.subTest(tokens=tokens), self.assertRaises(ValueError):
                lcd_reservation(tokens, length)
        with self.assertRaises(ValueError):
            bootargs(size, display=True)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'originals/p1/boot').mkdir(parents=True)
            (root / 'originals/p1/boot/kemco.txt').write_text('memrsv=0x1000@0x283700000:uc')
            with patch('a7m5_vm.PREPARED', root):
                self.assertNotIn(token, bootargs(size, app=True))
                self.assertIn(token, bootargs(size, app=True, display=True))
                dmm = bootargs(size, app=True, functional_dmm=True)
                self.assertIn('memrsv=0x5b00000@0x23f500000:uc', dmm)
                self.assertIn(VIRTUAL_GPE_RAM_TOKEN, dmm.split())
                self.assertNotIn(VIRTUAL_GPE_RAM_TOKEN, bootargs(size, app=True))
                self.assertNotIn('memrsv=0x5b00000@0x23f500000:uc', bootargs(size, app=True))
                (root / 'originals/p1/boot/kemco.txt').write_text('memrsv=0x1000@0x242cf8000:uc')
                with self.assertRaises(ValueError):
                    bootargs(size, app=True, functional_dmm=True)

    def test_virtual_gpe_ram_is_explicit_and_disjoint(self):
        arguments = [Path('/' + name) for name in ('qemu', 'kernel', 'cpio', 'dtb', 'qmp', 'entry')]
        baseline = command_line(*arguments, app=True)
        enabled = command_line(*arguments, app=True, gpe_ram=True)
        self.assertNotIn('a7m5-gpe-ram=on', baseline[2])
        self.assertIn('a7m5-gpe-ram=on', enabled[2].split(','))
        self.assertEqual(enabled[enabled.index('-m') + 1], '4096')
        self.assertEqual(VIRTUAL_GPE_RAM_RANGE, (0x3fe000000, 0x3ff000000))
        self.assertNotIn('a7m5,virtual-backing;', dts_text('', 4096, app=True))
        text = dts_text(VIRTUAL_GPE_RAM_TOKEN, 4096, app=True)
        self.assertIn('a7m5,virtual-backing;', text)
        self.assertIn('reg = <2 0 1 0>;', text)
        with self.assertRaises(ValueError):
            command_line(*arguments, gpe_ram=True)

    def test_virtual_sd_uses_separate_unit_and_explicit_copy(self):
        arguments = [Path('/' + name) for name in ('qemu', 'kernel', 'cpio', 'dtb', 'qmp', 'entry')]
        baseline = command_line(*arguments, app=True)
        enabled = command_line(*arguments, app=True, sd_card=Path('/run/sd-card.img'))
        self.assertFalse(any(arg.startswith('-drive') for arg in baseline))
        self.assertIn('-drive', enabled)
        drive = enabled[enabled.index('-drive') + 1]
        self.assertEqual(drive, 'if=sd,format=raw,file=/run/sd-card.img,id=sd0,unit=1')
        self.assertNotIn('a7m5-sd=on', enabled[2])

    def test_sd_budget_keeps_64gib_and_separates_minimal_probe_overhead(self):
        from a7m5_vm import sd_storage_budget
        image = 1 << 30
        reserve = 64 << 30
        self.assertEqual(sd_storage_budget(image, minimal=True), reserve + (2 << 30))
        self.assertEqual(sd_storage_budget(image), reserve + (17 << 30) + (512 << 20))

    def test_qmp_socket_cleanup_requires_actual_close(self):
        directory = Path(tempfile.mkdtemp(prefix='m5-test-', dir='/run/user/%d' % os.getuid()))
        path = directory / 'sock'
        server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        debugger = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        debug_path = directory / 'gdb.sock'
        try:
            server.bind(str(path))
            debugger.bind(str(debug_path))
            with self.assertRaisesRegex(RuntimeError, 'still registered'):
                remove_qmp_directory(directory)
            self.assertTrue(path.exists())
            server.close()
            with self.assertRaisesRegex(RuntimeError, 'still registered'):
                remove_qmp_directory(directory)
            self.assertTrue(path.exists() and debug_path.exists())
            debugger.close()
            remove_qmp_directory(directory)
            self.assertFalse(directory.exists())
        finally:
            server.close(); debugger.close()
            if path.exists(): path.unlink()
            if debug_path.exists(): debug_path.unlink()
            if directory.exists(): directory.rmdir()

    def test_mp_resource_placement_and_overlap(self):
        size = 547634688
        argv = command_line(Path('/qemu'), Path('/kernel'), Path('/cpio'), Path('/dtb'), Path('/qmp'), Path('/entry'), app=True, mp_file=Path('/mp.dat'))
        self.assertIn('loader,file=/mp.dat,addr=%#x,force-raw=on' % MP_RESOURCE_ADDR, argv)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'originals/p1/boot').mkdir(parents=True)
            config = root / 'originals/p1/boot/kemco.txt'
            config.write_text('memrsv=0x1000@0x283700000:uc')
            with patch('a7m5_vm.PREPARED', root):
                self.assertIn(MP_RESOURCE_TOKEN, bootargs(size, app=True, mp_resources=True))
                self.assertNotIn(MP_RESOURCE_TOKEN, bootargs(size, app=True))
                with self.assertRaises(ValueError):
                    bootargs(MP_RESOURCE_ADDR-APP_INITRD_ADDR+4096, app=True, mp_resources=True)
                config.write_text('memrsv=0x1000@%#x:uc' % MP_RESOURCE_ADDR)
                with self.assertRaises(ValueError):
                    bootargs(size, app=True, mp_resources=True)

    def test_original_ui_cache_backing_is_explicit_and_disjoint(self):
        from a7m5_vm import cache_reservation,UI_CACHE_RANGE,UI_CACHE_TOKEN,APP_INITRD_ADDR
        self.assertEqual(cache_reservation([],0x20000000),UI_CACHE_TOKEN)
        self.assertGreaterEqual(UI_CACHE_RANGE[1]-UI_CACHE_RANGE[0],0xb02040)
        for token in [UI_CACHE_TOKEN,'memrsv=0x4000000@0x2df000000:uc',
                      'memrsv=0x1000@0x2e0fff000:uc','bad']:
            with self.assertRaises(ValueError):cache_reservation([token],0x20000000)
        with self.assertRaises(ValueError):
            cache_reservation([],UI_CACHE_RANGE[0]-APP_INITRD_ADDR+1)

    def test_mpr_cold_reservations_are_explicit_and_disjoint(self):
        size = 547634688
        tokens = mpr_reservations(['memrsv=0x1000@0x283700000:uc'], size)
        self.assertEqual(tokens, ['memrsv=0x1000@0x2f2000000:uc',
                                  'memrsv=0x4000@0x2f2010000:uc',
                                  'memrsv=0x20000000@0x250000000:uc'])
        self.assertEqual(MPR_RESOURCE_VALUES[0xfa0089], MPR_BACKING_RANGES[0][1] - MPR_BACKING_RANGES[0][0])
        self.assertEqual(sum(MPR_RESOURCE_VALUES[i] for i in (0xfa019b, 0xfa01c8, 0xfa01cb, 0xfa01ce)),
                         MPR_BACKING_RANGES[1][1] - MPR_BACKING_RANGES[1][0])
        with self.assertRaises(ValueError):
            bootargs(size, mpr_memory=True)
        for begin, end in MPR_BACKING_RANGES:
            with self.subTest(begin=begin), self.assertRaises(ValueError):
                mpr_reservations(['memrsv=0x1000@%#x:uc' % begin], size)
        with self.assertRaises(ValueError):
            mpr_reservations([], MPR_BACKING_RANGES[0][0] - APP_INITRD_ADDR + 4096)
        with self.assertRaises(ValueError):
            mpr_reservations(['memrsv=bad'], size)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'originals/p1/boot').mkdir(parents=True)
            (root / 'originals/p1/boot/kemco.txt').write_text('memrsv=0x1000@0x283700000:uc')
            with patch('a7m5_vm.PREPARED', root):
                original = bootargs(size, app=True)
                enabled = bootargs(size, app=True, display=True, functional_dmm=True, mp_resources=True, mpr_memory=True)
                for token in tokens:
                    self.assertNotIn(token, original)
                    self.assertEqual(enabled.split().count(token), 1)
                self.assertNotIn('0x640000000', enabled)

    def test_dmm_audio_uses_kernel_owned_pages(self):
        size = 547634688
        with self.assertRaises(ValueError):
            bootargs(size, dmm_audio=True)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            config = root / 'originals/p1/boot/kemco.txt'
            config.parent.mkdir(parents=True)
            config.write_text('memrsv=0x0f800000@0x214200000:uc memrsv=0x1000@0x283700000:uc')
            with patch('a7m5_vm.PREPARED', root):
                base=bootargs(size,app=True,display=True,functional_dmm=True,mp_resources=True,mpr_memory=True)
                owned=bootargs(size,app=True,display=True,functional_dmm=True,mp_resources=True,mpr_memory=True,dmm_audio=True)
                self.assertEqual(base,owned)
                self.assertNotIn('memrsv=0x402000@0x222000000:uc',owned)
                self.assertNotIn('memrsv=0x402000@0x224000000:uc',owned)

    def test_app_psci_and_loader_agree(self):
        text = dts_text('test', 547634688, app=True)
        self.assertIn('cpu@1', text)
        self.assertIn('enable-method = "psci"', text)
        self.assertIn('method = "hvc"', text)
        self.assertIn('linux,initrd-start = <0x2 0xb0000000>', text)
        argv = command_line(Path('/qemu'), Path('/kernel'), Path('/cpio'), Path('/dtb'), Path('/qmp'), Path('/entry'), app=True)
        self.assertEqual(argv[argv.index('-smp') + 1], '2')
        self.assertIn('loader,file=/cpio,addr=%#x,force-raw=on' % APP_INITRD_ADDR, argv)

    def test_entry_protocol(self):
        words = struct.unpack('<8I2Q', entry_stub())
        self.assertEqual(words[-2:], (DTB_ADDR, KERNEL_ADDR))
        # Decode the two PC-relative LDR literals independently.
        for pc, instruction, destination in ((0, words[0], 32), (16, words[4], 40)):
            self.assertEqual(pc + ((instruction >> 5) & 0x7ffff) * 4, destination)
        self.assertEqual(words[5], 0xd61f0080)  # br x4
        self.assertEqual(words[1:4], (0xaa1f03e1, 0xaa1f03e2, 0xaa1f03e3))

    def test_isolated_devices_and_placements(self):
        argv = command_line(Path('/qemu'), Path('/kernel'), Path('/cpio'), Path('/dtb'), Path('/qmp'), Path('/entry'))
        self.assertNotIn('-drive', argv)
        self.assertNotIn('-blockdev', argv)
        self.assertEqual(argv[argv.index('-nic') + 1], 'none')
        self.assertIn('loader,addr=%#x,cpu-num=0' % ENTRY_ADDR, argv)
        self.assertIn('loader,file=/kernel,addr=%#x,force-raw=on' % KERNEL_ADDR, argv)
        self.assertIn('loader,file=/cpio,addr=%#x,force-raw=on' % INITRD_ADDR, argv)

    def test_initrd_and_uart(self):
        size = 547634176
        text = dts_text(bootargs(size), size)
        self.assertIn('linux,initrd-end = <%s %s>' % (hex((INITRD_ADDR + size) >> 32), hex((INITRD_ADDR + size) & 0xffffffff)), text)
        self.assertIn('reg-shift = <2>', text)
        self.assertIn('physaddr = <0 0xf0000000>', text)
        self.assertIn('initcall_blacklist=', text)
        self.assertEqual(DTB_ADDR, KERNEL_ADDR - 0x10000)
        self.assertIn('arm,gic-v3', text)
        self.assertNotIn('pl011', text)
        self.assertIn('console=ttyS0', text)
        self.assertLess(KERNEL_ADDR + 0xaf0000, INITRD_ADDR)
        self.assertLess(INITRD_ADDR + size, 0x300000000)


class LifecycleTests(unittest.TestCase):
    def fake_guest(self, root, returncode=0):
        guest = Guest.__new__(Guest)
        guest.dir = root
        guest.closed = False
        guest.resources = ExitStack()
        guest.released = Mock()
        guest.resources.callback(guest.released)
        guest.proc = Mock(pid=123)
        guest.proc.poll.return_value = returncode
        guest.proc.wait.return_value = returncode
        return guest

    def test_abnormal_exit_is_failure_and_releases_resources(self):
        with tempfile.TemporaryDirectory() as tmp:
            guest = self.fake_guest(Path(tmp), -11)
            with self.assertRaisesRegex(RuntimeError, 'abnormally'):
                guest.close()
            guest.released.assert_called_once()
            self.assertTrue(guest.closed)
            self.assertEqual(json.loads((Path(tmp) / 'shutdown.json').read_text())['returncode'], -11)

    def test_shutdown_report_failure_still_releases_resources(self):
        with tempfile.TemporaryDirectory() as tmp:
            guest = self.fake_guest(Path(tmp))
            with patch.object(Path, 'write_text', side_effect=OSError('disk full')):
                with self.assertRaises(OSError):
                    guest.close()
            guest.released.assert_called_once()
            self.assertTrue(guest.closed)

    def test_terminal_failure_wins_over_old_ready(self):
        with tempfile.TemporaryDirectory() as tmp:
            guest = self.fake_guest(Path(tmp))
            guest.console = Path(tmp) / 'console.log'
            for text, returncode in ((b'\nA7M5_GUEST_READY\nKernel panic\n', None),
                                     (b'\nA7M5_GUEST_READY\n', -11)):
                guest.console.write_bytes(text)
                guest.proc.poll.return_value = returncode
                with self.assertRaises(RuntimeError):
                    guest.wait_ready(1)

    def test_incomplete_serial_boundary_refuses_further_writes(self):
        for failure in ('timeout', 'write'):
            with self.subTest(failure=failure), tempfile.TemporaryDirectory() as tmp:
                guest = self.fake_guest(Path(tmp), None)
                guest.console = Path(tmp) / 'console.log'
                guest.console.write_bytes(b'')
                if failure == 'write':
                    guest.proc.stdin.write.side_effect = BrokenPipeError('partial transmission')
                with self.assertRaises((TimeoutError, BrokenPipeError)):
                    guest.run('true', -1)
                count = guest.proc.stdin.write.call_count
                with self.assertRaisesRegex(RuntimeError, 'serial boundary uncertain'):
                    guest.run('echo never-send-after-loss', 1)
                self.assertEqual(guest.proc.stdin.write.call_count, count)

    def test_serial_completion_releases_boundary_after_nonzero_exit(self):
        with tempfile.TemporaryDirectory() as tmp:
            guest = self.fake_guest(Path(tmp), None)
            guest.console = Path(tmp) / 'console.log'
            guest.console.write_bytes(b'')
            def reply(wire):
                token = wire.split(b"echo '")[-1].split(b"'")[0]
                with guest.console.open('ab') as log:
                    log.write(b'\n' + token + b':7\n')
            guest.proc.stdin.write.side_effect = reply
            self.assertEqual(guest.run('false', 1)[1], 7)
            self.assertFalse(guest.serial_boundary_uncertain)
            self.assertEqual(guest.run('false', 1)[1], 7)
            self.assertEqual(guest.proc.stdin.write.call_count, 2)

    def test_launch_report_failure_quits_spawned_vm(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            prepared = root / 'prepared'
            (prepared / 'imports/dev').mkdir(parents=True)
            (prepared / 'root.cpio').write_bytes(b'cpio')
            (prepared / 'imports/dev/vmlinux.bin').write_bytes(b'kernel')
            qemu, dtc = root / 'qemu', root / 'dtc'
            qemu.write_bytes(b'qemu')
            dtc.write_bytes(b'dtc')
            proc = Mock(pid=456)
            proc.poll.return_value = None
            proc.wait.return_value = 0
            original_write = Path.write_text

            def write(path, text, *args, **kwargs):
                if path.name == 'launch.json':
                    raise OSError('launch disk full')
                return original_write(path, text, *args, **kwargs)

            with patch('a7m5_vm.PREPARED', prepared), \
                 patch('a7m5_vm.verify_prepared', return_value={'firmware_sha256': FIRMWARE_SHA256}), \
                 patch('a7m5_vm.verify_build', return_value={'patch_sha256': 'patch'}), \
                 patch('a7m5_vm.subprocess.run', side_effect=lambda argv, **kwargs: Path(argv[-2]).write_bytes(b'dtb')), \
                 patch('a7m5_vm.subprocess.Popen', return_value=proc), \
                 patch.object(Guest, 'qmp') as qmp, patch.object(Path, 'write_text', write):
                with self.assertRaisesRegex(OSError, 'launch disk full'):
                    Guest(root / 'run', qemu=qemu, dtc=dtc)
            qmp.assert_called_once_with('quit')
            proc.wait.assert_called_once()
            proc.stdin.close.assert_called_once()
            self.assertTrue(json.loads((root / 'run/shutdown.json').read_text())['qmp_quit'])

    def test_cli_rejects_shutdown_crash_after_command_success(self):
        import a7m5
        with tempfile.TemporaryDirectory() as tmp:
            run = Path(tmp) / 'runtime/runs/mock'
            run.mkdir(parents=True)
            guest = Mock(dir=run)
            guest.run.return_value = (b'', 0)
            guest.close.side_effect = RuntimeError('QEMU exited abnormally: rc=-11')
            with patch.object(a7m5, 'ROOT', Path(tmp)), \
                 patch('a7m5_vm.Guest', return_value=guest), \
                 patch.object(sys, 'argv', ['a7m5.py', 'boot']), \
                 patch.object(Path, 'write_text') as write:
                self.assertEqual(a7m5.main(), 1)
                result = json.loads(write.call_args.args[0])
                self.assertIn('shutdown_error', result)


if __name__ == '__main__':
    unittest.main()
