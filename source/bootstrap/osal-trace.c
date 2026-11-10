/* SPDX-License-Identifier: GPL-2.0-only */
/* The AP asserts in infra_wrapper_bb::detail::send_no_wait_i because an async send
 * returned -EPIPE (no receiver). Nothing in our modules logs unserved queues, so
 * observe the failing sends here: log the qid whenever a send reports an error. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

typedef int (*snd_fn)(unsigned, void *);
static snd_fn real_snd, real_usnd;

static int tracing(void)
{
    const char *on = getenv("A7M5_UI_TRACE_OSAL");
    return on && *on == '1';
}

int osal_snd_msg(unsigned qid, void *body)
{
    int rc;
    if (!real_snd) real_snd = (snd_fn)dlsym(RTLD_NEXT, "osal_snd_msg");
    if (!real_snd) return -1;
    rc = real_snd(qid, body);
    if (rc && tracing())
        dprintf(2, "M5_OSAL_SND qid=%#x rc=%d\n", qid, rc);
    return rc;
}

int u_osal_snd_msg(unsigned qid, void *body)
{
    int rc;
    if (!real_usnd) real_usnd = (snd_fn)dlsym(RTLD_NEXT, "u_osal_snd_msg");
    if (!real_usnd) return -1;
    rc = real_usnd(qid, body);
    if (rc && tracing())
        dprintf(2, "M5_OSAL_SND_U qid=%#x rc=%d\n", qid, rc);
    return rc;
}
