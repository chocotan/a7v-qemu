// SPDX-License-Identifier: GPL-2.0-only
/* Cross-module import/descriptor ABI check only; this module refuses runtime loading. */
#include <linux/module.h>
#include "table_lease.h"
static const struct {
    int (*claim)(u64, struct s2_cap_lease *);
    int (*read)(const struct s2_cap_lease *, u64, void *, size_t);
    int (*write)(const struct s2_cap_lease *, u64, const void *, size_t);
    int (*publish)(const struct s2_cap_lease *);
    int (*release)(const struct s2_cap_lease *);
} api __used = {
    a7m5_stream2_cap_claim, a7m5_stream2_cap_read, a7m5_stream2_cap_write,
    a7m5_stream2_cap_publish, a7m5_stream2_cap_release
};
static int __init check_init(void) { return -EOPNOTSUPP; }
module_init(check_init);
MODULE_LICENSE("GPL");
MODULE_VERSION("1");
MODULE_DESCRIPTION("Compile-only stream2 metadata lease consumer ABI check; refuses loading");
