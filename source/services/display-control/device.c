// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/of.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/interrupt.h>
#include <linux/magic.h>
#include <generated/utsrelease.h>
#include <crypto/sha2.h>
#include "core.h"
#include "native_abi.h"
#include "assets_generated.h"

static int ui_memory_only,public_owner;
static char *profile;
static char *info_profile="disabled";
static unsigned panel_width,panel_height,panel_aspect,evf_width,evf_height,evf_aspect;
static unsigned long long generation;
module_param(ui_memory_only,int,0400);
module_param(profile,charp,0400);
module_param(generation,ullong,0400);
module_param(public_owner,int,0400);
module_param(info_profile,charp,0400);
module_param(panel_width,uint,0400);
module_param(panel_height,uint,0400);
module_param(panel_aspect,uint,0400);
module_param(evf_width,uint,0400);
module_param(evf_height,uint,0400);
module_param(evf_aspect,uint,0400);
MODULE_PARM_DESC(info_profile,"disabled or virtual-vdf-info-v1; explicit owned geometry/aspect, no physical or ready claim");
MODULE_PARM_DESC(profile,"Required display-control-ui-v1; finite policies only");
MODULE_PARM_DESC(generation,"Required nonzero instance generation; no reset/unload");
MODULE_PARM_DESC(public_owner,"0: exported router target; 1: exclusive standalone public owner");
static struct dc_state state;
static DEFINE_MUTEX(state_lock);
static atomic_t reentry_fault=ATOMIC_INIT(0);
static unsigned long transaction_task;
static struct task_struct *pinned_leader;
static bool available,registered;
static unsigned hashed_assets;

static struct dc_actor live_actor(void)
{
    struct dc_actor a={0}; struct task_struct *leader=READ_ONCE(current->group_leader);
    char name[TASK_COMM_LEN]; unsigned i;
    if (!current->mm || !leader) return a;
    a.tgid=READ_ONCE(current->tgid); a.start_time=READ_ONCE(leader->start_time);
    a.start_boottime=READ_ONCE(leader->start_boottime); a.exec_id=READ_ONCE(leader->self_exec_id);
    a.leader_cookie=(unsigned long)leader; a.mm_cookie=(unsigned long)READ_ONCE(current->mm);
    for (i=0;i<sizeof(name);i++) name[i]=READ_ONCE(leader->comm[i]);
    name[sizeof(name)-1]=0; a.is_im=!strcmp(name,"im.elf") || !strcmp(name,"im");
    return a;
}
static int queue(void *ctx,dc_u32 qid,struct dc_queue *q) { return osal_stat_msgq(qid,q); }
static int allocate(void *ctx,dc_u32 qid,void **body,unsigned bytes)
{ return osal_valloc_msg_wait(qid,body,bytes,0); }
static void source(void *ctx,void *body,dc_u32 qid) { osal_set_msg_src(body,qid); }
static int send(void *ctx,dc_u32 qid,void *body) { return osal_snd_msg(qid,body); }
static int release(void *ctx,dc_u32 qid,void *body) { return osal_free_msg(qid,body); }
static int interrupted(void *ctx) { return atomic_read(&reentry_fault)!=0; }
static const struct dc_ops ops={queue,allocate,source,send,release,interrupted};
static int receive(int sync,u32 qid,void *body)
{
    struct dc_actor actor; struct dc_record r; int bytes,rc; u32 src;
    /* Public is bus-wide. Unknown endpoints do not read metadata, lock, or poison display. */
    if (!dc_endpoint_supported(qid) || !READ_ONCE(available)) return DC_BAD;
    if (READ_ONCE(transaction_task)==(unsigned long)current) {
        atomic_set(&reentry_fault,1); return DC_BUSY;
    }
    if (in_atomic() || irqs_disabled()) return DC_BUSY;
    mutex_lock(&state_lock);
    WRITE_ONCE(transaction_task,(unsigned long)current);
    actor=live_actor(); bytes=body ? osal_msg_size(body) : 0;
    src=body && bytes>0 ? osal_get_msg_src(body) : 0;
    rc=dc_dispatch(&state,&actor,sync,qid,src,body,bytes,&ops,NULL);
    if ((state.owner_bound || state.uncertain) && !pinned_leader) {
        /* One resident sender generation: retain only its actual live leader, never a saved cookie. */
        pinned_leader=READ_ONCE(current->group_leader); get_task_struct(pinned_leader);
    }
    r=state.last;
    if (!state.uncertain) atomic_set(&reentry_fault,0);
    WRITE_ONCE(transaction_task,0);
    mutex_unlock(&state_lock);
    pr_info("M5_DISPLAY_CONTROL seq=%llu generation=%llu qid=%#x source=%#x ptr=%px size=%d raw=%*phN "
            "tgid=%u tid=%u transport_sync=%d rc=%d committed=%u published=%u reply=%px req_owner=%u "
            "reply_owner=%u alloc=%d send=%d reqfree=%d replyfree=%d rollback=%u "
            "value_slot=%u value_scalar=%#x value_readback_rc=%d physical_LCD=0 HDMI=0 frames=0\n",
            (unsigned long long)r.sequence,(unsigned long long)r.generation,qid,src,body,bytes,r.raw_bytes,r.raw,
            actor.tgid,READ_ONCE(current->pid),sync,rc,r.committed,r.published,(void *)(unsigned long)r.reply,
            r.request_owner,r.reply_owner,r.allocate_rc,r.send_rc,r.request_free_rc,r.reply_free_rc,r.rollback,
            r.value_slot,r.value_scalar,r.value_readback_rc);
    return rc;
}
int a7m5_display_control_send(u32 qid,void *body) { return receive(0,qid,body); }
int a7m5_display_control_sync_send(u32 qid,void *body)
{ /* Borrowed buffers need not carry an OSAL allocation header. Never inspect/free them. */
    return DC_BAD;
}
EXPORT_SYMBOL(a7m5_display_control_send);
EXPORT_SYMBOL(a7m5_display_control_sync_send);
static const struct dc_public_ops public_ops={a7m5_display_control_send,a7m5_display_control_sync_send};

struct diagnostic { char text[16384]; size_t bytes; };
static int diagnostic_open(struct inode *inode,struct file *file)
{
    struct diagnostic *d; struct dc_record *r; unsigned i;
    if ((file->f_flags&O_ACCMODE)!=O_RDONLY) return -EPERM;
    d=kmalloc(sizeof(*d),GFP_KERNEL); if (!d) return -ENOMEM;
    mutex_lock(&state_lock); r=&state.last;
    d->bytes=scnprintf(d->text,sizeof(d->text),
        "profile=%s generation=%llu available=%u public_registered=%u owner_bound=%u leader_pinned=%u "
        "tgid=%u start=%llu boottime=%llu exec=%llu leader=%#llx mm=%#llx pending=%u uncertain=%u "
        "main_source=%#x requests=%llu commits=%llu replies=%llu request_frees=%llu reply_frees=%llu "
        "rejected=%llu last_seq=%llu last_error=%d last_command=%#x last_raw=%*phN "
        "last_request=%px last_reply=%px last_request_owner=%u last_reply_owner=%u "
        "first_failure_seq=%llu first_failure_error=%d retained_request=%px retained_reply=%px "
        "files_hashed=%u queue_generation_pin=0 running_kernel_attested=0 loaded_text_attested=0 "
        "native_AP_verified=0 physical_LCD=0 physical_HDMI=0 connected=0 ready=0 scanout=0 frames=0\n",
        DC_PROFILE,(unsigned long long)state.generation,available,registered,state.owner_bound,!!pinned_leader,
        state.owner.tgid,(unsigned long long)state.owner.start_time,(unsigned long long)state.owner.start_boottime,
        (unsigned long long)state.owner.exec_id,(unsigned long long)state.owner.leader_cookie,
        (unsigned long long)state.owner.mm_cookie,state.pending,state.uncertain,state.main_source,
        (unsigned long long)state.requests,(unsigned long long)state.commits,(unsigned long long)state.replies,
        (unsigned long long)state.request_frees,(unsigned long long)state.reply_frees,(unsigned long long)state.rejected,
        (unsigned long long)r->sequence,r->error,r->command,r->raw_bytes,r->raw,
        (void *)(unsigned long)r->request,(void *)(unsigned long)r->reply,r->request_owner,r->reply_owner,
        (unsigned long long)state.first_failure.sequence,state.first_failure.error,
        (void *)(unsigned long)state.first_failure.request,(void *)(unsigned long)state.first_failure.reply,hashed_assets);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "info_profile=%s info_source_configured=%u panel_width=%u panel_height=%u panel_aspect=%u "
        "evf_width=%u evf_height=%u evf_aspect=%u source_generation=%llu factory_values=0 original_frame_geometry_verified=0\n",
        info_profile,state.values[DC_DEVICE_INFO_0165].known,panel_width,panel_height,panel_aspect,
        evf_width,evf_height,evf_aspect,generation);
    for (i=0;i<DC_SLOTS;i++) {
        struct dc_value v={0}; int rc=dc_readback(&state,i,&v);
        d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
            "slot=%u known=%u revision=%llu bytes=%u readback_rc=%d scalar=%#x payload=%*phN\n",
            i,v.known,(unsigned long long)v.revision,v.bytes,rc,v.scalar,v.bytes,v.payload);
    }
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "async_gate_known=%u async_gate_u32=%#x async_gate_source=%#x async_gate_generation=%llu "
        "async_gate_revision=%llu layout_known=%u layout_active=%u layout_bytes=%u layout_records=%u "
        "layout_generation=%llu layout_revision=%llu layout_dirty_pending=%u "
        "layout_input_bytes=%u layout_converted_bytes=%u downstream_applied=0\n",
        state.async_gate.known,state.async_gate.gate,state.async_gate.saved_source,state.async_gate.generation,
        state.async_gate.revision,state.layout_options.known,state.layout_options.active,state.layout_options.bytes,
        state.layout_options.records,state.layout_options.generation,state.layout_options.revision,
        state.layout_options.dirty_pending,state.layout_options.last_input_bytes,state.layout_options.converted_bytes);
    if (state.layout_options.known && state.layout_options.active<2 &&
        state.layout_options.bytes==DC_LAYOUT_BYTES && state.layout_options.records==DC_LAYOUT_RECORDS &&
        state.layout_options.generation==state.generation && d->bytes+2*DC_LAYOUT_BYTES+40<sizeof(d->text)) {
        const unsigned char *data=state.layout_options.bank[state.layout_options.active];
        d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,"layout_active_raw768=");
        /* Kernel %%ph output is limited to64B; emit the actual complete owned bank. */
        for (i=0;i<DC_LAYOUT_BYTES;i++) {
            d->text[d->bytes++]="0123456789abcdef"[data[i]>>4];
            d->text[d->bytes++]="0123456789abcdef"[data[i]&15];
        }
        d->text[d->bytes++]='\n';
    }
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "software_field_active=%u software_field_revision=%u software_field_pending=%u virtual=1 not_Sony_data=1 physical_apply=0\n",
        state.fields.active,state.fields.revision,state.fields.pending);
    if(state.fields.active<2)for(i=0;i<DC_FIELD_BYTES;i+=4) {
        const struct dc_field_bank *b=&state.fields.bank[state.fields.active];
        unsigned mask=b->known[i]|(b->known[i+1]<<1)|(b->known[i+2]<<2)|(b->known[i+3]<<3);
        if(mask)d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
            "software_field_offset=%#x known_mask=%#x value=%4phN\n",i,mask,b->value+i);
    }
    mutex_unlock(&state_lock); file->private_data=d; return 0;
}
static ssize_t diagnostic_read(struct file *file,char __user *out,size_t bytes,loff_t *at)
{ struct diagnostic *d=file->private_data; return simple_read_from_buffer(out,bytes,at,d->text,d->bytes); }
static int diagnostic_close(struct inode *inode,struct file *file) { kfree(file->private_data); return 0; }
static const struct file_operations diagnostic_ops={
    .owner=THIS_MODULE,.open=diagnostic_open,.read=diagnostic_read,.release=diagnostic_close,.llseek=no_llseek
};
static struct miscdevice diagnostic_device={
    .minor=MISC_DYNAMIC_MINOR,.name="a7m5-display-control-state",.fops=&diagnostic_ops,.mode=0400
};
static int hash_asset(const struct dc_asset *asset,unsigned char *buffer)
{
    struct file *file; struct sha256_state hash; unsigned char digest[32],extra;
    loff_t at=0; ssize_t n; int rc=0;
    file=filp_open(asset->path,O_RDONLY|O_NOFOLLOW,0); if (IS_ERR(file)) return PTR_ERR(file);
    if (!S_ISREG(file_inode(file)->i_mode) || i_size_read(file_inode(file))!=asset->bytes) { rc=-EINVAL; goto done; }
    sha256_init(&hash);
    while (at<asset->bytes) {
        size_t count=asset->bytes-at<4096 ? (size_t)(asset->bytes-at) : 4096;
        n=kernel_read(file,buffer,count,&at);
        if (n<=0 || n>count) { rc=n<0 ? (int)n : -EIO; goto done; }
        sha256_update(&hash,buffer,(unsigned)n);
    }
    n=kernel_read(file,&extra,1,&at); if (n) { rc=n<0 ? (int)n : -EFBIG; goto done; }
    sha256_final(&hash,digest); if (memcmp(digest,asset->digest,32)) rc=-EINVAL;
done:
    filp_close(file,NULL); return rc;
}
static int runtime_assets(void)
{
    struct file *file; unsigned char *buffer; loff_t at=0; ssize_t n; unsigned i; int rc=0;
    file=filp_open("/proc/sys/kernel/osrelease",O_RDONLY|O_NOFOLLOW,0); if (IS_ERR(file)) return PTR_ERR(file);
    if (file_inode(file)->i_sb->s_magic!=PROC_SUPER_MAGIC) { filp_close(file,NULL); return -ENODEV; }
    buffer=kmalloc(4096,GFP_KERNEL); if (!buffer) { filp_close(file,NULL); return -ENOMEM; }
    n=kernel_read(file,buffer,4096,&at); filp_close(file,NULL);
    if (n!=sizeof(UTS_RELEASE) || memcmp(buffer,UTS_RELEASE,strlen(UTS_RELEASE)) ||
        buffer[strlen(UTS_RELEASE)]!='\n') { rc=-EINVAL; goto done; }
    for (i=0;i<ARRAY_SIZE(dc_assets);i++) {
        rc=hash_asset(&dc_assets[i],buffer);
        if (rc) { pr_err("M5_DISPLAY_CONTROL_ASSET path=%s rc=%d\n",dc_assets[i].path,rc); goto done; }
        hashed_assets++;
    }
done:
    kfree(buffer); return rc;
}
static int __init display_init(void)
{
    const void *model; int bytes,rc;
    BUILD_BUG_ON(BITS_PER_LONG!=64);
    BUILD_BUG_ON(sizeof(struct dc_public_ops)!=16);
    BUILD_BUG_ON(sizeof(struct dc_queue)!=16);
    if (!dc_parameters_valid(ui_memory_only,profile) || !generation || (public_owner!=0 && public_owner!=1) ||
        !info_profile || (strcmp(info_profile,"disabled") && strcmp(info_profile,DC_INFO_PROFILE))) return -EINVAL;
    if (!strcmp(info_profile,"disabled") &&
        (panel_width || panel_height || panel_aspect || evf_width || evf_height || evf_aspect)) return -EINVAL;
    if (!of_root) return -ENODEV;
    model=of_get_property(of_root,"model",&bytes);
    if (!model || bytes!=sizeof(DC_DT_MODEL) || memcmp(model,DC_DT_MODEL,sizeof(DC_DT_MODEL))) return -ENODEV;
    rc=runtime_assets(); if (rc) return rc;
    rc=dc_initialize(&state,generation); if (rc) return rc;
    if (!strcmp(info_profile,DC_INFO_PROFILE)) {
        struct dc_device_info info={panel_width,panel_height,panel_aspect,evf_width,evf_height,evf_aspect};
        rc=dc_device_info_configure(&state,generation,&info);
        if (rc) return -EINVAL;
    }
    rc=misc_register(&diagnostic_device); if (rc) return rc;
    __module_get(THIS_MODULE);
    WRITE_ONCE(available,true);
    if (public_owner) {
        rc=osal_reg_public(&public_ops);
        if (rc) {
            WRITE_ONCE(available,false); module_put(THIS_MODULE);
            misc_deregister(&diagnostic_device); return rc;
        }
        registered=true;
    }
    pr_info("M5_DISPLAY_CONTROL_REGISTERED profile=%s generation=%llu public_owner=%u files=%u "
            "permanent_self_pin=1 geometry=unknown physical_LCD=0 physical_HDMI=0 frames=0\n",
            DC_PROFILE,generation,registered,hashed_assets);
    pr_info("M5_DISPLAY_INFO_SOURCE profile=%s configured=%u panel=%ux%u aspect=%u evf=%ux%u aspect=%u generation=%llu "
            "virtual_configuration=1 factory_values=0 physical=0 ready_claim=0\n",info_profile,
            state.values[DC_DEVICE_INFO_0165].known,panel_width,panel_height,panel_aspect,
            evf_width,evf_height,evf_aspect,generation);
    return 0;
}
/* Original public API has no owner/drain lease. Resident until normal isolated VM shutdown. */
module_init(display_init);
MODULE_LICENSE("GPL");
MODULE_VERSION("6");
MODULE_DESCRIPTION("Finite M5 display policies with native OSAL ownership; no scanout");
