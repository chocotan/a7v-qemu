// SPDX-License-Identifier: GPL-2.0-only
/* ABI-only object, not linked into the guest module. */
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/stddef.h>
#define FIELD(name, value) const unsigned long name=(value)
FIELD(kl_module_size,sizeof(struct module));
FIELD(kl_module_name,offsetof(struct module,name));
FIELD(kl_module_init,offsetof(struct module,init));
FIELD(kl_module_exit,offsetof(struct module,exit));
FIELD(kl_module_core_layout,offsetof(struct module,core_layout));
FIELD(kl_module_init_layout,offsetof(struct module,init_layout));
FIELD(kl_task_tgid,offsetof(struct task_struct,tgid));
FIELD(kl_task_mm,offsetof(struct task_struct,mm));
FIELD(kl_task_group_leader,offsetof(struct task_struct,group_leader));
FIELD(kl_task_start_time,offsetof(struct task_struct,start_time));
FIELD(kl_task_start_boottime,offsetof(struct task_struct,start_boottime));
FIELD(kl_task_canary,offsetof(struct task_struct,stack_canary));
