// SPDX-License-Identifier: GPL-2.0-only
/* Compile-time ABI evidence only; this object is never linked into the module. */
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/sched.h>
#include <linux/stddef.h>

#define ABI_VALUE(name, value) const unsigned long name = (value)
ABI_VALUE(a7m5_sizeof_module, sizeof(struct module));
ABI_VALUE(a7m5_alignof_module, __alignof__(struct module));
ABI_VALUE(a7m5_module_name_offset, offsetof(struct module, name));
ABI_VALUE(a7m5_module_init_offset, offsetof(struct module, init));
ABI_VALUE(a7m5_module_exit_offset, offsetof(struct module, exit));
ABI_VALUE(a7m5_module_core_layout_offset, offsetof(struct module, core_layout));
ABI_VALUE(a7m5_module_init_layout_offset, offsetof(struct module, init_layout));
ABI_VALUE(a7m5_sizeof_kernel_param, sizeof(struct kernel_param));
ABI_VALUE(a7m5_kernel_param_name_offset, offsetof(struct kernel_param, name));
ABI_VALUE(a7m5_kernel_param_perm_offset, offsetof(struct kernel_param, perm));
ABI_VALUE(a7m5_kernel_param_arg_offset, offsetof(struct kernel_param, arg));
ABI_VALUE(a7m5_task_stack_canary_offset, offsetof(struct task_struct, stack_canary));
