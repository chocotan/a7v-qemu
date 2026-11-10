/* SPDX-License-Identifier: GPL-2.0-only */
/* Attribute the AP's "WARNING: file not found: /usr/lib/libInfraRemote.so" to the real
 * dlopen call: the file is visible in the guest root and no second root exists, so the
 * path and dlerror text have to be observed instead of inferred. Observation only. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void *(*open_fn)(const char *, int);
static open_fn real_open;

void *dlopen(const char *path, int flags)
{
    const char *on = getenv("A7M5_UI_TRACE_DLOPEN");
    void *handle;
    if (!real_open) real_open = (open_fn)dlsym(RTLD_NEXT, "dlopen");
    if (!real_open) return NULL;
    handle = real_open(path, flags);
    if (on && *on == '1' && (!handle || (path && strstr(path, "Infra"))))
        dprintf(2, "M5_DLOPEN path=%s flags=%d result=%p error=%s\n",
                path ? path : "(null)", flags, handle, handle ? "-" : dlerror());
    return handle;
}
