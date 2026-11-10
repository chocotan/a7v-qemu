// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/magic.h>
#include <linux/of.h>
#include <linux/mm.h>
#include <linux/mman.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include "core.h"
#include "table_lease_core.h"

static int ui_memory_only, base_count, length_count;
static unsigned long long backing_base[3], backing_length[3], logical_alias, logical_size;
module_param(ui_memory_only, int, 0400);
module_param_array(backing_base, ullong, &base_count, 0400);
module_param_array(backing_length, ullong, &length_count, 0400);
module_param(logical_alias, ullong, 0400);
module_param(logical_size, ullong, 0400);
MODULE_PARM_DESC(ui_memory_only, "Required 1: isolated UI memory only");
MODULE_PARM_DESC(backing_base, "Required three typed DDR bases, in primary/combined/window order");
MODULE_PARM_DESC(backing_length, "Required three explicit reserved DDR lengths");
MODULE_PARM_DESC(logical_alias, "Required fixed logical alias 0x640000000");
MODULE_PARM_DESC(logical_size, "Required full logical size 0x20000000");
static struct s2_config config;
static bool ready;
struct s2_owner { struct mutex lock; struct s2_fd state; };
static struct miscdevice stream_device;
static const struct file_operations operations;

static struct s2_actor live_actor(void)
{
    struct task_struct *leader = READ_ONCE(current->group_leader);
    struct s2_actor actor = {0};
    if (!current->mm || !leader) return actor;
    /* Saved identity is scalar; only current's live group leader is dereferenced. */
    actor.tgid = (u32)READ_ONCE(current->tgid);
    actor.start_time_ns = READ_ONCE(leader->start_time);
    actor.start_boottime_ns = READ_ONCE(leader->start_boottime);
    actor.self_exec_id = READ_ONCE(leader->self_exec_id);
    actor.leader_cookie = (unsigned long)leader;
    actor.mm_cookie = (unsigned long)READ_ONCE(current->mm);
    return actor;
}
static bool correct_inode(struct inode *inode, struct file *file)
{
    return ready && ui_memory_only == 1 && file_inode(file) == inode &&
        S_ISCHR(inode->i_mode) && inode->i_rdev == MKDEV(MISC_MAJOR, stream_device.minor) &&
        file->f_op == &operations && (file->f_flags & O_ACCMODE) == O_RDWR &&
        (file->f_flags & O_SYNC) == O_SYNC;
}
static int stream2_open(struct inode *inode, struct file *file)
{
    struct s2_owner *owner;
    struct s2_actor actor = live_actor();
    int rc;
    if (!correct_inode(inode, file) || file->private_data != &stream_device) return -EPERM;
    owner = kzalloc(sizeof(*owner), GFP_KERNEL);
    if (!owner) return -ENOMEM;
    mutex_init(&owner->lock);
    rc = s2_open(&owner->state, &actor);
    if (rc) { kfree(owner); return rc; }
    file->private_data = owner;
    return nonseekable_open(inode, file);
}
static int stream_release(struct inode *inode, struct file *file)
{
    struct s2_owner *owner = file->private_data;
    /* Every VMA holds vm_file; final fput cannot run until all VMA closes have run. */
    WARN_ON_ONCE(s2_close(&owner->state));
    kfree(owner);
    file->private_data = NULL;
    return 0;
}
static long stream_ioctl(struct file *file, unsigned int command, unsigned long argument)
{
    struct s2_owner *owner = file->private_data;
    struct s2_actor actor = live_actor();
    unsigned char table[(S2_MAX_SEGMENTS + 1) * S2_PAIR_BYTES];
    unsigned i;
    int rc = -E2BIG;
    if (!correct_inode(file_inode(file), file)) return -EPERM;
    mutex_lock(&owner->lock);
    if (!s2_actor_matches(&owner->state.owner, &actor)) { rc = -EPERM; goto done; }
    if (command != S2_SET_PHYS_TBL) { rc = -ENOTTY; goto done; }
    if (owner->state.pending.count) { rc = -EBUSY; goto done; }
    /* _IOC_SIZE is 4, but the original ABI is a direct pointer to 16B pairs. */
    for (i = 0; i <= S2_MAX_SEGMENTS; i++) {
        unsigned long offset = i * S2_PAIR_BYTES;
        const void __user *pair;
        if (argument > ULONG_MAX - offset - S2_PAIR_BYTES) { rc = -EFAULT; break; }
        pair = (const void __user *)(argument + offset);
        if (copy_from_user(table + offset, pair, S2_PAIR_BYTES)) { rc = -EFAULT; break; }
        if (!memchr_inv(table + offset, 0, S2_PAIR_BYTES)) {
            rc = s2_ioctl(&owner->state, &config, &actor, command,
                           table, offset + S2_PAIR_BYTES);
            break;
        }
    }
done:
    mutex_unlock(&owner->lock);
    return rc;
}
static unsigned long stream_get_area(struct file *file, unsigned long address,
                                     unsigned long length, unsigned long pgoff, unsigned long flags)
{
    struct s2_owner *owner = file->private_data;
    struct s2_actor actor = live_actor();
    if (!correct_inode(file_inode(file), file) ||
        !s2_actor_matches(&owner->state.owner, &actor)) return -EPERM;
    if (pgoff || flags != MAP_SHARED) return -EINVAL;
    return current->mm->get_unmapped_area(file, address, length, pgoff, flags);
}
static void stream_vma_open(struct vm_area_struct *vma)
{
    struct s2_owner *owner = vma->vm_private_data;
    mutex_lock(&owner->lock);
    WARN_ON_ONCE(s2_vma_get(&owner->state));
    mutex_unlock(&owner->lock);
}
static void stream_vma_close(struct vm_area_struct *vma)
{
    struct s2_owner *owner = vma->vm_private_data;
    mutex_lock(&owner->lock);
    WARN_ON_ONCE(s2_vma_put(&owner->state));
    mutex_unlock(&owner->lock);
}
static int stream_mremap(struct vm_area_struct *vma) { return -EINVAL; }
static int stream_mprotect(struct vm_area_struct *vma, unsigned long start,
                           unsigned long end, unsigned long flags)
{
    struct s2_owner *owner = vma->vm_private_data;
    struct s2_actor actor = live_actor();
    if (!s2_actor_matches(&owner->state.owner, &actor)) return -EPERM;
    return (flags & (VM_READ | VM_WRITE | VM_EXEC)) == (VM_READ | VM_WRITE) ? 0 : -EACCES;
}
static const struct vm_operations_struct vma_operations = {
    .open = stream_vma_open, .close = stream_vma_close,
    .mremap = stream_mremap, .mprotect = stream_mprotect
};
static int stream_mmap(struct file *file, struct vm_area_struct *vma)
{
    struct s2_owner *owner = file->private_data;
    struct s2_actor actor = live_actor();
    struct s2_plan plan;
    unsigned long address = vma->vm_start;
    unsigned prot = 0, flags = 0, i;
    int rc;
    if (!correct_inode(file_inode(file), file) || vma->vm_file != file) return -EPERM;
    if (vma->vm_flags & VM_READ) prot |= 1;
    if (vma->vm_flags & VM_WRITE) prot |= 2;
    if (vma->vm_flags & VM_EXEC) prot |= 4;
    if (vma->vm_flags & VM_SHARED) flags |= S2_MAP_SHARED;
    if (vma->vm_flags & (VM_GROWSDOWN | VM_GROWSUP | VM_HUGETLB | VM_LOCKED)) flags |= 2;
    mutex_lock(&owner->lock);
    rc = s2_map_begin(&owner->state, &actor, vma->vm_end - vma->vm_start,
                       vma->vm_pgoff, prot, flags, &plan);
    if (rc) goto done;
    rc = s2_vma_get(&owner->state);
    if (rc) goto done;
    vma->vm_flags |= VM_DONTCOPY | VM_DONTEXPAND | VM_DONTDUMP | VM_IO | VM_PFNMAP;
    vma->vm_flags &= ~VM_MAYEXEC;
    /* memrsv=:uc installs Normal-NC linear backing; avoid mixed cache attributes. */
    vma->vm_page_prot = pgprot_writecombine(vma->vm_page_prot);
    for (i = 0; i < plan.count; i++) {
        rc = remap_pfn_range(vma, address, plan.backing[i].base >> PAGE_SHIFT,
                             plan.backing[i].length, vma->vm_page_prot);
        if (rc) { s2_vma_put(&owner->state); goto done; }
        address += plan.backing[i].length;
    }
    vma->vm_private_data = owner;
    vma->vm_ops = &vma_operations;
    /* mmap_region unmaps the whole partial VMA on an error; vm_ops is set only on success. */
done:
    mutex_unlock(&owner->lock);
    return rc;
}
static const struct file_operations operations = {
    .owner = THIS_MODULE, .open = stream2_open, .release = stream_release,
    .unlocked_ioctl = stream_ioctl, .mmap = stream_mmap,
    .get_unmapped_area = stream_get_area, .llseek = no_llseek
};
static struct miscdevice stream_device = {
    .minor = MISC_DYNAMIC_MINOR, .name = "stream2", .fops = &operations, .mode = 0600
};
static int command_line_guard(void)
{
    struct file *file;
    char *text;
    loff_t pos = 0;
    ssize_t bytes, extra;
    char last;
    int rc;
    file = filp_open("/proc/cmdline", O_RDONLY | O_NOFOLLOW, 0);
    if (IS_ERR(file)) return PTR_ERR(file);
    if (file_inode(file)->i_sb->s_magic != PROC_SUPER_MAGIC) { rc = -ENODEV; goto close; }
    text = kmalloc(4096, GFP_KERNEL);
    if (!text) { rc = -ENOMEM; goto close; }
    bytes = kernel_read(file, text, 4096, &pos);
    extra = bytes > 0 && bytes < 4096 ? kernel_read(file, &last, 1, &pos) : -EINVAL;
    rc = bytes > 0 && bytes < 4096 && !extra ?
        s2_reservations_valid(&config, text, bytes) : -EINVAL;
    kfree(text);
close:
    filp_close(file, NULL);
    return rc;
}
static int ddr_guard(void)
{
    struct device_node *memory;
    const void *data;
    const __be32 expected[4] = {cpu_to_be32(2), 0, cpu_to_be32(1), 0};
    int bytes, rc = -ENODEV;
    if (!of_root) return -ENODEV;
    data = of_get_property(of_root, "model", &bytes);
    if (!s2_model_matches(data, bytes)) return -ENODEV;
    memory = of_find_node_by_path("/memory@200000000");
    if (!memory) return -ENODEV;
    data = of_get_property(memory, "device_type", &bytes);
    if (!data || bytes != 7 || memcmp(data, "memory", 7)) goto done;
    data = of_get_property(memory, "reg", &bytes);
    if (data && bytes == sizeof(expected) && !memcmp(data, expected, sizeof(expected))) rc = 0;
done:
    of_node_put(memory);
    return rc;
}
static int initrd_guard(void)
{
    const void *data;
    __be64 raw;
    u64 start, end;
    unsigned i;
    int bytes;
    if (!of_chosen) return -ENODEV;
    data = of_get_property(of_chosen, "linux,initrd-start", &bytes);
    if (!data || bytes != sizeof(raw)) return -ENODEV;
    memcpy(&raw, data, sizeof(raw)); start = be64_to_cpu(raw);
    data = of_get_property(of_chosen, "linux,initrd-end", &bytes);
    if (!data || bytes != sizeof(raw)) return -ENODEV;
    memcpy(&raw, data, sizeof(raw)); end = be64_to_cpu(raw);
    if (start >= end || start < 0x200000000ULL || end > 0x300000000ULL) return -ERANGE;
    for (i = 0; i < 3; i++)
        if (start < config.backing[i].base + config.backing[i].length &&
            config.backing[i].base < end) return -EBUSY;
    return 0;
}
static int reserved_pages_guard(void)
{
    unsigned i;
    /* This prepared kernel has no MEMORY_HOTPLUG. Only present boot sections are accepted. */
    for (i = 0; i < 3; i++) {
        unsigned long pfn = config.backing[i].base >> PAGE_SHIFT;
        unsigned long end = (config.backing[i].base + config.backing[i].length) >> PAGE_SHIFT;
        for (; pfn < end; pfn++) {
            if (!pfn_in_present_section(pfn) || !early_section(__pfn_to_section(pfn)) ||
                !valid_section(__pfn_to_section(pfn)) || !PageReserved(pfn_to_page(pfn))) return -EPERM;
        }
    }
    return 0;
}
static int __init stream_init(void)
{
    unsigned i;
    int rc;
    BUILD_BUG_ON(PAGE_SIZE != S2_PAGE);
    BUILD_BUG_ON(BITS_PER_LONG != 64);
    BUILD_BUG_ON(IS_ENABLED(CONFIG_MEMORY_HOTPLUG));
    if (ui_memory_only != 1) return -EPERM;
    if (base_count != 3 || length_count != 3) return -EINVAL;
    for (i = 0; i < 3; i++) {
        config.backing[i].base = backing_base[i]; config.backing[i].length = backing_length[i];
    }
    config.logical_alias = logical_alias; config.logical_size = logical_size;
    rc = s2_config_valid(&config);
    if (!rc) rc = ddr_guard();
    if (!rc) rc = initrd_guard();
    if (!rc) rc = command_line_guard();
    if (!rc) rc = reserved_pages_guard();
    if (!rc) rc = s2_cap_service_start(&config);
    if (rc) return rc;
    ready = true;
    rc = misc_register(&stream_device);
    if (rc) {
        ready = false;
        WARN_ON_ONCE(s2_cap_service_stop());
        return rc;
    }
    pr_info("M5_STREAM2_MEMORY ui_memory_only=1 typed_domains=3 logical_alias=%#llx size=%#llx "
            "major=%u minor=%u reserved_pages=1 DMA=0 CP=0 capture=0\n",
            logical_alias, logical_size, MISC_MAJOR, stream_device.minor);
    return 0;
}
static void __exit stream_exit(void)
{
    /* fops/VMA refs and every live cap lease prevent normal unload. */
    misc_deregister(&stream_device);
    ready = false;
    WARN_ON_ONCE(s2_cap_service_stop());
}
module_init(stream_init); module_exit(stream_exit);
MODULE_LICENSE("GPL");
MODULE_VERSION("2");
MODULE_DESCRIPTION("Isolated UI typed stream2 DDR mappings and one opaque metadata lease; no DMA or capture");
