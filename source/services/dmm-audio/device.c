// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/mman.h>
#include <linux/of.h>
#include <linux/magic.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/interrupt.h>
#include <linux/random.h>
#include <linux/slab.h>
#include <crypto/sha2.h>
#include <generated/utsrelease.h>
#include "core.h"
#include "native_abi.h"
#include "assets_generated.h"

static int isolated_only;
static char *model_tag;
module_param(isolated_only,int,0400);
module_param(model_tag,charp,0400);
MODULE_PARM_DESC(isolated_only,"Required 1: explicitly isolated functional audio allocator");
MODULE_PARM_DESC(model_tag,"Required functional-audio-unit063a-v1; real allocation/query only, no DMA or playback");
static struct da_state state;
static DEFINE_MUTEX(lock);
static unsigned long transaction_task;
static atomic_t reentry=ATOMIC_INIT(0);
static unsigned vmas[DA_SLOTS],assets_hashed;
static bool service_ready;
static void *ddr_backing;
static u64 ddr_base;
static struct da_span initrd_span;
static struct miscdevice audio_device;
static const struct file_operations audio_fops;

static struct da_actor live_actor(void)
{
    struct task_struct *leader=READ_ONCE(current->group_leader);
    struct da_actor a={0}; char name[TASK_COMM_LEN]; unsigned i;
    if (!current->mm || !leader) return a;
    a.tgid=READ_ONCE(current->tgid); a.start_time=READ_ONCE(leader->start_time);
    a.start_boottime=READ_ONCE(leader->start_boottime); a.self_exec_id=READ_ONCE(leader->self_exec_id);
    a.leader_cookie=(unsigned long)leader; a.mm_cookie=(unsigned long)READ_ONCE(current->mm);
    for (i=0;i<sizeof(name);i++) name[i]=READ_ONCE(leader->comm[i]);
    name[sizeof(name)-1]=0; a.is_im=!strcmp(name,"im") || !strcmp(name,"im.elf"); return a;
}
static int enter(void)
{
    if (in_atomic() || irqs_disabled() || READ_ONCE(transaction_task)==(unsigned long)current) {
        atomic_set(&reentry,1); return DA_BUSY;
    }
    mutex_lock(&lock); WRITE_ONCE(transaction_task,(unsigned long)current);
    if (atomic_read(&reentry)) state.stopped=1;
    return 0;
}
static int leave(int rc)
{
    if (atomic_read(&reentry)) { state.stopped=1; if (!rc) rc=DA_STOPPED; }
    WRITE_ONCE(transaction_task,0); mutex_unlock(&lock); return rc;
}
static int map_backing(void *unused,u64 physical,size_t bytes,void **view)
{
    u64 offset;
    (void)unused;
    if (!view || !ddr_backing || !state.initialized || state.base!=ddr_base ||
        state.span_bytes!=DA_RESERVED || bytes!=DA_VIEW || physical<state.base) return -EINVAL;
    offset=physical-state.base;
    if (offset>state.span_bytes-DA_VIEW || offset%DA_VIEW) return -EINVAL;
    *view=(unsigned char *)ddr_backing+(size_t)offset; return 0;
}
static int unmap_backing(void *unused,void *view,size_t bytes)
{
    unsigned i;
    (void)unused;
    if (!ddr_backing || !view || bytes!=DA_VIEW) return -EINVAL;
    for (i=0;i<DA_SLOTS;i++) if (view==(unsigned char *)ddr_backing+i*DA_VIEW) {
        if (state.slot[i].view!=view) return -EINVAL;
        return vmas[i] ? -EBUSY : 0;
    }
    return -EINVAL;
}
static int queue(void *unused,u32 qid,struct da_queue *q) { return osal_stat_msgq(qid,q); }
static int allocate(void *unused,u32 qid,void **body,unsigned bytes)
{ return osal_valloc_msg_wait(qid,body,bytes,0); }
static void source(void *unused,void *body,u32 qid) { osal_set_msg_src(body,qid); }
static int send(void *unused,u32 qid,void *body) { return osal_snd_msg(qid,body); }
static int release(void *unused,u32 qid,void *body) { return osal_free_msg(qid,body); }
static int interrupted(void *context)
{
    const struct da_guard *guard=context;
    return atomic_read(&reentry) || (guard && guard->interrupted && guard->interrupted(guard->context));
}
static const struct da_ops ops={map_backing,unmap_backing,queue,allocate,source,send,release,interrupted};

int a7m5_dmm_audio_claim(struct da_lease *out)
{
    struct da_actor a=live_actor(); int rc=enter(); if (rc) return rc;
    rc=da_claim(&state,&a,&ops,NULL,out); smp_wmb(); return leave(rc);
}
EXPORT_SYMBOL(a7m5_dmm_audio_claim);
int a7m5_dmm_audio_read(const struct da_lease *l,u64 offset,void *out,size_t bytes)
{
    struct da_actor a=live_actor(); int rc=enter(); if (rc) return rc;
    smp_rmb(); rc=da_read(&state,&a,l,offset,out,bytes); return leave(rc);
}
EXPORT_SYMBOL(a7m5_dmm_audio_read);
int a7m5_dmm_audio_write(const struct da_lease *l,u64 offset,const void *in,size_t bytes)
{
    struct da_actor a=live_actor(); int rc=enter(); if (rc) return rc;
    rc=da_write(&state,&a,l,offset,in,bytes); smp_wmb(); return leave(rc);
}
EXPORT_SYMBOL(a7m5_dmm_audio_write);
int a7m5_dmm_audio_release_unpublished(const struct da_lease *l)
{
    struct da_actor a=live_actor(); int rc=enter(); if (rc) return rc;
    rc=da_release_unpublished(&state,&a,l,&ops,NULL); return leave(rc);
}
EXPORT_SYMBOL(a7m5_dmm_audio_release_unpublished);
int a7m5_dmm_audio_identity(struct da_identity *out)
{
    struct da_identity id={0}; int rc;
    if (!out) return DA_BAD;
    rc=enter(); if (rc) return rc;
    if (!service_ready || !state.initialized || state.stopped) return leave(DA_STOPPED);
    id.abi=DA_ABI; id.size=sizeof(id); id.instance=state.instance;
    id.physical=state.base; id.span_bytes=state.span_bytes;
    id.wire_bytes=DA_BYTES; id.owned_bytes=DA_VIEW; id.slots=DA_SLOTS; id.flags=DA_ID_READY;
    memcpy(id.model,DA_MODEL,sizeof(DA_MODEL)); *out=id; return leave(0);
}
EXPORT_SYMBOL(a7m5_dmm_audio_identity);
int a7m5_dmm_audio_transport(const struct da_actor *expected,int sync,u32 qid,u32 src,void *body,int bytes,
                            struct da_record *out,const struct da_guard *guard)
{
    struct da_actor a=live_actor(); int observed,rc; u32 observed_source;
    if (!out) return DA_BAD;
    memset(out,0,sizeof(*out));
    rc=enter(); if (rc) return rc;
    observed=body ? osal_msg_size(body) : 0;
    observed_source=body && observed>0 ? osal_get_msg_src(body) : 0;
    if (!service_ready || !da_actor_equal(expected,&a) || bytes!=observed || src!=observed_source)
        rc=da_refuse(&state,&a,sync,qid,observed_source,body,observed,DA_BAD);
    else
        rc=da_native_dispatch(&state,&a,sync,qid,src,body,bytes,&ops,(void *)guard);
    *out=state.last; rc=leave(rc);
    pr_info("M5_DMM_AUDIO_REQUEST seq=%llu qid=%#x source=%#x bytes=%d raw=%*phN tgid=%u tid=%u rc=%d "
            "request=%px reply=%px published=%u req_owner=%u reply_owner=%u handle=%#x instance=%llu serial=%llu "
            "physical=%#llx wire_bytes=%#x alloc=%d send=%d reqfree=%d replyfree=%d unmap=%d DMA=0 codec=0 playback=0\n",
            out->sequence,qid,src,bytes,out->raw_bytes,out->raw,a.tgid,READ_ONCE(current->pid),rc,body,
            (void *)(unsigned long)out->reply_pointer,out->published,out->request_owner,out->reply_owner,
            out->lease.handle,out->lease.instance,out->lease.serial,out->lease.physical,DA_BYTES,
            out->allocate_rc,out->send_rc,out->request_free_rc,out->reply_free_rc,out->unmap_rc);
    return rc;
}
EXPORT_SYMBOL(a7m5_dmm_audio_transport);
static int receive(int sync,u32 qid,void *body)
{
    struct da_actor a=live_actor(); struct da_record r;
    int bytes; u32 src;
    if (qid!=DA_QID) return DA_BAD;
    bytes=body ? osal_msg_size(body) : 0;
    src=body && bytes>0 ? osal_get_msg_src(body) : 0;
    return a7m5_dmm_audio_transport(&a,sync,qid,src,body,bytes,&r,NULL);
}
int a7m5_dmm_audio_send(u32 qid,void *body) { return receive(0,qid,body); }
EXPORT_SYMBOL(a7m5_dmm_audio_send);
int a7m5_dmm_audio_sync_send(u32 qid,void *body) { return receive(1,qid,body); }
EXPORT_SYMBOL(a7m5_dmm_audio_sync_send);

static void vma_open(struct vm_area_struct *vma)
{
    unsigned slot=(unsigned long)vma->vm_private_data;
    mutex_lock(&lock); vmas[slot]++; mutex_unlock(&lock);
}
static void vma_close(struct vm_area_struct *vma)
{
    unsigned slot=(unsigned long)vma->vm_private_data;
    mutex_lock(&lock); if (WARN_ON_ONCE(!vmas[slot])) state.stopped=1; else vmas[slot]--; mutex_unlock(&lock);
}
static int vma_remap(struct vm_area_struct *vma) { return -EINVAL; }
static int vma_protect(struct vm_area_struct *vma,unsigned long begin,unsigned long end,unsigned long flags)
{
    struct da_actor a=live_actor(); int rc;
    mutex_lock(&lock);
    rc=da_actor_equal(&state.actor,&a) &&
       (flags&(VM_READ|VM_WRITE|VM_EXEC))==(VM_READ|VM_WRITE) ? 0 : -EPERM;
    mutex_unlock(&lock); return rc;
}
static const struct vm_operations_struct vma_ops={.open=vma_open,.close=vma_close,.mremap=vma_remap,.mprotect=vma_protect};
static int audio_mmap(struct file *file,struct vm_area_struct *vma)
{
    struct da_actor a=live_actor(); u64 physical=(u64)vma->vm_pgoff<<PAGE_SHIFT;
    void *view;
    unsigned i; int rc=enter(); if (rc) return rc;
    rc=-EPERM;
    if (!service_ready || !ddr_backing || state.stopped || file->f_op!=&audio_fops || vma->vm_file!=file ||
        (file->f_flags&O_ACCMODE)!=O_RDWR || !(file->f_flags&O_SYNC) ||
        !da_actor_equal(&state.actor,&a) || vma->vm_end-vma->vm_start!=DA_VIEW ||
        (vma->vm_flags&(VM_READ|VM_WRITE|VM_EXEC|VM_SHARED))!=(VM_READ|VM_WRITE|VM_SHARED) ||
        (vma->vm_flags&(VM_GROWSDOWN|VM_GROWSUP|VM_HUGETLB|VM_LOCKED))) goto done;
    for (i=0;i<DA_SLOTS;i++) if (state.slot[i].active && state.slot[i].lease.physical==physical) break;
    if (i==DA_SLOTS || vma->vm_pgoff!=(physical>>PAGE_SHIFT) ||
        da_resolve(&state,&a,&state.slot[i].lease,0,DA_VIEW,&view) ||
        view!=(unsigned char *)ddr_backing+i*DA_VIEW || physical!=state.base+(u64)i*DA_VIEW) goto done;
    vma->vm_flags|=VM_DONTCOPY|VM_DONTEXPAND|VM_DONTDUMP|VM_IO|VM_PFNMAP;
    vma->vm_flags&=~VM_MAYEXEC; vma->vm_page_prot=vm_get_page_prot(vma->vm_flags);
    rc=remap_pfn_range(vma,vma->vm_start,physical>>PAGE_SHIFT,DA_VIEW,vma->vm_page_prot);
    if (!rc) { vmas[i]++; vma->vm_private_data=(void *)(unsigned long)i; vma->vm_ops=&vma_ops; }
done:
    return leave(rc);
}
static ssize_t audio_read(struct file *file,char __user *out,size_t bytes,loff_t *position)
{
    char text[1400]; int length,rc=enter(); if (rc) return rc;
    length=scnprintf(text,sizeof(text),
        "model=%s abi=3 instance=%llu owned_base=%#llx span_bytes=%#llx extent_bytes=%#x "
        "owned_page_bytes=%#x pcm_extra=%#x mode=0 slots=2 active=%u/%u handles=%#x/%#x vmas=%u/%u "
        "stopped=%u requests=%llu rejected=%llu last_error=%d retained_request=%#llx "
        "assets_hashed=%u owned_pages=1 reserved_pages=0 system_ram_claim=0 cached_views=1 public_registration=0 "
        "native_allocator_enabled=1 native_query_enabled=1 DMA=0 playback=0 "
        "native_ap_source_span=0 native_cp_sound_consumer=0 native_runtime_verified=0 "
        "physical_asic_verified=0 codec_verified=0 gui_pixels=0 unload_supported=0\n",
        DA_MODEL,state.instance,state.base,state.span_bytes,DA_BYTES,DA_VIEW,DA_EXTRA,
        state.slot[0].active,state.slot[1].active,state.slot[0].lease.handle,state.slot[1].lease.handle,vmas[0],vmas[1],
        state.stopped,state.requests,state.rejected,state.last.error,state.first_failure.request_pointer,assets_hashed);
    leave(0); return simple_read_from_buffer(out,bytes,position,text,length);
}
static const struct file_operations audio_fops={.owner=THIS_MODULE,.read=audio_read,.mmap=audio_mmap,.llseek=no_llseek};
static struct miscdevice audio_device={.minor=MISC_DYNAMIC_MINOR,.name="a7m5-dmm-audio",.fops=&audio_fops,.mode=0600};

static int hash_asset(const struct da_asset *asset,unsigned char *buffer)
{
    struct file *f; struct sha256_state h; u8 digest[SHA256_DIGEST_SIZE],extra;
    loff_t at=0; ssize_t n; int rc=0;
    f=filp_open(asset->guest,O_RDONLY|O_NOFOLLOW,0); if (IS_ERR(f)) return PTR_ERR(f);
    if (!S_ISREG(file_inode(f)->i_mode) || i_size_read(file_inode(f))!=asset->bytes) { rc=-EINVAL; goto done; }
    sha256_init(&h);
    while (at<asset->bytes) {
        size_t count=min_t(u64,4096,asset->bytes-at);
        n=kernel_read(f,buffer,count,&at); if (n<=0 || n>count) { rc=n<0 ? n : -EIO; goto done; }
        sha256_update(&h,buffer,n);
    }
    n=kernel_read(f,&extra,1,&at); if (n) { rc=n<0 ? n : -EFBIG; goto done; }
    sha256_final(&h,digest); if (memcmp(digest,asset->digest,sizeof(digest))) rc=-EINVAL;
done:
    filp_close(f,NULL); return rc;
}
static int init_rc(const char *stage,int rc)
{
    pr_info("M5_DMM_AUDIO_INIT stage=%s rc=%d\n",stage,rc); return rc;
}
static int runtime_assets(void)
{
    unsigned char *buffer=kmalloc(4096,GFP_KERNEL); unsigned i; int rc=0;
    struct file *f; loff_t at=0; ssize_t n;
    assets_hashed=0;
    if (!buffer) return -ENOMEM;
    f=filp_open("/proc/sys/kernel/osrelease",O_RDONLY|O_NOFOLLOW,0);
    if (IS_ERR(f)) { kfree(buffer); return PTR_ERR(f); }
    if (file_inode(f)->i_sb->s_magic!=PROC_SUPER_MAGIC) { filp_close(f,NULL); kfree(buffer); return -ENODEV; }
    n=kernel_read(f,buffer,4096,&at); filp_close(f,NULL);
    if (n!=sizeof(UTS_RELEASE) || memcmp(buffer,UTS_RELEASE,sizeof(UTS_RELEASE)-1) ||
        buffer[sizeof(UTS_RELEASE)-1]!='\n') { kfree(buffer); return -EINVAL; }
    init_rc("kernel-release",0);
    for (i=0;i<ARRAY_SIZE(da_assets);i++) {
        rc=hash_asset(&da_assets[i],buffer);
        pr_info("M5_DMM_AUDIO_ASSET index=%u path=%s bytes=%llu rc=%d\n",i,da_assets[i].guest,da_assets[i].bytes,rc);
        if (rc) break;
        assets_hashed++;
    }
    kfree(buffer); return rc;
}
static int machine_guard(void)
{
    struct device_node *memory; const void *data;
    __be32 expected[4]={cpu_to_be32(2),0,cpu_to_be32(1),0}; int bytes,rc=-ENODEV;
    if (!of_root || !of_chosen) return init_rc("dt-root-chosen",-ENODEV);
    data=of_get_property(of_root,"model",&bytes);
    if (!data || bytes!=sizeof(DA_DT_MODEL) || memcmp(data,DA_DT_MODEL,bytes)) return init_rc("dt-model",-ENODEV);
    init_rc("dt-model",0);
    memory=of_find_node_by_path("/memory@200000000"); if (!memory) return init_rc("dt-memory-node",-ENODEV);
    data=of_get_property(memory,"reg",&bytes);
    if (data && bytes==sizeof(expected) && !memcmp(data,expected,bytes)) rc=0;
    of_node_put(memory); init_rc("dt-memory-reg",rc); if (rc) return rc;
    {
        __be64 raw; u64 initrd_begin,initrd_end;
        data=of_get_property(of_chosen,"linux,initrd-start",&bytes);
        if (!data || bytes!=sizeof(raw)) return init_rc("dt-initrd-start",-ENODEV);
        memcpy(&raw,data,sizeof(raw)); initrd_begin=be64_to_cpu(raw);
        data=of_get_property(of_chosen,"linux,initrd-end",&bytes);
        if (!data || bytes!=sizeof(raw)) return init_rc("dt-initrd-end",-ENODEV);
        memcpy(&raw,data,sizeof(raw)); initrd_end=be64_to_cpu(raw);
        rc=initrd_begin>=initrd_end || initrd_begin<DA_DDR_BEGIN || initrd_end>DA_DDR_END ? -EINVAL : 0;
        pr_info("M5_DMM_AUDIO_INITRD start=%#llx end=%#llx rc=%d\n",initrd_begin,initrd_end,rc);
        if (rc) return rc;
        initrd_span=(struct da_span){initrd_begin,initrd_end-initrd_begin};
    }
    return 0;
}
static int allocate_backing(void)
{
    unsigned long first,pfn; unsigned i,j;
    ddr_backing=alloc_pages_exact(DA_RESERVED,GFP_KERNEL|__GFP_ZERO);
    if (!ddr_backing) return init_rc("owned-allocation",-ENOMEM);
    first=page_to_pfn(virt_to_page(ddr_backing));
    if (((unsigned long)ddr_backing&(PAGE_SIZE-1)) || first>(~0ULL>>PAGE_SHIFT))
        return init_rc("owned-base",-EINVAL);
    ddr_base=(u64)first<<PAGE_SHIFT;
    /* The allocator may reuse initrd pages after rootfs unpacking; validate their current ownership below. */
    if (da_layout_valid(ddr_base,DA_RESERVED,NULL,0)) return init_rc("owned-ddr-span",-ERANGE);
    for (i=0;i<DA_RESERVED/PAGE_SIZE;i++) {
        bool present,early,valid,reserved,contiguous;
        pfn=first+i;
        present=pfn_in_present_section(pfn);
        early=present && early_section(__pfn_to_section(pfn));
        valid=early && valid_section(__pfn_to_section(pfn));
        reserved=valid && PageReserved(pfn_to_page(pfn));
        contiguous=valid && virt_to_page((unsigned char *)ddr_backing+i*PAGE_SIZE)==pfn_to_page(pfn);
        if (!valid || reserved || !contiguous) {
            pr_info("M5_DMM_AUDIO_PAGES pfn=%#lx present=%u early=%u valid=%u reserved=%u contiguous=%u checked=%u rc=%d\n",
                    pfn,present,early,valid,reserved,contiguous,i,-EPERM);
            return -EPERM;
        }
    }
    for (j=0;j<DA_RESERVED;j++) if (READ_ONCE(((unsigned char *)ddr_backing)[j])) {
        pr_info("M5_DMM_AUDIO_ZERO offset=%#x rc=%d\n",j,-EIO); return -EIO;
    }
    pr_info("M5_DMM_AUDIO_PAGES base=%#llx bytes=%#x checked=%u present_early_valid_contiguous=1 "
            "reserved=0 zero_readback_bytes=%#x owned_pages=1 system_ram_claim=0 former_initrd_overlap=%u rc=0\n",
            ddr_base,DA_RESERVED,i,DA_RESERVED,
            ddr_base<initrd_span.physical+initrd_span.bytes && initrd_span.physical<ddr_base+DA_RESERVED);
    return 0;
}
static int __init audio_init(void)
{
    u64 instance; int rc;
    BUILD_BUG_ON(PAGE_SIZE!=4096); BUILD_BUG_ON(BITS_PER_LONG!=64);
    BUILD_BUG_ON(IS_ENABLED(CONFIG_MEMORY_HOTPLUG));
    BUILD_BUG_ON(CONFIG_FORCE_MAX_ZONEORDER!=12);
    BUILD_BUG_ON(sizeof(struct da_public_ops)!=16); BUILD_BUG_ON(sizeof(struct da_queue)!=16);
    rc=isolated_only!=1 || !model_tag || strcmp(model_tag,DA_MODEL) ? -EINVAL : 0;
    init_rc("parameters",rc); if (rc) goto done;
    init_rc("runtime-assets-begin",0);
    rc=runtime_assets(); init_rc("runtime-assets",rc); if (rc) goto done;
    rc=machine_guard(); init_rc("machine-guard",rc); if (rc) goto done;
    rc=allocate_backing(); init_rc("owned-backing",rc); if (rc) goto done;
    get_random_bytes(&instance,sizeof(instance)); rc=instance ? 0 : -EAGAIN;
    init_rc("instance",rc); if (rc) goto done;
    rc=da_initialize(&state,instance,model_tag,0,ddr_base,DA_RESERVED,NULL,0);
    init_rc("allocator-init",rc); if (rc) goto done;
    rc=misc_register(&audio_device); init_rc("misc-register",rc); if (rc) goto done;
    __module_get(THIS_MODULE); service_ready=true;
    pr_info("M5_DMM_AUDIO_ALLOCATOR model=%s abi=3 base=%#llx bytes=%#x owned_pages=1 reserved=0 "
            "system_ram_claim=0 public_registration=0 native_allocator_enabled=1 native_query_enabled=1 "
            "self_pin=1 DMA=0 playback=0\n",DA_MODEL,state.base,DA_RESERVED);
done:
    if (rc && ddr_backing) {
        free_pages_exact(ddr_backing,DA_RESERVED); ddr_backing=NULL;
        pr_info("M5_DMM_AUDIO_PAGES phase=free-issued base=%#llx bytes=%#x api_return=void\n",ddr_base,DA_RESERVED);
    }
    if (rc) { memset(&state,0,sizeof(state)); ddr_base=0; }
    pr_info("M5_DMM_AUDIO_INIT stage=return rc=%d assets_hashed=%u owned_allocation_live=%u misc_registered=%u ready=%u\n",
            rc,assets_hashed,ddr_backing!=NULL,service_ready,service_ready);
    return rc;
}
module_init(audio_init);
/* The public bus has no drain API. Explicit instance residency also pins all mapped leases. */
MODULE_LICENSE("GPL");
MODULE_VERSION("3");
MODULE_DESCRIPTION("Isolated typed unit063a native allocation and extent query; no DMA, codec or playback");
