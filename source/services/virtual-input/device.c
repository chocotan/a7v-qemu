/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/of.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/magic.h>
#include <generated/utsrelease.h>
#include <crypto/sha2.h>
#include "abi.h"
#include "native_abi.h"
#include "virtual_input_config_generated.h"
#include "assets_generated.h"

static int ui_memory_only;
static char *profile;
static unsigned int status_qid;
module_param(ui_memory_only,int,0400);
module_param(profile,charp,0400);
module_param(status_qid,uint,0400);
MODULE_PARM_DESC(ui_memory_only,"Required 1: isolated VM only");
MODULE_PARM_DESC(profile,"Required virtual-six-tact-resident-v1; resident original AP/Recv only");
MODULE_PARM_DESC(status_qid,"Required explicit registered queue, equal to the generated config QID");
static struct vp_state state;
static DEFINE_MUTEX(state_lock);
static void *registration;
/* One permanent task reference, bounded by this VM's single original AP lifetime. */
static struct task_struct *reader_task;
static unsigned asset_files_hashed;
static struct vp_actor current_actor(void)
{
    struct task_struct *leader=READ_ONCE(current->group_leader);
    struct vp_actor a={0};
    if (!current->mm || !leader) return a;
    a.tgid=READ_ONCE(current->tgid); a.start_ns=READ_ONCE(leader->start_time);
    a.boot_ns=READ_ONCE(leader->start_boottime); a.exec_id=READ_ONCE(leader->self_exec_id);
    a.leader=(unsigned long)leader; a.mm=(unsigned long)READ_ONCE(current->mm);
    return a;
}
static int original_ap_actor(void)
{
    char name[TASK_COMM_LEN]; unsigned i;
    struct task_struct *leader=READ_ONCE(current->group_leader);
    if (!current->mm || !leader) return 0;
    for (i=0;i<sizeof(name);i++) name[i]=READ_ONCE(leader->comm[i]);
    name[sizeof(name)-1]=0;
    return !strcmp(name,"im.elf") || !strcmp(name,"im");
}
static int bind_reader(const struct vp_actor *a)
{
    int rc;
    if (!original_ap_actor()) return -EPERM;
    rc=vp_bind_reader(&state,a);
    if (!rc && !reader_task) {
        reader_task=READ_ONCE(current->group_leader);
        get_task_struct(reader_task);
        /* No put_task_struct/GPL-only dependency: exactly one ref until VM destruction. */
    }
    return rc;
}
static int reader_live(void)
{
    struct task_struct *task=reader_task;
    if (!task || READ_ONCE(task->exit_state) || (READ_ONCE(task->flags)&PF_EXITING) ||
        READ_ONCE(task->self_exec_id)!=state.reader.exec_id ||
        (unsigned long)READ_ONCE(task->mm)!=state.reader.mm) return -ENODEV;
    return 0;
}
static void status_callback(void *body,void *context)
{
    struct vp_actor actor=current_actor();
    struct vp_status request;
    int bytes=body ? osal_msg_size(body):0,rc;
    u32 source=body ? osal_get_msg_src(body):0;
    mutex_lock(&state_lock);
    /* Bind only a genuine-shaped original getter, never an arbitrary malformed message. */
    if (context==&state && body && bytes==sizeof(request) && source==VP_GETTER_SOURCE && !state.reader.tgid) {
        unsigned i; bool known=false;
        memcpy(&request,body,sizeof(request));
        for (i=0;i<VP_KEY_COUNT;i++) if (request.phy.key_code==state.keys[i].key_code) known=true;
        if (!request.opcode && known) (void)bind_reader(&actor);
    }
    if (context!=&state || !original_ap_actor()) {
        /* A zero actor deliberately fails the same output-preserving boundary checks. */
        struct vp_actor rejected={0};
        rc=vp_sync_reply(&state,&rejected,status_qid,source,body,bytes>0 ? bytes:0);
    } else rc=vp_sync_reply(&state,&actor,status_qid,source,body,bytes>0 ? bytes:0);
    state.last_status_tgid=actor.tgid;
    mutex_unlock(&state_lock);
    if (rc) pr_warn_ratelimited("M5_INPUT_STATUS rc=%d bytes=%d source=%#x tgid=%u unknown_status=%u transport_errno=0\n",
                                rc,bytes,source,actor.tgid,VP_STATUS_UNKNOWN);
    /* Borrowed request: write in place, never free; original caller copies and frees. */
}
static int receiver_live(void *unused)
{
    struct vp_queue_status queue={0};
    int rc=reader_live();
    if (rc) return rc;
    rc=osal_stat_msgq(VP_RECV_QID,&queue);
    if (rc) return rc;
    pr_info("M5_INPUT_RECV_SHAPE qid=%#x queued=%u waiters=%u broadcast=%u sync=%u reader_live=1\n",
            VP_RECV_QID,queue.queued,queue.async,queue.broadcast,queue.sync);
    if (!vp_receiver_shape_valid(queue.queued,queue.async,queue.broadcast,queue.sync)) return -EBUSY;
    /* shortcut: stat is not a Recv pin; activation requires the main supervisor to have
     * verified the original Recv and keep it resident. Upgrade before supporting AP restart. */
    return 0;
}
static int allocate(void *unused,vp_u32 qid,void **body,unsigned bytes)
{ return osal_valloc_msg_wait(qid,body,bytes,0); }
static void set_source(void *unused,void *body,vp_u32 source)
{ osal_set_msg_src(body,source); }
static enum vp_outcome send_edge(void *unused,vp_u32 qid,void *body,int *rc)
{
    /* 807a0020 takes the proven local linked-list path; nonzero is before enqueue. */
    *rc=osal_snd_msg(qid,body);
    return *rc ? VP_NOT_ENQUEUED:VP_ENQUEUED;
}
static int release_edge(void *unused,vp_u32 qid,void *body)
{ return osal_free_msg(qid,body); }
static const struct vp_transport transport={receiver_live,allocate,set_source,send_edge,release_edge};
struct vp_file { struct vp_actor actor; bool writer; };
static int device_open(struct inode *inode,struct file *file)
{
    struct vp_file *owner;
    int rc=0;
    if (!current->mm || (file->f_flags&O_ACCMODE)==O_WRONLY) return -EPERM;
    owner=kzalloc(sizeof(*owner),GFP_KERNEL);
    if (!owner) return -ENOMEM;
    owner->actor=current_actor(); owner->writer=(file->f_flags&O_ACCMODE)==O_RDWR;
    if (owner->writer) {
        mutex_lock(&state_lock); rc=vp_open(&state,&owner->actor); mutex_unlock(&state_lock);
    } else if (!original_ap_actor()) rc=-EPERM;
    if (rc) { kfree(owner); return rc; }
    file->private_data=owner;
    return nonseekable_open(inode,file);
}
static int correct_owner(struct vp_file *owner)
{
    struct vp_actor actor=current_actor();
    return owner && vp_actor_equal(&owner->actor,&actor);
}
static int device_close(struct inode *inode,struct file *file)
{
    struct vp_file *owner=file->private_data;
    int rc=0;
    if (owner->writer) {
        mutex_lock(&state_lock); rc=vp_close(&state,&owner->actor); mutex_unlock(&state_lock);
    }
    kfree(owner); file->private_data=NULL;
    return rc;
}
static long device_ioctl(struct file *file,unsigned int cmd,unsigned long arg)
{
    struct vp_file *owner=file->private_data;
    struct vp_activation activation;
    struct vp_snapshot snapshot;
    int rc;
    if (!correct_owner(owner)) return -EPERM;
    if (cmd==VP_BIND_READER) {
        if (arg || owner->writer) return -EINVAL;
        mutex_lock(&state_lock); rc=bind_reader(&owner->actor); mutex_unlock(&state_lock);
        return rc;
    }
    if (!owner->writer) return -EPERM;
    if (cmd==VP_ACTIVATE) {
        if (copy_from_user(&activation,(void __user *)arg,sizeof(activation))) return -EFAULT;
        if (activation.version!=VP_ABI_VERSION) return -EINVAL;
        mutex_lock(&state_lock);
        rc=receiver_live(NULL);
        if (!rc) rc=vp_activate(&state,&owner->actor,activation.lease,activation.flags);
        mutex_unlock(&state_lock);
        return rc;
    }
    if (cmd!=VP_READBACK) return -ENOTTY;
    mutex_lock(&state_lock); rc=vp_readback(&state,&owner->actor,&snapshot); mutex_unlock(&state_lock);
    if (!rc && copy_to_user((void __user *)arg,&snapshot,sizeof(snapshot))) rc=-EFAULT;
    return rc;
}
static ssize_t device_write(struct file *file,const char __user *data,size_t count,loff_t *offset)
{
    struct vp_file *owner=file->private_data;
    struct vp_edge edge;
    struct vp_result result;
    vp_u64 token=0,lease;
    int rc;
    if (!correct_owner(owner) || !owner->writer) return -EPERM;
    if (count!=sizeof(edge)) return -EMSGSIZE;
    if (copy_from_user(&edge,data,sizeof(edge))) return -EFAULT;
    mutex_lock(&state_lock);
    lease=state.lease; rc=vp_prepare(&state,&owner->actor,lease,&edge,&token);
    mutex_unlock(&state_lock);
    if (rc) return rc;
    /* Original async enqueue never invokes our sync callback inline. Pending queries get UNKNOWN. */
    result=vp_deliver(&state,&owner->actor,lease,token,&transport,NULL);
    mutex_lock(&state_lock); rc=vp_finish(&state,&owner->actor,lease,token,result); mutex_unlock(&state_lock);
    pr_info("M5_INPUT_EDGE key=%#x status=%d rc=%d send=%d free=%d outcome=%u enqueue_only=1\n",
            edge.key_code,edge.status,rc,result.send_rc,result.free_rc,result.outcome);
    return rc ? (rc>0 ? -EIO:rc):sizeof(edge);
}
static const struct file_operations operations={
    .owner=THIS_MODULE,.open=device_open,.release=device_close,.unlocked_ioctl=device_ioctl,
    .write=device_write,.llseek=no_llseek
};
static struct miscdevice input_device={
    .minor=MISC_DYNAMIC_MINOR,.name="a7m5-virtual-input",.fops=&operations,.mode=0600
};
static int hash_asset(const struct vp_asset *asset,unsigned char *buffer)
{
    struct file *file;
    struct sha256_state hash;
    unsigned char digest[SHA256_DIGEST_SIZE],extra;
    loff_t at=0; ssize_t bytes; int rc=0;
    file=filp_open(asset->path,O_RDONLY|O_NOFOLLOW,0);
    if (IS_ERR(file)) return PTR_ERR(file);
    if (!S_ISREG(file_inode(file)->i_mode) || i_size_read(file_inode(file))!=asset->bytes) { rc=-EINVAL; goto done; }
    sha256_init(&hash);
    while (at<asset->bytes) {
        size_t count=asset->bytes-at<4096 ? (size_t)(asset->bytes-at):4096;
        bytes=kernel_read(file,buffer,count,&at);
        if (bytes<=0 || bytes>count) { rc=bytes<0 ? (int)bytes:-EIO; goto done; }
        sha256_update(&hash,buffer,(unsigned)bytes);
    }
    bytes=kernel_read(file,&extra,1,&at);
    if (bytes) { rc=bytes<0 ? (int)bytes:-EFBIG; goto done; }
    sha256_final(&hash,digest);
    if (memcmp(digest,asset->digest,sizeof(digest))) rc=-EINVAL;
done:
    filp_close(file,NULL); return rc;
}
static int runtime_assets(void)
{
    struct file *file;
    unsigned char *buffer; unsigned i;
    loff_t at=0; ssize_t bytes; int rc=0;
    file=filp_open("/proc/sys/kernel/osrelease",O_RDONLY|O_NOFOLLOW,0);
    if (IS_ERR(file)) return PTR_ERR(file);
    if (file_inode(file)->i_sb->s_magic!=PROC_SUPER_MAGIC) { filp_close(file,NULL); return -ENODEV; }
    buffer=kmalloc(4096,GFP_KERNEL);
    if (!buffer) { filp_close(file,NULL); return -ENOMEM; }
    bytes=kernel_read(file,buffer,4096,&at); filp_close(file,NULL);
    if (bytes!=sizeof(UTS_RELEASE) || memcmp(buffer,UTS_RELEASE,strlen(UTS_RELEASE)) ||
        buffer[strlen(UTS_RELEASE)]!='\n') { rc=-EINVAL; goto done; }
    for (i=0;i<ARRAY_SIZE(vp_assets);i++) {
        rc=hash_asset(&vp_assets[i],buffer);
        if (rc) { pr_err("M5_INPUT_ASSET path=%s rc=%d\n",vp_assets[i].path,rc); goto done; }
        asset_files_hashed++;
    }
done:
    kfree(buffer); return rc;
}
static int __init input_init(void)
{
    const void *model; int bytes=0,rc;
    struct vp_queue_status queue={0};
    BUILD_BUG_ON(BITS_PER_LONG!=64);
    BUILD_BUG_ON(sizeof(struct vp_public_ops)!=16);
    BUILD_BUG_ON(sizeof(struct vp_queue_status)!=16);
    if (ui_memory_only!=1 || !profile || strcmp(profile,VP_PROFILE) ||
        !vp_qid_valid(status_qid) || status_qid!=A7M5_INPUT_STATUS_QID) return -EINVAL;
    if (!of_root) return -ENODEV;
    model=of_get_property(of_root,"model",&bytes);
    if (!model || bytes!=sizeof("A7M5 isolated QEMU bring-up") ||
        memcmp(model,"A7M5 isolated QEMU bring-up",bytes)) return -ENODEV;
    rc=runtime_assets(); if (rc) return rc;
    rc=vp_init(&state,status_qid); if (rc) return rc;
    rc=osal_stat_msgq(status_qid,&queue);
    if (rc || queue.queued || queue.async || queue.broadcast || queue.sync) return rc ? rc:-EBUSY;
    rc=misc_register(&input_device); if (rc) return rc;
    __module_get(THIS_MODULE);
    /* Local sync registration atomically rejects an occupied slot. Global CP public ops stay intact. */
    rc=osal_reg_sync_msg_queue_cb(status_qid,&registration,status_callback,&state);
    if (rc) { module_put(THIS_MODULE); misc_deregister(&input_device); return rc; }
    mutex_lock(&state_lock);
    rc=vp_attach(&state,(unsigned long)registration);
    if (rc) state.uncertain=1;
    mutex_unlock(&state_lock);
    /* Once published, never return init failure and leave a callback into freed module memory. */
    pr_info("M5_INPUT_REGISTERED qid=%#x attach_rc=%d profile=%s keys=%u files_hashed=%u permanent_self_pin=1 "
            "AP_restart_supported=0 Recv_thread_pin=0 native_consumption_verified=0\n",
            status_qid,rc,VP_PROFILE,VP_KEY_COUNT,asset_files_hashed);
    return 0;
}
/* No exit/unregister: original OSAL has no safe consumer drain/owner contract. */
module_init(input_init);
MODULE_LICENSE("GPL");
MODULE_VERSION("1");
MODULE_DESCRIPTION("Explicit resident VM six-tact virtual physical input; enqueue and owned status only");
