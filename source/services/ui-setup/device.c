/* SPDX-License-Identifier: GPL-2.0-only */
#ifdef M5_SETUP_DEVICE_HOST
#include "host_kernel.h"
#else
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/of.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/sched/task.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/jiffies.h>
#include <generated/utsrelease.h>
#include <crypto/sha2.h>
#endif
#include "abi.h"
#include "assets_generated.h"

static int ui_memory_only,fields_count,date_count,zone_count;
static char *profile,*clock_model,*locale_profile=A7M5_UI_SETUP_LOCALE_DISABLED;
static char *media_profile=A7M5_UI_SETUP_MEDIA_DISABLED;
static unsigned int locale_summer_name;
static unsigned long long generation;
static unsigned int initial_fields[3],initial_date[16],initial_zone[8];
module_param(ui_memory_only,int,0400);
module_param(profile,charp,0400);
module_param(clock_model,charp,0400);
module_param(locale_profile,charp,0400);
module_param(locale_summer_name,uint,0400);
module_param(media_profile,charp,0400);
MODULE_PARM_DESC(media_profile,"disabled or ui-media-simulated-v1: owned logical config for original software endpoint; no physical media or files");
MODULE_PARM_DESC(locale_profile,"disabled or ui-locale-english-v1: explicit virtual UI values, not Sony bank data");
MODULE_PARM_DESC(locale_summer_name,"Required raw1 (explicit virtual logical0) or raw2 (logical1) when locale enabled; factory/text meanings unknown");
module_param(generation,ullong,0400);
module_param_array(initial_fields,uint,&fields_count,0400);
module_param_array(initial_date,uint,&date_count,0400);
module_param_array(initial_zone,uint,&zone_count,0400);
MODULE_PARM_DESC(initial_fields,"Required 0,0,1: explicit local functional profile, not original bank data");
MODULE_PARM_DESC(initial_date,"Required 16 explicit LE date bytes, valid type0/1, no built-in initial time");
MODULE_PARM_DESC(initial_zone,"Required 8 explicit LE zone bytes, valid type0");
static struct m5_setup_native state;
static unsigned locale_asset_guard_passed,media_asset_guard_passed;
static DEFINE_MUTEX(state_lock);
static struct task_struct *owner_task;
static void *registration;
struct session {
    struct list_head link;
    struct m5_setup_actor actor;
    struct m5_setup_request ticket;
    unsigned armed,called;
};
static LIST_HEAD(sessions);
static unsigned session_count;
static bool published;
static struct m5_setup_actor actor_now(void)
{
    struct task_struct *leader=READ_ONCE(current->group_leader);
    struct m5_setup_actor a={0};
    if (!leader || !current->mm) return a;
    a.tgid=READ_ONCE(current->tgid); a.tid=READ_ONCE(current->pid);
    a.leader=(unsigned long)leader; a.mm=(unsigned long)READ_ONCE(current->mm);
    a.start=READ_ONCE(leader->start_time); a.boot=READ_ONCE(leader->start_boottime);
    a.exec=READ_ONCE(leader->self_exec_id); a.thread_start=READ_ONCE(current->start_time);
    return a;
}
static int mono(void *unused,m5_setup_u64 *out)
{
    u64 ms=jiffies64_to_msecs(get_jiffies_64());
    if (ms>~0ULL/1000000) return -EOVERFLOW;
    *out=ms*1000000; return 0;
}
static int hash_file(const char *path,u64 expected_bytes,const u8 *expected)
{
    struct file *file; struct sha256_state hash;
    u8 *buffer,digest[32],extra; loff_t at=0; ssize_t n; int rc=0;
    file=filp_open(path,O_RDONLY,0);
    if (IS_ERR(file)) return PTR_ERR(file);
    if (!S_ISREG(file_inode(file)->i_mode) || i_size_read(file_inode(file))!=expected_bytes) {
        rc=-EINVAL; goto close;
    }
    buffer=kmalloc(4096,GFP_KERNEL);
    if (!buffer) { rc=-ENOMEM; goto close; }
    sha256_init(&hash);
    while (at<expected_bytes) {
        size_t count=min_t(u64,4096,expected_bytes-at);
        n=kernel_read(file,buffer,count,&at);
        if (n<=0 || n>count) { rc=n<0 ? (int)n:-EIO; goto free; }
        sha256_update(&hash,buffer,(unsigned)n);
    }
    n=kernel_read(file,&extra,1,&at);
    if (n) { rc=n<0 ? (int)n:-EFBIG; goto free; }
    sha256_final(&hash,digest);
    if (memcmp(digest,expected,32)) rc=-EINVAL;
free:
    kfree(buffer);
close:
    filp_close(file,NULL); return rc;
}
static int bind_im(const struct m5_setup_actor *a)
{
    int rc;
    char name[TASK_COMM_LEN]; unsigned i;
    struct task_struct *leader=READ_ONCE(current->group_leader);
    if (state.bound) return m5_setup_actor_equal(&state.owner,a) ? 0:-EPERM;
    if (!leader || !current->mm) return -EPERM;
    for (i=0;i<sizeof(name);i++) name[i]=READ_ONCE(leader->comm[i]);
    name[sizeof(name)-1]=0;
    if (strcmp(name,"im.elf") && strcmp(name,"im")) return -EPERM;
    /* Hash the executing file, not only a comm string or an unrelated on-disk path. */
    rc=hash_file("/proc/self/exe",setup_im_bytes,setup_im_sha);
    if (rc) return rc;
    rc=m5_setup_bind(&state,a,1);
    if (!rc && !owner_task) {
        owner_task=leader; get_task_struct(owner_task);
        /* One bounded permanent task ref; no GPL-only put_task_struct dependency. */
    }
    return rc ? -EPERM:0;
}
static int owner_live(void)
{
    return owner_task && !READ_ONCE(owner_task->exit_state) &&
           !(READ_ONCE(owner_task->flags)&PF_EXITING) &&
           READ_ONCE(owner_task->self_exec_id)==state.owner.exec &&
           (unsigned long)READ_ONCE(owner_task->mm)==state.owner.mm;
}
#include "rm-native.inc"
static void clock_callback(void *body,void *context)
{
    struct m5_setup_actor actor=actor_now();
    struct session *s,*found=NULL;
    int bytes=body ? osal_msg_size(body):0,rc;
    u32 source=body ? osal_get_msg_src(body):~0U;
    mutex_lock(&state_lock);
    list_for_each_entry(s,&sessions,link)
        if (s->armed && s->actor.tid==actor.tid && s->actor.thread_start==actor.thread_start &&
            m5_setup_actor_equal(&s->actor,&actor)) found=s;
    if (found && found->called) found=NULL;
    rc=m5_setup_clock(&state,&actor,A7M5_UI_SETUP_DATE_QID,source,body,
                      bytes>0 ? (size_t)bytes:0,
                      context==&state && owner_live() && found ? &found->ticket:NULL);
    if (found) found->called=1;
    pr_info("M5_UI_SETUP_CLOCK qid=%#x source=%#x bytes=%d tgid=%u tid=%u rc=%d reply=%d admitted=%d revision=%llu\n",
            A7M5_UI_SETUP_DATE_QID,source,bytes,actor.tgid,actor.tid,rc,
            rc ? M5_SETUP_SONY_ERROR:0,found!=NULL,state.setup.revision);
    if (body && bytes==32)
        pr_info("M5_UI_SETUP_CLOCK_RAW %*phN\n",32,body);
    mutex_unlock(&state_lock);
    /* OSAL owns metadata, allocation, copy-back and free. Never touch body[-16..-1]. */
    if (!body || bytes<4) panic("M5 UI setup cannot represent direct-sync error; startup stopped");
}
static int device_open(struct inode *inode,struct file *file)
{
    struct session *s=kzalloc(sizeof(*s),GFP_KERNEL);
    if (!s) return -ENOMEM;
    mutex_lock(&state_lock);
    if (state.fatal || !published || session_count>=64) {
        mutex_unlock(&state_lock); kfree(s); return -ENODEV;
    }
    list_add(&s->link,&sessions); session_count++;
    file->private_data=s;
    mutex_unlock(&state_lock);
    return nonseekable_open(inode,file);
}
static int device_close(struct inode *inode,struct file *file)
{
    struct session *s=file->private_data;
    mutex_lock(&state_lock);
    list_del(&s->link); session_count--;
    mutex_unlock(&state_lock);
    kfree(s); return 0;
}
static long device_ioctl(struct file *file,unsigned int cmd,unsigned long arg)
{
    struct m5_setup_request r;
    struct session *s=file->private_data,*other;
    struct m5_setup_actor a=actor_now();
    struct m5_ui_setup before;
    int rc=0;
    if (cmd!=M5_SETUP_IOCTL) return -ENOTTY;
    if (copy_from_user(&r,(void __user *)arg,sizeof(r))) return -EFAULT;
    if (r.version!=M5_SETUP_ABI || r.reserved || r.generation!=generation) return -EINVAL;
    mutex_lock(&state_lock);
    before=state.setup;
    if (state.fatal || !published) { rc=-EIO; goto done; }
    if (r.operation==M5_SETUP_CLOCK_BEGIN) {
        if (s->armed || r.id || r.bytes!=32 || r.qid!=A7M5_UI_SETUP_DATE_QID || r.source) {
            rc=-EINVAL; goto done;
        }
        list_for_each_entry(other,&sessions,link) if (other->armed && other->actor.tid==a.tid) {
            rc=-EBUSY; goto done;
        }
        rc=bind_im(&a);
        if (rc || !owner_live()) { if (!rc) rc=-ESTALE; goto done; }
        s->actor=a; s->ticket=r; s->armed=1; s->called=0; r.result=0;
    } else if (r.operation==M5_SETUP_CLOCK_END) {
        if (!s->armed || !m5_setup_actor_equal(&s->actor,&a) || s->actor.tid!=a.tid ||
            s->actor.thread_start!=a.thread_start ||
            r.id || r.bytes!=32 || r.qid!=A7M5_UI_SETUP_DATE_QID || r.source) {
            rc=-EPERM; goto done;
        }
        s->armed=0;
        /* Native errors remain native errors; a zero return requires actual callback consumption. */
        if (!r.result && !s->called) { rc=-EPROTO; goto done; }
    } else {
        rc=m5_setup_backup(&state,&r);
        if (rc) { rc=rc==M5_SETUP_UNSUPPORTED ? -ENOENT:-EINVAL; goto done; }
        if (m5_setup_locale_index(r.id)>=0 || m5_setup_media_index(r.id)>=0) {
            rc=bind_im(&a);
            if (rc || !owner_live()) {
                state.setup=before;
                if (!rc) rc=-ESTALE;
                goto done;
            }
        }
    }
    if (copy_to_user((void __user *)arg,&r,sizeof(r))) {
        if (r.operation==M5_SETUP_WRITE) state.setup=before;
        if (r.operation==M5_SETUP_CLOCK_BEGIN) s->armed=0;
        rc=-EFAULT;
    } else if (m5_setup_locale_index(r.id)>=0 &&
               (r.operation==M5_SETUP_READ || r.operation==M5_SETUP_WRITE)) {
        if (r.operation==M5_SETUP_READ) state.locale_reads++;
        else state.locale_writes++;
        pr_info("M5_UI_SETUP_LOCALE_IO locale_profile=%s locale_enabled=%u id=%#x op=%u raw=%u bytes=1 reads=%llu writes=%llu revision=%llu\n",
                locale_profile,state.setup.locale_enabled,r.id,r.operation,(unsigned)r.data[0],
                state.locale_reads,state.locale_writes,state.setup.revision);
    } else if (m5_setup_media_index(r.id)>=0 &&
               (r.operation==M5_SETUP_READ || r.operation==M5_SETUP_MEDIA_READ)) {
        state.media_reads++;
        state.media_bytes+=(unsigned)r.result;
        pr_info("M5_UI_SETUP_MEDIA_IO media_profile=%s id=%#x op=%u copied=%d reads=%llu total_bytes=%llu generation=%llu\n",
                media_profile,r.id,r.operation,r.result,state.media_reads,state.media_bytes,generation);
    }
done:
    mutex_unlock(&state_lock); return rc;
}
static void locale_raw(char *out)
{
    unsigned i;
    for (i=0;i<A7M5_UI_SETUP_LOCALE_COUNT;i++) {
        out[i*2]="0123456789abcdef"[state.setup.locale[i]>>4];
        out[i*2+1]="0123456789abcdef"[state.setup.locale[i]&15];
    }
    out[A7M5_UI_SETUP_LOCALE_COUNT*2]=0;
}
static void media_raw(char *out)
{
    unsigned i;
    for (i=0;i<sizeof(state.setup.media_config);i++) {
        out[i*2]="0123456789abcdef"[state.setup.media_config[i]>>4];
        out[i*2+1]="0123456789abcdef"[state.setup.media_config[i]&15];
    }
    out[sizeof(state.setup.media_config)*2]=0;
}
static ssize_t device_read(struct file *file,char __user *out,size_t count,loff_t *at)
{
    char text[1280],raw[A7M5_UI_SETUP_LOCALE_COUNT*2+1];
    char config[sizeof(state.setup.media_config)*2+1];
    int bytes;
    mutex_lock(&state_lock);
    if (state.fatal || !published) { mutex_unlock(&state_lock); return -EIO; }
    locale_raw(raw);
    bytes=scnprintf(text,sizeof(text),
        "locale_profile=%s locale_enabled=%u locale_count=%u locale_current=%u locale_english=%u locale_summer_name=%u locale_raw_hex=%s locale_asset_guard_expected=%u locale_asset_guard_passed=%u locale_reads=%llu locale_writes=%llu locale_revision=%llu generation=%llu\n",
        locale_profile,state.setup.locale_enabled,state.setup.locale_enabled ? A7M5_UI_SETUP_LOCALE_COUNT:0U,
        (unsigned)state.setup.locale[36],(unsigned)state.setup.locale[0],(unsigned)state.setup.locale[37],raw,
        state.setup.locale_enabled ? (unsigned)ARRAY_SIZE(setup_locale_assets):0U,locale_asset_guard_passed,
        state.locale_reads,state.locale_writes,state.setup.revision,generation);
    media_raw(config);
    bytes+=scnprintf(text+bytes,sizeof(text)-(size_t)bytes,
        "media_profile=%s media_enabled=%u media_cfg_slots=%u media_config_raw_hex=%s media_asset_guard_expected=%u media_asset_guard_passed=%u media_reads=%llu media_bytes=%llu generation=%llu\n",
        media_profile,state.setup.media_enabled,state.setup.media_enabled ? A7M5_UI_SETUP_MEDIA_CONFIGURED_SLOTS:0U,config,
        state.setup.media_enabled ? (unsigned)ARRAY_SIZE(setup_media_assets):0U,media_asset_guard_passed,
        state.media_reads,state.media_bytes,generation);
    if (state.setup.media_empty)
        bytes+=scnprintf(text+bytes,sizeof(text)-(size_t)bytes,
            "rm_empty_registered=%u rm_notify=%#x rm_requests=%u rm_configs=%u rm_notifications=%u rm_request_frees=%u rm_replies=%u rm_rejected=%u virtual=1 physical_media=0 filesystem_ready=0\n",
            rm_registration!=NULL,rm_notify_qid,rm_requests,rm_configs,rm_notifications,rm_request_frees,rm_replies,rm_rejected);
    mutex_unlock(&state_lock);
    return simple_read_from_buffer(out,count,at,text,(size_t)bytes);
}
static const struct file_operations operations={
    .owner=THIS_MODULE,.open=device_open,.release=device_close,.read=device_read,
    .unlocked_ioctl=device_ioctl,.llseek=no_llseek
};
static struct miscdevice device={.minor=MISC_DYNAMIC_MINOR,.name="a7m5-ui-setup",.fops=&operations,.mode=0600};
static int __init setup_init(void)
{
    struct file *original;
    struct m5_setup_queue status={0};
    u8 fields[3],date[16],zone[8];
    char raw[A7M5_UI_SETUP_LOCALE_COUNT*2+1];
    const void *model; int bytes=0,rc; unsigned i;
    BUILD_BUG_ON(sizeof(struct m5_setup_request)!=72);
    BUILD_BUG_ON(sizeof(struct m5_setup_queue)!=16);
    BUILD_BUG_ON(BITS_PER_LONG!=64);
    if (ui_memory_only!=1 || !profile || strcmp(profile,A7M5_UI_SETUP_PROFILE) ||
        !clock_model || strcmp(clock_model,A7M5_UI_SETUP_CLOCK) || !generation ||
        !locale_profile || (strcmp(locale_profile,A7M5_UI_SETUP_LOCALE_DISABLED) &&
                            strcmp(locale_profile,A7M5_UI_SETUP_LOCALE_ENGLISH)) ||
        (!strcmp(locale_profile,A7M5_UI_SETUP_LOCALE_ENGLISH) &&
         locale_summer_name!=1 && locale_summer_name!=2) ||
        !media_profile || (strcmp(media_profile,A7M5_UI_SETUP_MEDIA_DISABLED) &&
                           strcmp(media_profile,A7M5_UI_SETUP_MEDIA_SIMULATED) &&
                           strcmp(media_profile,A7M5_UI_SETUP_MEDIA_EMPTY)) ||
        fields_count!=3 || date_count!=16 || zone_count!=8 ||
        initial_fields[0] || initial_fields[1] || initial_fields[2]!=1) return -EINVAL;
    for (i=0;i<3;i++) fields[i]=initial_fields[i];
    for (i=0;i<16;i++) { if (initial_date[i]>255) return -EINVAL; date[i]=initial_date[i]; }
    for (i=0;i<8;i++) { if (initial_zone[i]>255) return -EINVAL; zone[i]=initial_zone[i]; }
    if (date[12]>1) return -EINVAL;
    if (!of_root) return -ENODEV;
    model=of_get_property(of_root,"model",&bytes);
    if (!model || bytes!=sizeof("A7M5 isolated QEMU bring-up") ||
        memcmp(model,"A7M5 isolated QEMU bring-up",bytes)) return -ENODEV;
    original=filp_open("/sys/module/udate",O_RDONLY|O_DIRECTORY,0);
    if (!IS_ERR(original)) { filp_close(original,NULL); return -EBUSY; }
    if (PTR_ERR(original)!=-ENOENT) return PTR_ERR(original);
    for (i=0;i<ARRAY_SIZE(setup_assets);i++) {
        rc=hash_file(setup_assets[i].path,setup_assets[i].bytes,setup_assets[i].sha);
        if (rc) { pr_err("M5_UI_SETUP_ASSET path=%s rc=%d\n",setup_assets[i].path,rc); return rc; }
    }
    if (!strcmp(locale_profile,A7M5_UI_SETUP_LOCALE_ENGLISH))
        for (i=0;i<ARRAY_SIZE(setup_locale_assets);i++) {
            rc=hash_file(setup_locale_assets[i].path,setup_locale_assets[i].bytes,setup_locale_assets[i].sha);
            if (rc) { pr_err("M5_UI_SETUP_LOCALE_ASSET path=%s rc=%d\n",setup_locale_assets[i].path,rc); return rc; }
            locale_asset_guard_passed++;
        }
    if (strcmp(media_profile,A7M5_UI_SETUP_MEDIA_DISABLED))
        for (i=0;i<ARRAY_SIZE(setup_media_assets);i++) {
            rc=hash_file(setup_media_assets[i].path,setup_media_assets[i].bytes,setup_media_assets[i].sha);
            if (rc) { pr_err("M5_UI_SETUP_MEDIA_ASSET path=%s rc=%d\n",setup_media_assets[i].path,rc); return rc; }
            media_asset_guard_passed++;
        }
    if (!strcmp(media_profile,A7M5_UI_SETUP_MEDIA_EMPTY)) {
        original=filp_open("/sys/module/mcmn_drv",O_RDONLY|O_DIRECTORY,0);
        if (!IS_ERR(original)) { filp_close(original,NULL); return -EBUSY; }
        if (PTR_ERR(original)!=-ENOENT) return PTR_ERR(original);
        for (i=0;i<ARRAY_SIZE(setup_rm_assets);i++) {
            rc=hash_file(setup_rm_assets[i].path,setup_rm_assets[i].bytes,setup_rm_assets[i].sha);
            if (rc) return rc;
        }
    }
    rc=a7m5_ui_setup_init(&state.setup,profile,generation,fields,date,zone,mono,NULL);
    if (rc) return -EINVAL;
    rc=a7m5_ui_setup_locale_init(&state.setup,locale_profile,generation,locale_summer_name);
    if (rc) return -EINVAL;
    rc=a7m5_ui_setup_media_init(&state.setup,media_profile,generation);
    if (rc) return -EINVAL;
    rc=osal_stat_msgq(A7M5_UI_SETUP_DATE_QID,&status);
    if (rc || status.queued || status.async || status.broadcast || status.sync) return -EBUSY;
    if (state.setup.media_empty) {
        rc=osal_stat_msgq(M5_RM_QUEUE,&status);
        if (rc || status.queued || status.async || status.broadcast || status.sync) return -EBUSY;
    }
    rc=misc_register(&device); if (rc) return rc;
    __module_get(THIS_MODULE);
    rc=osal_reg_sync_msg_queue_cb(A7M5_UI_SETUP_DATE_QID,&registration,clock_callback,&state);
    if (rc) { module_put(THIS_MODULE); misc_deregister(&device); return -EBUSY; }
    mutex_lock(&state_lock);
    state.fatal=registration==NULL; published=true;
    mutex_unlock(&state_lock);
    if (state.setup.media_empty && !state.fatal) {
        rc=osal_reg_msg_queue_cb(M5_RM_QUEUE,&rm_registration,rm_callback,&state);
        if (rc || !rm_registration) state.fatal=1;
    }
    /* A published callback can never point into an init-failed/unloaded module. */
    pr_info("M5_UI_SETUP_REGISTERED profile=%s clock=%s generation=%llu qid=%#x ready=%d permanent_self_pin=1 no_unreg=1\n",
            profile,clock_model,generation,A7M5_UI_SETUP_DATE_QID,!state.fatal);
    locale_raw(raw);
    pr_info("M5_UI_SETUP_LOCALE locale_profile=%s locale_enabled=%u locale_count=%u current=%u English=%u summer=%u raw=%s reads=%llu writes=%llu revision=%llu\n",
            locale_profile,state.setup.locale_enabled,
            state.setup.locale_enabled ? A7M5_UI_SETUP_LOCALE_COUNT:0U,
            (unsigned)state.setup.locale[36],(unsigned)state.setup.locale[0],
            (unsigned)state.setup.locale[37],raw,state.locale_reads,state.locale_writes,state.setup.revision);
    return 0;
}
module_init(setup_init);
MODULE_LICENSE("GPL");
MODULE_VERSION("4");
MODULE_DESCRIPTION("Explicit local UI setup and monotonic logical clock; no RTC/notify/bank");
