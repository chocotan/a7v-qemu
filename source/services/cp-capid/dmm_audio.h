/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_DMM_AUDIO_H
#define A7M5_CP_DMM_AUDIO_H
#include "dmm_audio_api.h"
#define CP_DMM_DISABLED "disabled"
struct cp_state;
struct cp_actor;
struct cp_record;
struct cp_ops;
struct cp_dmm_state { unsigned enabled; struct da_identity identity; struct da_record last; };
int cp_dmm_profile_valid(const char *);
int cp_dmm_bind(struct cp_state *,const char *,const struct cp_ops *,void *);
int cp_dmm_dispatch(struct cp_state *,const struct cp_actor *,struct cp_record *,void *,int,const struct cp_ops *,void *);
#endif
