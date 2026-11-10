#!/usr/bin/env python3
"""Test one stopped board through real MMIO; exit only via QMP quit."""
import hashlib
import json
import os
from pathlib import Path
import resource
import socket
import stat
import subprocess
import tempfile
import time

import cxd90201_checks

ROOT = Path(__file__).resolve().parents[1]
QEMU = ROOT / 'runtime/qemu/build/qemu-system-aarch64'


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main(gpe_ram=False):
    run = Path(tempfile.mkdtemp(prefix='board-smoke-', dir=ROOT / 'runtime/qemu'))
    runtime = Path('/run/user') / str(os.getuid())
    assert runtime.is_dir() and not runtime.is_symlink() and runtime.stat().st_uid == os.getuid()
    sockets = Path(tempfile.mkdtemp(prefix='m5-b-', dir=runtime))
    machine = 'virt,a7m5=on,secure=off,gic-version=3,acpi=off'
    if gpe_ram:
        machine += ',a7m5-gpe-ram=on'
    argv = [str(QEMU), '-machine', machine,
            '-accel', 'qtest', '-cpu', 'cortex-a53', '-smp', '2', '-m', '4G',
            '-nodefaults', '-display', 'none', '-monitor', 'none',
            '-serial', 'null', '-nic', 'none', '-S',
            '-qmp', 'unix:%s,server=on,wait=off' % (sockets / 'qmp.sock'),
            '-qtest', 'unix:%s,server=on,wait=off' % (sockets / 'qtest.sock'), '-qtest-log', 'qtest.log',
            '-d', 'guest_errors', '-D', 'guest-errors.log',
            '-device', 'loader,addr=0xf4100020,data=16000000,data-len=4',
            '-device', 'loader,addr=0xf4100000,data=1,data-len=4']
    result = {'argv': argv, 'qemu_sha256': sha256(QEMU), 'vm_signals_sent': [],
              'virtual_GPE_RAM': gpe_ram, 'runtime_socket_directory': str(sockets),
              'kernel_loaded': False, 'guest_cpu_started': False,
              'host_write_mechanisms': ['loader', 'qtest-physical-mmio'],
              'qmp_quit_acknowledged': False}
    sock = stream = qt_sock = qt_stream = proc = None
    ready = False
    errors = []
    next_id = 0
    wire = []

    def qmp(execute, arguments=None):
        nonlocal next_id
        next_id += 1
        request = {'execute': execute, 'id': next_id}
        if arguments is not None:
            request['arguments'] = arguments
        stream.write((json.dumps(request) + '\n').encode())
        stream.flush()
        while True:
            raw = stream.readline()
            if not raw:
                raise RuntimeError('QMP closed before reply to ' + execute)
            reply = json.loads(raw)
            if reply.get('id') == next_id:
                if 'error' in reply:
                    raise RuntimeError('QMP error: ' + str(reply['error']))
                return reply['return']

    def qtest(command):
        qt_stream.write((command + '\n').encode())
        qt_stream.flush()
        while True:
            raw = qt_stream.readline().decode().strip()
            wire.append({'request': command, 'reply': raw})
            if raw.startswith('IRQ '):
                result.setdefault('timer_irq_events', []).append(raw)
                continue
            assert raw == 'OK' or raw.startswith('OK '), wire[-1]
            return int(raw.split()[1], 0) if raw != 'OK' else None

    def expect(name, address, expected, width='l', group='uart_readbacks'):
        actual = qtest('read%s %#x' % (width, address))
        result.setdefault(group, {})[name] = {'address': hex(address), 'actual': actual,
                                            'expected': expected, 'matched': actual == expected}
        assert actual == expected, result[group][name]

    try:
        with (run / 'console.log').open('wb') as console:
            proc = subprocess.Popen(argv, cwd=run, stdin=subprocess.DEVNULL,
                                    stdout=console, stderr=subprocess.STDOUT,
                                    preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0)))
            result['pid'] = proc.pid
            deadline = time.monotonic() + 20
            while not (sockets / 'qmp.sock').exists():
                if proc.poll() is not None:
                    raise RuntimeError('Board exited before QMP; see console.log')
                if time.monotonic() >= deadline:
                    raise TimeoutError('Board QMP socket timeout; process retained')
                time.sleep(0.05)
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sock.settimeout(10)
            sock.connect(str(sockets / 'qmp.sock'))
            stream = sock.makefile('rwb')
            greeting = json.loads(stream.readline())
            assert 'QMP' in greeting, greeting
            qmp('qmp_capabilities')
            ready = True
            status = qmp('query-status')
            result['status_before_checks'] = status
            assert not status['running'] and status['status'] in ('prelaunch', 'paused'), status
            assert qmp('qom-get', {'path': '/machine/a7m5-uart0', 'property': 'realized'}) is True
            qt_sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            qt_sock.settimeout(10)
            qt_sock.connect(str(sockets / 'qtest.sock'))
            qt_stream = qt_sock.makefile('rwb')
            qtest('writel 0x0900001c 0x5a')
            qtest('writel 0xf4100020 16000000')
            qtest('writel 0xf4100000 1')
            expected = [('entry-frequency', 0xf4100020, (16000000).to_bytes(4, 'little')),
                        ('entry-enable', 0xf4100000, (1).to_bytes(4, 'little')),
                        ('uart0-scratch', 0x0900001c, b'\x5a'),
                        ('uart-alias-scratch', 0xfc59201c, b'\x5a')]
            readbacks = result['host_controlled_readbacks'] = {}
            for name, address, data in expected:
                path = run / (name + '.bin')
                qmp('pmemsave', {'val': address, 'size': len(data), 'filename': str(path)})
                actual = path.read_bytes()
                readbacks[name] = {'address': hex(address), 'actual': actual.hex(),
                                   'expected': data.hex(), 'matched': actual == data}
                assert actual == data, readbacks[name]
            mtree = qmp('human-monitor-command', {'command-line': 'info mtree -f'})
            (run / 'mtree.txt').write_text(mtree)
            assert qmp('qom-get', {'path': '/machine', 'property': 'a7m5-gpe-ram'}) is gpe_ram
            region = '00000003fe000000-00000003feffffff'
            assert any(region in line and 'a7m5.virtual-gpe-ram' in line
                       for line in mtree.splitlines()) is gpe_ram
            if gpe_ram:
                qtest('writel 0x200000000 0x6c52414d')
                for index, address in enumerate((0x3fe000000, 0x3fe4c1000, 0x3fe557000, 0x3fefffffc)):
                    qtest('writel %#x %#x' % (address, 0xa7000000 + index))
                for index, address in enumerate((0x3fe000000, 0x3fe4c1000, 0x3fe557000, 0x3fefffffc)):
                    expect('GPE-%x' % address, address, 0xa7000000 + index, group='virtual_GPE_RAM_readbacks')
                expect('DDR-not-aliased', 0x200000000, 0x6c52414d, group='virtual_GPE_RAM_readbacks')
            result['virtual_GPE_RAM_profile_verified'] = True
            for start, end, name in [(0xfc5e1400, 0xfc5e16ff, 'a7m5.uart-reset'),
                                     (0x090000f4, 0x090000fb, 'a7m5.dw-features-absent'),
                                     (0x090003d0, 0x090003d3, 'a7m5.dw-shifted-cpr-absent'),
                                     (0xf1a20000, 0xf1a23fff, 'cxd90201.hwtimer'),
                                     (0xf4100000, 0xf4100fff, 'cxd90201.counter'),
                                     (0xfc5e10a0, 0xfc5e10af, 'cxd90201.timer-clock'),
                                     (0xf4400000, 0xf440ffff, 'gicv3_dist')]:
                assert any(('%016x-%016x' % (start, end)) in line and name in line
                           for line in mtree.splitlines()), name
            result['uart_readbacks'] = {}
            for offset in (0x40, 0x44, 0x48):
                expect('initial-reset-%x' % offset, 0xfc5e1400 + offset, 0x300)
            for address in (0x090000f4, 0x090000f8, 0x090003d0):
                expect('absent-feature-%x' % address, address, 0)
            expect('shifted-cpr-byte', 0x090003d0, 0, 'b')
            for bit in (0x100, 0x200):
                prefix = 'reset-bit-%x-' % bit
                qtest('writel 0x0900001c 0x5a')
                qtest('writel 0x09000004 0x0f')
                qtest('writel 0x0900000c 0x1b')
                expect(prefix + 'scratch-before', 0xfc59201c, 0x5a)
                qtest('writel 0xfc5e1448 %#x' % bit)
                for offset in (0x40, 0x44, 0x48):
                    expect(prefix + 'asserted-state-%x' % offset,
                           0xfc5e1400 + offset, 0x300 & ~bit)
                for name, address, value in [('scratch', 0x0900001c, 0),
                                              ('alias-scratch', 0xfc59201c, 0),
                                              ('ier', 0x09000004, 0),
                                              ('lcr', 0x0900000c, 0),
                                              ('lsr', 0x09000014, 0x60)]:
                    expect(prefix + name + '-reset', address, value)
                qtest('writel 0xfc5e1444 %#x' % bit)
                expect(prefix + 'release-readback', 0xfc5e1444, 0x300)
                qtest('writel 0xfc59201c 0xa5')
                expect(prefix + 'write-after-release', 0x0900001c, 0xa5)
            # qtest ACK alone does not expose MemTxResult: verify state and error log too.
            qtest('writel 0xfc5e1444 0x500')
            qtest('writel 0xfc5e1448 0x500')
            qtest('writel 0xfc5e1440 0')
            qtest('readl 0xfc5e1400')
            expect('unknown-reset-writes-atomic', 0xfc5e1440, 0x300)
            expect('unknown-reset-writes-no-uart-reset', 0x0900001c, 0xa5)
            qtest('writel 0x090000f8 0xffffffff')
            qtest('writeb 0x090003d0 0xff')
            expect('ucv-still-read-only-zero', 0x090000f8, 0)
            expect('shifted-cpr-still-read-only-zero', 0x090003d0, 0, 'b')
            result['uart_reset_sequence_passed'] = True
            cxd90201_checks.run(qmp, qtest, expect, result)
            status = qmp('query-status')
            result['status_after_checks'] = status
            assert not status['running'] and status['status'] in ('prelaunch', 'paused'), status
    except Exception as error:
        errors.append(type(error).__name__ + ': ' + str(error))
    finally:
        if proc is not None:
            if proc.poll() is None and ready:
                try:
                    qmp('quit')
                    result['qmp_quit_acknowledged'] = True
                except Exception as error:
                    errors.append('QMP shutdown: ' + str(error))
            try:
                result['returncode'] = proc.wait(timeout=15)
                result['owner_exited'] = True
            except subprocess.TimeoutExpired:
                result['owner_exited'] = False
                errors.append('Owner still running; no signal sent; retain pid=%d' % proc.pid)
        for connection in (qt_stream, qt_sock, stream, sock):
            if connection is not None:
                connection.close()
        if proc is None or result.get('owner_exited'):
            try:
                for name in ('qmp.sock', 'qtest.sock'):
                    path = sockets / name
                    if path.exists():
                        info = path.lstat()
                        assert stat.S_ISSOCK(info.st_mode) and info.st_uid == os.getuid(), path
                        path.unlink()
                sockets.rmdir()
                result['runtime_sockets_removed'] = True
            except Exception as error:
                errors.append('Owned socket cleanup: ' + str(error))
        if result.get('uart_reset_sequence_passed'):
            log = (run / 'guest-errors.log').read_text()
            rejected = ['rejected write offset 0x44 value 0x500',
                        'rejected write offset 0x48 value 0x500',
                        'rejected write offset 0x40', 'rejected read offset 0x0',
                        'a7m5.uart-features: rejected read-only write',
                        'cxd90201.clock: rejected write offset 0x4 value 0x101',
                        'a7m5.uart-reset: rejected write offset 0xa8 value 0x101',
                        'cxd90201.timer: rejected write offset 0x0 value 0x1112',
                        'cxd90201.timer: rejected write offset 0x10 value 0x1234',
                        'cxd90201.timer: rejected read offset 0x14',
                        'cxd90201.counter: rejected write offset 0x20 value 0x1d905c0',
                        'cxd90201.counter: rejected write offset 0x0 value 0x2']
            result['rejected_access_logs_verified'] = all(item in log for item in rejected)
            if not result['rejected_access_logs_verified']:
                errors.append('Missing expected rejected-access guest-error evidence')
        (run / 'qtest-wire.json').write_text(json.dumps(wire, indent=2) + '\n')
        result['errors'] = errors
        result['passed'] = (not errors and result.get('owner_exited') is True
                            and result.get('timer_sequence_passed') is True
                            and result.get('returncode') == 0 and result['qmp_quit_acknowledged'])
        (run / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    receipt_path = ROOT / 'runtime/qemu/build-receipt.json'
    receipt = json.loads(receipt_path.read_text())
    assert receipt['qemu_sha256'] == result['qemu_sha256'] == sha256(QEMU)
    receipt['board_gpe_ram' if gpe_ram else 'board_smoke'] = {'result': str((run / 'result.json').relative_to(ROOT)),
                              'virtual_GPE_RAM': gpe_ram,
                              'virtual_GPE_RAM_profile_verified': result.get('virtual_GPE_RAM_profile_verified') is True,
                              'runtime_sockets_removed': result.get('runtime_sockets_removed') is True,
                              'passed': result['passed'], 'paused_without_kernel': True,
                              'host_controlled_readbacks_verified': result['passed'],
                              'uart_reset_and_feature_probes_verified': result['passed'],
                              'qmp_quit_acknowledged': result['qmp_quit_acknowledged'],
                              'timer_virtual_clock_irq_and_gic_alias_verified': result['passed'],
                              'timer_readbacks': len(result.get('timer_readbacks', {})),
                              'qtest_dummy_cpus_only': True,
                              'owner_returncode': result.get('returncode'), 'vm_signals_sent': []}
    receipt['vm_started_by_build_or_check'] = proc is not None
    receipt['guest_cpu_started_by_build_or_check'] = False
    if result['passed']:
        receipt['host_checks_passed'].append('paused-board-virtual-GPE-RAM-on' if gpe_ram else 'paused-board-qmp-qtest-uart-reset-and-readback')
    receipt_path.write_text(json.dumps(receipt, indent=2) + '\n')
    if not result['passed']:
        raise SystemExit('BOARD_SMOKE_FAILED: ' + str(run / 'result.json'))
    print('PAUSED_BOARD_SMOKE_PASS=' + str(run / 'result.json'))


if __name__ == '__main__':
    main()
    main(gpe_ram=True)
