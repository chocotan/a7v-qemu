// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/of.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/wait.h>
#include "battery_contract.h"
#include "delivery.h"
#include "factor_contract.h"
#include "native_abi.h"
#include "policy.h"

static int ui_memory_only, level=-1, lower=-1, upper=-1;
module_param(ui_memory_only,int,0400);
module_param(level,int,0400);
module_param(lower,int,0400);
module_param(upper,int,0400);
MODULE_PARM_DESC(ui_memory_only,"Required 1: isolated stable external-mains functional model");
MODULE_PARM_DESC(level,"Required explicit virtual battery percent 0..100, immutable; not a Sony value");
MODULE_PARM_DESC(lower,"Required explicit virtual lower threshold 0..100");
MODULE_PARM_DESC(upper,"Required explicit virtual upper threshold lower..100");
static struct bc_state battery;
static struct fc_state factor;
static struct heat_state heat;
static struct fe_state extra;
static DEFINE_MUTEX(state_lock);
static DEFINE_MUTEX(factor_lock);
static DEFINE_MUTEX(stop_lock);
static DECLARE_WAIT_QUEUE_HEAD(callback_wait);
static atomic_t callbacks=ATOMIC_INIT(0);
static void *registration, *retained, *factor_registration, *heat_registration, *lens_registration, *mss_registration;
static bool accepting, started, quarantined, held_module;
static struct osal_queue_status last_queue;
static int last_queue_error;
static u64 native_failures;

static struct bc_actor live_actor(void)
{
    struct task_struct *leader=READ_ONCE(current->group_leader);
    struct bc_actor actor={0};
    if (!current->mm || !leader) return actor;
    actor.tgid=(u32)READ_ONCE(current->tgid);
    actor.start_time_ns=READ_ONCE(leader->start_time);
    actor.start_boottime_ns=READ_ONCE(leader->start_boottime);
    actor.leader_cookie=(unsigned long)leader;
    actor.mm_cookie=(unsigned long)READ_ONCE(current->mm);
    return actor;
}
static int native_ready(void *unused)
{
    struct osal_queue_status status={0};
    int rc=osal_stat_msgq(BC_QID,&status);
    if (!rc && !bc_queue_ready(status.queued,status.async_callbacks,status.broadcast,status.sync_callback))
        rc=BC_NO_CONSUMER;
    mutex_lock(&state_lock);
    last_queue=status; last_queue_error=rc;
    mutex_unlock(&state_lock);
    return rc;
}
static int native_allocate(void *unused,bc_u32 qid,void **body,unsigned bytes)
{
    return osal_valloc_msg_wait(qid,body,bytes,0);
}
static void native_source(void *unused,void *body,bc_u32 source)
{
    osal_set_msg_src(body,source);
}
static int native_send(void *unused,bc_u32 qid,void *body)
{
    return osal_snd_msg(qid,body);
}
static int native_release(void *unused,bc_u32 qid,void *body)
{
    return osal_free_msg(qid,body);
}
static const struct bc_transport transport={
    .ready=native_ready,.allocate=native_allocate,.source=native_source,
    .send=native_send,.release=native_release
};

static void consume(void *body,void *context)
{
    struct bc_actor actor=live_actor();
    struct bc_notify notice={0};
    void *owned=NULL;
    unsigned char raw[BC_BYTES]={0};
    int size,raw_bytes,rc,finish_rc;
    u32 source;
    atomic_inc(&callbacks);
    size=body ? osal_msg_size(body) : 0;
    source=body ? osal_get_msg_src(body) : 0;
    raw_bytes=size>0 ? min_t(int,size,BC_BYTES) : 0;
    if (raw_bytes) memcpy(raw,body,raw_bytes);
    mutex_lock(&state_lock);
    if (!accepting || context!=&battery) {
        rc=-ESHUTDOWN;
        if (body && size>=8) { u32 error=(u32)rc; memcpy((char *)body+4,&error,4); }
    } else {
        rc=bc_dispatch(&battery,&actor,BC_QID,source,body,size>0 ? (size_t)size : 0,&notice);
        if (notice.present) owned=retained;
    }
    mutex_unlock(&state_lock);
    if (notice.present) {
        /* No state lock across native send: an original callback may synchronously GET. */
        rc=bc_deliver(&notice,&owned,&transport,NULL);
        mutex_lock(&state_lock);
        retained=owned;
        finish_rc=bc_notify_finish(&battery,&actor,notice.token,rc,owned!=NULL);
        if (finish_rc!=rc) { quarantined=true; accepting=false; rc=finish_rc; }
        if (rc) native_failures++;
        mutex_unlock(&state_lock);
        { u32 error=(u32)rc; memcpy((char *)body+4,&error,4); }
    }
    pr_info("M5_UPM_REQUEST qid=%#x source=%#x tgid=%u size=%d raw=%*phN rc=%d notify=%d retained=%d\n",
        BC_QID,source,actor.tgid,size,raw_bytes,raw,rc,notice.present,owned!=NULL);
    /* Sync input is borrowed; send16 in the original AP releases it. */
    if (atomic_dec_and_test(&callbacks)) wake_up_all(&callback_wait);
}

static void factor_consume(void *body,void *context)
{
    int size=body ? osal_msg_size(body) : 0,rc;
    mutex_lock(&factor_lock);
    rc=fc_dispatch(&factor,body,size>0 ? (size_t)size : 0);
    pr_info("M5_UPM_FACTOR qid=%#x size=%d command=%#x selection=%u rc=%d revision=%u "
            "requests=%llu gets=%llu sets=%llu rejected=%llu stored_snapshot=0 physical=0\n",
        FC_QID,size,factor.last_command,factor.last_selection,rc,factor.revision,
        (unsigned long long)factor.requests,(unsigned long long)factor.gets,
        (unsigned long long)factor.sets,(unsigned long long)factor.rejected);
    mutex_unlock(&factor_lock);
}

static void heat_consume(void *body,void *context)
{
    int size=body ? osal_msg_size(body) : 0,rc;
    mutex_lock(&factor_lock);
    rc=heat_dispatch(&heat,body,size>0 ? (size_t)size : 0);
    pr_info("M5_UPM_HEAT qid=%#x size=%d command=%#x index=%u rc=%d revision=%u requests=%llu "
            "gets=%llu sets=%llu rejected=%llu notifications_sent=0 notifications_not_sent=%u physical=0\n",
        HEAT_QID,size,heat.last_command,heat.last_index,rc,heat.revision,
        (unsigned long long)heat.requests,(unsigned long long)heat.gets,
        (unsigned long long)heat.sets,(unsigned long long)heat.rejected,heat.notifications_not_sent);
    mutex_unlock(&factor_lock);
}

static void extra_consume(bc_u32 qid, void *body)
{
    int size=body ? osal_msg_size(body) : 0,rc;
    mutex_lock(&factor_lock);
    rc=fe_dispatch(&extra,qid,body,size>0 ? (size_t)size : 0);
    pr_info("M5_UPM_EXTRA qid=%#x size=%d command=%#x rc=%d revision=%u requests=%llu rejected=%llu "
            "notifications_sent=0 notifications_not_sent=%u physical=0\n",
        qid,size,extra.last_command,rc,extra.revision,(unsigned long long)extra.requests,
        (unsigned long long)extra.rejected,extra.notifications_not_sent);
    mutex_unlock(&factor_lock);
}
static void lens_consume(void *body,void *context)
{
    (void)context; extra_consume(FE_QID_LENS,body);
}
static void mss_consume(void *body,void *context)
{
    (void)context; extra_consume(FE_QID_MSS,body);
}

static ssize_t state_read(struct file *file,char __user *output,size_t count,loff_t *offset)
{
    char text[1800]; int bytes;
    u32 status=0; int rc;
    mutex_lock(&state_lock);
    rc=battery.sub.live ? bc_evaluate(&battery,&battery.sub,&status) : BC_UNAVAILABLE;
    bytes=scnprintf(text,sizeof(text),
        "model=upm-ui-stable-external-mains-v1 ui_memory_only=1 physical_battery=0 Backup=0 "
        "attached=%d accepting=%d quarantined=%d records=%d capacity=1 level=%u lower=%u upper=%u "
        "status=%u status_rc=%d hysteresis_status=%u selector=%#x bkid=%#x owner_tgid=%u generation=%llu "
        "pending=%d in_flight=%d native_retained=%d requests=%llu gets=%llu rejected=%llu "
        "attempts=%llu queued_notifications=%llu native_failures=%llu last_error=%d last_command=%#x "
        "last_source=%#x qid=%#x queue_error=%d queue_pending=%u async_callbacks=%u broadcast=%u sync_callback=%u "
        "owner_generation_pin_verified=0 delivery=verified_request_window_only wire114_supported=0 "
        "wire114_original_qid=%#x notify_bytes=16 GUI=0 power_hw=0\n",
        registration!=NULL,accepting,quarantined,battery.sub.live,battery.level,battery.lower,battery.upper,
        status,rc,battery.sub.status,battery.sub.selector,battery.sub.bkid,battery.owner.tgid,
        (unsigned long long)battery.generation,battery.pending,battery.in_flight,retained!=NULL,
        (unsigned long long)battery.requests,(unsigned long long)battery.gets,(unsigned long long)battery.rejected,
        (unsigned long long)battery.attempts,(unsigned long long)battery.delivered,
        (unsigned long long)native_failures,battery.last_error,battery.last_command,battery.last_source,
        BC_QID,last_queue_error,last_queue.queued,last_queue.async_callbacks,last_queue.broadcast,
        last_queue.sync_callback,BC_UPDATE_QID);
    mutex_unlock(&state_lock);
    mutex_lock(&factor_lock);
    if (bytes>0 && bytes<(int)sizeof(text)-8)
    bytes+=scnprintf(text+bytes,sizeof(text)-(size_t)bytes,
        "factor_qid=%#x factor_registered=%d factor_origin=guest-provided-or-zero-not-Sony-factors "
        "factor_requests=%llu factor_gets=%llu factor_sets=%llu factor_rejected=%llu "
        "factor_revision=%u factor_default_slot=%u factor_default_written=%u "
        "factor_last_command=%#x factor_last_selection=%u factor_stored_snapshot_supported=0",
        FC_QID,factor_registration!=NULL,(unsigned long long)factor.requests,
        (unsigned long long)factor.gets,(unsigned long long)factor.sets,
        (unsigned long long)factor.rejected,factor.revision,factor.default_index,
        factor.default_written,factor.last_command,factor.last_selection);
    if (bytes>0 && bytes<(int)sizeof(text)-8)
    bytes+=scnprintf(text+bytes,sizeof(text)-(size_t)bytes,
        "\nheat_qid=%#x heat_registered=%d heat_origin=virtual-zero-not-Sony-thermal "
        "heat_requests=%llu heat_gets=%llu heat_sets=%llu heat_rejected=%llu heat_revision=%u "
        "heat_last_command=%#x heat_last_index=%u heat_notifications_sent=0 heat_notifications_not_sent=%u "
        "heat_notify_supported=0",
        HEAT_QID,heat_registration!=NULL,(unsigned long long)heat.requests,
        (unsigned long long)heat.gets,(unsigned long long)heat.sets,
        (unsigned long long)heat.rejected,heat.revision,heat.last_command,heat.last_index,
        heat.notifications_not_sent);
    if (bytes>0 && bytes<(int)sizeof(text)-8)
    bytes+=scnprintf(text+bytes,sizeof(text)-(size_t)bytes,
        "\nextra_lens_qid=%#x extra_lens_registered=%d extra_mss_qid=%#x extra_mss_registered=%d "
        "extra_origin=virtual-accept-without-data-not-Sony "
        "extra_requests=%llu extra_rejected=%llu extra_revision=%u extra_last_qid=%#x "
        "extra_last_command=%#x extra_last_bytes=%u extra_notifications_sent=0 extra_notifications_not_sent=%u",
        FE_QID_LENS,lens_registration!=NULL,FE_QID_MSS,mss_registration!=NULL,
        (unsigned long long)extra.requests,(unsigned long long)extra.rejected,extra.revision,
        extra.last_qid,extra.last_command,extra.last_bytes,extra.notifications_not_sent);
    mutex_unlock(&factor_lock);
    return simple_read_from_buffer(output,count,offset,text,bytes);
}
static const struct file_operations operations={
    .owner=THIS_MODULE,.open=nonseekable_open,.read=state_read,.llseek=no_llseek
};
static struct miscdevice state_device={
    .minor=MISC_DYNAMIC_MINOR,.name="a7m5-upm-state",.fops=&operations,.mode=0400
};

static int stop_set(const char *value,const struct kernel_param *parameter)
{
    int requested,rc=kstrtoint(value,0,&requested);
    if (rc) return rc;
    if (requested!=1) return -EINVAL;
    mutex_lock(&stop_lock);
    mutex_lock(&state_lock);
    if (!started) { rc=-ENODEV; goto unlock; }
    if (quarantined) { rc=-EIO; goto unlock; }
    if (battery.sub.live || battery.pending || battery.in_flight || retained) { rc=-EBUSY; goto unlock; }
    accepting=false;
    mutex_unlock(&state_lock);
    rc=osal_unreg_msg_queue_cb(BC_QID,registration);
    wait_event(callback_wait,atomic_read(&callbacks)==0);
    mutex_lock(&state_lock);
    if (rc) {
        quarantined=true; native_failures++;
        pr_err("M5_UPM_QUARANTINED native detach rc=%d; module ref retained\n",rc);
    } else { registration=NULL; started=false; }
unlock:
    mutex_unlock(&state_lock);
    if (!rc && mss_registration) {
        int mss_rc=osal_unreg_msg_queue_cb(FE_QID_MSS,mss_registration);
        pr_info("M5_UPM_MSS_DETACH rc=%d\n",mss_rc);
        if (!mss_rc) mss_registration=NULL; else rc=mss_rc;
    }
    if (!rc && lens_registration) {
        int lens_rc=osal_unreg_msg_queue_cb(FE_QID_LENS,lens_registration);
        pr_info("M5_UPM_LENS_DETACH rc=%d\n",lens_rc);
        if (!lens_rc) lens_registration=NULL; else rc=lens_rc;
    }
    if (!rc && heat_registration) {
        int heat_rc=osal_unreg_msg_queue_cb(HEAT_QID,heat_registration);
        pr_info("M5_UPM_HEAT_DETACH rc=%d\n",heat_rc);
        if (!heat_rc) heat_registration=NULL; else rc=heat_rc;
    }
    if (!rc && factor_registration) {
        int factor_rc=osal_unreg_msg_queue_cb(FC_QID,factor_registration);
        pr_info("M5_UPM_FACTOR_DETACH rc=%d\n",factor_rc);
        if (!factor_rc) factor_registration=NULL; else rc=factor_rc;
    }
    if (!rc && held_module) { held_module=false; module_put(THIS_MODULE); }
    mutex_unlock(&stop_lock);
    return rc;
}
static const struct kernel_param_ops stop_ops={.set=stop_set};
module_param_cb(stop,&stop_ops,NULL,0200);
MODULE_PARM_DESC(stop,"Write 1 after original REMOVE; refuses live subscriptions or retained resources");

static int __init memory_init(void)
{
    const void *model; void *handle=NULL,*factor_handle=NULL,*heat_handle=NULL,*lens_handle=NULL,*mss_handle=NULL;
    struct osal_queue_status queue={0};
    int bytes=0,rc;
    BUILD_BUG_ON(sizeof(struct osal_queue_status)!=16);
    BUILD_BUG_ON(sizeof(((struct bc_notify *)0)->words)!=BC_BYTES);
    BUILD_BUG_ON(BITS_PER_LONG!=64);
    if (ui_memory_only!=1) return -EPERM;
    if (!of_root) return -ENODEV;
    model=of_get_property(of_root,"model",&bytes);
    if (!bc_model_matches(model,bytes)) return -ENODEV;
    if (level<0 || lower<0 || upper<0) return -EINVAL;
    rc=bc_init(&battery,(unsigned)level,(unsigned)lower,(unsigned)upper);
    if (rc) return -EINVAL;
    rc=osal_stat_msgq(BC_QID,&queue);
    if (rc) return rc;
    if (queue.queued || queue.sync_callback) return -EBUSY;
    rc=osal_stat_msgq(FC_QID,&queue);
    if (rc) return rc;
    if (queue.queued || queue.sync_callback) return -EBUSY;
    rc=osal_stat_msgq(HEAT_QID,&queue);
    if (rc) return rc;
    if (queue.queued || queue.sync_callback) return -EBUSY;
    rc=osal_stat_msgq(FE_QID_LENS,&queue);
    if (rc) return rc;
    if (queue.queued || queue.sync_callback) return -EBUSY;
    rc=osal_stat_msgq(FE_QID_MSS,&queue);
    if (rc) return rc;
    if (queue.queued || queue.sync_callback) return -EBUSY;
    rc=misc_register(&state_device);
    if (rc) return rc;
    __module_get(THIS_MODULE); held_module=true;
    accepting=true;
    rc=osal_reg_sync_msg_queue_cb(BC_QID,&handle,consume,&battery);
    if (rc) {
        accepting=false; held_module=false; module_put(THIS_MODULE);
        misc_deregister(&state_device);
        return rc;
    }
    registration=handle; started=true;
    fc_init(&factor,0);
    rc=osal_reg_sync_msg_queue_cb(FC_QID,&factor_handle,factor_consume,NULL);
    if (rc) {
        int detach=osal_unreg_msg_queue_cb(BC_QID,registration);
        registration=NULL; started=false;
        accepting=false; held_module=false; module_put(THIS_MODULE);
        misc_deregister(&state_device);
        pr_err("M5_UPM_FACTOR_REGISTER rc=%d battery_detach=%d\n",rc,detach);
        return rc;
    }
    factor_registration=factor_handle;
    heat_init(&heat);
    rc=osal_reg_sync_msg_queue_cb(HEAT_QID,&heat_handle,heat_consume,NULL);
    if (rc) {
        int a=osal_unreg_msg_queue_cb(FC_QID,factor_registration);
        int b=osal_unreg_msg_queue_cb(BC_QID,registration);
        factor_registration=NULL; registration=NULL; started=false;
        accepting=false; held_module=false; module_put(THIS_MODULE);
        misc_deregister(&state_device);
        pr_err("M5_UPM_HEAT_REGISTER rc=%d factor_detach=%d battery_detach=%d\n",rc,a,b);
        return rc;
    }
    heat_registration=heat_handle;
    fe_init(&extra);
    rc=osal_reg_sync_msg_queue_cb(FE_QID_LENS,&lens_handle,lens_consume,NULL);
    if (rc) goto fail_heat;
    lens_registration=lens_handle;
    rc=osal_reg_sync_msg_queue_cb(FE_QID_MSS,&mss_handle,mss_consume,NULL);
    if (rc) goto fail_heat;
    mss_registration=mss_handle;
    pr_info("M5_UPM_MEMORY model=stable-external-mains-v1 qid=%#x level=%d lower=%d upper=%d "
            "factor_qid=%#x factor_origin=guest-provided-or-zero-not-Sony-factors heat_qid=%#x "
            "heat_origin=virtual-zero-not-Sony-thermal lens_qid=%#x mss_qid=%#x "
            "notify_bytes=16 owner_generation_pin_verified=0 GUI=0 power_hw=0\n",
            BC_QID,level,lower,upper,FC_QID,HEAT_QID,FE_QID_LENS,FE_QID_MSS);
    return 0;
fail_heat:
    osal_unreg_msg_queue_cb(FE_QID_LENS,lens_registration);
    lens_registration=NULL;
    osal_unreg_msg_queue_cb(HEAT_QID,heat_registration);
    heat_registration=NULL;
    osal_unreg_msg_queue_cb(FC_QID,factor_registration);
    factor_registration=NULL;
    osal_unreg_msg_queue_cb(BC_QID,registration);
    registration=NULL; started=false;
    accepting=false; held_module=false; module_put(THIS_MODULE);
    misc_deregister(&state_device);
    pr_err("M5_UPM_EXTRA_REGISTER rc=%d\n",rc);
    return rc;
}
static void __exit memory_exit(void)
{
    /* stop=1 detached the pinned callback before normal module unload is possible. */
    misc_deregister(&state_device);
}
module_init(memory_init); module_exit(memory_exit);
MODULE_LICENSE("GPL");
MODULE_VERSION("1");
MODULE_DESCRIPTION("Explicit isolated stable external-mains virtual battery; no physical power/Backup");
