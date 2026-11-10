/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_MP_H
#define A7M5_CP_MP_H
#include "mp-model-sync/core.h"
#include "mp-model-sync/control.h"
#define CP_MP_DISABLED "disabled"
#define CP_MP_BYTES 55u
struct cp_state;
struct cp_actor;
struct cp_ops;
struct cp_mp_state;
int cp_mp_parameters_valid(const char *, int boot_byte);
/* Caller supplies zeroed heap/BSS storage; never allocate this object on a kernel stack. */
int cp_mp_create(struct cp_state *, struct cp_mp_state *, const char *, int,
                 const struct cp_ops *, void *);
int cp_mp_routed(const struct cp_state *, cp_u32 qid);
int cp_mp_dispatch(struct cp_state *, const struct cp_actor *, int, cp_u32, cp_u32,
                   void *, int, const struct cp_ops *, void *);
int cp_mp_refuse(struct cp_state *, const struct cp_actor *, int, cp_u32, cp_u32,
                 void *, int, int);
#endif
