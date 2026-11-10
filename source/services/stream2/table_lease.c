// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/mm.h>
#include <linux/vmalloc.h>
#include <linux/mutex.h>
#include <linux/interrupt.h>
#include "table_lease_core.h"

static DEFINE_MUTEX(cap_lock);
static struct s2_cap_state cap_state;
static int cap_get(void *context)
{
    return try_module_get(THIS_MODULE) ? 0 : -ENODEV;
}
static void cap_put(void *context) { module_put(THIS_MODULE); }
static int cap_map(void *context, u64 physical, void **view)
{
    struct page *pages[5];
    struct s2_span window = cap_state.config.backing[2];
    unsigned i;
    BUILD_BUG_ON(S2_CAP_VIEW_BYTES != 5 * PAGE_SIZE);
    if (physical % PAGE_SIZE || physical < window.base || window.length < S2_CAP_VIEW_BYTES ||
        physical - window.base > window.length - S2_CAP_VIEW_BYTES) return -ERANGE;
    for (i = 0; i < ARRAY_SIZE(pages); i++) {
        unsigned long pfn = (physical >> PAGE_SHIFT) + i;
        if (!pfn_in_present_section(pfn) || !early_section(__pfn_to_section(pfn)) ||
            !valid_section(__pfn_to_section(pfn)) || !PageReserved(pfn_to_page(pfn))) return -EPERM;
        pages[i] = pfn_to_page(pfn);
    }
    /* VM_MAP borrows the reserved pages; no VM_MAP_PUT_PAGES ownership or shadow table. */
    *view = vmap(pages, ARRAY_SIZE(pages), VM_MAP, pgprot_writecombine(PAGE_KERNEL));
    return *view ? 0 : -ENOMEM;
}
static void cap_unmap(void *context, void *view) { vunmap(view); }
static const struct s2_cap_ops cap_ops = {
    .get = cap_get, .put = cap_put, .map = cap_map, .unmap = cap_unmap
};
static int cap_context(void)
{
    return in_atomic() || irqs_disabled() ? -EWOULDBLOCK : 0;
}
int s2_cap_service_start(const struct s2_config *config)
{
    int rc;
    mutex_lock(&cap_lock);
    rc = s2_cap_start(&cap_state, config);
    mutex_unlock(&cap_lock);
    return rc;
}
int s2_cap_service_stop(void)
{
    int rc;
    mutex_lock(&cap_lock);
    rc = s2_cap_stop(&cap_state);
    mutex_unlock(&cap_lock);
    return rc;
}
int a7m5_stream2_cap_claim(u64 table_offset, struct s2_cap_lease *out)
{
    int rc = cap_context();
    if (rc) return rc;
    mutex_lock(&cap_lock);
    rc = s2_cap_claim(&cap_state, &cap_ops, table_offset, out);
    mutex_unlock(&cap_lock);
    return rc;
}
EXPORT_SYMBOL(a7m5_stream2_cap_claim);
int a7m5_stream2_cap_read(const struct s2_cap_lease *lease, u64 offset, void *out, size_t bytes)
{
    int rc = cap_context();
    if (rc) return rc;
    mutex_lock(&cap_lock);
    smp_rmb();
    rc = s2_cap_read(&cap_state, lease, offset, out, bytes);
    mutex_unlock(&cap_lock);
    return rc;
}
EXPORT_SYMBOL(a7m5_stream2_cap_read);
int a7m5_stream2_cap_write(const struct s2_cap_lease *lease, u64 offset, const void *in, size_t bytes)
{
    int rc = cap_context();
    if (rc) return rc;
    mutex_lock(&cap_lock);
    rc = s2_cap_write(&cap_state, lease, offset, in, bytes);
    if (!rc) smp_wmb();
    mutex_unlock(&cap_lock);
    return rc;
}
EXPORT_SYMBOL(a7m5_stream2_cap_write);
int a7m5_stream2_cap_publish(const struct s2_cap_lease *lease)
{
    int rc = cap_context();
    if (rc) return rc;
    mutex_lock(&cap_lock);
    smp_wmb();
    /* claim already owns the one self-pin; publishing never takes a second reference. */
    rc = s2_cap_publish(&cap_state, lease);
    mutex_unlock(&cap_lock);
    return rc;
}
EXPORT_SYMBOL(a7m5_stream2_cap_publish);
int a7m5_stream2_cap_release(const struct s2_cap_lease *lease)
{
    int rc = cap_context();
    if (rc) return rc;
    mutex_lock(&cap_lock);
    rc = s2_cap_release(&cap_state, &cap_ops, lease);
    mutex_unlock(&cap_lock);
    return rc;
}
EXPORT_SYMBOL(a7m5_stream2_cap_release);
