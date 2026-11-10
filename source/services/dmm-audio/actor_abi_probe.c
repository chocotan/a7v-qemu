// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/stddef.h>
#include "native_abi.h"
#define FIELD(name,value) const unsigned long name=(value)
FIELD(da_module_size,sizeof(struct module));
FIELD(da_module_init,offsetof(struct module,init));
FIELD(da_module_exit,offsetof(struct module,exit));
FIELD(da_task_tgid,offsetof(struct task_struct,tgid));
FIELD(da_task_mm,offsetof(struct task_struct,mm));
FIELD(da_task_group_leader,offsetof(struct task_struct,group_leader));
FIELD(da_task_start_time,offsetof(struct task_struct,start_time));
FIELD(da_task_start_boottime,offsetof(struct task_struct,start_boottime));
FIELD(da_task_self_exec_id,offsetof(struct task_struct,self_exec_id));
FIELD(da_task_canary,offsetof(struct task_struct,stack_canary));
FIELD(da_public_size,sizeof(struct da_public_ops));
FIELD(da_public_sync,offsetof(struct da_public_ops,sync_send));
FIELD(da_queue_size,sizeof(struct da_queue));
FIELD(da_actor_size,sizeof(struct da_actor));
FIELD(da_lease_size,sizeof(struct da_lease));
FIELD(da_identity_size,sizeof(struct da_identity));
FIELD(da_record_size,sizeof(struct da_record));
