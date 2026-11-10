// SPDX-License-Identifier: GPL-2.0-only
#include <linux/init.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/of.h>

#include "ui_mode_policy.h"

static int ui_only_no_ssbi;
module_param(ui_only_no_ssbi, int, 0400);
MODULE_PARM_DESC(ui_only_no_ssbi, "Required value 1: isolated UI policy without SSBI");

int Backup_read(unsigned int id, void *output);
int Backup_read(unsigned int id, void *output)
{
	return a7m5_ui_mode_read(id, output);
}
EXPORT_SYMBOL(Backup_read);

int Backup_get_datasize(unsigned int id);
int Backup_get_datasize(unsigned int id)
{
	return a7m5_ui_mode_datasize(id);
}
EXPORT_SYMBOL(Backup_get_datasize);

static int __init a7m5_ui_resources_init(void)
{
	const char *model = NULL;

	if (ui_only_no_ssbi != 1)
		return -EPERM;
	if (of_property_read_string(of_root, "model", &model))
		return -ENODEV;
	return a7m5_ui_profile_check(ui_only_no_ssbi, model);
}

static void __exit a7m5_ui_resources_exit(void)
{
}

module_init(a7m5_ui_resources_init);
module_exit(a7m5_ui_resources_exit);
MODULE_LICENSE("GPL");
MODULE_VERSION("2");
MODULE_DESCRIPTION("Isolated M5 virtual UI mode resource; no Backup bank or readiness");
