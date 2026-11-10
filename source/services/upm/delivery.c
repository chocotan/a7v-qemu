/* SPDX-License-Identifier: GPL-2.0-only */
#include "delivery.h"
int bc_deliver(const struct bc_notify *n, void **retained,
               const struct bc_transport *ops, void *context)
{
    int rc,free_rc;
    if (!n || !retained || !ops || !ops->ready || !ops->allocate || !ops->source ||
        !ops->send || !ops->release || !n->present || n->qid!=BC_QID || n->source!=BC_SOURCE ||
        (n->words[0]!=0x920112 && n->words[0]!=0x920113) || n->words[1] ||
        n->words[2]!=BC_BKID || (n->words[3]!=2 && n->words[3]!=3)) return BC_BAD;
    if (*retained) {
        rc=ops->release(context,BC_QID,*retained);
        if (rc) return rc;
        *retained=NULL;
    }
    rc=ops->ready(context);
    if (rc) return rc;
    rc=ops->allocate(context,BC_QID,retained,BC_BYTES);
    if (!rc && !*retained) rc=BC_BAD;
    if (!rc) {
        memcpy(*retained,n->words,BC_BYTES);
        ops->source(context,*retained,BC_SOURCE);
        rc=ops->send(context,BC_QID,*retained);
        if (!rc) { *retained=NULL; return 0; }
    }
    if (*retained) {
        free_rc=ops->release(context,BC_QID,*retained);
        if (!free_rc) *retained=NULL;
        else return free_rc;
    }
    return rc;
}
