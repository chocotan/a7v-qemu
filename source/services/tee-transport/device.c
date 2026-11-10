// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/of.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/mm.h>
#include <linux/tee_drv.h>
#include <linux/atomic.h>
#include <asm/io.h>
#include "policy.h"

static char *profile;
static int ui_memory_only;
module_param(profile,charp,0400);
module_param(ui_memory_only,int,0400);
MODULE_PARM_DESC(profile,"Required virtual-tee-unavailable-v1: real contexts/shared RAM, absent Sony TA returns ITEM_NOT_FOUND; no keys or cipher success");
static atomic_long_t allocated=ATOMIC_LONG_INIT(0);
static atomic_t contexts=ATOMIC_INIT(0);
static struct tee_device *device;
struct vtee_owner {
    struct mm_struct *mm;
    unsigned long exec_id;
    u64 start_time;
    pid_t tgid;
};
static int same_owner(struct tee_context *ctx)
{
    struct vtee_owner *owner=ctx->data;
    struct task_struct *leader=current->group_leader;
    return owner && current->mm && leader && current->tgid==owner->tgid &&
        current->mm==owner->mm && leader->start_time==owner->start_time &&
        leader->self_exec_id==owner->exec_id;
}
static void version(struct tee_device *dev,struct tee_ioctl_version_data *out)
{
    memset(out,0,sizeof(*out));
    /* Original client requires the OP-TEE transport ABI, not a physical secure-world claim. */
    out->impl_id=TEE_IMPL_ID_OPTEE; out->impl_caps=0;
    out->gen_caps=TEE_GEN_CAP_GP;
}
static int open_context(struct tee_context *ctx)
{
    struct vtee_owner *owner;
    char comm[TASK_COMM_LEN];
    if (!current->mm || !current->group_leader) return -EPERM;
    get_task_comm(comm,current->group_leader);
    if (strcmp(comm,"im") && strcmp(comm,"im.elf")) return -EPERM;
    if (atomic_inc_return(&contexts)>8) { atomic_dec(&contexts); return -EMFILE; }
    owner=kzalloc(sizeof(*owner),GFP_KERNEL);
    if (!owner) { atomic_dec(&contexts); return -ENOMEM; }
    owner->tgid=current->tgid; owner->mm=current->mm;
    owner->exec_id=current->group_leader->self_exec_id;
    owner->start_time=current->group_leader->start_time; ctx->data=owner;
    pr_info("M5_VTEE_CONTEXT_OPEN tgid=%d contexts=%d virtual=1 Sony_TA=absent\n",owner->tgid,atomic_read(&contexts));
    return 0;
}
static void close_context(struct tee_context *ctx)
{
    kfree(ctx->data); ctx->data=NULL;
    atomic_dec(&contexts);
    pr_info("M5_VTEE_CONTEXT_CLOSE contexts=%d allocated=%ld\n",atomic_read(&contexts),atomic_long_read(&allocated));
}
static int pool_alloc(struct tee_shm_pool *pool,struct tee_shm *shm,size_t bytes,size_t align)
{
    size_t rounded;
    void *memory;
    if (!same_owner(shm->ctx) || !vtee_size_valid(bytes,align,PAGE_SIZE)) return -EINVAL;
    rounded=PAGE_ALIGN(bytes);
    if (atomic_long_add_return(rounded,&allocated)>VTEE_TOTAL_MAX) {
        atomic_long_sub(rounded,&allocated); return -ENOMEM;
    }
    memory=alloc_pages_exact(rounded,GFP_KERNEL|__GFP_ZERO);
    if (!memory) { atomic_long_sub(rounded,&allocated); return -ENOMEM; }
    shm->kaddr=memory; shm->paddr=virt_to_phys(memory); shm->size=rounded;
    pr_info("M5_VTEE_SHM_ALLOC tgid=%d bytes=%zu total=%ld real_RAM=1\n",current->tgid,rounded,atomic_long_read(&allocated));
    return 0;
}
static void pool_free(struct tee_shm_pool *pool,struct tee_shm *shm)
{
    if (!shm->kaddr || !shm->size) return;
    memzero_explicit(shm->kaddr,shm->size);
    free_pages_exact(shm->kaddr,shm->size); atomic_long_sub(shm->size,&allocated);
    pr_info("M5_VTEE_SHM_FREE bytes=%zu total=%ld\n",shm->size,atomic_long_read(&allocated));
    shm->kaddr=NULL; shm->size=0;
}
static void pool_destroy(struct tee_shm_pool *pool) { }
static const struct tee_shm_pool_ops pool_ops={.alloc=pool_alloc,.free=pool_free,.destroy_pool=pool_destroy};
static struct tee_shm_pool memory_pool={.ops=&pool_ops};
static int open_session(struct tee_context *ctx,struct tee_ioctl_open_session_arg *arg,struct tee_param *params)
{
    if (!same_owner(ctx)) return -EPERM;
    /* No Sony trusted application is present. Do not allocate a false session or alter outputs. */
    arg->session=0; arg->ret=VTEE_ITEM_NOT_FOUND; arg->ret_origin=2;
    pr_info("M5_VTEE_TA_ABSENT tgid=%d uuid=%16phN params=%u ret=%#x origin=%u cipher_executed=0\n",
            current->tgid,arg->uuid,arg->num_params,arg->ret,arg->ret_origin);
    return 0;
}
static int close_session(struct tee_context *ctx,u32 session) { return -EINVAL; }
static int invoke(struct tee_context *ctx,struct tee_ioctl_invoke_arg *arg,struct tee_param *params)
{ return -EINVAL; }
static const struct tee_driver_ops operations={.get_version=version,.open=open_context,
    .release=close_context,.open_session=open_session,.close_session=close_session,.invoke_func=invoke};
static const struct tee_desc description={.name="a7m5-virtual-tee",.ops=&operations,.owner=THIS_MODULE};
static int __init vtee_init(void)
{
    const char *model;
    int bytes,rc;
    if (ui_memory_only!=1 || !profile || strcmp(profile,VTEE_PROFILE) || !of_root) return -EINVAL;
    model=of_get_property(of_root,"model",&bytes);
    if (!model || bytes!=sizeof("A7M5 isolated QEMU bring-up") ||
        memcmp(model,"A7M5 isolated QEMU bring-up",bytes)) return -ENODEV;
    device=tee_device_alloc(&description,NULL,&memory_pool,NULL);
    if (IS_ERR(device)) return PTR_ERR(device);
    rc=tee_device_register(device);
    if (rc) { tee_device_unregister(device); return rc; }
    __module_get(THIS_MODULE);
    pr_info("M5_VTEE_REGISTERED profile=%s transport_context=real shared_memory=real Sony_TA=absent cipher_success=0 permanent_self_pin=1 physical_secure_world=0\n",profile);
    return 0;
}
module_init(vtee_init);
MODULE_LICENSE("GPL");
MODULE_VERSION("1");
MODULE_DESCRIPTION("Isolated virtual TEE transport, actual shared RAM and explicit absent trusted application");
