// SPDX-License-Identifier: GPL-2.0-only
/* Build-only layout probe, never loaded or linked into the provider. */
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/stddef.h>
#include "native_abi.h"
#define FIELD(name,value) const unsigned long name=(value)
FIELD(dc_module_size,sizeof(struct module));
FIELD(dc_task_tgid,offsetof(struct task_struct,tgid));
FIELD(dc_task_mm,offsetof(struct task_struct,mm));
FIELD(dc_task_group_leader,offsetof(struct task_struct,group_leader));
FIELD(dc_task_start_time,offsetof(struct task_struct,start_time));
FIELD(dc_task_start_boottime,offsetof(struct task_struct,start_boottime));
FIELD(dc_task_self_exec_id,offsetof(struct task_struct,self_exec_id));
FIELD(dc_task_canary,offsetof(struct task_struct,stack_canary));
FIELD(dc_public_size,sizeof(struct dc_public_ops));
FIELD(dc_public_sync,offsetof(struct dc_public_ops,sync_send));
FIELD(dc_queue_size,sizeof(struct dc_queue));
