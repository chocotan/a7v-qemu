// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/jiffies.h>
#include <linux/wait.h>
#include "core.h"
#include "native_abi.h"
#include "policy.h"

static int ui_memory_only;
module_param(ui_memory_only,int,0400);
MODULE_PARM_DESC(ui_memory_only,"Required 1, isolated virtual UI memory journal only");
static struct kl_core journal;
static DEFINE_MUTEX(state_lock);
static DEFINE_MUTEX(io_lock);
static DECLARE_WAIT_QUEUE_HEAD(callback_wait);
static atomic_t callbacks=ATOMIC_INIT(0), opened=ATOMIC_INIT(0);
static atomic64_t generation=ATOMIC64_INIT(0);
static bool accepting, quarantined, held_module;
static u64 ingress_count, main_count, forward_failures, native_failures;
struct endpoint { u32 qid; bool asynchronous; void *handle; };
static struct endpoint endpoints[] = {
    {0x811006e9U,true,NULL},{0x811006e9U,false,NULL},
    {0x81100a36U,true,NULL},{0x81100a36U,false,NULL}
};
struct owner { struct kl_actor actor; u64 token; };
struct read_request { u32 offset,bytes; u64 pointer; };
static u64 now_ms(void) { return jiffies64_to_msecs(get_jiffies_64()); }
static struct kl_actor live_actor(void)
{
    struct task_struct *leader=READ_ONCE(current->group_leader);
    struct kl_actor actor={0};
    /* Only current's live group leader is dereferenced; saved cookies never are. */
    actor.tgid=(u32)READ_ONCE(current->tgid);
    actor.start_time_ns=READ_ONCE(leader->start_time);
    actor.start_boottime_ns=READ_ONCE(leader->start_boottime);
    actor.leader_cookie=(unsigned long)leader;
    actor.mm_cookie=(unsigned long)READ_ONCE(current->mm);
    return actor;
}
static bool correct_owner(struct file *file)
{
    struct owner *o=file->private_data;
    struct kl_actor live=live_actor();
    return o && kl_actor_matches(&o->actor,&live);
}

static void consume(void *body,void *opaque)
{
    struct endpoint *ep=opaque;
    u8 input[20]; void *copy=NULL; int size,rc=-ESHUTDOWN,free_rc;
    atomic_inc(&callbacks);
    size=osal_msg_size(body);
    if(size==20)memcpy(input,body,20);
    if(READ_ONCE(accepting) && size==20) {
        if(ep->qid==0x81100a36U) {
            mutex_lock(&state_lock); ingress_count++; mutex_unlock(&state_lock);
            rc=osal_valloc_msg_wait(0x811006e9U,&copy,20,0);
            if(!rc) {
                memcpy(copy,input,20);
                osal_set_msg_src(copy,osal_get_msg_src(body));
                rc=osal_snd_sync_msg(0x811006e9U,copy);
                free_rc=osal_free_msg(0x811006e9U,copy);
                if(free_rc)rc=free_rc;
            }
            if(rc) { mutex_lock(&state_lock); forward_failures++; mutex_unlock(&state_lock); }
        } else {
            mutex_lock(&state_lock);
            main_count++;
            /* Temporary: the model still refuses a payload whose bytes look accepted by the
             * type 0x2a shape, so print what kl_ingest will actually parse. */
            pr_warn_ratelimited("M5_KIKI_PARSE type=%#x id=%#x flags=%#x now=%llu records=%u pending=%u\n",
                (unsigned)input[0]|((unsigned)input[1]<<8),
                (unsigned)input[2]|((unsigned)input[3]<<8)|((unsigned)input[4]<<16)|((unsigned)input[5]<<24),
                (unsigned)input[6]|((unsigned)input[7]<<8)|((unsigned)input[8]<<16)|((unsigned)input[9]<<24),
                (unsigned long long)now_ms(), journal.records, journal.pending_count);
            rc=kl_ingest(&journal,input,20,now_ms());
            mutex_unlock(&state_lock);
        }
    } else if(size!=20) {
        mutex_lock(&state_lock); journal.rejected++; journal.last_error=-EMSGSIZE; mutex_unlock(&state_lock);
        rc=-EMSGSIZE;
    }
    if(rc) {
        if(size==20)pr_warn_ratelimited("M5_KIKI_REJECT qid=%#x size=%d rc=%d input=%*phN\n",ep->qid,size,rc,20,input);
        else pr_warn_ratelimited("M5_KIKI_REJECT qid=%#x size=%d rc=%d\n",ep->qid,size,rc);
    }
    /* Async callbacks own the received ref; sync callbacks borrow it. */
    if(ep->asynchronous) {
        free_rc=osal_free_msg(ep->qid,body);
        if(free_rc) { mutex_lock(&state_lock); native_failures++; mutex_unlock(&state_lock); }
    }
    if(atomic_dec_and_test(&callbacks))wake_up_all(&callback_wait);
}

static int detach_inputs(void)
{
    int i,rc,first=0;
    WRITE_ONCE(accepting,false);
    for(i=ARRAY_SIZE(endpoints)-1;i>=0;i--)if(endpoints[i].handle) {
        rc=osal_unreg_msg_queue_cb(endpoints[i].qid,endpoints[i].handle);
        if(rc) { if(!first)first=rc; }
        else endpoints[i].handle=NULL;
    }
    wait_event(callback_wait,atomic_read(&callbacks)==0);
    if(first) {
        quarantined=true;
        pr_err("M5_KIKI_QUARANTINED callback detach rc=%d; module ref retained\n",first);
    } else if(held_module) {
        held_module=false; module_put(THIS_MODULE);
    }
    return first;
}
static int attach_inputs(void)
{
    unsigned i; int rc; struct osal_queue_status status;
    for(i=0;i<ARRAY_SIZE(endpoints);i+=2) {
        rc=osal_stat_msgq(endpoints[i].qid,&status);
        if(rc)return rc;
        if(status.queued || status.async_callbacks || status.sync_callback)return -EBUSY;
    }
    __module_get(THIS_MODULE); held_module=true;
    WRITE_ONCE(accepting,true);
    for(i=0;i<ARRAY_SIZE(endpoints);i++) {
        void *handle=NULL;
        if(endpoints[i].asynchronous)
            rc=osal_reg_msg_queue_cb(endpoints[i].qid,&handle,consume,&endpoints[i]);
        else rc=osal_reg_sync_msg_queue_cb(endpoints[i].qid,&handle,consume,&endpoints[i]);
        /* Native registration frees its temporary handle on failure. */
        if(rc) { detach_inputs(); return rc; }
        endpoints[i].handle=handle;
    }
    WRITE_ONCE(accepting,true); return 0;
}
static int queue_live(u32 qid)
{
    struct osal_queue_status st;
    if((qid&0xf0008000U)!=0x80000000U || (qid&0x7fff)<0x6000 || (qid&0x7fff)>=0x7000)return 0;
    return !osal_stat_msgq(qid,&st) && st.sync_callback==1 && !st.broadcast;
}
/* shortcut: no native owner/generation pin exists; only explicit registration
 * ioctl windows deliver. Upgrade when a real queue lease ABI is proven. */
static int deliver_window(struct owner *owner,u32 qid)
{
    unsigned count=0; int rc,free_rc; void *body; u8 bytes[12];
    while(count++<KL_PENDING) {
        mutex_lock(&state_lock);
        rc=kl_notify_begin(&journal,owner->token,bytes);
        mutex_unlock(&state_lock);
        if(rc==-ENODATA)return 0;
        if(rc)return rc;
        body=NULL;
        rc=queue_live(qid)?0:-ESTALE;
        if(!rc)rc=osal_valloc_msg_wait(qid,&body,12,0);
        if(!rc) {
            memcpy(body,bytes,12); osal_set_msg_src(body,0xa5a5a5a5U);
            rc=osal_snd_sync_msg(qid,body);
            free_rc=osal_free_msg(qid,body);
            if(free_rc) { rc=free_rc; mutex_lock(&state_lock); native_failures++; mutex_unlock(&state_lock); }
        }
        mutex_lock(&state_lock);
        kl_notify_end(&journal,owner->token,rc);
        mutex_unlock(&state_lock);
        if(rc)return rc;
    }
    return 0;
}
static int device_open(struct inode *inode,struct file *file)
{
    struct owner *o; int rc;
    if(!current->mm || quarantined)return -EBUSY;
    if(atomic_cmpxchg(&opened,0,1))return -EBUSY;
    o=kzalloc(sizeof(*o),GFP_KERNEL);
    if(!o) { atomic_set(&opened,0); return -ENOMEM; }
    o->actor=live_actor();
    o->token=atomic64_inc_return(&generation);
    mutex_lock(&state_lock); rc=kl_open(&journal,o->token); mutex_unlock(&state_lock);
    if(rc) { kfree(o); atomic_set(&opened,0); return rc; }
    file->private_data=o; return nonseekable_open(inode,file);
}
static int device_release(struct inode *inode,struct file *file)
{
    struct owner *o=file->private_data; int rc;
    mutex_lock(&io_lock);
    rc=detach_inputs();
    mutex_lock(&state_lock);
    if(!rc)rc=kl_close(&journal,o->token,now_ms());
    mutex_unlock(&state_lock);
    if(rc)quarantined=true;
    kfree(o); file->private_data=NULL;
    if(!quarantined)atomic_set(&opened,0);
    mutex_unlock(&io_lock); return rc;
}
static long device_ioctl(struct file *file,unsigned int cmd,unsigned long arg)
{
    struct owner *o=file->private_data; struct read_request request;
    const u8 *view=NULL; u32 actual=0,capacity=KL_RAW_BYTES; int rc=0;
    if(!correct_owner(file))return -EPERM;
    if(!kl_known_command(cmd)) {
        mutex_lock(&state_lock); journal.rejected++; journal.last_error=-ENOTTY; mutex_unlock(&state_lock);
        pr_warn_ratelimited("M5_KIKI_UNKNOWN_IOCTL %#x\n",cmd); return -ENOTTY;
    }
    mutex_lock(&io_lock);
    if(quarantined) { rc=-EIO; goto out; }
    switch(cmd) {
    case KL_INIT:
        if(arg) { rc=-EINVAL; break; }
        if(!journal.initialized) {
            mutex_lock(&state_lock); rc=kl_initialize(&journal,o->token,now_ms()); mutex_unlock(&state_lock);
            if(!rc)rc=attach_inputs();
            if(rc) { mutex_lock(&state_lock); journal.initialized=0; journal.last_error=rc; mutex_unlock(&state_lock); }
        }
        break;
    case KL_NOTIFY:
        if(arg!=(u32)arg) { rc=-EINVAL; break; }
        mutex_lock(&state_lock);
        rc=kl_register(&journal,o->token,(u32)arg,queue_live((u32)arg));
        mutex_unlock(&state_lock);
        if(!rc)rc=deliver_window(o,(u32)arg);
        break;
    case KL_UNNOTIFY:
        if(arg) { rc=-EINVAL; break; }
        mutex_lock(&state_lock); rc=kl_unregister(&journal,o->token); mutex_unlock(&state_lock);
        break;
    case KL_SIZE:
        if(!journal.initialized) { rc=-ENODEV; break; }
        if(copy_to_user((void __user *)arg,&capacity,4))rc=-EFAULT;
        break;
    case KL_READ:
        if(copy_from_user(&request,(void __user *)arg,sizeof(request))) { rc=-EFAULT; break; }
        mutex_lock(&state_lock);
        rc=kl_export(&journal,o->token,request.offset,request.bytes,&view,&actual);
        if(!rc && copy_to_user(u64_to_user_ptr(request.pointer),view,actual))rc=-EFAULT;
        if(!rc) { request.bytes=actual; if(copy_to_user((void __user *)arg,&request,sizeof(request)))rc=-EFAULT; }
        if(rc==-EFAULT)kl_finish(&journal,o->token);
        mutex_unlock(&state_lock);
        break;
    case KL_FINISH:
        if(arg) { rc=-EINVAL; break; }
        mutex_lock(&state_lock); rc=kl_finish(&journal,o->token); mutex_unlock(&state_lock);
        break;
    }
out:
    mutex_unlock(&io_lock); return rc;
}
static ssize_t device_read(struct file *file,char __user *out,size_t count,loff_t *position)
{
    char text[768]; int length;
    if(!correct_owner(file))return -EPERM;
    mutex_lock(&state_lock);
    kl_advance(&journal,now_ms());
    length=scnprintf(text,sizeof(text),"model=kikilog-memory-v1 initialized=%d records=%u sequence=%llu pending=%u delivered=%u rejected=%u last_error=%d ingress=%llu main=%llu forward_failures=%llu native_failures=%llu timer_active=%d timer_elapsed_ms=%llu export=%llu qid=%#x owner_pin_verified=0 delivery=register_ioctl_window_only quarantined=%d\n",
        journal.initialized,journal.records,(unsigned long long)journal.sequence,journal.pending_count,journal.delivered,journal.rejected,journal.last_error,
        (unsigned long long)ingress_count,(unsigned long long)main_count,(unsigned long long)forward_failures,(unsigned long long)native_failures,
        journal.timer[0].active,(unsigned long long)journal.timer[0].elapsed_ms,(unsigned long long)journal.export_owner,journal.qid,quarantined);
    mutex_unlock(&state_lock);
    return simple_read_from_buffer(out,count,position,text,length);
}
static const struct file_operations operations={ .owner=THIS_MODULE,.open=device_open,.release=device_release,.unlocked_ioctl=device_ioctl,.read=device_read,.llseek=no_llseek };
static struct miscdevice device={ .minor=MISC_DYNAMIC_MINOR,.name="a7m5-kikilog-memory",.nodename="usb/kikilog",.fops=&operations,.mode=0600 };
static int __init memory_init(void)
{
    const void *model; u8 *raw,*snapshot; int bytes=0,rc;
    BUILD_BUG_ON(sizeof(struct read_request)!=16);
    BUILD_BUG_ON(sizeof(struct osal_queue_status)!=16);
    BUILD_BUG_ON(BITS_PER_LONG!=64);
    if(ui_memory_only!=1)return -EPERM;
    if(!of_root)return -ENODEV;
    model=of_get_property(of_root,"model",&bytes);
    if(!kl_model_matches(model,bytes))return -ENODEV;
    raw=vmalloc(KL_RAW_BYTES); snapshot=vmalloc(KL_RAW_BYTES);
    if(!raw || !snapshot) { vfree(raw); vfree(snapshot); return -ENOMEM; }
    kl_setup(&journal,raw,snapshot);
    rc=misc_register(&device);
    if(rc) { vfree(raw); vfree(snapshot); return rc; }
    pr_info("M5_KIKI_MEMORY ui_memory_only=1 no Backup; native owner/generation pin UNKNOWN; one fd and register-ioctl delivery only\n");
    return 0;
}
static void __exit memory_exit(void)
{
    misc_deregister(&device); vfree(journal.raw); vfree(journal.snapshot);
}
module_init(memory_init); module_exit(memory_exit);
MODULE_LICENSE("GPL");
MODULE_VERSION("2");
MODULE_DESCRIPTION("Explicit isolated M5 RAM Kikilog journal; no Backup or physical device");
