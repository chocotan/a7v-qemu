"""Host end-to-end test for the resident virtual-key daemon (single long-lived process).

Host fixture only, NOT native: the daemon binary is the ordinary non-aarch64
build of source/services/virtual-input/key.c, and the endpoint is an
LD_PRELOAD shim (runtime/research/key-daemon-host/fake_device.c) that replaces
only "/dev/a7m5-virtual-input". Keys and states are decided by the real
source/services/virtual-input/core.c; the transport is a heap fixture that
copies the 16B edge and frees it, so nothing here proves kernel char
file_operations, real OSAL/Recv consumption or a capture. No VM, no QEMU,
no firmware.

Commands reach the daemon only through a real FIFO; its stdout is a real file
so the ordinary stdio path must keep working while only the fixture fd is
intercepted.
"""
import json
import os
import signal
import subprocess
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'source/services/virtual-input'
HOST = ROOT / 'runtime/research/key-daemon-host'
GEN = HOST / 'generated'
BUILD = HOST / 'build'
ARTIFACTS = HOST / 'artifacts'
QID = 0x807a0060
LEASE = '0x1'

READY = 'M5_VKEY_READY owner=single-long-lived-process'
DONE = 'M5_VKEY_DONE'

def write_generated_header():
    GEN.mkdir(parents=True, exist_ok=True)
    text = ('/* Host fixture build: same explicit QID the device build uses. */\n'
            '#ifndef A7M5_VIRTUAL_INPUT_CONFIG_GENERATED_H\n'
            '#define A7M5_VIRTUAL_INPUT_CONFIG_GENERATED_H\n'
            f'#define A7M5_INPUT_STATUS_QID 0x{QID:08x}u\n'
            '#endif\n')
    path = GEN / 'virtual_input_config_generated.h'
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def compile_tools():
    write_generated_header()
    BUILD.mkdir(parents=True, exist_ok=True)
    daemon = BUILD / 'a7m5-virtual-key-host'
    preload = BUILD / 'fake-device-host.so'
    common = ['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
              '-I' + str(SRC), '-I' + str(GEN)]
    subprocess.run(['cc', *common, str(SRC / 'key.c'), str(SRC / 'key_protocol.c'),
                    '-o', str(daemon)], check=True, capture_output=True, timeout=60)
    subprocess.run(['cc', *common, '-shared', '-fPIC', str(SRC / 'core.c'),
                    str(HOST / 'fake_device.c'), '-ldl', '-o', str(preload)],
                   check=True, capture_output=True, timeout=60)
    return daemon, preload


@pytest.fixture(scope='session')
def tools():
    return compile_tools()


def fields(line):
    return dict(token.split('=', 1) for token in line.split() if '=' in token)


def as_int(value):
    return int(value, 0)


class Daemon:
    """One daemon process, driven only through its FIFO, one scenario."""

    def __init__(self, tools, name, env_extra=None):
        daemon, preload = tools
        self.dir = ARTIFACTS / name
        self.dir.mkdir(parents=True, exist_ok=True)
        self.fifo = self.dir / 'commands.fifo'
        if self.fifo.exists():
            self.fifo.unlink()
        os.mkfifo(self.fifo)
        self.out_path = self.dir / 'daemon.stdout'
        self.err_path = self.dir / 'daemon.stderr'
        self.fake_path = self.dir / 'fake-device.log'
        self.result_path = self.dir / 'result.json'
        self.result = {'scenario': name, 'host_fixture': True, 'kernel_char_device': False,
                       'native_fops_executed': False, 'native_osal_consumption': False,
                       'vm_started': False}
        env = {k: v for k, v in os.environ.items() if not k.startswith('A7M5_FAKE_')}
        env.update(LD_PRELOAD=str(preload), A7M5_FAKE_LOG=str(self.fake_path), LC_ALL='C')
        env.update(env_extra or {})
        self.env = env
        self.stdout = open(self.out_path, 'wb')
        self.stderr = open(self.err_path, 'wb')
        self.proc = subprocess.Popen([str(daemon), 'daemon', str(self.fifo), LEASE],
                                     stdout=self.stdout, stderr=self.stderr,
                                     stdin=subprocess.DEVNULL, env=env)
        self.wfd = os.open(self.fifo, os.O_RDWR | os.O_NONBLOCK)

    def lines(self):
        try:
            return self.out_path.read_text(errors='replace').splitlines()
        except FileNotFoundError:
            return []

    def fake_lines(self):
        try:
            return self.fake_path.read_text(errors='replace').splitlines()
        except FileNotFoundError:
            return []

    def send(self, text):
        os.write(self.wfd, (text + '\n').encode())

    def wait_for(self, needle, timeout=5.0, start=0):
        deadline = time.monotonic() + timeout
        while True:
            found = self.lines()
            for line in found[start:]:
                if needle in line:
                    return line
            if time.monotonic() > deadline or self.proc.poll() is not None:
                raise AssertionError(
                    f'timeout waiting for {needle!r} (rc={self.proc.poll()})\n'
                    + '\n'.join(found[-40:]) + '\n-- fixture --\n'
                    + '\n'.join(self.fake_lines()[-20:]))
            time.sleep(0.01)

    def matching(self, needle):
        return [line for line in self.lines() if needle in line]

    def snapshot_state(self, sequence):
        """Return the M5_VKEY_STATE fields the daemon printed for that command."""
        for line in self.matching('M5_VKEY_STATE'):
            if as_int(fields(line)['seq']) == sequence:
                return fields(line)
        raise AssertionError(f'no state for seq {sequence}\n' + '\n'.join(self.lines()))

    def finish(self, expect_exit):
        self.send('quit')
        self.wait_for(DONE)
        rc = self.proc.wait(timeout=5)
        self.result.update(exit=rc, expect_exit=expect_exit)
        assert rc == expect_exit, (rc, '\n'.join(self.lines()[-10:]))
        return rc

    def close(self):
        if self.proc.poll() is None:
            self.proc.send_signal(signal.SIGTERM)
            try:
                self.proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait(timeout=5)
        if self.wfd is not None:
            os.close(self.wfd)
            self.wfd = None
        self.stdout.close()
        self.stderr.close()
        if self.fifo.exists():
            self.fifo.unlink()

    def __enter__(self):
        return self

    def __exit__(self, kind, value, tb):
        self.close()
        self.result['daemon_stdout'] = str(self.out_path.relative_to(ROOT))
        self.result['fake_device_log'] = str(self.fake_path.relative_to(ROOT))
        self.result['passed'] = kind is None
        self.result_path.write_text(json.dumps(self.result, indent=2) + '\n')
        return False


def ready_state(daemon):
    daemon.wait_for(READY)
    state = daemon.snapshot_state(0)
    assert as_int(state['generation']) == 1, state
    assert as_int(state['rc']) == 0 and as_int(state['active']) == 1, state
    assert as_int(state['reader']) == 1 and as_int(state['pending']) == 0, state
    line = next(l for l in daemon.matching('M5_VKEY_STATE') if as_int(fields(l)['seq']) == 0)
    assert ' serial=0 ' in line, line
    return state, line


def edge_lines(daemon, key='MENU'):
    return [fields(line) for line in daemon.matching(f'M5_VKEY_EDGE key={key}')]


def test_ready_tap_menu_and_snapshot_marker(tools):
    with Daemon(tools, 'tap-menu') as d:
        _, ready_line = ready_state(d)
        assert as_int(fields(ready_line)['qid']) == QID, ready_line
        d.send('tap MENU')
        tap = fields(d.wait_for('M5_VKEY_TAP'))
        edges = edge_lines(d)
        assert [as_int(e['status']) for e in edges] == [1, 0], edges
        assert [as_int(e['serial']) for e in edges] == [1, 2], edges
        assert all(as_int(e['write_rc']) == 0 and as_int(e['readback_rc']) == 0 for e in edges), edges
        assert [as_int(e['observed_status']) for e in edges] == [1, 0], edges
        assert (as_int(tap['on_rc']), as_int(tap['off_rc']), as_int(tap['wait_rc'])) == (0, 0, 0), tap
        assert as_int(tap['release_uncertain']) == 0, tap
        command = fields(d.wait_for('M5_VKEY_COMMAND seq=1 '))
        assert as_int(command['action']) == 1 and command['key'] == 'MENU', command
        assert as_int(command['rc']) == 0 and as_int(command['held']) == 0, command

        d.send('snapshot')
        command = fields(d.wait_for('M5_VKEY_COMMAND seq=2 '))
        assert as_int(command['action']) == 4 and as_int(command['rc']) == 0, command
        state = d.snapshot_state(2)
        assert (as_int(state['generation']), as_int(state['serial'])) == (3, 2), state
        d.finish(expect_exit=0)

        lines = d.lines()
        assert len([line for line in lines if READY in line]) == 1
        fake = d.fake_lines()
        assert any('FAKE_ACTIVATE' in line for line in fake), fake
        assert any(f'qid=0x{0x807a0020:x}' in line and 'source=' + hex(QID) in line
                   for line in fake), fake
        assert len([line for line in fake if 'FAKE_SEND' in line]) == 2, fake
        assert len([line for line in fake if 'FAKE_OPEN' in line]) == 1, fake
        assert not [line for line in fake if 'fd=1 ' in line], fake
        assert d.err_path.read_text() == '', d.err_path.read_text()


def test_on_off_state_persists_across_commands(tools):
    with Daemon(tools, 'on-off-persist') as d:
        ready_state(d)
        d.send('on MENU')
        command = fields(d.wait_for('M5_VKEY_COMMAND seq=1 '))
        assert as_int(command['rc']) == 0 and as_int(command['held']) == 0x8, command
        edge = fields(d.wait_for('M5_VKEY_EDGE key=MENU status=1'))
        assert (as_int(edge['serial']), as_int(edge['observed_status'])) == (1, 1), edge

        d.send('snapshot')
        d.wait_for('M5_VKEY_COMMAND seq=2 ')
        state = d.snapshot_state(2)
        assert (as_int(state['generation']), as_int(state['serial'])) == (2, 1), state

        d.send('off MENU')
        command = fields(d.wait_for('M5_VKEY_COMMAND seq=3 '))
        assert as_int(command['rc']) == 0 and as_int(command['held']) == 0, command
        edges = edge_lines(d)
        assert [as_int(e['status']) for e in edges] == [1, 0], edges
        assert [as_int(e['serial']) for e in edges] == [1, 2], edges

        d.send('snapshot')
        d.wait_for('M5_VKEY_COMMAND seq=4 ')
        state = d.snapshot_state(4)
        assert (as_int(state['generation']), as_int(state['serial'])) == (3, 2), state
        d.finish(expect_exit=0)
        assert any('FAKE_WRITE key=0x1ab status=1 finish_rc=0 generation=2 serial=1'
                   in line for line in d.fake_lines()), d.fake_lines()


def test_quit_releases_held_key(tools):
    with Daemon(tools, 'quit-release') as d:
        ready_state(d)
        d.send('on ENTER')
        d.wait_for('M5_VKEY_COMMAND seq=1 ')
        d.send('snapshot')
        d.wait_for('M5_VKEY_COMMAND seq=2 ')
        command = fields(next(l for l in d.matching('M5_VKEY_COMMAND') if as_int(fields(l)['seq']) == 2))
        assert as_int(command['held']) == 0x10, command
        d.finish(expect_exit=0)
        done = fields(d.matching(DONE)[-1])
        assert as_int(done['held']) == 0 and as_int(done['failed']) == 0, done
        edges = edge_lines(d, 'ENTER')
        assert [as_int(e['status']) for e in edges] == [1, 0], edges
        assert len([l for l in d.fake_lines() if 'FAKE_SEND' in l]) == 2, d.fake_lines()


def test_write_failure_stays_nonzero_and_not_released(tools):
    with Daemon(tools, 'write-failure',
                env_extra={'A7M5_FAKE_FAIL_WRITE_KEY': hex(0x1ab)}) as d:
        ready_state(d)
        d.send('tap MENU')
        tap = fields(d.wait_for('M5_VKEY_TAP'))
        edges = edge_lines(d)
        assert [as_int(e['write_rc']) for e in edges] == [-5, -5], edges
        assert as_int(tap['release_uncertain']) == 1, tap
        assert as_int(tap['off_rc']) != 0 and as_int(tap['on_rc']) != 0, tap
        command = fields(d.wait_for('M5_VKEY_COMMAND seq=1 '))
        assert as_int(command['rc']) != 0 and as_int(command['held']) == 0x8, command

        d.send('snapshot')
        d.wait_for('M5_VKEY_COMMAND seq=2 ')
        state = d.snapshot_state(2)
        assert (as_int(state['generation']), as_int(state['serial'])) == (1, 0), state
        d.finish(expect_exit=1)
        done = fields(d.matching(DONE)[-1])
        assert as_int(done['held']) == 0x8 and as_int(done['failed']) == 1, done
        assert len([l for l in d.fake_lines() if 'FAKE_SEND' in l]) == 0, d.fake_lines()


def test_readback_failure_stays_nonzero(tools):
    with Daemon(tools, 'readback-failure',
                env_extra={'A7M5_FAKE_READBACK_FAIL_AFTER': '2'}) as d:
        ready_state(d)
        d.send('on MENU')
        edge = fields(d.wait_for('M5_VKEY_EDGE key=MENU'))
        assert as_int(edge['write_rc']) == 0 and as_int(edge['readback_rc']) != 0, edge
        assert as_int(edge['observed_status']) == 0x7fffffff, edge
        command = fields(d.wait_for('M5_VKEY_COMMAND seq=1 '))
        assert as_int(command['rc']) != 0 and as_int(command['held']) == 0x8, command
        d.send('snapshot')
        d.wait_for('M5_VKEY_COMMAND seq=2 ')
        state = d.snapshot_state(2)
        assert as_int(state['rc']) != 0, state
        d.finish(expect_exit=1)
        done = fields(d.matching(DONE)[-1])
        assert as_int(done['failed']) == 1 and as_int(done['held']) == 0x8, done
        # The write did reach the real core, but the failed readback must not be
        # reported as a release: held stays set and the exit code stays nonzero.
        assert len([l for l in d.fake_lines() if 'FAKE_SEND' in l]) == 2, d.fake_lines()
        assert any('FAKE_WRITE key=0x1ab status=0 finish_rc=0' in l for l in d.fake_lines())


def test_sigterm_during_tap_wait_still_releases(tools):
    with Daemon(tools, 'sigterm-tap') as d:
        ready_state(d)
        d.send('tap MENU')
        # The daemon flushes the ON edge only after the tap sleep, so time the
        # signal inside the 50ms wait instead of waiting for that line.
        time.sleep(0.02)
        d.proc.send_signal(signal.SIGTERM)
        tap = fields(d.wait_for('M5_VKEY_TAP'))
        assert (as_int(tap['wait_rc']), as_int(tap['wait_errno'])) == (-1, 4), tap
        assert as_int(tap['off_rc']) == 0 and as_int(tap['release_uncertain']) == 0, tap
        edges = edge_lines(d)
        assert [as_int(e['status']) for e in edges] == [1, 0], edges
        done = fields(d.wait_for(DONE))
        assert as_int(done['interrupted']) == signal.SIGTERM, done
        rc = d.proc.wait(timeout=5)
        assert rc != 0, rc
        assert as_int(done['held']) == 0, done


def test_long_line_and_unknown_key_never_execute(tools):
    with Daemon(tools, 'malformed-commands') as d:
        ready_state(d)
        d.send('X' * 200)
        d.send('tap FOO')
        d.send('tap MENU extra')
        d.send('off')
        d.send('snapshot')
        d.wait_for('M5_VKEY_STATE seq=7 ')
        assert not d.matching('M5_VKEY_EDGE'), d.lines()
        state = d.snapshot_state(7)
        assert (as_int(state['generation']), as_int(state['serial'])) == (1, 0), state
        rejected = [fields(l) for l in d.matching('M5_VKEY_COMMAND') if as_int(fields(l)['action']) == 0]
        assert len(rejected) == 6, rejected
        assert all(as_int(i['rc']) == -22 for i in rejected), rejected
        d.finish(expect_exit=1)
        assert not any('FAKE_WRITE' in line or 'FAKE_SEND' in line for line in d.fake_lines())
        assert len([line for line in d.lines() if READY in line]) == 1
