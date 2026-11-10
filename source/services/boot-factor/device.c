// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/of.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/wait.h>
#include <crypto/sha2.h>
#include "core.h"
#include "native_abi.h"

static int ui_memory_only, record_count;
static unsigned int record_words[BF_WORDS];
static char *model_tag;
module_param(ui_memory_only,int,0400);
module_param_array(record_words,uint,&record_count,0400);
module_param(model_tag,charp,0400);
MODULE_PARM_DESC(ui_memory_only,"Required 1: isolated UI memory only");
MODULE_PARM_DESC(record_words,"Required exactly nine explicit u32 words; no default record or physical interpretation");
MODULE_PARM_DESC(model_tag,"Required explicit version boot-factor-ui-memory-v1");
static struct bf_state boot_record;
static unsigned char words_sha256[SHA256_DIGEST_SIZE];
static DEFINE_MUTEX(state_lock);
static DEFINE_MUTEX(stop_lock);
static DECLARE_WAIT_QUEUE_HEAD(callback_wait);
static atomic_t callbacks=ATOMIC_INIT(0);
static void *registration;
static bool held_module;
static struct osal_queue_status initial_queue;
static int last_native_size, last_unregister_rc;

static struct bf_actor live_actor(void)
{
    struct task_struct *leader=READ_ONCE(current->group_leader);
    struct bf_actor actor={0};
    if (!current->mm || !leader) return actor;
    /* Only current's live group leader is read; saved cookies are never dereferenced. */
    actor.tgid=(u32)READ_ONCE(current->tgid);
    actor.start_time_ns=READ_ONCE(leader->start_time);
    actor.start_boottime_ns=READ_ONCE(leader->start_boottime);
    actor.leader_cookie=(unsigned long)leader;
    actor.mm_cookie=(unsigned long)READ_ONCE(current->mm);
    return actor;
}
static void consume(void *body,void *context)
{
    struct bf_actor actor;
    int size,rc;
    u32 source;
    atomic_inc(&callbacks);
    actor=live_actor();
    size=body ? osal_msg_size(body) : 0;
    source=body ? osal_get_msg_src(body) : 0;
    mutex_lock(&state_lock);
    last_native_size=size;
    rc=bf_query(&boot_record,context==&boot_record ? boot_record.instance : 0,
                &actor,BF_QID,source,body,size>0 ? (size_t)size : 0);
    /* The proven void callback has no transport error return and no business rc slot. */
    if (rc) boot_record.transport_unable_to_reject++;
    pr_info("M5_BOOT_FACTOR_REQUEST qid=%#x source=%#x tgid=%u size=%d raw=%*phN rc=%d "
            "business_accepted=%d transport_unable_to_reject=%d caller_owns_body=1\n",
            BF_QID,source,actor.tgid,size,(int)boot_record.last_raw_bytes,boot_record.last_raw,
            rc,!rc,!!rc);
    mutex_unlock(&state_lock);
    /* Borrowed sync body: no free, retained pointer, allocation, send or notification. */
    if (atomic_dec_and_test(&callbacks)) wake_up_all(&callback_wait);
}
static ssize_t state_read(struct file *file,char __user *output,size_t count,loff_t *offset)
{
    char text[2000];
    int bytes;
    mutex_lock(&state_lock);
    bytes=scnprintf(text,sizeof(text),
        "model=%s ui_memory_only=1 count=9 record_words_le_hex=%*phN record_words_sha256=%*phN "
        "body_hex=%*phN key_level=%#x instance=%llu owner_bound=%d owner_tgid=%u "
        "owner_start_time_ns=%llu owner_start_boottime_ns=%llu owner_leader_cookie=%lx owner_mm_cookie=%lx "
        "requests=%llu gets=%llu rejected=%llu last_rc=%d last_source=%#x last_qid=%#x "
        "last_command=%#x last_tgid=%u last_native_size=%d last_raw_bytes=%zu last_raw=%*phN "
        "attached=%d active=%d stopping=%d quarantined=%d live_callbacks=%d last_unregister_rc=%d "
        "initial_queued=%u initial_async=%u initial_broadcast=%u initial_sync=%u "
        "unsupported_business_rejections=%llu transport_unable_to_reject=%llu "
        "transport_error_return_available=0 native_qid_pin_verified=0 notifications=0 owned_message_buffers=0 "
        "Sony_physical_enums_verified=0 physical_record=0 key_level_physical_bits_verified=0 "
        "original_ap_consumed_unverified=1 GUI=0 power_hw=0 Backup=0 Bank=0 CP=0\n",
        BF_MODEL_TAG,36,boot_record.record+4,SHA256_DIGEST_SIZE,words_sha256,BF_BYTES,boot_record.record,
        record_words[3],(unsigned long long)boot_record.instance,boot_record.bound,boot_record.owner.tgid,
        (unsigned long long)boot_record.owner.start_time_ns,(unsigned long long)boot_record.owner.start_boottime_ns,
        boot_record.owner.leader_cookie,boot_record.owner.mm_cookie,
        (unsigned long long)boot_record.requests,(unsigned long long)boot_record.gets,
        (unsigned long long)boot_record.rejected,boot_record.last_rc,boot_record.last_source,
        boot_record.last_qid,boot_record.last_command,boot_record.last_actor.tgid,last_native_size,
        boot_record.last_raw_bytes,(int)boot_record.last_raw_bytes,boot_record.last_raw,
        registration!=NULL,boot_record.active,boot_record.stopping,boot_record.quarantined,
        atomic_read(&callbacks),last_unregister_rc,initial_queue.queued,initial_queue.async_callbacks,
        initial_queue.broadcast,initial_queue.sync_callback,
        (unsigned long long)boot_record.rejected,(unsigned long long)boot_record.transport_unable_to_reject);
    mutex_unlock(&state_lock);
    return simple_read_from_buffer(output,count,offset,text,bytes);
}
static const struct file_operations operations={
    .owner=THIS_MODULE,.open=nonseekable_open,.read=state_read,.llseek=no_llseek
};
static struct miscdevice state_device={
    .minor=MISC_DYNAMIC_MINOR,.name="a7m5-boot-factor",.fops=&operations,.mode=0400
};
static int stop_set(const char *value,const struct kernel_param *parameter)
{
    int requested,rc=kstrtoint(value,0,&requested);
    if (rc) return rc;
    if (requested!=1) return -EINVAL;
    mutex_lock(&stop_lock);
    mutex_lock(&state_lock);
    rc=registration ? bf_stop_begin(&boot_record,(unsigned)atomic_read(&callbacks)) : -ENODEV;
    mutex_unlock(&state_lock);
    if (rc) goto done;
    rc=osal_unreg_msg_queue_cb(BF_QID,registration);
    wait_event(callback_wait,atomic_read(&callbacks)==0);
    mutex_lock(&state_lock);
    last_unregister_rc=rc;
    rc=bf_stop_finish(&boot_record,rc,(unsigned)atomic_read(&callbacks));
    if (!rc) registration=NULL;
    mutex_unlock(&state_lock);
    if (!rc && held_module) { held_module=false; module_put(THIS_MODULE); }
    if (rc) pr_err("M5_BOOT_FACTOR_QUARANTINED unregister rc=%d; module ref retained\n",rc);
done:
    mutex_unlock(&stop_lock);
    return rc;
}
static const struct kernel_param_ops stop_ops={.set=stop_set};
module_param_cb(stop,&stop_ops,NULL,0200);
MODULE_PARM_DESC(stop,"Write 1: refuses live callbacks, unregisters own handle, drains callbacks before releasing module pin");
static int __init memory_init(void)
{
    const void *model;
    void *handle=NULL;
    int bytes=0,rc;
    BUILD_BUG_ON(sizeof(struct osal_queue_status)!=16);
    BUILD_BUG_ON(sizeof(record_words)!=36);
    BUILD_BUG_ON(BITS_PER_LONG!=64);
    if (ui_memory_only!=1) return -EPERM;
    if (!of_root) return -ENODEV;
    model=of_get_property(of_root,"model",&bytes);
    if (!bf_model_matches(model,bytes)) return -ENODEV;
    rc=bf_init(&boot_record,record_words,(size_t)record_count,ui_memory_only,
               model_tag,(unsigned long)&boot_record);
    if (rc) { pr_err("M5_BOOT_FACTOR_INIT_FAIL stage=bf_init rc=%d\n",rc); return rc; }
    sha256(boot_record.record+4,36,words_sha256);
    rc=osal_stat_msgq(BF_QID,&initial_queue);
    pr_info("M5_BOOT_FACTOR_QUEUE_STATUS qid=%#x rc=%d valid=%d raw=%*phN queued=%u async=%u broadcast=%u sync=%u\n",
            BF_QID,rc,!rc,16,&initial_queue,initial_queue.queued,initial_queue.async_callbacks,
            initial_queue.broadcast,initial_queue.sync_callback);
    if (rc) { pr_err("M5_BOOT_FACTOR_INIT_FAIL stage=stat_msgq rc=%d\n",rc); return rc; }
    if (!bf_queue_available(initial_queue.queued,initial_queue.async_callbacks,
                            initial_queue.broadcast,initial_queue.sync_callback)) {
        pr_err("M5_BOOT_FACTOR_INIT_FAIL stage=queue_guard rc=%d\n",-EBUSY); return -EBUSY;
    }
    rc=misc_register(&state_device);
    if (rc) { pr_err("M5_BOOT_FACTOR_INIT_FAIL stage=misc_register rc=%d\n",rc); return rc; }
    __module_get(THIS_MODULE); held_module=true;
    rc=osal_reg_sync_msg_queue_cb(BF_QID,&handle,consume,&boot_record);
    if (rc) {
        pr_err("M5_BOOT_FACTOR_INIT_FAIL stage=reg_sync rc=%d\n",rc);
        boot_record.active=0; held_module=false; module_put(THIS_MODULE);
        misc_deregister(&state_device);
        return rc;
    }
    mutex_lock(&state_lock);
    registration=handle;
    if (!handle) { boot_record.quarantined=1; boot_record.last_rc=-EIO; }
    mutex_unlock(&state_lock);
    pr_info("M5_BOOT_FACTOR_MEMORY model=%s qid=%#x words_sha256=%*phN attached=%d "
            "ui_memory_only=1 GUI=0 power_hw=0 physical_record=0\n",
            BF_MODEL_TAG,BF_QID,SHA256_DIGEST_SIZE,words_sha256,handle!=NULL);
    return 0;
}
static void __exit memory_exit(void)
{
    /* The registration pins this module until a successful stop=1. */
    misc_deregister(&state_device);
}
module_init(memory_init); module_exit(memory_exit);
MODULE_LICENSE("GPL");
MODULE_VERSION("2");
MODULE_DESCRIPTION("Explicit isolated UI immutable boot-factor record; no physical boot/UPM/Backup model");
