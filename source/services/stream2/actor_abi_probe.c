// SPDX-License-Identifier: GPL-2.0-only
/* ABI-only object, not linked into the guest module. */
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/stddef.h>
#include "table_lease.h"
#define FIELD(name, value) const unsigned long name = (value)
FIELD(s2_module_size, sizeof(struct module));
FIELD(s2_module_name, offsetof(struct module, name));
FIELD(s2_module_init, offsetof(struct module, init));
FIELD(s2_module_exit, offsetof(struct module, exit));
FIELD(s2_module_core_layout, offsetof(struct module, core_layout));
FIELD(s2_module_init_layout, offsetof(struct module, init_layout));
FIELD(s2_task_tgid, offsetof(struct task_struct, tgid));
FIELD(s2_task_mm, offsetof(struct task_struct, mm));
FIELD(s2_task_group_leader, offsetof(struct task_struct, group_leader));
FIELD(s2_task_start_time, offsetof(struct task_struct, start_time));
FIELD(s2_task_start_boottime, offsetof(struct task_struct, start_boottime));
FIELD(s2_task_self_exec_id, offsetof(struct task_struct, self_exec_id));
FIELD(s2_task_canary, offsetof(struct task_struct, stack_canary));
FIELD(s2_cap_version, S2_CAP_LEASE_VERSION);
FIELD(s2_cap_size, sizeof(struct s2_cap_lease));
FIELD(s2_cap_generation, offsetof(struct s2_cap_lease, generation));
FIELD(s2_cap_logical, offsetof(struct s2_cap_lease, logical));
FIELD(s2_cap_physical, offsetof(struct s2_cap_lease, physical));
FIELD(s2_cap_bytes, offsetof(struct s2_cap_lease, bytes));
FIELD(s2_cap_table_bytes, S2_CAP_TABLE_BYTES);
