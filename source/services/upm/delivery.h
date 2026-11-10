/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_UPM_DELIVERY_H
#define M5_UPM_DELIVERY_H
#include "battery_contract.h"
struct bc_transport {
    int (*ready)(void *);
    int (*allocate)(void *, bc_u32 qid, void **body, unsigned bytes);
    void (*source)(void *, void *body, bc_u32 source);
    int (*send)(void *, bc_u32 qid, void *body);
    int (*release)(void *, bc_u32 qid, void *body);
};
/* Caller reserves one owned request window; never frees a successful async send. */
int bc_deliver(const struct bc_notify *, void **retained, const struct bc_transport *, void *);
#endif
