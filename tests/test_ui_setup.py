"""Host-only tests; compiling an AArch64 object never executes it or starts a VM."""
import ctypes as C
from datetime import datetime, timedelta, timezone
from pathlib import Path
import shutil
import re
import struct
import subprocess
import time

import pytest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'source/bootstrap/ui-setup.c'
HEADER = ROOT / 'source/bootstrap/ui-setup.h'
PROFILE = b'ui-setup-functional-v1'
IDS = (0x02cf0014, 0x01070140, 0x02cf136b)
QID = 0x0090013d
CLOCK = C.CFUNCTYPE(C.c_int, C.c_void_p, C.POINTER(C.c_ulonglong))
SIZE = C.CFUNCTYPE(C.c_int, C.c_void_p, C.c_uint)
READ = C.CFUNCTYPE(C.c_int, C.c_void_p, C.c_uint, C.c_void_p, C.c_size_t)
WRITE = C.CFUNCTYPE(C.c_int, C.c_void_p, C.c_uint, C.c_void_p, C.c_size_t)


class State(C.Structure):
    _fields_ = [('generation', C.c_ulonglong), ('revision', C.c_ulonglong),
                ('anchor_ns', C.c_ulonglong), ('last_ns', C.c_ulonglong),
                ('utc_ms', C.c_longlong), ('monotonic_ns', CLOCK),
                ('clock_context', C.c_void_p), ('fields', C.c_ubyte * 3),
                ('date', C.c_ubyte * 16), ('zone', C.c_ubyte * 8),
                ('initialized', C.c_uint), ('locale', C.c_ubyte * 38),
                ('locale_initialized', C.c_uint), ('locale_enabled', C.c_uint),
                ('media_config', C.c_ubyte * 128), ('media_empty', C.c_uint),
                ('media_initialized', C.c_uint), ('media_enabled', C.c_uint)]


class IO(C.Structure):
    _fields_ = [('context', C.c_void_p), ('generation', C.c_ulonglong),
                ('size', SIZE), ('read', READ), ('write', WRITE)]


class Undo(C.Structure):
    _fields_ = [('generation', C.c_ulonglong), ('fields', C.c_ubyte * 3),
                ('valid', C.c_uint)]


def date_bytes(date, kind=1):
    return struct.pack('<H6BHHB3x', date.year, date.month, date.day,
                       date.hour, date.minute, date.second, 0,
                       date.microsecond // 1000, 0, kind)


def zone_bytes(utc=0, daylight=0, kind=0):
    return struct.pack('<hhhH', utc, daylight, kind, 0)


def request(op=2, date=None, zone=None, reason=1):
    data = bytearray(48)
    struct.pack_into('<I', data, 0, 48)
    struct.pack_into('<H', data, 16, op)
    if date is not None:
        data[20:36] = date
    if zone is not None:
        data[36:44] = zone
    struct.pack_into('<H', data, 44, reason)
    return C.create_string_buffer(bytes(data), 48)


@pytest.fixture(scope='module')
def api(tmp_path_factory):
    library = tmp_path_factory.mktemp('m5-setup') / 'ui-setup.so'
    layout = library.with_suffix('.c')
    layout.write_text('#include "ui-setup.h"\n'
                      'const size_t m5_test_layout[]={sizeof(struct m5_ui_setup),'
                      'offsetof(struct m5_ui_setup,media_config),'
                      'offsetof(struct m5_ui_setup,media_initialized),'
                      'offsetof(struct m5_ui_setup,media_enabled)};\n')
    subprocess.run(['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                    '-Wconversion', '-Wshadow', '-fstrict-aliasing', '-shared', '-fPIC',
                    '-I'+str(HEADER.parent),str(SOURCE),str(layout),'-o',str(library)], check=True)
    api = C.CDLL(str(library))
    actual_layout=tuple((C.c_size_t*4).in_dll(api,'m5_test_layout'))
    assert actual_layout==(C.sizeof(State),State.media_config.offset,
                           State.media_initialized.offset,State.media_enabled.offset), 'C/ctypes state ABI mismatch'
    api.a7m5_ui_setup_init.argtypes = [C.POINTER(State), C.c_char_p, C.c_ulonglong,
                                      C.c_void_p, C.c_void_p, C.c_void_p, CLOCK, C.c_void_p]
    for name in ('read', 'write'):
        getattr(api, 'a7m5_ui_setup_' + name).argtypes = [C.POINTER(State), C.c_ulonglong,
                                                        C.c_uint, C.c_void_p, C.c_size_t]
    api.a7m5_ui_setup_size.argtypes = [C.c_uint]
    api.a7m5_ui_setup_locale_init.argtypes = [C.POINTER(State), C.c_char_p, C.c_ulonglong, C.c_uint]
    api.a7m5_ui_setup_object_size.argtypes = [C.POINTER(State), C.c_ulonglong, C.c_uint]
    api.a7m5_ui_setup_date.argtypes = [C.POINTER(State), C.c_ulonglong, C.c_uint,
                                     C.c_void_p, C.c_size_t]
    api.a7m5_ui_setup_date_payload.argtypes = api.a7m5_ui_setup_date.argtypes
    for name in ('complete', 'restore'):
        getattr(api, 'a7m5_ui_setup_' + name).argtypes = [C.POINTER(IO), C.POINTER(Undo)]
    return api


class Provider:
    def __init__(self, api, fields=(1, 1, 0), date=None, zone=None, clock=None):
        self.api = api
        self.state = State()
        self.fail_clock = False
        self.now = 1_000_000_000
        self.clock = CLOCK(clock or self.monotonic)
        self.date = date if date is not None else date_bytes(datetime(2026, 11, 7, 12, 0, 0))
        self.zone = zone if zone is not None else zone_bytes()
        self.original = bytes(fields)
        self.rc = api.a7m5_ui_setup_init(C.byref(self.state), PROFILE, 7, bytes(fields),
                                         self.date, self.zone, self.clock, None)

    def monotonic(self, _, result):
        if self.fail_clock:
            return -1
        result[0] = self.now
        return 0

    def read(self, id, count=1):
        value = C.create_string_buffer(b'X' * max(1, count), max(1, count))
        rc = self.api.a7m5_ui_setup_read(C.byref(self.state), 7, id, value, count)
        return rc, bytes(value)

    def send(self, message, count=48, qid=QID):
        return self.api.a7m5_ui_setup_date(C.byref(self.state), 7, qid, message, count)


def test_setup_ids_match_original_instructions(api):
    # Bind the provider IDs to the original producers, rather than observed read counts.
    app = (ROOT / 'runtime/prepared/root/usr/lib/appFw.so').read_bytes()
    def original_id(low_at, high_at):
        low, = struct.unpack_from('<I', app, low_at)
        high, = struct.unpack_from('<I', app, high_at)
        assert low & 0xffe00000 == 0x52800000  # MOVZ Wn, imm16
        assert high & 0xffe00000 == 0x72a00000  # MOVK Wn, imm16, LSL16
        assert low & 31 == high & 31
        return ((low >> 5) & 0xffff) | (((high >> 5) & 0xffff) << 16)
    assert IDS == (original_id(0x3b27008, 0x3b27010),
                   original_id(0x3b27044, 0x3b2704c),
                   original_id(0x352ae80, 0x352ae88))
    seed = (ROOT / 'source/services/backup-memory/core.c').read_text().split('static void bm_seed_setup(void)', 1)[1]
    seed = seed.split('unsigned i;', 1)[0]
    assert tuple(int(value, 16) for value in re.findall(r'\{ (0x[0-9a-f]+)u, 1, [01] \}', seed)) == IDS
    for unrelated in (0x02f90021, 0x02f90023, 0x02f9001d):
        assert api.a7m5_ui_setup_size(unrelated) == -2


def test_generation_profile_and_repeat_init_preserve_written_state(api):
    p = Provider(api)
    assert p.rc == 0
    assert api.a7m5_ui_setup_init(C.byref(State()), b'strict', 7, p.original,
                                 p.date, p.zone, p.clock, None) == -1
    assert api.a7m5_ui_setup_write(C.byref(p.state), 7, IDS[0], b'\0', 1) == 1
    p.now += 1_234_000_000
    before = bytes(p.state)
    assert api.a7m5_ui_setup_init(C.byref(p.state), PROFILE, 7, p.original,
                                 p.date, p.zone, p.clock, None) == 0
    assert bytes(p.state) == before
    assert api.a7m5_ui_setup_init(C.byref(p.state), PROFILE, 8, p.original,
                                 p.date, p.zone, p.clock, None) == -5
    assert api.a7m5_ui_setup_read(C.byref(p.state), 8, IDS[0], C.create_string_buffer(1), 1) == -5
    assert bytes(p.state) == before


@pytest.mark.parametrize('id', IDS)
def test_fields_write_and_read_same_storage(api, id):
    p = Provider(api)
    assert api.a7m5_ui_setup_size(id) == 1
    for value in (0, 1, 0):
        assert api.a7m5_ui_setup_write(C.byref(p.state), 7, id, bytes([value]), 1) == 1
        assert p.read(id) == (1, bytes([value]))
    before = bytes(p.state)
    assert api.a7m5_ui_setup_write(C.byref(p.state), 7, id, b'\2', 1) == -1
    assert bytes(p.state) == before


@pytest.mark.parametrize('count', [0, 2, 8, 48])
def test_bad_field_lengths_and_unknown_ids_preserve_buffers(api, count):
    p = Provider(api)
    before = bytes(p.state)
    assert p.read(IDS[0], count) == (-1, b'X' * max(1, count))
    assert api.a7m5_ui_setup_write(C.byref(p.state), 7, IDS[0], b'\1' * 48, count) == -1
    assert api.a7m5_ui_setup_size(0x02cf1701) == -2  # M4 tutorial ID must not be supplied.
    assert p.read(0x02cf1701) == (-2, b'X')
    assert bytes(p.state) == before


@pytest.mark.parametrize('field,value', [(0, 1969), (0, 2038), (2, 0), (2, 13),
                                        (3, 0), (3, 32), (4, 24), (5, 60),
                                        (6, 60), (8, 1000), (12, 4), (13, 1)])
def test_invalid_date_and_reserved_bytes_rejected_atomically(api, field, value):
    p = Provider(api)
    data = bytearray(p.date)
    if field in (0, 8):
        struct.pack_into('<H', data, field, value)
    else:
        data[field] = value
    wire = request(0, bytes(data), p.zone)
    before = bytes(p.state), bytes(wire)
    assert p.send(wire) == -1
    assert (bytes(p.state), bytes(wire)) == before


def test_calendar_leap_day_timezone_and_elapsed_roundtrip(api):
    start = datetime(2024, 2, 29, 23, 59, 59, 750000)
    p = Provider(api, date=date_bytes(start), zone=zone_bytes(60, 30))
    assert p.rc == 0
    p.now += 500_000_000
    msg = request()
    assert p.send(msg) == 0
    assert bytes(msg)[20:36] == date_bytes(start + timedelta(seconds=5400.5), kind=0)
    assert bytes(msg)[36:44] == p.zone
    new = datetime(2027, 1, 1, 4, 5, 6, 125000)
    setter = request(0, date_bytes(new, kind=0), zone_bytes(-60), reason=2)
    assert p.send(setter) == 0
    p.now += 1_500_000_000
    msg = request()
    assert p.send(msg) == 0
    assert bytes(msg)[20:36] == date_bytes(new + timedelta(seconds=1.5), kind=0)
    assert bytes(msg)[36:44] == zone_bytes(-60)
    invalid = request(0, date_bytes(datetime(2025, 2, 28)), p.zone)
    invalid[23] = 29
    assert p.send(invalid) == -1


def test_timezone_keep_sentinels_resolve_against_same_generation(api):
    p = Provider(api, zone=zone_bytes(120, 30))
    assert p.send(request(0, p.date, zone_bytes(32767, -15))) == 0
    msg = request()
    assert p.send(msg) == 0
    assert bytes(msg)[36:44] == zone_bytes(120, -15)
    assert p.send(request(0, p.date, zone_bytes(0, 0, 1))) == 0
    msg = request()
    assert p.send(msg) == 0
    assert bytes(msg)[36:44] == zone_bytes(120, -15)
    before = bytes(p.state)
    assert p.send(request(0, p.date, zone_bytes(1441))) == -1
    assert bytes(p.state) == before


@pytest.mark.parametrize('count', [0, 16, 47, 49, 64])
def test_clock_short_long_and_wrong_endpoint_are_unchanged(api, count):
    p = Provider(api)
    msg = request()
    before = bytes(p.state), bytes(msg)
    assert p.send(msg, count=count) == -1
    assert p.send(msg, qid=0x8090013d) == -2
    assert (bytes(p.state), bytes(msg)) == before


@pytest.mark.parametrize('op,reason', [(1, 1), (3, 1), (65535, 1), (0, 0), (0, 4), (0, 8)])
def test_unknown_operations_and_unmodeled_boot_distribution_refused(api, op, reason):
    p = Provider(api)
    msg = request(op, p.date, p.zone, reason)
    before = bytes(p.state), bytes(msg)
    assert p.send(msg) == -2
    assert (bytes(p.state), bytes(msg)) == before


def test_clock_failure_backwards_and_rollover_do_not_commit(api):
    p = Provider(api)
    for failed, now in [(True, p.now), (False, p.now - 1)]:
        p.fail_clock, p.now = failed, now
        msg = request(0, p.date, p.zone)
        before = bytes(p.state), bytes(msg)
        assert p.send(msg) == -3
        assert (bytes(p.state), bytes(msg)) == before
    p = Provider(api, date=date_bytes(datetime(2037, 12, 31, 23, 59, 59)))
    p.now += 1_000_000_000
    msg = request()
    before = bytes(p.state), bytes(msg)
    assert p.send(msg) == -1
    assert (bytes(p.state), bytes(msg)) == before


@pytest.mark.parametrize('kind', [2, 3])
def test_unset_no_data_status_preserved_without_invented_calendar(api, kind):
    data = bytes(12) + bytes([kind, 0, 0, 0])
    p = Provider(api, date=data)
    assert p.rc == 0
    p.now += 15_000_000_000
    msg = request()
    assert p.send(msg) == 0
    assert bytes(msg)[20:36] == data


def test_clock_really_advances_with_host_monotonic(api):
    @CLOCK
    def real_clock(_, out):
        out[0] = time.monotonic_ns()
        return 0
    p = Provider(api, clock=real_clock)
    assert p.rc == 0
    first, second = request(), request()
    assert p.send(first) == 0
    start = time.monotonic_ns()
    time.sleep(0.035)
    assert p.send(second) == 0
    elapsed = time.monotonic_ns() - start
    def value(msg):
        d = bytes(msg)[20:36]
        return datetime(struct.unpack_from('<H', d)[0], *d[2:7],
                        microsecond=struct.unpack_from('<H', d, 8)[0] * 1000)
    advance = (value(second) - value(first)).total_seconds()
    assert 0.02 <= advance <= elapsed / 1e9 + 0.1


class Backend:
    def __init__(self, fields=(1, 0, 0), *, fail_write=0, short_read=0,
                 bad_size=0, bad_readback=0, permanent_failure=False):
        self.values = dict(zip(IDS, fields))
        self.initial = self.values.copy()
        self.writes = self.reads = 0
        self.fail_write = fail_write
        self.short_read = short_read
        self.bad_size = bad_size
        self.bad_readback = bad_readback
        self.permanent_failure = permanent_failure
        self.callbacks = SIZE(self.size), READ(self.read), WRITE(self.write)
        self.io = IO(None, 7, *self.callbacks)

    def size(self, _, id):
        return self.bad_size if id == IDS[0] and self.bad_size else 1

    def read(self, _, id, out, count):
        assert count == 1
        self.reads += 1
        if self.reads == self.short_read:
            return 0
        value = self.values[id]
        if self.reads == self.bad_readback:
            value ^= 1
        C.cast(out, C.POINTER(C.c_ubyte))[0] = value
        return 1

    def write(self, _, id, value, count):
        assert count == 1
        self.writes += 1
        self.values[id] = C.cast(value, C.POINTER(C.c_ubyte))[0]
        if self.writes == self.fail_write or (self.permanent_failure and self.writes > 1):
            return -1  # Deliberately mutate before error, forcing a real rollback.
        return 1


def test_setup_complete_and_explicit_restore_use_all_original_bytes(api):
    b, undo = Backend(), Undo()
    assert api.a7m5_ui_setup_complete(C.byref(b.io), C.byref(undo)) == 0
    assert list(b.values.values()) == [0, 0, 1]
    assert list(undo.fields) == [1, 0, 0] and undo.valid == 1
    assert api.a7m5_ui_setup_complete(C.byref(b.io), C.byref(undo)) == -1
    b.io.generation = 8
    assert api.a7m5_ui_setup_restore(C.byref(b.io), C.byref(undo)) == -5
    b.io.generation = 7
    assert api.a7m5_ui_setup_restore(C.byref(b.io), C.byref(undo)) == 0
    assert b.values == b.initial and undo.valid == 0


@pytest.mark.parametrize('options', [dict(fail_write=1), dict(fail_write=2),
                                     dict(fail_write=3), dict(short_read=4),
                                     dict(short_read=5), dict(short_read=6),
                                     dict(bad_readback=4), dict(bad_readback=6)])
def test_write_and_readback_failures_restore_all_fields(api, options):
    b, undo = Backend(**options), Undo()
    assert api.a7m5_ui_setup_complete(C.byref(b.io), C.byref(undo)) == -3
    assert b.values == b.initial and undo.valid == 0
    assert b.writes >= 4


@pytest.mark.parametrize('options', [dict(fields=(2, 0, 0)), dict(bad_size=2),
                                     dict(bad_size=-1), dict(short_read=2)])
def test_bad_original_enum_length_and_short_read_never_write(api, options):
    b, undo = Backend(**options), Undo()
    assert api.a7m5_ui_setup_complete(C.byref(b.io), C.byref(undo)) == -1
    assert b.writes == 0 and b.values == b.initial and undo.valid == 0


def test_rollback_failure_remains_retryable_with_original_evidence(api):
    b, undo = Backend(fail_write=2, permanent_failure=True), Undo()
    assert api.a7m5_ui_setup_complete(C.byref(b.io), C.byref(undo)) == -4
    assert undo.valid == 1 and list(undo.fields) == [1, 0, 0]
    b.permanent_failure = False
    assert api.a7m5_ui_setup_restore(C.byref(b.io), C.byref(undo)) == 0
    assert b.values == b.initial


def test_native_payload_keeps_all_surrounding_osal_metadata(api):
    p = Provider(api)
    msg = request()
    storage = C.create_string_buffer(b'P' * 16 + bytes(msg)[16:] + b'S' * 16, 64)
    payload = C.byref(storage, 16)
    for count in (0, 31, 33, 48):
        before = bytes(storage), bytes(p.state)
        assert api.a7m5_ui_setup_date_payload(C.byref(p.state), 7, QID, payload, count) == -1
        assert (bytes(storage), bytes(p.state)) == before
    assert api.a7m5_ui_setup_date_payload(C.byref(p.state), 7, QID, payload, 32) == 0
    assert bytes(storage)[:16] == b'P' * 16 and bytes(storage)[48:] == b'S' * 16
    assert bytes(storage)[20:36] == date_bytes(datetime(2026, 11, 7, 12), kind=0)


def test_transaction_callbacks_use_the_actual_c_provider_storage(api):
    p = Provider(api)
    callbacks = (
        SIZE(lambda _, id: api.a7m5_ui_setup_size(id)),
        READ(lambda _, id, out, n: api.a7m5_ui_setup_read(C.byref(p.state), 7, id, out, n)),
        WRITE(lambda _, id, data, n: api.a7m5_ui_setup_write(C.byref(p.state), 7, id, data, n)),
    )
    io, undo = IO(None, 7, *callbacks), Undo()
    assert api.a7m5_ui_setup_complete(C.byref(io), C.byref(undo)) == 0
    assert [p.read(id)[1][0] for id in IDS] == [0, 0, 1]
    assert api.a7m5_ui_setup_restore(C.byref(io), C.byref(undo)) == 0
    assert [p.read(id)[1][0] for id in IDS] == [1, 1, 0]


def test_aarch64_freestanding_build_has_only_provider_exports(tmp_path):
    compiler = shutil.which('aarch64-linux-gnu-gcc')
    assert compiler, 'AArch64 compiler required for this delivery gate'
    obj = tmp_path / 'ui-setup.o'
    subprocess.run([compiler, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                    '-ffreestanding', '-fno-builtin', '-fno-stack-protector',
                    '-c', str(SOURCE), '-o', str(obj)], check=True)
    assert struct.unpack_from('<H', obj.read_bytes(), 18)[0] == 183
    undefined = subprocess.check_output(['aarch64-linux-gnu-nm', '-u', str(obj)], text=True)
    assert not undefined.strip()
    exports = subprocess.check_output(['aarch64-linux-gnu-nm', '-g', '--defined-only', str(obj)], text=True)
    assert {line.split()[-1] for line in exports.splitlines()} == {
        'a7m5_ui_setup_init', 'a7m5_ui_setup_size', 'a7m5_ui_setup_read',
        'a7m5_ui_setup_write', 'a7m5_ui_setup_date', 'a7m5_ui_setup_date_payload',
        'a7m5_ui_setup_complete', 'a7m5_ui_setup_restore',
        'a7m5_ui_setup_locale_init', 'a7m5_ui_setup_object_size',
        'a7m5_ui_setup_media_init', 'a7m5_ui_setup_media_chunk'}
    assert 'EXPORT_SYMBOL_GPL' not in SOURCE.read_text() + HEADER.read_text()
