/* Boot/media IPC observation; the original caller keeps ownership throughout sync.
 * Explicit UI media configuration reads use the shared read-only monitor client. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "../services/boot-factor/core.h"
#include "../services/ui-setup/monitor.h"

struct model_pin { uintptr_t va; size_t bytes; const unsigned char *data; };
/* Generated from the fixed original ELF SHA and the existing domain projector. */
#include "boot-model-profile.h"

#define BOOT_QID UINT32_C(0x80924127)
#define BOOT_BYTES 40u
#define MEDIA_QID UINT32_C(0x80cf016d)
#define MEDIA_BYTES 96u
#define HEADER_BYTES 24u
#define BOOT_BUDGET 3u
#define MEDIA_BUDGET 3u
#define DMM_QID UINT32_C(0x9061003c)
#define DMM_BUDGET 4u
#define VERSION_QID UINT32_C(0x832f0a18)
#define VERSION_BYTES 12u
#define VERSION_BUDGET 3u

typedef int (*allocator)(uint32_t, void **, uint32_t, int32_t);
typedef int (*sender)(uint32_t, void *);
static _Atomic(void *) alloc_native, sync_native;
static __thread struct {
    void *body;
    uint32_t qid;
    unsigned transactions, media_transactions, dmm_transactions, version_transactions;
} tracked;

enum event { ALLOC, SYNC_BEFORE, SYNC_RETURN };

static void *resolve(_Atomic(void *) *slot, const char *name)
{
    void *symbol = atomic_load_explicit(slot, memory_order_acquire);
    if (!symbol) {
        symbol = dlsym(RTLD_NEXT, name);
        if (!symbol) _exit(126);
        atomic_store_explicit(slot, symbol, memory_order_release);
    }
    return symbol;
}

static int enabled(uint32_t qid)
{
    if (qid != BOOT_QID && qid != MEDIA_QID && qid != DMM_QID && qid != VERSION_QID) return 0;
    const char *flag = getenv(qid == BOOT_QID ? "A7M5_UI_TRACE_BOOT" :
                              qid == MEDIA_QID ? "A7M5_UI_TRACE_MEDIA" :
                              qid == VERSION_QID ? "A7M5_UI_TRACE_VERSION" : "A7M5_UI_TRACE_DMM");
    return flag && !strcmp(flag, "1");
}

static void hex(char *text, const unsigned char *raw, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; ++i) {
        text[2 * i] = "0123456789abcdef"[raw[i] >> 4];
        text[2 * i + 1] = "0123456789abcdef"[raw[i] & 15];
    }
    text[2 * bytes] = '\0';
}

__attribute__((visibility("default")))
int Backup_read_multi(uint32_t *ids,void **destinations)
{
    int saved_errno=errno;
    if (m5_setup_selected() && m5_setup_media_selected() && ids && m5_setup_media_index(ids[0])>=0) {
        uint32_t base=ids[0];
        if (!a7m5_setup_monitor_media_multi) { errno=ENOSYS; return -1; }
        errno=saved_errno;
        int rc=a7m5_setup_monitor_media_multi(ids,destinations);
        saved_errno=errno;
        static __thread unsigned records;
        if (rc==(int)A7M5_UI_SETUP_MEDIA_BYTES && records<A7M5_UI_SETUP_MEDIA_SLOTS) {
            unsigned char raw[A7M5_UI_SETUP_MEDIA_BYTES];
            char text[A7M5_UI_SETUP_MEDIA_BYTES*2+1];
            for (unsigned i=0;i<A7M5_UI_SETUP_MEDIA_BYTES;i++) raw[i]=*(const unsigned char *)destinations[i];
            hex(text,raw,A7M5_UI_SETUP_MEDIA_BYTES);
            ++records;
            dprintf(2,"M5_UI_SETUP_MEDIA_MULTI idbase=%08x ids=64 bytes=64 copied=64 raw64=%s\n",base,text);
        }
        errno=saved_errno;
        return rc;
    }
    typedef int (*reader)(uint32_t *,void **);
    static _Atomic(void *) native;
    void *symbol=resolve(&native,"Backup_read_multi");
    reader original;
    _Static_assert(sizeof(original)==sizeof(symbol),"native pointer width");
    memcpy(&original,&symbol,sizeof(original));
    errno=saved_errno;
    return original(ids,destinations);
}

static void record(enum event event, uint32_t qid, unsigned transaction, void *body,
                   int rc, void *caller, const unsigned char *snapshot)
{
    int saved_errno = errno;
    unsigned bytes = qid == MEDIA_QID ? MEDIA_BYTES : qid == VERSION_QID ? VERSION_BYTES : BOOT_BYTES;
    static const char *const names[] = { "ALLOC", "SYNC_BEFORE", "SYNC_RETURN" };
    Dl_info info = {0};
    (void)dladdr(caller, &info);
    char text[1536], result[24];
    if (event == SYNC_BEFORE) strcpy(result, "pending");
    else (void)snprintf(result, sizeof(result), "%d", rc);
    int length = snprintf(text, sizeof(text),
        "M5_%s %s pid=%ld tid=%ld tx=%u id=%08x ptr=%p bytes=%u flags=00000001 rc=%s errno=%d caller=%.512s+%lx pc=%p",
        qid == BOOT_QID ? "BOOT" : qid == MEDIA_QID ? "MEDIA" : qid == VERSION_QID ? "VERSION" : "DMM", names[event], (long)getpid(), syscall(SYS_gettid),
        transaction, qid, body, bytes, result, saved_errno, info.dli_fname ? info.dli_fname : "?",
        (unsigned long)(info.dli_fbase ? (uintptr_t)caller - (uintptr_t)info.dli_fbase : (uintptr_t)caller),
        caller);
    if (length > 0 && (size_t)length < sizeof(text) && snapshot) {
        char header[HEADER_BYTES * 2 + 1], raw[MEDIA_BYTES * 2 + 1];
        uint32_t source, command;
        hex(header, snapshot, HEADER_BYTES);
        hex(raw, snapshot + HEADER_BYTES, bytes);
        memcpy(&source, snapshot + 12, sizeof(source)); /* Original source is body-12. */
        memcpy(&command, snapshot + HEADER_BYTES, sizeof(command));
        int extra = snprintf(text + length, sizeof(text) - (size_t)length,
            " observed=%u header=%s source=%08x command=%08x raw=%s reply=%s",
            bytes, header, source, command, raw, event == SYNC_BEFORE ? "request" :
            rc ? "notvalidreply" : "transport_success");
        if (extra < 0 || (size_t)extra >= sizeof(text) - (size_t)length) length = 0;
        else length += extra;
    }
    if (length > 0 && (size_t)length + 1 < sizeof(text)) {
        text[length++] = '\n';
        (void)write(STDERR_FILENO, text, (size_t)length);
    }
    errno = saved_errno;
}

#define MODEL_VA UINT64_C(0x935a3c8)
#define MODEL_CALLER UINT64_C(0x3b1cfc8)
#define MODEL_WORDS 8u
#define MODEL_POLLS 1000u
#define MODEL_NS UINT64_C(1000000000)

struct model_job {
    void *handle;
    uintptr_t base, begin, end;
    const uint32_t *model;
    uint32_t before[MODEL_WORDS], expected[MODEL_WORDS];
    unsigned transaction;
    int before_read, expected_ready;
    long owner_tid;
    uint64_t start;
};
static _Atomic int model_busy;

#ifdef __aarch64__
extern int __fxstat(int, int, struct stat *);
#define model_fstat(fd, st) __fxstat(0, fd, st)
_Static_assert(sizeof(struct stat) == 128 && offsetof(struct stat, st_size) == 48 &&
               offsetof(struct stat, st_mode) == 16 && offsetof(struct stat, st_ino) == 8,
               "original AArch64 glibc stat ABI");
#else
#define model_fstat fstat
#endif
extern int model_sscanf(const char *, const char *, ...) __asm__("__isoc99_sscanf");

static uint64_t model_now(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) return 0;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
}

/* File pins require the same read-only RX inode/offset; BSS requires anonymous RW. */
static int model_mapping(uintptr_t address, size_t bytes, const struct stat *file,
                         uintptr_t bias)
{
    if (!address || !bytes || address > UINTPTR_MAX - bytes) return 0;
    FILE *maps = fopen("/proc/self/maps", "re");
    if (!maps) return 0;
    char line[1024], permissions[5];
    unsigned long begin, end, offset, inode;
    unsigned major_id, minor_id;
    uintptr_t cursor = address, finish = address + bytes;
    for (unsigned lines = 0; lines < 2048 && fgets(line, sizeof(line), maps); ++lines) {
        if (model_sscanf(line, "%lx-%lx %4s %lx %x:%x %lu", &begin, &end,
                         permissions, &offset, &major_id, &minor_id, &inode) != 7 ||
            cursor < begin || cursor >= end) continue;
        if (file ? (strcmp(permissions, "r-xp") || inode != file->st_ino ||
                    major_id != major(file->st_dev) || minor_id != minor(file->st_dev) ||
                    offset + cursor - begin != cursor - bias) :
                   (strcmp(permissions, "rw-p") || inode || major_id || minor_id)) break;
        cursor = end < finish ? end : finish;
        if (cursor == finish) break;
    }
    (void)fclose(maps);
    return cursor == finish;
}

static int model_open(void *caller, struct model_job *job)
{
    Dl_info info = {0};
    if (!dladdr(caller, &info) || !info.dli_fbase || !info.dli_fname) return 0;
    uintptr_t base = (uintptr_t)info.dli_fbase;
    if (base > UINTPTR_MAX - MODEL_APP_RW_END || (uintptr_t)caller - base != MODEL_CALLER)
        return 0;
    void *handle = dlopen(info.dli_fname, RTLD_LAZY | RTLD_NOLOAD);
    if (!handle) return 0;
    struct link_map *map = NULL;
    int fd = -1, ok = 0;
    if (dlinfo(handle, RTLD_DI_LINKMAP, &map) || !map || (uintptr_t)map->l_addr != base)
        goto done;
    fd = open(info.dli_fname, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    struct stat file;
    if (fd < 0 || model_fstat(fd, &file) || !S_ISREG(file.st_mode) ||
        file.st_size != MODEL_APP_FILE_BYTES) goto done;
    unsigned char raw[1024];
    for (size_t i = 0; i < sizeof(model_pins) / sizeof(model_pins[0]); ++i) {
        const struct model_pin *pin = model_pins + i;
        if (pin->bytes > sizeof(raw) || pin->va > MODEL_APP_RX_BYTES ||
            pin->bytes > MODEL_APP_RX_BYTES - pin->va ||
            pread(fd, raw, pin->bytes, (off_t)pin->va) != (ssize_t)pin->bytes ||
            memcmp(raw, pin->data, pin->bytes) ||
            !model_mapping(base + pin->va, pin->bytes, &file, base) ||
            memcmp((const void *)(base + pin->va), pin->data, pin->bytes)) goto done;
    }
    /* The exact pinned ELF phdrs put model32 in this original RW PT_LOAD's BSS. */
    if (MODEL_VA < MODEL_APP_BSS_BEGIN || MODEL_VA > MODEL_APP_RW_END - 32 ||
        !model_mapping(base + MODEL_APP_BSS_BEGIN,
                       MODEL_APP_RW_END - MODEL_APP_BSS_BEGIN, NULL, 0)) goto done;
    job->handle = handle;
    job->base = base;
    job->begin = base + MODEL_APP_BSS_BEGIN;
    job->end = base + MODEL_APP_RW_END;
    job->model = (const uint32_t *)(base + MODEL_VA);
    ok = 1;
 done:
    if (fd >= 0) (void)close(fd);
    if (!ok) (void)dlclose(handle);
    return ok;
}

static void model_pair(const uint32_t *model, uint32_t first[MODEL_WORDS],
                       uint32_t second[MODEL_WORDS])
{
    for (unsigned i = 0; i < MODEL_WORDS; ++i)
        first[i] = __atomic_load_n(model + i, __ATOMIC_ACQUIRE);
    atomic_thread_fence(memory_order_seq_cst);
    for (unsigned i = 0; i < MODEL_WORDS; ++i)
        second[i] = __atomic_load_n(model + i, __ATOMIC_ACQUIRE);
}

static void model_record(const struct model_job *job, const char *status,
                         const uint32_t *first, const uint32_t *second, unsigned reads)
{
    char before[65] = "none", expected[65] = "none";
    char observed[65] = "none", again[65] = "none", text[768];
    if (job->before_read) hex(before, (const unsigned char *)job->before, 32);
    if (job->expected_ready) hex(expected, (const unsigned char *)job->expected, 32);
    if (first) hex(observed, (const unsigned char *)first, 32);
    if (second) hex(again, (const unsigned char *)second, 32);
    int length = snprintf(text, sizeof(text),
        "M5_BOOT_MODEL status=%s verified=%u pid=%ld tid=%ld owner_tid=%ld tx=%u base=%lx model=%p start_ns=%llu end_ns=%llu reads=%u before=%s expected=%s observed=%s second=%s\n",
        status, !strcmp(status, "matched"), (long)getpid(), syscall(SYS_gettid),
        job->owner_tid, job->transaction, (unsigned long)job->base, (const void *)job->model,
        (unsigned long long)job->start, (unsigned long long)model_now(), reads,
        before, expected, observed, again);
    if (length > 0 && (size_t)length < sizeof(text))
        (void)write(STDERR_FILENO, text, (size_t)length);
}

static void model_release(struct model_job *job)
{
    if (job->handle) (void)dlclose(job->handle);
    free(job);
    atomic_store_explicit(&model_busy, 0, memory_order_release);
}

static void *model_worker(void *argument)
{
    struct model_job *job = argument;
    uint32_t first[MODEL_WORDS], second[MODEL_WORDS];
    unsigned reads = 0;
    const char *status = "timeout";
    for (unsigned attempt = 0; attempt < MODEL_POLLS; ++attempt) {
        uint64_t now = model_now();
        if (!now || now < job->start || now - job->start >= MODEL_NS) break;
        model_pair(job->model, first, second);
        reads += 2;
        now = model_now();
        if (!now || now < job->start || now - job->start >= MODEL_NS) break;
        if (!memcmp(first, job->expected, 32) && !memcmp(second, job->expected, 32)) {
            status = "matched";
            break;
        }
        const struct timespec pause = {0, 1000000};
        (void)nanosleep(&pause, NULL);
    }
    model_record(job, status, reads ? first : NULL, reads ? second : NULL, reads);
    model_release(job);
    return NULL;
}

/* job is private, pinned, and already projected; this function never waits for the worker. */
static void model_launch(struct model_job *job)
{
    uintptr_t address = (uintptr_t)job->model;
    uint32_t second[MODEL_WORDS];
    if (address < job->begin || address > UINTPTR_MAX - 32 || address + 32 > job->end ||
        (address & 3) || !model_mapping(address, 32, NULL, 0)) {
        model_record(job, "mapping_rejected", NULL, NULL, 0);
        model_release(job);
        return;
    }
    model_pair(job->model, job->before, second);
    job->before_read = 1;
    const char *status = memcmp(job->before, second, 32) ? "unstable_before" :
                         !memcmp(job->before, job->expected, 32) ? "preexisting" : NULL;
    if (status) {
        model_record(job, status, job->before, second, 2);
        model_release(job);
        return;
    }
    pthread_attr_t attr;
    int rc = pthread_attr_init(&attr);
    if (!rc) {
        rc = pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        pthread_t thread;
        if (!rc) rc = pthread_create(&thread, &attr, model_worker, job);
        (void)pthread_attr_destroy(&attr);
    }
    if (rc) {
        model_record(job, "thread_rejected", NULL, NULL, 2);
        model_release(job);
    }
}

static void model_observe(void *caller, const unsigned char *reply, unsigned transaction)
{
    const char *flag = getenv("A7M5_UI_TRACE_BOOT_MODEL");
    if (!flag || strcmp(flag, "1")) return;
    int idle = 0;
    if (!atomic_compare_exchange_strong_explicit(&model_busy, &idle, 1,
                                                 memory_order_acquire, memory_order_relaxed)) return;
    struct model_job *job = calloc(1, sizeof(*job));
    if (!job) { atomic_store_explicit(&model_busy, 0, memory_order_release); return; }
    job->transaction = transaction;
    job->owner_tid = syscall(SYS_gettid);
    job->start = model_now();
    uint32_t projection[BF_WORDS];
    if (!model_open(caller, job)) {
        model_record(job, "profile_rejected", NULL, NULL, 0);
        model_release(job);
    } else if (!job->start || boot_model_project(reply, BOOT_BYTES, projection)) {
        model_record(job, "reply_rejected", NULL, NULL, 0);
        model_release(job);
    } else {
        memcpy(job->expected, projection, 32); /* item4532 is projection[8], outside global32. */
        job->expected_ready = 1;
        model_launch(job);
    }
}

__attribute__((visibility("default")))
int osal_valloc_msg_wait(uint32_t qid, void **output, uint32_t bytes, int32_t flags)
{
    int saved_errno = errno;
    void *symbol = resolve(&alloc_native, "osal_valloc_msg_wait");
    allocator original;
    _Static_assert(sizeof(original) == sizeof(symbol), "native pointer width");
    memcpy(&original, &symbol, sizeof(original));
    unsigned *transactions = qid == BOOT_QID ? &tracked.transactions :
                             qid == DMM_QID ? &tracked.dmm_transactions :
                             qid == VERSION_QID ? &tracked.version_transactions : &tracked.media_transactions;
    unsigned bytes_expected = qid == MEDIA_QID ? MEDIA_BYTES : qid == VERSION_QID ? VERSION_BYTES : BOOT_BYTES;
    unsigned budget = qid == BOOT_QID ? BOOT_BUDGET : qid == DMM_QID ? DMM_BUDGET :
                      qid == VERSION_QID ? VERSION_BUDGET : MEDIA_BUDGET;
    int observing = enabled(qid) && bytes == bytes_expected &&
                    flags == 1 && *transactions < budget;
    tracked.body = NULL;
    errno = saved_errno;
    int rc = original(qid, output, bytes, flags);
    saved_errno = errno;
    if (observing) {
        ++*transactions; /* Failed attempts also consume this source's logging budget. */
        void *allocated = !rc && output ? *output : NULL;
        if (qid != DMM_QID) {
            tracked.body = allocated;
            tracked.qid = qid;
        }
        /* Async DMM logging stops at allocation; no transferred body is tracked or read. */
        record(ALLOC, qid, *transactions, allocated, rc, __builtin_return_address(0), NULL);
    }
    errno = saved_errno;
    return rc;
}

__attribute__((visibility("default")))
int osal_snd_sync_msg(uint32_t qid, void *body)
{
    int saved_errno = errno;
    void *symbol = resolve(&sync_native, "osal_snd_sync_msg");
    sender original;
    _Static_assert(sizeof(original) == sizeof(symbol), "native pointer width");
    memcpy(&original, &symbol, sizeof(original));
    int observing = qid != DMM_QID && enabled(qid) && qid == tracked.qid && body && body == tracked.body;
    unsigned transaction = qid == BOOT_QID ? tracked.transactions : tracked.media_transactions;
    unsigned bytes = HEADER_BYTES + (qid == BOOT_QID ? BOOT_BYTES : qid == VERSION_QID ? VERSION_BYTES : MEDIA_BYTES);
    tracked.body = NULL;
    void *caller = __builtin_return_address(0);
    unsigned char snapshot[HEADER_BYTES + MEDIA_BYTES];
    if (observing) {
        /* Only the matching caller-owned live allocation has this proven header. */
        memcpy(snapshot, (const unsigned char *)body - HEADER_BYTES, bytes);
        record(SYNC_BEFORE, qid, transaction, body, 0, caller, snapshot);
    }
    errno = saved_errno;
    int rc = original(qid, body);
    saved_errno = errno;
    if (observing) {
        /* Sync never transfers ownership, including on transport failure. */
        memcpy(snapshot, (const unsigned char *)body - HEADER_BYTES, bytes);
        record(SYNC_RETURN, qid, transaction, body, rc, caller, snapshot);
        if (!rc && qid == BOOT_QID) model_observe(caller, snapshot + HEADER_BYTES, transaction);
    }
    errno = saved_errno;
    return rc;
}
