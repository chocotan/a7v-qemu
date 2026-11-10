/* SPDX-License-Identifier: GPL-2.0-only */
/* Compile-only probe; never linked into the module. */
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/stddef.h>
#define FIELD(name,value) const unsigned long name=(value)
FIELD(bc_module_size,sizeof(struct module));
FIELD(bc_module_name,offsetof(struct module,name));
FIELD(bc_module_init,offsetof(struct module,init));
FIELD(bc_module_exit,offsetof(struct module,exit));
FIELD(bc_module_core_layout,offsetof(struct module,core_layout));
FIELD(bc_module_init_layout,offsetof(struct module,init_layout));
FIELD(bc_task_tgid,offsetof(struct task_struct,tgid));
FIELD(bc_task_mm,offsetof(struct task_struct,mm));
FIELD(bc_task_group_leader,offsetof(struct task_struct,group_leader));
FIELD(bc_task_start_time,offsetof(struct task_struct,start_time));
FIELD(bc_task_start_boottime,offsetof(struct task_struct,start_boottime));
FIELD(bc_task_canary,offsetof(struct task_struct,stack_canary));
