"""Host-only proof of the boot observer's allocation, ownership and errno boundary."""
import errno
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


sys.path.insert(0, str(ROOT / 'source/bootstrap'))
from boot_model_profile import write_boot_model_profile


COMMON = r'''
#define _GNU_SOURCE
#include <assert.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#define QID UINT32_C(0x80924127)
#define MEDIA_QID UINT32_C(0x80cf016d)
struct native_state {
    uint32_t qid, bytes, sync_qid, source;
    int32_t flags;
    int alloc_rc, sync_rc, unsafe, keep_errno;
    void **output;
    void *body, *sync_body, *mapping;
    unsigned allocations, sends, frees;
};
extern __thread struct native_state state;
extern int osal_valloc_msg_wait(uint32_t, void **, uint32_t, int32_t);
extern int osal_snd_sync_msg(uint32_t, void *);
extern int osal_free_msg(uint32_t, void *);
extern int osal_snd_msg(uint32_t, void *);
extern uint32_t osal_get_msg_src(void *);
extern int osal_msg_size(void *);
'''

STUB = COMMON + r'''
__thread struct native_state state;
int osal_valloc_msg_wait(uint32_t qid, void **output, uint32_t bytes, int32_t flags) {
    assert(errno == EDOM && qid == state.qid && output == state.output);
    assert(bytes == state.bytes && flags == state.flags);
    ++state.allocations;
    if (!state.alloc_rc && output) {
        if (state.unsafe) state.body = state.unsafe == 2 ? NULL : (void *)1;
        else {
            state.mapping = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                                 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            assert(state.mapping != MAP_FAILED);
            unsigned char *frame = state.mapping;
            for (unsigned i = 0; i < 24; ++i) frame[i] = (unsigned char)(0x80 + i);
            memcpy(frame + 12, &state.source, 4);
            memcpy(frame + 16, &bytes, 4);
            state.body = frame + 24;
            for (unsigned i = 0; i < bytes; ++i) frame[24 + i] = (unsigned char)(3 * i + 1);
            uint32_t command = qid == MEDIA_QID ? 0x1004 : 0x920111;
            memcpy(state.body, &command, 4);
        }
        *output = state.body;
    }
    if (!state.keep_errno) errno = EBUSY;
    return state.alloc_rc;
}
int osal_snd_sync_msg(uint32_t qid, void *body) {
    assert(errno == EDOM && qid == state.sync_qid && body == state.sync_body);
    ++state.sends;
    if (state.mapping && body == state.body) {
        unsigned char expected[96], header[24];
        for (unsigned i = 0; i < state.bytes; ++i) expected[i] = (unsigned char)(3 * i + 1);
        uint32_t command = state.qid == MEDIA_QID ? 0x1004 : 0x920111;
        memcpy(expected, &command, 4);
        assert(!memcmp(body, expected, state.bytes));
        for (unsigned i = 0; i < 24; ++i) header[i] = (unsigned char)(0x80 + i);
        memcpy(header + 12, &state.source, 4); memcpy(header + 16, &state.bytes, 4);
        assert(!memcmp((unsigned char *)body - 24, header, 24));
    }
    if (state.mapping && body == state.body && !(qid == MEDIA_QID && state.sync_rc)) {
        unsigned char *raw = body;
        for (unsigned i = 0; i < state.bytes; ++i) raw[i] = (unsigned char)(i ^ 0x5a);
        uint32_t command = state.qid == MEDIA_QID ? 0x1004 : 0x920111;
        memcpy(raw, &command, 4);
        if (qid == MEDIA_QID) {
            unsigned char *header = raw - 24;
            for (unsigned i = 0; i < 24; ++i) header[i] = (unsigned char)(0xc0 + i);
            uint32_t reply_source = state.source ^ 0x12345678;
            memcpy(header + 12, &reply_source, 4);
            memcpy(header + 16, &state.bytes, 4);
        }
    }
    if (!state.keep_errno) errno = ENOSPC;
    return state.sync_rc;
}
int osal_free_msg(uint32_t qid, void *body) {
    assert(errno == EDOM && qid == state.qid && body == state.body);
    ++state.frees;
    if (state.mapping) assert(!munmap(state.mapping, 4096));
    state.mapping = NULL;
    errno = ECHILD;
    return 17;
}
int osal_snd_msg(uint32_t qid, void *body) {
    assert(qid == 0x1234 && body == (void *)1 && errno == EDOM);
    errno = EACCES; return -83;
}
uint32_t osal_get_msg_src(void *body) {
    assert(body == (void *)1 && errno == EDOM); errno = ERANGE; return 0xdeadbeef;
}
int osal_msg_size(void *body) {
    assert(body == (void *)1 && errno == EDOM); errno = EPIPE; return 77;
}
'''

MAIN = COMMON + r'''
static void *allocate(uint32_t qid, uint32_t bytes, int32_t flags, int unsafe, int rc) {
    assert(!state.mapping);
    void *body = (void *)0x123;
    state.qid = qid; state.bytes = bytes; state.flags = flags;
    state.output = rc ? (void **)1 : &body;
    state.unsafe = unsafe; state.alloc_rc = rc; state.body = NULL;
    errno = EDOM;
    assert(osal_valloc_msg_wait(qid, state.output, bytes, flags) == rc);
    assert(errno == (state.keep_errno ? EDOM : EBUSY));
    if (!rc) assert(body == state.body);
    else assert(body == (void *)0x123);
    return body;
}
static void send_message(uint32_t qid, void *body, int rc) {
    state.sync_qid = qid; state.sync_body = body; state.sync_rc = rc;
    errno = EDOM;
    assert(osal_snd_sync_msg(qid, body) == rc);
    assert(errno == (state.keep_errno ? EDOM : ENOSPC));
    if (state.mapping && body == state.body) {
        unsigned char expected[96];
        for (unsigned i = 0; i < state.bytes; ++i)
            expected[i] = state.sync_qid == MEDIA_QID && rc ? (unsigned char)(3 * i + 1) :
                                                           (unsigned char)(i ^ 0x5a);
        uint32_t command = state.qid == MEDIA_QID ? 0x1004 : 0x920111;
        memcpy(expected, &command, 4);
        assert(!memcmp(body, expected, state.bytes));
    }
}
static void release(void *body) {
    errno = EDOM;
    assert(osal_free_msg(state.qid, body) == 17 && errno == ECHILD);
}
static void check_identity(void) {
    const char *names[] = {"osal_snd_msg", "osal_free_msg", "osal_get_msg_src", "osal_msg_size"};
    for (unsigned i = 0; i < sizeof(names)/sizeof(names[0]); ++i) {
        Dl_info info = {0};
        assert(dladdr(dlsym(RTLD_DEFAULT, names[i]), &info));
        assert(info.dli_fname && strstr(info.dli_fname, "libnative.so"));
    }
}
static void *worker(void *arg) {
    state.source = 0x6ab41234 + (uint32_t)(uintptr_t)arg;
    for (unsigned i = 0; i < 5; ++i) {
        void *body = allocate(QID, 40, 1, i >= 3, 0);
        send_message(QID, body, i == 1 ? -1020 : 0);
        release(body);
    }
    assert(state.allocations == 5 && state.sends == 5 && state.frees == 5);
    return NULL;
}
static void *foreign_thread(void *body) {
    /* No allocation in this thread; even another thread's actual live body is foreign. */
    send_message(QID, body, -71);
    assert(state.allocations == 0 && state.sends == 1 && state.frees == 0);
    return NULL;
}
static void *media_foreign_thread(void *body) {
    send_message(MEDIA_QID, body, -71);
    assert(state.allocations == 0 && state.sends == 1 && state.frees == 0);
    return NULL;
}
static void media_transaction(uint32_t qid, int unsafe, int rc) {
    void *body = allocate(qid, qid == QID ? 40 : 96, 1, unsafe, 0);
    send_message(qid, body, rc);
    release(body);
}
static void *media_worker(void *argument) {
    state.source = 0x6ab41234 + (uint32_t)(uintptr_t)argument;
    for (unsigned i = 0; i < 5; ++i) {
        media_transaction(MEDIA_QID, i >= 3, i == 1 ? -1020 : 0);
        media_transaction(QID, i >= 3, 0);
    }
    assert(state.allocations == 10 && state.sends == 10 && state.frees == 10);
    return NULL;
}
static void media_mode(const char *mode) {
    errno = EDOM; assert(osal_snd_msg(0x1234, (void *)1) == -83 && errno == EACCES);
    errno = EDOM; assert(osal_get_msg_src((void *)1) == 0xdeadbeef && errno == ERANGE);
    errno = EDOM; assert(osal_msg_size((void *)1) == 77 && errno == EPIPE);
    if (!strcmp(mode, "media_threads")) {
        pthread_t threads[4];
        for (unsigned i = 0; i < 4; ++i)
            assert(!pthread_create(&threads[i], NULL, media_worker, (void *)(uintptr_t)i));
        for (unsigned i = 0; i < 4; ++i) assert(!pthread_join(threads[i], NULL));
        assert(!state.allocations && !state.sends && !state.frees);
        return;
    }
    if (!strcmp(mode, "media_mixed")) { media_worker(NULL); return; }
    if (!strcmp(mode, "media_boot_first") || !strcmp(mode, "media_first")) {
        uint32_t first = !strcmp(mode, "media_boot_first") ? QID : MEDIA_QID;
        uint32_t second = first == QID ? MEDIA_QID : QID;
        for (unsigned i = 0; i < 4; ++i) media_transaction(first, i >= 3, 0);
        for (unsigned i = 0; i < 4; ++i) media_transaction(second, i >= 3, 0);
        return;
    }
    if (!strcmp(mode, "media_alloc_failure") || !strcmp(mode, "media_alloc_failure_budget")) {
        unsigned attempts = !strcmp(mode, "media_alloc_failure_budget") ? 4 : 1;
        for (unsigned i = 0; i < attempts; ++i) {
            allocate(MEDIA_QID, 96, 1, 0, -1024);
            send_message(MEDIA_QID, (void *)1, -72);
        }
        media_transaction(QID, 0, 0);
        return;
    }
    if (!strcmp(mode, "media_null_output")) {
        state.qid = MEDIA_QID; state.bytes = 96; state.flags = 1;
        errno = EDOM;
        assert(!osal_valloc_msg_wait(MEDIA_QID, NULL, 96, 1) && errno == EBUSY);
        send_message(MEDIA_QID, (void *)1, -72);
        return;
    }
    if (!strcmp(mode, "media_closed_stderr")) assert(!close(2));
    state.keep_errno = !strcmp(mode, "media_unchanged_errno");
    uint32_t qid = !strcmp(mode, "media_unknown") ? MEDIA_QID + 1 : MEDIA_QID;
    uint32_t bytes = !strcmp(mode, "media_size40") ? 40 :
                     !strcmp(mode, "media_wrong_size") ? 95 : 96;
    int32_t flags = !strcmp(mode, "media_flags_zero") ? 0 :
                    !strcmp(mode, "media_flags_negative") ? INT32_MIN : 1;
    int unsafe = !strcmp(mode, "media_off") || qid != MEDIA_QID || bytes != 96 || flags != 1;
    if (!strcmp(mode, "media_null_body")) unsafe = 2;
    void *body = allocate(qid, bytes, flags, unsafe, 0);
    if (!strcmp(mode, "media_replacement") || !strcmp(mode, "media_failed_replacement") ||
        !strcmp(mode, "media_boot_replacement")) {
        struct native_state previous = state;
        state.mapping = NULL;
        if (!strcmp(mode, "media_boot_replacement")) allocate(QID, 40, 1, 0, 0);
        else allocate(MEDIA_QID + 1, 96, 1, 1, !strcmp(mode, "media_failed_replacement") ? -1024 : 0);
        void *replacement = state.body;
        struct native_state replaced = state;
        state = previous;
        send_message(MEDIA_QID, body, 0);
        release(body);
        if (replaced.mapping) { state = replaced; release(replacement); }
        return;
    }
    if (!strcmp(mode, "media_foreign")) {
        send_message(MEDIA_QID, (void *)1, -72);
        release(body);
        send_message(MEDIA_QID, body, -72);
        return;
    }
    if (!strcmp(mode, "media_cross_thread")) {
        pthread_t thread;
        assert(!pthread_create(&thread, NULL, media_foreign_thread, body));
        assert(!pthread_join(thread, NULL));
    }
    if (!strcmp(mode, "media_toggle_off")) assert(!setenv("A7M5_UI_TRACE_MEDIA", "0", 1));
    if (!strcmp(mode, "media_toggle_on")) assert(!setenv("A7M5_UI_TRACE_MEDIA", "1", 1));
    uint32_t sync_qid = !strcmp(mode, "media_wrong_sync_qid") ? QID : qid;
    int rc = !strcmp(mode, "media_send_failure") ? -1020 : !strcmp(mode, "media_positive_rc") ? 7 : 0;
    send_message(sync_qid, body, rc);
    assert(state.allocations == 1 && state.sends == 1 && state.frees == 0);
    release(body);
    send_message(MEDIA_QID, body, -72);
    assert(state.allocations == 1 && state.sends == 2 && state.frees == 1);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    const char *mode = argv[1];
    check_identity();
    state.source = 0x6ab41234;
    if (!strcmp(mode, "version")) {
        void *body=allocate(0x832f0a18,12,1,0,0);
        send_message(0x832f0a18,body,0);
        release(body);
        assert(state.allocations==1 && state.sends==1 && state.frees==1);
        return 0;
    }
    if (!strncmp(mode, "dmm", 3)) {
        if (!strcmp(mode, "dmm_closed")) assert(!close(2));
        uint32_t bytes = !strcmp(mode, "dmm_size") ? 39 : 40;
        int flags = !strcmp(mode, "dmm_flags") ? 0 : 1;
        for (unsigned i = 0; i < 6; ++i) {
            void *body = allocate(0x9061003c, bytes, flags, 1, i == 1 ? -1024 : 0);
            if (i != 1) { send_message(0x9061003c, (void *)1, -72); release(body); }
        }
        assert(state.allocations == 6 && state.sends == 5 && state.frees == 5);
        return 0;
    }
    if (!strncmp(mode, "media_", 6)) { media_mode(mode); return 0; }
    if (!strcmp(mode, "threads")) {
        pthread_t threads[4];
        for (unsigned i = 0; i < 4; ++i)
            assert(!pthread_create(&threads[i], NULL, worker, (void *)(uintptr_t)i));
        for (unsigned i = 0; i < 4; ++i) assert(!pthread_join(threads[i], NULL));
        assert(state.allocations == 0 && state.sends == 0 && state.frees == 0);
        return 0;
    }
    if (!strcmp(mode, "budget")) { worker(NULL); return 0; }
    if (!strcmp(mode, "alloc_failure")) {
        allocate(QID, 40, 1, 0, -1024);
        send_message(QID, (void *)1, -72);
        assert(state.allocations == 1 && state.sends == 1 && state.frees == 0);
        return 0;
    }
    if (!strcmp(mode, "null_output")) {
        state.qid = QID; state.bytes = 40; state.flags = 1;
        errno = EDOM;
        assert(!osal_valloc_msg_wait(QID, NULL, 40, 1) && errno == EBUSY);
        send_message(QID, (void *)1, -72);
        return 0;
    }
    if (!strcmp(mode, "closed_stderr")) assert(!close(2));
    state.keep_errno = !strcmp(mode, "unchanged_errno");
    uint32_t qid = !strcmp(mode, "wrong_qid") ? QID + 1 : QID;
    uint32_t bytes = !strcmp(mode, "wrong_size") ? 39 : 40;
    int32_t flags = !strcmp(mode, "flags_zero") ? 0 :
                    !strcmp(mode, "flags_negative") ? INT32_MIN : 1;
    int unsafe = !strcmp(mode, "off") || qid != QID || bytes != 40 || flags != 1;
    if (!strcmp(mode, "null_body")) unsafe = 2;
    void *body = allocate(qid, bytes, flags, unsafe, 0);
    assert(state.allocations == 1 && state.sends == 0 && state.frees == 0);
    if (!strcmp(mode, "no_send")) {
        release(body);
        send_message(QID, (void *)1, -72);
        return 0;
    }
    if (!strcmp(mode, "replacement")) {
        /* An unrelated later allocation invalidates the earlier tracked candidate. */
        struct native_state original = state;
        state.mapping = NULL;
        allocate(QID, 39, 1, 1, 0);
        state = original;
        send_message(QID, body, 0);
        release(body);
        return 0;
    }
    if (!strcmp(mode, "foreign")) {
        send_message(QID, (void *)1, -72);
        release(body);
        send_message(QID, body, -72);
        return 0;
    }
    if (!strcmp(mode, "cross_thread")) {
        pthread_t thread;
        assert(!pthread_create(&thread, NULL, foreign_thread, body));
        assert(!pthread_join(thread, NULL));
    }
    uint32_t sync_qid = !strcmp(mode, "wrong_sync_qid") ? QID + 1 : qid;
    int rc = !strcmp(mode, "send_failure") ? -1020 : !strcmp(mode, "positive_rc") ? 7 : 0;
    send_message(sync_qid, body, rc);
    assert(state.allocations == 1 && state.sends == 1 && state.frees == 0);
    release(body);
    /* Already unmapped: a second sync must pass through without any observer read. */
    send_message(QID, body, -72);
    assert(state.allocations == 1 && state.sends == 2 && state.frees == 1);
    return 0;
}
'''


def test_boot_observer_preserves_native_boundary(tmp_path):
    common = ['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-pthread']
    stub, main = tmp_path / 'native.c', tmp_path / 'main.c'
    stub.write_text(STUB)
    main.write_text(MAIN)
    native, observer, check = (tmp_path / name for name in ['libnative.so', 'observer.so', 'check'])
    subprocess.run(common + ['-shared', '-fPIC', str(stub), '-o', str(native)], check=True)
    write_boot_model_profile(tmp_path)
    subprocess.run(common + ['-shared', '-fPIC', '-fvisibility=hidden', '-I' + str(tmp_path),
                            str(ROOT / 'source/bootstrap/boot-observe.c'), '-ldl', '-o', str(observer)], check=True)
    subprocess.run(common + [str(main), '-L' + str(tmp_path), '-lnative', '-ldl',
                            '-Wl,-rpath,$ORIGIN', '-o', str(check)], check=True)
    exports = subprocess.check_output(['readelf', '--dyn-syms', '--wide', str(observer)], text=True)
    defined = {fields[7] for line in exports.splitlines()
               if len(fields := line.split()) >= 8 and fields[4] in {'GLOBAL', 'WEAK'} and fields[6] != 'UND'}
    assert defined == {'osal_valloc_msg_wait', 'osal_snd_sync_msg', 'Backup_read_multi'}
    environment = {**os.environ, 'LD_PRELOAD': str(observer), 'A7M5_UI_TRACE_BOOT': '1',
                   'A7M5_UI_TRACE_MEDIA': '0', 'A7M5_UI_TRACE_BOOT_MODEL': '0'}

    def run(mode, flag='1'):
        env = {**environment, 'A7M5_UI_TRACE_BOOT': flag}
        if flag is None:
            env.pop('A7M5_UI_TRACE_BOOT')
        result = subprocess.run([str(check), mode], env=env, capture_output=True, check=True, timeout=5)
        assert result.stdout == b''
        rows = []
        for line in result.stderr.decode().splitlines():
            prefix, phase, *fields = line.split()
            assert prefix == 'M5_BOOT'
            row = dict(field.split('=', 1) for field in fields)
            row['phase'] = phase
            assert row['id'] == '80924127' and row['bytes'] == '40' and row['flags'] == '00000001'
            assert int(row['pid']) > 0 and int(row['tid']) > 0
            assert re.fullmatch(r'.*/check\+[0-9a-f]+', row['caller']) and int(row['pc'], 16) > 0
            rows.append(row)
        return rows

    before = bytearray(3 * i + 1 for i in range(40))
    after = bytearray(i ^ 0x5a for i in range(40))
    before[:4] = after[:4] = (0x920111).to_bytes(4, 'little')

    def transaction(rows, rc='0', source=0x6ab41234):
        assert [row['phase'] for row in rows] == ['ALLOC', 'SYNC_BEFORE', 'SYNC_RETURN']
        allocation, request, reply = rows
        assert allocation['rc'] == '0' and 'raw' not in allocation and 'source' not in allocation
        assert len({row['ptr'] for row in rows}) == 1
        assert len({row['tx'] for row in rows}) == len({row['tid'] for row in rows}) == 1
        header = bytearray(0x80 + i for i in range(24))
        header[12:16] = source.to_bytes(4, 'little')
        header[16:20] = (40).to_bytes(4, 'little')
        for row, raw in [(request, before), (reply, after)]:
            assert row['observed'] == '40' and row['header'] == header.hex()
            assert row['source'] == f'{source:08x}' and row['command'] == '00920111'
            assert row['raw'] == raw.hex()
        assert request['rc'] == 'pending' and request['reply'] == 'request'
        assert reply['rc'] == rc
        assert reply['reply'] == ('transport_success' if rc == '0' else 'notvalidreply')

    for mode, rc in [('success', '0'), ('send_failure', '-1020'), ('positive_rc', '7'),
                     ('unchanged_errno', '0'), ('cross_thread', '0')]:
        rows = run(mode)
        transaction(rows, rc)
        assert rows[0]['errno'] == str(errno.EDOM if mode == 'unchanged_errno' else errno.EBUSY)
        assert rows[2]['errno'] == str(errno.EDOM if mode == 'unchanged_errno' else errno.ENOSPC)
    failed = run('alloc_failure')
    assert len(failed) == 1 and failed[0]['phase'] == 'ALLOC' and failed[0]['rc'] == '-1024'
    assert 'raw' not in failed[0] and 'source' not in failed[0]
    for mode in ['no_send', 'replacement', 'foreign', 'wrong_sync_qid', 'null_output', 'null_body']:
        rows = run(mode)
        assert len(rows) == 1 and rows[0]['phase'] == 'ALLOC' and 'raw' not in rows[0]
    for mode in ['wrong_qid', 'wrong_size', 'flags_zero', 'flags_negative', 'closed_stderr']:
        assert run(mode) == []
    for flag in [None, '0', '01', 'true']:
        assert run('off', flag) == []
    for mode, threads in [('budget', 1), ('threads', 4)]:
        rows = run(mode)
        tids = {row['tid'] for row in rows}
        assert len(tids) == threads and len({row['pid'] for row in rows}) == 1
        assert len(rows) == threads * 9
        sources = set()
        for tid in tids:
            local = [row for row in rows if row['tid'] == tid]
            source = int(local[1]['source'], 16)
            sources.add(source)
            for i in range(3):
                chunk = local[i * 3:(i + 1) * 3]
                assert all(row['tx'] == str(i + 1) for row in chunk)
                transaction(chunk, '-1020' if i == 1 else '0', source)
        assert sources == set(range(0x6ab41234, 0x6ab41234 + threads))

    for mode, flag, expected in [('dmm', '1', 4), ('dmm', '0', 0), ('dmm', 'true', 0),
                                 ('dmm_size', '1', 0), ('dmm_flags', '1', 0), ('dmm_closed', '1', 0)]:
        result = subprocess.run([str(check), mode], env={**environment, 'A7M5_UI_TRACE_DMM': flag},
                                capture_output=True, check=True, timeout=5)
        lines = result.stderr.decode().splitlines()
        assert len(lines) == expected
        for index, line in enumerate(lines):
            prefix, event, *fields = line.split()
            row = dict(field.split('=', 1) for field in fields)
            assert prefix == 'M5_DMM' and event == 'ALLOC'
            assert row['tx'] == str(index + 1) and row['id'] == '9061003c' and row['bytes'] == '40'
            assert row['rc'] == ('-1024' if index == 1 else '0') and row['errno'] == str(errno.EBUSY)
            assert 'raw' not in row and 'source' not in row and 'observed' not in row

    for flag, expected in [('1',3),('0',0),('true',0)]:
        result = subprocess.run([str(check),'version'],env={**environment,'A7M5_UI_TRACE_VERSION':flag},
                                capture_output=True,check=True,timeout=5)
        lines=result.stderr.decode().splitlines()
        assert len(lines)==expected
        for index,line in enumerate(lines):
            prefix,event,*fields=line.split()
            row=dict(field.split('=',1) for field in fields)
            assert prefix=='M5_VERSION' and event==['ALLOC','SYNC_BEFORE','SYNC_RETURN'][index]
            assert row['id']=='832f0a18' and row['bytes']=='12'
            assert row['rc']==('pending' if index==1 else '0')
            if index:
                assert row['observed']=='12' and len(row['raw'])==24

    # A host caller cannot pass the original appFw profile, even with both flags set.
    for mode in ['success', 'send_failure', 'foreign']:
        result = subprocess.run([str(check), mode], env={**environment, 'A7M5_UI_TRACE_BOOT_MODEL': '1'},
                                capture_output=True, check=True, timeout=5)
        model_rows = [line for line in result.stderr.splitlines() if line.startswith(b'M5_BOOT_MODEL ')]
        if mode == 'success':
            assert len(model_rows) == 1 and b'status=profile_rejected verified=0' in model_rows[0]
            assert b'reads=0' in model_rows[0] and b'observed=none' in model_rows[0]
        else:
            assert model_rows == []

    missing = tmp_path / 'missing.c'
    missing.write_text(COMMON + r'''
int main(int argc, char **argv) {
    assert(argc == 3);
    void *handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL); assert(handle);
    if (!strcmp(argv[2], "alloc")) {
        int (*call)(uint32_t, void **, uint32_t, int32_t) = dlsym(handle, "osal_valloc_msg_wait");
        assert(call); call(QID, (void **)1, 40, 1);
    } else {
        int (*call)(uint32_t, void *) = dlsym(handle, "osal_snd_sync_msg");
        assert(call); call(QID, (void *)1);
    }
    return 99;
}
''')
    missing_check = tmp_path / 'missing'
    subprocess.run(common + [str(missing), '-ldl', '-o', str(missing_check)], check=True)
    for symbol in ['alloc', 'sync']:
        for flag in ['0', '1']:
            env = {**os.environ, 'A7M5_UI_TRACE_BOOT': flag}
            env.pop('LD_PRELOAD', None)
            result = subprocess.run([str(missing_check), str(observer), symbol], env=env,
                                    capture_output=True, timeout=5)
            assert result.returncode == 126 and result.stdout == result.stderr == b''


def test_media_observer_preserves_native_boundary(tmp_path):
    common = ['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-pthread']
    stub, main = tmp_path / 'native.c', tmp_path / 'main.c'
    stub.write_text(STUB)
    main.write_text(MAIN)
    native, observer, check = (tmp_path / name for name in ['libnative.so', 'observer.so', 'check'])
    subprocess.run(common + ['-shared', '-fPIC', str(stub), '-o', str(native)], check=True)
    write_boot_model_profile(tmp_path)
    subprocess.run(common + ['-shared', '-fPIC', '-fvisibility=hidden', '-I' + str(tmp_path),
                            str(ROOT / 'source/bootstrap/boot-observe.c'), '-ldl', '-o', str(observer)], check=True)
    subprocess.run(common + [str(main), '-L' + str(tmp_path), '-lnative', '-ldl',
                            '-Wl,-rpath,$ORIGIN', '-o', str(check)], check=True)

    def run(mode, media='1', boot='0', executable=check):
        env = {**os.environ, 'LD_PRELOAD': str(observer), 'A7M5_UI_TRACE_BOOT': boot,
               'A7M5_UI_TRACE_MEDIA': media, 'A7M5_UI_TRACE_BOOT_MODEL': '1'}
        if media is None:
            env.pop('A7M5_UI_TRACE_MEDIA')
        result = subprocess.run([str(executable), mode], env=env, capture_output=True, check=True, timeout=5)
        (tmp_path / f'{mode}-{media}-{boot}.log').write_bytes(result.stderr)
        assert result.stdout == b''
        rows = []
        for line in result.stderr.decode().splitlines():
            if line.startswith('M5_BOOT_MODEL '):
                assert boot == '1'
                model = dict(field.split('=', 1) for field in line.split()[1:])
                assert model['status'] == 'profile_rejected' and model['reads'] == '0'
                continue
            prefix, phase, *fields = line.split()
            # Model tracing is enabled to prove Media96 never enters the Boot40 projector.
            assert prefix in {'M5_BOOT', 'M5_MEDIA'}
            row = dict(field.split('=', 1) for field in fields)
            row.update(prefix=prefix, phase=phase)
            assert row['id'] == ('80924127' if prefix == 'M5_BOOT' else '80cf016d')
            assert row['bytes'] == ('40' if prefix == 'M5_BOOT' else '96')
            assert row['flags'] == '00000001'
            assert int(row['pid']) > 0 and int(row['tid']) > 0
            assert re.fullmatch(r'.+\+[0-9a-f]+', row['caller']) and int(row['pc'], 16) > 0
            rows.append(row)
        return rows

    def transaction(rows, rc='0', source=0x6ab41234):
        assert [row['phase'] for row in rows] == ['ALLOC', 'SYNC_BEFORE', 'SYNC_RETURN']
        allocation, request, reply = rows
        assert allocation['rc'] == '0' and 'raw' not in allocation and 'source' not in allocation
        assert len({row['ptr'] for row in rows}) == 1
        assert len({row['tx'] for row in rows}) == len({row['tid'] for row in rows}) == 1
        assert all(row['prefix'] == 'M5_MEDIA' for row in rows)
        before = bytearray((3 * i + 1) & 255 for i in range(96))
        after = bytearray(i ^ 0x5a for i in range(96))
        before[:4] = after[:4] = (0x1004).to_bytes(4, 'little')
        for row, raw, changed in [(request, before, False), (reply, after if rc == '0' else before, rc == '0')]:
            header = bytearray((0xc0 if changed else 0x80) + i for i in range(24))
            actual_source = source ^ 0x12345678 if changed else source
            header[12:16] = actual_source.to_bytes(4, 'little')
            header[16:20] = (96).to_bytes(4, 'little')
            assert row['observed'] == '96' and row['header'] == header.hex()
            assert row['source'] == f'{actual_source:08x}' and row['command'] == '00001004'
            assert row['raw'] == raw.hex() and len(row['raw']) == 192
        assert request['rc'] == 'pending' and request['reply'] == 'request'
        assert reply['rc'] == rc
        assert reply['reply'] == ('transport_success' if rc == '0' else 'notvalidreply')

    for mode, rc in [('media_success', '0'), ('media_send_failure', '-1020'), ('media_positive_rc', '7'),
                     ('media_unchanged_errno', '0'), ('media_cross_thread', '0')]:
        rows = run(mode)
        transaction(rows, rc)
        assert rows[0]['errno'] == str(errno.EDOM if mode == 'media_unchanged_errno' else errno.EBUSY)
        assert rows[2]['errno'] == str(errno.EDOM if mode == 'media_unchanged_errno' else errno.ENOSPC)
    failed = run('media_alloc_failure')
    assert len(failed) == 1 and failed[0]['phase'] == 'ALLOC' and failed[0]['rc'] == '-1024'
    assert failed[0]['errno'] == str(errno.EBUSY) and 'raw' not in failed[0]
    for mode in ['media_replacement', 'media_failed_replacement', 'media_boot_replacement', 'media_foreign',
                 'media_wrong_sync_qid', 'media_null_output', 'media_null_body', 'media_toggle_off']:
        rows = run(mode)
        assert len(rows) == 1 and rows[0]['phase'] == 'ALLOC' and 'raw' not in rows[0]
    for mode in ['media_unknown', 'media_wrong_size', 'media_size40', 'media_flags_zero',
                 'media_flags_negative', 'media_closed_stderr']:
        assert run(mode) == []
    for flag in [None, '0', '01', 'true', '']:
        assert run('media_off', flag, boot='1') == []
    assert run('media_toggle_on', media='0') == []

    # Isolate budgets and then alternate both proven request types on each thread.
    for mode, threads in [('media_mixed', 1), ('media_threads', 4),
                          ('media_boot_first', 1), ('media_first', 1)]:
        rows = run(mode, boot='1')
        assert len(rows) == threads * 18
        tids = {row['tid'] for row in rows}
        assert len(tids) == threads and len({row['pid'] for row in rows}) == 1
        sources = set()
        for tid in tids:
            for prefix in ['M5_BOOT', 'M5_MEDIA']:
                local = [row for row in rows if row['tid'] == tid and row['prefix'] == prefix]
                assert len(local) == 9
                for i in range(3):
                    chunk = local[i * 3:(i + 1) * 3]
                    assert all(row['tx'] == str(i + 1) for row in chunk)
                    if prefix == 'M5_MEDIA':
                        source = int(chunk[1]['source'], 16)
                        sources.add(source)
                        transaction(chunk, '-1020' if i == 1 and mode in ['media_mixed', 'media_threads'] else '0', source)
                    else:
                        assert [row['phase'] for row in chunk] == ['ALLOC', 'SYNC_BEFORE', 'SYNC_RETURN']
                        assert chunk[1]['observed'] == chunk[2]['observed'] == '40'
                        assert len(chunk[1]['raw']) == len(chunk[2]['raw']) == 80
        assert sources == set(range(0x6ab41234, 0x6ab41234 + threads))
    failures = run('media_alloc_failure_budget', boot='1')
    media_rows = [row for row in failures if row['prefix'] == 'M5_MEDIA']
    boot_rows = [row for row in failures if row['prefix'] == 'M5_BOOT']
    assert len(media_rows) == 3 and all(row['phase'] == 'ALLOC' and row['rc'] == '-1024' for row in media_rows)
    assert [row['tx'] for row in media_rows] == ['1', '2', '3']
    assert len(boot_rows) == 3 and all(row['tx'] == '1' for row in boot_rows)

    # dladdr may return a path longer than the caller field's 512-character cap.
    long_directory = tmp_path.joinpath(*(['p' * 80] * 7))
    long_directory.mkdir(parents=True)
    long_check = long_directory / 'check'
    long_check.write_bytes(check.read_bytes())
    long_check.chmod(0o700)
    (long_directory / native.name).symlink_to(native)
    rows = run('media_success', executable=long_check)
    transaction(rows)
    assert all(len(row['caller'].rsplit('+', 1)[0]) == 512 for row in rows)


MODEL_MAIN = r'''
#include "source/bootstrap/boot-observe.c"
#include <assert.h>
#include <sys/mman.h>
static _Atomic int sender_returned, writer_done;
static uint32_t *target;
static const uint32_t expected[8] = {2, 0, 1, 0x11223344, 1, 1, 0, 2};
static int partial;
static void *delayed_writer(void *unused) {
    (void)unused;
    unsigned spins;
    for (spins = 0; spins < 2000 && !atomic_load(&sender_returned); ++spins) {
        const struct timespec pause = {0, 1000000}; nanosleep(&pause, NULL);
    }
    assert(spins < 2000);
    const struct timespec delay = {0, 50000000}; nanosleep(&delay, NULL);
    for (unsigned i = 0; i < (partial ? 7u : 8u); ++i)
        __atomic_store_n(target + i, expected[i], __ATOMIC_RELEASE);
    atomic_store(&writer_done, 1);
    return NULL;
}
static int fixture_sender(struct model_job *job) {
    /* This is the private observer tail; the writer cannot proceed until it returns. */
    int native_result = 0, native_errno = EOVERFLOW;
    errno = native_errno;
    model_launch(job);
    errno = native_errno;
    return native_result;
}
int main(int argc, char **argv) {
    assert(argc == 3);
    const char *mode = argv[1];
    assert(!setenv("A7M5_UI_TRACE_BOOT_MODEL", "1", 1));
    if (!strcmp(mode, "disabled") || !strcmp(mode, "badprofile") || !strcmp(mode, "badidentity")) {
        if (!strcmp(mode, "disabled")) assert(!setenv("A7M5_UI_TRACE_BOOT_MODEL", "0", 1));
        void *caller = (void *)1, *handle = NULL;
        if (!strcmp(mode, "badidentity")) {
            handle = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL); assert(handle);
            caller = dlsym(handle, "host_boot_caller");
            Dl_info info = {0}; assert(caller && dladdr(caller, &info));
            assert((uintptr_t)caller - (uintptr_t)info.dli_fbase == MODEL_CALLER);
        }
        model_observe(caller, (const unsigned char *)1, 91);
        if (handle) assert(!dlclose(handle));
        assert(!dlopen(argv[2], RTLD_NOW | RTLD_NOLOAD));
        assert(!atomic_load(&model_busy));
        return 0;
    }
    unsigned char reply[40];
    uint32_t words[10] = {0x920111, 2, 1, 2, 0x11223344, 2, 1, 1, 0, 2}, projected[9];
    memcpy(reply, words, sizeof(reply));
    assert(!boot_model_project(reply, sizeof(reply), projected));
    assert(!memcmp(projected, expected, 32) && projected[8] == 0);
    words[7] = 0; memcpy(reply, words, sizeof(reply));
    assert(!boot_model_project(reply, sizeof(reply), projected));
    assert(!memcmp(projected, expected, 32) && projected[8] == 1);
    words[2] = 0; memcpy(reply, words, sizeof(reply));
    assert(boot_model_project(reply, sizeof(reply), projected));
    assert(boot_model_project((const unsigned char *)1, 39, projected));
    target = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(target != MAP_FAILED);
    uint32_t before[8] = {27, 4, 0, 0, 0, 0, 0, 0};
    memcpy(target, before, 32);
    if (!strcmp(mode, "preexisting")) memcpy(target, expected, 32);
    struct model_job *job = calloc(1, sizeof(*job)); assert(job);
    void *first_handle = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL); assert(first_handle);
    job->handle = dlopen(argv[2], RTLD_NOW | RTLD_NOLOAD); assert(job->handle);
    assert(!dlclose(first_handle));
    job->begin = (uintptr_t)target; job->end = (uintptr_t)target + 4096;
    job->model = target; job->owner_tid = syscall(SYS_gettid); job->transaction = 7;
    job->start = model_now(); memcpy(job->expected, expected, 32); job->expected_ready = 1;
    assert(!atomic_exchange(&model_busy, 1));
    if (!strcmp(mode, "mapping")) assert(!mprotect(target, 4096, PROT_NONE));
    if (!strcmp(mode, "pointer")) job->model = (const uint32_t *)1;
    pthread_t writer;
    int writing = !strcmp(mode, "match") || !strcmp(mode, "partial");
    partial = !strcmp(mode, "partial");
    if (writing) assert(!pthread_create(&writer, NULL, delayed_writer, NULL));
    uint64_t begin = model_now();
    assert(!fixture_sender(job) && errno == EOVERFLOW);
    assert(model_now() - begin < UINT64_C(300000000));
    if (writing) {
        assert(!atomic_load(&writer_done));
        assert(__atomic_load_n(target, __ATOMIC_ACQUIRE) == 27);
        /* An active observer rejects a second request without touching these bad pointers. */
        model_observe((void *)1, (const unsigned char *)1, 92);
        atomic_store(&sender_returned, 1);
        assert(!pthread_join(writer, NULL));
    }
    unsigned spins;
    for (spins = 0; spins < 2500 && atomic_load_explicit(&model_busy, memory_order_acquire); ++spins) {
        const struct timespec pause = {0, 1000000}; nanosleep(&pause, NULL);
    }
    assert(spins < 2500);
    /* Every path closes its retained DSO reference; detached workers release their job. */
    assert(!dlopen(argv[2], RTLD_NOW | RTLD_NOLOAD));
    assert(!munmap(target, 4096));
    return 0;
}
'''


def test_boot_model_bounded_actual_readback(tmp_path):
    profile = write_boot_model_profile(tmp_path)
    assert profile['appFw_sha256'].startswith('23ab675f')
    main = tmp_path / 'model.c'
    main.write_text(MODEL_MAIN)
    lifetime = tmp_path / 'lifetime.c'
    lifetime.write_text(r'''
int model_fixture_anchor(void) { return 1; }
__asm__(".section .bootcaller,\"aw\",@nobits\n.global host_boot_caller\n"
        "host_boot_caller:\n.space 1\n.previous\n");
''')
    held = tmp_path / 'lifetime.so'
    common = ['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-pthread']
    subprocess.run(common + ['-shared', '-fPIC', str(lifetime),
                            '-Wl,--section-start=.bootcaller=0x3b1cfc8', '-o', str(held)], check=True)
    check = tmp_path / 'model-check'
    subprocess.run(common + ['-I' + str(ROOT), '-I' + str(tmp_path), str(main), '-ldl', '-o', str(check)], check=True)
    expected = struct.pack('<8I', 2, 0, 1, 0x11223344, 1, 1, 0, 2).hex()
    before = struct.pack('<8I', 27, 4, 0, 0, 0, 0, 0, 0).hex()
    for mode, status in [('match', 'matched'), ('timeout', 'timeout'), ('partial', 'timeout'),
                         ('preexisting', 'preexisting'), ('mapping', 'mapping_rejected'),
                         ('pointer', 'mapping_rejected'), ('badprofile', 'profile_rejected'),
                         ('badidentity', 'profile_rejected'), ('disabled', None)]:
        env = dict(os.environ)
        env.pop('LD_PRELOAD', None)
        result = subprocess.run([str(check), mode, str(held)], env=env, capture_output=True,
                                check=True, timeout=5)
        (tmp_path / (mode + '.log')).write_bytes(result.stdout + result.stderr)
        assert result.stdout == b''
        lines = result.stderr.decode().splitlines()
        if status is None:
            assert not lines
            continue
        assert len(lines) == 1 and lines[0].startswith('M5_BOOT_MODEL ')
        row = dict(field.split('=', 1) for field in lines[0].split()[1:])
        assert row['status'] == status and row['verified'] == str(int(mode == 'match'))
        assert int(row['pid']) > 0 and int(row['tid']) > 0 and int(row['owner_tid']) > 0
        assert 0 <= int(row['reads']) <= 2000
        assert int(row['end_ns']) >= int(row['start_ns']) > 0
        if mode in ['match', 'timeout', 'partial']:
            assert row['before'] == before and row['expected'] == expected
            assert row['tid'] != row['owner_tid'] and row['tx'] == '7'
            assert len(row['observed']) == len(row['second']) == 64
            if mode == 'match':
                assert row['observed'] == row['second'] == expected
            else:
                assert row['observed'] == row['second'] != expected
                assert int(row['end_ns']) - int(row['start_ns']) >= 1000000000
        elif mode == 'preexisting':
            assert row['before'] == row['observed'] == row['second'] == row['expected'] == expected
            assert row['tid'] == row['owner_tid'] and row['reads'] == '2'
        else:
            assert row['reads'] == '0' and row['observed'] == row['second'] == 'none'
            assert row['before'] == 'none'
            if mode in ['badprofile', 'badidentity']:
                assert row['expected'] == 'none'
