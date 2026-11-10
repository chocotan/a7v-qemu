/* Passive original dynamic-ID observation; no synthetic IDs or altered allocation. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

typedef int (*allocator)(uint32_t, uint32_t, uint32_t *);
int osal_dynamic_id(uint32_t flags, uint32_t subsystem, uint32_t *output)
{
    static _Atomic(allocator) native;
    static _Atomic unsigned count;
    int saved_errno = errno;
    allocator original = atomic_load_explicit(&native, memory_order_acquire);
    if (!original) {
        void *symbol = dlsym(RTLD_NEXT, "osal_dynamic_id");
        memcpy(&original, &symbol, sizeof(original));
        if (!original) _exit(126);
        atomic_store_explicit(&native, original, memory_order_release);
    }
    errno = saved_errno;
    int rc = original(flags, subsystem, output);
    saved_errno = errno;
    const char *enabled = getenv("A7M5_UI_TRACE_IDS");
    if (enabled && !strcmp(enabled, "1") && atomic_fetch_add(&count, 1) < 96) {
        Dl_info info = {0};
        void *caller = __builtin_return_address(0);
        dladdr(caller, &info);
        dprintf(2, "M5_NATIVE_DYNAMIC_ID tid=%ld flags=%#x sid=%#x output=%p rc=%d id=%#x caller=%s+%lx\n",
                syscall(SYS_gettid), flags, subsystem, (void *)output, rc,
                !rc && output && !(flags & 0x40) ? *output : 0,
                info.dli_fname ? info.dli_fname : "?",
                info.dli_fbase ? (uintptr_t)caller - (uintptr_t)info.dli_fbase : (uintptr_t)caller);
    }
    errno = saved_errno;
    return rc;
}
