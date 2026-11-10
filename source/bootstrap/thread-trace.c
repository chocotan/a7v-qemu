/* SPDX-License-Identifier: GPL-2.0-only */
/* The AP aborts inside a thread started through libosal_utm's osal_create_thread.
 * Static scanning found no reference to that thread entry, so log which entry
 * function each thread gets. Observation only: every argument is forwarded. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

typedef int (*create_fn)(void *, void *, void *, void *, void *, void *, void *, void *);

static create_fn real_create;

int osal_create_thread(void *fn, void *arg, void *a2, void *a3, void *a4, void *a5, void *a6, void *a7)
{
    const char *on = getenv("A7M5_UI_TRACE_THREADS");
    if (!real_create) real_create = (create_fn)dlsym(RTLD_NEXT, "osal_create_thread");
    if (on && *on == '1')
        dprintf(2, "M5_THREAD_CREATE pid=%ld entry=%p arg=%p a2=%p a3=%p a4=%p text=%s\n",
                (long)getpid(), fn, arg, a2, a3, a4, a5 ? (const char *)a5 : "-");
    if (!real_create) return -1;
    return real_create(fn, arg, a2, a3, a4, a5, a6, a7);
}
