/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/module.h>
#include <linux/sched.h>
#include "abi.h"
#include "native_abi.h"
#define PROBE(name,value) const unsigned long name=(value)
PROBE(vp_module_size,sizeof(struct module));
PROBE(vp_task_tgid,offsetof(struct task_struct,tgid));
PROBE(vp_task_canary,offsetof(struct task_struct,stack_canary));
PROBE(vp_task_leader,offsetof(struct task_struct,group_leader));
PROBE(vp_task_mm,offsetof(struct task_struct,mm));
PROBE(vp_task_start,offsetof(struct task_struct,start_time));
PROBE(vp_task_boottime,offsetof(struct task_struct,start_boottime));
PROBE(vp_task_exec,offsetof(struct task_struct,self_exec_id));
PROBE(vp_task_flags,offsetof(struct task_struct,flags));
PROBE(vp_task_exit,offsetof(struct task_struct,exit_state));
PROBE(vp_task_usage,offsetof(struct task_struct,usage));
PROBE(vp_public_size,sizeof(struct vp_public_ops));
PROBE(vp_public_sync,offsetof(struct vp_public_ops,sync_send));
PROBE(vp_edge_size,sizeof(struct vp_edge));
PROBE(vp_status_size,sizeof(struct vp_status));
PROBE(vp_snapshot_size,sizeof(struct vp_snapshot));
PROBE(vp_unknown,VP_STATUS_UNKNOWN);
