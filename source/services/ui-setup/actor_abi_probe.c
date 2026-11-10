/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/module.h>
#include <linux/sched.h>
#include "abi.h"
#define P(n,v) const unsigned long n=(v)
P(setup_module_size,sizeof(struct module));
P(setup_task_tgid,offsetof(struct task_struct,tgid));
P(setup_task_pid,offsetof(struct task_struct,pid));
P(setup_task_canary,offsetof(struct task_struct,stack_canary));
P(setup_task_leader,offsetof(struct task_struct,group_leader));
P(setup_task_mm,offsetof(struct task_struct,mm));
P(setup_task_start,offsetof(struct task_struct,start_time));
P(setup_task_boot,offsetof(struct task_struct,start_boottime));
P(setup_task_exec,offsetof(struct task_struct,self_exec_id));
P(setup_request_bytes,sizeof(struct m5_setup_request));
P(setup_queue_bytes,sizeof(struct m5_setup_queue));
