/* SPDX-License-Identifier: GPL-2.0-only */
/* Passive observation of the two OSAL send paths the original AP uses during the
 * UI bring-up. Forward only: no reply, no retargeting, no change to arguments,
 * return value, errno or message ownership. Enabled with A7M5_UI_TRACE_MSG=1 and
 * bounded per thread, so it can run for a whole acceptance without flooding.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TRACE_MAX 32

typedef int (*sender)(uint32_t, void *);
typedef unsigned (*size_of)(void *);
typedef uint32_t (*source_of)(void *);

static int (*native_snd)(uint32_t, void *);
static int (*native_sync)(uint32_t, void *);
static unsigned (*native_size)(void *);
static uint32_t (*native_source)(void *);
static __thread unsigned snd_count, sync_count;
static int console_fd = -1;

static int watched(uint32_t id)
{
    return id == 0x92840747u || id == 0x809243d8u;
}

static int enabled(void)
{
    const char *flag = getenv("A7M5_UI_TRACE_MSG");
    return flag && flag[0] == '1' && flag[1] == '\0';
}

static void observe(const char *operation, uint32_t id, void *message, int result, void *caller)
{
    unsigned bytes = 0;
    uint32_t source = 0;
    Dl_info info = {0};
    char line[512];
    int length;

    if (!native_size) {
        void *symbol = dlsym(RTLD_NEXT, "osal_msg_size");
        memcpy(&native_size, &symbol, sizeof(native_size));
    }
    if (!native_source) {
        void *symbol = dlsym(RTLD_NEXT, "osal_get_msg_src");
        memcpy(&native_source, &symbol, sizeof(native_source));
    }
    if (native_size && message) bytes = native_size(message);
    if (native_source && message) source = native_source(message);
    (void)dladdr(caller, &info);
    length = snprintf(line, sizeof(line), "M5_MSG op=%s qid=%#x bytes=%u src=%#x rc=%d caller=%s+%#lx\n",
                      operation, id, bytes, source, result,
                      info.dli_fname ? info.dli_fname : "?",
                      info.dli_fbase ? (unsigned long)((uintptr_t)caller - (uintptr_t)info.dli_fbase)
                                     : (unsigned long)(uintptr_t)caller);
    if (length > 0) {
        /* The original app redirects stderr to a guest file; mirror to the console too. */
        if (console_fd < 0) console_fd = open("/dev/console", O_WRONLY | O_NOCTTY | O_CLOEXEC);
        if (console_fd >= 0) (void)!write(console_fd, line, (size_t)length);
        (void)!write(2, line, (size_t)length);
    }
}

int osal_snd_msg(uint32_t id, void *message)
{
    int saved_errno = errno, result;

    if (!native_snd) {
        void *symbol = dlsym(RTLD_NEXT, "osal_snd_msg");
        memcpy(&native_snd, &symbol, sizeof(native_snd));
        if (!native_snd) _exit(126);
    }
    result = native_snd(id, message);
    if (watched(id) && enabled() && snd_count++ < TRACE_MAX)
        observe("snd", id, message, result, __builtin_return_address(0));
    errno = saved_errno;
    return result;
}

int osal_snd_sync_msg(uint32_t id, void *message)
{
    int saved_errno = errno, result;

    if (!native_sync) {
        void *symbol = dlsym(RTLD_NEXT, "osal_snd_sync_msg");
        memcpy(&native_sync, &symbol, sizeof(native_sync));
        if (!native_sync) _exit(126);
    }
    result = native_sync(id, message);
    if (watched(id) && enabled() && sync_count++ < TRACE_MAX)
        observe("sync", id, message, result, __builtin_return_address(0));
    errno = saved_errno;
    return result;
}
