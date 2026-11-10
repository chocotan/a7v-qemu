/* SPDX-License-Identifier: GPL-2.0-only */
/* Local virtual io-expander / GPIO / indicator provider.
 *
 * The original indctr.ko fails init with -14 (EFAULT) because ioexp_get() reaches
 * the real io expander, which this guest does not have; its user-space thread
 * (im.elf InfraIndctr) then dereferences a NULL callback object at
 * libObj.so+0xca1ec. This module supplies the ioexp/gpio ABI with explicit
 * virtual values and registers indctr.ko's sync queue 0x004e013b, so the driver
 * and the thread find a well-formed peer instead of a missing chip.
 *
 * Nothing here reports Sony hardware state: reads return the last written value
 * and 0 for the power-on state, every call is counted, and the queue handler
 * only echoes the command word.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/mutex.h>
#include <linux/errno.h>
#include <linux/types.h>

typedef void (*ix_callback)(void *body, void *context);

extern int osal_reg_sync_msg_queue_cb(u32, void **, ix_callback, void *);
/* Guarded original osal_uipc.ko .data public table is exactly these two callbacks;
 * the tag-9 (CP) route in osal_snd_msg never reaches the local queue table, so this
 * is the only place a virtual responder can answer indctr's request. */
struct ix_public_ops { int (*send)(u32, void *); int (*sync_send)(u32, void *); };
extern int osal_reg_public(const struct ix_public_ops *);
extern int osal_unreg_msg_queue_cb(u32, void *);
extern int osal_msg_size(void *);
extern u32 osal_get_msg_src(void *);

/* indR_open_if() registers 0x004e013b itself and indR_sw_init() reads Backup
 * 0x01120002 (seeded by a7m5_backup_memory), so this shim only supplies the
 * virtual ioexp/gpio ABI and the tag-9 public route. */
#define IX_PINS 64

static DEFINE_MUTEX(ix_lock);
static u8 pin_state[IX_PINS];
static unsigned long ioexp_gets, ioexp_sets, gpio_gets, gpio_sets, ix_requests;

/* ioexp_get(device, channel) -> value in the original UDIF shape: 0 on success. */
int ioexp_get(u32 device, u32 channel)
{
    int value = 0;
    mutex_lock(&ix_lock);
    if (channel < IX_PINS) value = pin_state[channel];
    ioexp_gets++;
    mutex_unlock(&ix_lock);
    return value;
}
EXPORT_SYMBOL(ioexp_get);

int ioexp_set(u32 device, u32 channel, u32 value)
{
    mutex_lock(&ix_lock);
    if (channel < IX_PINS) pin_state[channel] = (u8)value;
    ioexp_sets++;
    mutex_unlock(&ix_lock);
    return 0;
}
EXPORT_SYMBOL(ioexp_set);

u32 gpio_get_data_bit(u32 pin)
{
    u32 value = 0;
    mutex_lock(&ix_lock);
    if (pin < IX_PINS) value = pin_state[pin];
    gpio_gets++;
    mutex_unlock(&ix_lock);
    return value;
}
EXPORT_SYMBOL(gpio_get_data_bit);

int gpio_set_data_bit(u32 pin, u32 value)
{
    mutex_lock(&ix_lock);
    if (pin < IX_PINS) pin_state[pin] = (u8)value;
    gpio_sets++;
    mutex_unlock(&ix_lock);
    return 0;
}
EXPORT_SYMBOL(gpio_set_data_bit);

static int ix_public_send(u32 qid, void *body)
{
    mutex_lock(&ix_lock);
    ix_requests++;
    mutex_unlock(&ix_lock);
    pr_info("M5_INDCTR_PUBLIC op=send qid=%#x physical=0\n", qid);
    return 0;
}

static int ix_public_sync(u32 qid, void *body)
{
    u32 *words = body;
    int size = body ? osal_msg_size(body) : 0;

    mutex_lock(&ix_lock);
    ix_requests++;
    mutex_unlock(&ix_lock);
    if (words && size >= 4) words[0] = words[0];
    pr_info("M5_INDCTR_PUBLIC op=sync qid=%#x size=%d physical=0\n", qid, size);
    return 0;
}

static const struct ix_public_ops ix_public = { ix_public_send, ix_public_sync };

/* osal_reg_public is a two-slot process-global singleton that the CP service owns in
 * the virtual-module route; registering it twice makes cp-capid.ko fail to load.
 * The public route is therefore opt-in and only used where no CP provider runs. */
static int public_route;
module_param(public_route, int, 0400);
MODULE_PARM_DESC(public_route, "1 = claim the osal public route (only when no CP provider is loaded)");

static int __init ix_init(void)
{
    /* indR_open_if() registers 0x004e013b itself, so this shim must NOT claim it;
     * claiming it first made indctr.ko fail with -12 (registration conflict). */
    int rc = 0;

    if (public_route != 1) {
        pr_info("M5_INDCTR_MEMORY virtual ioexp/gpio pins=%d public_route=0 (left to the CP provider)\n",
                IX_PINS);
        return 0;
    }
    rc = osal_reg_public(&ix_public);
    if (rc) {
        pr_err("M5_INDCTR_MEMORY public route rc=%d\n", rc);
        return rc;
    }
    pr_info("M5_INDCTR_MEMORY virtual ioexp/gpio pins=%d public_route=1 indctr_queue=left_to_driver\n",
            IX_PINS);
    return 0;
}

static void __exit ix_exit(void) { }

module_init(ix_init);
module_exit(ix_exit);
MODULE_LICENSE("GPL");
MODULE_VERSION("1");
MODULE_DESCRIPTION("Virtual ioexp/GPIO/indctr provider for the isolated A7M5 bring-up");
