/* Passive M5 OSAL sender observation. No replies, retargeting or ownership changes. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <unistd.h>

typedef int (*sender)(uint32_t, void *);
static _Atomic(sender) sync_native, async_native;
static __thread unsigned sync_count, async_count, boot_count, version_count;

static sender resolve(_Atomic(sender) *slot, const char *name)
{
    sender function = atomic_load_explicit(slot, memory_order_acquire);
    if (!function) {
        void *symbol = dlsym(RTLD_NEXT, name);
        memcpy(&function, &symbol, sizeof(function));
        if (!function) _exit(126);
        atomic_store_explicit(slot, function, memory_order_release);
    }
    return function;
}

static int selected(uint32_t id, int synchronous)
{
    const char *flag = getenv("A7M5_UI_TRACE_IPC");
    if (!flag || strcmp(flag, "1")) return 0;
    if (synchronous) {
        if (id == 0x80924127u && boot_count++ >= 3) return 0;
        if (id == 0x008f013au && version_count++ >= 3) return 0;
        return sync_count++ < 512;
    }
    return (id >> 28) == 9 && async_count++ < 64;
}

static void record(const char *tag, uint32_t id, void *message, int result,
                   int before, void *caller)
{
    int saved_errno = errno;
    unsigned char raw[32];
    ssize_t count = 0;
    /* Sync buffers need not have an allocated-message header. Read without dereferencing them. */
    if (before && message) {
        int fd = open("/proc/self/mem", O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            count = pread(fd, raw, sizeof(raw), (off_t)(uintptr_t)message);
            close(fd);
        }
        if (count < 0) count = 0;
    }
    Dl_info info = {0};
    (void)dladdr(caller, &info);
    char text[768];
    int length = snprintf(text, sizeof(text),
        "M5_IPC %s pid=%ld tid=%ld id=%08x ptr=%p rc=%d caller=%s+%lx observed=%ld raw=",
        tag, (long)getpid(), syscall(SYS_gettid), id, message, result,
        info.dli_fname ? info.dli_fname : "?",
        info.dli_fbase ? (uintptr_t)caller - (uintptr_t)info.dli_fbase : (uintptr_t)caller,
        (long)count);
    if (length > 0 && (size_t)length + 65 < sizeof(text)) {
        for (ssize_t i = 0; i < count; ++i) {
            text[length++] = "0123456789abcdef"[raw[i] >> 4];
            text[length++] = "0123456789abcdef"[raw[i] & 15];
        }
        text[length++] = '\n';
        (void)write(2, text, (size_t)length);
    }
    errno = saved_errno;
}

int osal_snd_sync_msg(uint32_t id, void *message)
{
    int saved_errno = errno;
    sender original = resolve(&sync_native, "osal_snd_sync_msg");
    int logging = selected(id, 1);
    void *caller = __builtin_return_address(0);
    if (logging) record("SYNC_ENTER", id, message, 0, 1, caller);
    errno = saved_errno;
    int result = original(id, message);
    if (logging) record("SYNC_RETURN", id, message, result, 0, caller);
    return result;
}

int osal_snd_msg(uint32_t id, void *message)
{
    int saved_errno = errno;
    sender original = resolve(&async_native, "osal_snd_msg");
    int logging = selected(id, 0);
    void *caller = __builtin_return_address(0);
    if (logging) record("SEND_ENTER", id, message, 0, 1, caller);
    errno = saved_errno;
    int result = original(id, message);
    /* A successful send transfers ownership, so never read the buffer afterwards. */
    if (logging) record("SEND_RETURN", id, message, result, 0, caller);
    return result;
}
