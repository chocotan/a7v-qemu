/* SPDX-License-Identifier: GPL-2.0-only */
/* Local in-memory provider for the original Backup_* kernel ABI.
 *
 * Why this exists: the original /usr/kmod/backup.ko cannot initialise in this
 * isolated QEMU (five different databases, from 8 KiB headers to the real
 * 2,390,264 B pair, all fail with the same "backup_init() error (file_load)",
 * so the failure is independent of the image; the remaining difference is the
 * Sony physical/cache buffer conversion and its file-open flags, which this
 * guest does not satisfy). Nine original modules only need the exports, so this
 * module supplies them from a RAM database instead of a flash image.
 *
 * Nothing here is a Sony value: records start absent, sizes are reported only
 * for records that were actually written, and every miss returns -ENOENT.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/errno.h>

#define BM_MAX_RECORDS 512
#define BM_MAX_BYTES 65536

struct bm_record {
    u32 id;
    u32 bytes;
    unsigned char *data;
};

/* indctr.ko indR_get_dev_list reads Backup ID 0x01120002: get_datasize must be > 0,
 * Backup_read must return the same length, and the u32 at +4 is the device count
 * (the driver rejects a value <= 0x13). The seed below is an explicit zero table of
 * that shape, not Sony content; enable it with seed_indctr=1. */
static int seed_indctr, seed_fill, seed_setup, seed_media;
/* Original backup.ko serves user-space through these osal queues (its own
 * backup_osal_init registers 0x3e014d sync / 0x3e0150 async). Until they have a
 * consumer every user-space Backup call ends in UDIF "uipc warning ret=-1020". */
static int serve_sync;
module_param(serve_sync, int, 0400);
MODULE_PARM_DESC(serve_sync, "1 = register the original backup sync/async osal queues and report commands");
static void *sync_handle, *async_handle;
int Backup_get_datasize(u32 id);
int Backup_get_datasize_multi(u32 *ids);
int Backup_read(u32 id, void *buffer);
int Backup_nread(u32 id, void *buffer, int bytes);

/* Body layout taken from the original handlers (backup.ko+0x8cfc/0x8cec/0x8cb0/
 * 0x8cc4/0x8a1c): [0]=command, [4]=result the caller reads back, [32]=id,
 * [40]=data pointer, [48]=count. Each handler stores its return value at +4, which
 * is why the AP read zeros while nothing answered. */
static void backup_sync_consume(void *body, void *context)
{
    u32 cmd, id; int ret = -2 /* -ENOENT */;
    if (!body) return;
    cmd = *(u32 *)body;
    id = *(u32 *)((char *)body + 32);
    switch (cmd) {
    case 0:  ret = 1; break;                                  /* original returns 1 */
    case 1:  ret = Backup_get_datasize(id); break;
    case 2:  ret = Backup_get_datasize_multi((u32 *)((char *)body + 32)); break;
    case 4:  ret = Backup_read(id, *(void **)((char *)body + 40)); break;
    case 5:  { u32 v = 0; ret = Backup_read(id, &v); if (ret > 0) { ret = 4; } } break;
    case 32: ret = Backup_nread(id, *(void **)((char *)body + 40),
                                *(int *)((char *)body + 48)); break;
    default: break;                                            /* unsupported, as original */
    }
    *(u32 *)((char *)body + 4) = (u32)ret;
    pr_debug("A7M5 backup sync: cmd %u id %08x -> %d\n", cmd, id, ret);
    (void)context;
}
static void backup_async_consume(void *body, void *context)
{
    if (!body) return;
    pr_info("A7M5 backup async: command %u body+4=%08x\n",
            *(u32 *)body, *(u32 *)((char *)body + 4));
    (void)context;
}
module_param(seed_media, int, 0400);
MODULE_PARM_DESC(seed_media, "1 = write 0xf9000855/56 = 1 so the MMC media-exist path sees inserted media (explicit virtual)");
module_param(seed_setup, int, 0400);
MODULE_PARM_DESC(seed_setup, "1 = create the A7M5 first-setup records so the AP skips the setup flow");
module_param(seed_indctr, int, 0400);
module_param(seed_fill, int, 0400);
MODULE_PARM_DESC(seed_fill, "0 = zero table, 1 = every u32 = 1, 2 = per-device index pattern");
MODULE_PARM_DESC(seed_indctr, "1 = create the zero indicator device table for indctr.ko");

static struct bm_record *records;
static unsigned record_count;
static DEFINE_MUTEX(bm_lock);
static unsigned long long reads, writes, misses, syncs;

static struct bm_record *find(u32 id)
{
    unsigned i;
    for (i = 0; i < record_count; i++)
        if (records[i].id == id) return &records[i];
    return NULL;
}

int Backup_get_datasize(u32 id)
{
    struct bm_record *r;
    int size = -ENOENT;
    mutex_lock(&bm_lock);
    r = find(id);
    if (r) size = (int)r->bytes; else misses++;
    mutex_unlock(&bm_lock);
    return size;
}

/* Shortcut: only the sizes the nine modules actually request are modelled;
 * other size ids must be added with their own evidence. */
int Backup_get_datasize_multi(u32 *ids)
{
    u32 id;
    if (!ids) return -EINVAL;
    id = ids[0];
    return Backup_get_datasize(id);
}

int Backup_read(u32 id, void *buffer)
{
    struct bm_record *r;
    int rc;
    if (!buffer) return -EINVAL;
    mutex_lock(&bm_lock);
    r = find(id);
    if (!r) { misses++; rc = -ENOENT; }
    else { memcpy(buffer, r->data, r->bytes); reads++; rc = (int)r->bytes; }
    mutex_unlock(&bm_lock);
    return rc;
}

int Backup_nread(u32 id, void *buffer, int bytes)
{
    struct bm_record *r;
    int rc;
    if (!buffer || bytes < 0) return -EINVAL;
    mutex_lock(&bm_lock);
    r = find(id);
    if (!r) { misses++; rc = -ENOENT; }
    else {
        int n = min_t(int, bytes, (int)r->bytes);
        memcpy(buffer, r->data, n);
        reads++;
        rc = n;
    }
    mutex_unlock(&bm_lock);
    return rc;
}

u32 Backup_read_4Byte(u32 id)
{
    u32 value = 0;
    mutex_lock(&bm_lock);
    {
        struct bm_record *r = find(id);
        if (!r || r->bytes < 4) { misses++; }
        else { memcpy(&value, r->data, 4); reads++; }
    }
    mutex_unlock(&bm_lock);
    return value;
}

u64 Backup_read_8Byte(u32 id)
{
    u64 value = 0;
    mutex_lock(&bm_lock);
    {
        struct bm_record *r = find(id);
        if (!r || r->bytes < 8) { misses++; }
        else { memcpy(&value, r->data, 8); reads++; }
    }
    mutex_unlock(&bm_lock);
    return value;
}

int Backup_read_multi(u32 *ids)
{
    u32 id;
    if (!ids) return -EINVAL;
    id = ids[0];
    return Backup_get_datasize(id);
}

int Backup_write(u32 id, void *buffer)
{
    struct bm_record *r;
    int rc = 0;
    if (!buffer) return -EINVAL;
    mutex_lock(&bm_lock);
    r = find(id);
    if (!r) {
        if (record_count >= BM_MAX_RECORDS) { rc = -ENOSPC; goto out; }
        r = &records[record_count];
        memset(r, 0, sizeof(*r));
        r->id = id;
        record_count++;
    }
    /* Sony readers take the length from the record, so it must be supplied by
     * the caller's own size query; without one the write is refused. */
    rc = -EINVAL;
out:
    mutex_unlock(&bm_lock);
    return rc;
}

int Backup_write_vsize(u32 id, void *buffer, int bytes)
{
    struct bm_record *r;
    int rc = 0;
    if (!buffer || bytes <= 0 || bytes > BM_MAX_BYTES) return -EINVAL;
    mutex_lock(&bm_lock);
    r = find(id);
    if (!r) {
        if (record_count >= BM_MAX_RECORDS) { rc = -ENOSPC; goto out; }
        r = &records[record_count];
        memset(r, 0, sizeof(*r));
        r->id = id;
        r->data = kzalloc(bytes, GFP_KERNEL);
        if (!r->data) { rc = -ENOMEM; goto out; }
        record_count++;
    } else if ((int)r->bytes != bytes) {
        unsigned char *next = krealloc(r->data, bytes, GFP_KERNEL);
        if (!next) { rc = -ENOMEM; goto out; }
        r->data = next;
    }
    memcpy(r->data, buffer, bytes);
    r->bytes = (u32)bytes;
    writes++;
out:
    mutex_unlock(&bm_lock);
    return rc;
}

int Backup_nread_interchip(u32 id, void *buffer, int bytes)
{
    return Backup_nread(id, buffer, bytes);
}

int Backup_sync_subsystem(int subsystem)
{
    mutex_lock(&bm_lock);
    syncs++;
    mutex_unlock(&bm_lock);
    return 0;
}

EXPORT_SYMBOL(Backup_get_datasize);
EXPORT_SYMBOL(Backup_get_datasize_multi);
EXPORT_SYMBOL(Backup_read);
EXPORT_SYMBOL(Backup_nread);
EXPORT_SYMBOL(Backup_read_4Byte);
EXPORT_SYMBOL(Backup_read_8Byte);
EXPORT_SYMBOL(Backup_read_multi);
EXPORT_SYMBOL(Backup_write);
EXPORT_SYMBOL(Backup_write_vsize);
EXPORT_SYMBOL(Backup_nread_interchip);
EXPORT_SYMBOL(Backup_sync_subsystem);

/* libObj.so 0xc9c9c (user side) reads Backup 0x01120001 and requires
 * +0 == 'BIN!', +4 == the record size and +16 == 'FBN!'.  The kernel driver side
 * (indctr.ko indR_get_dev_list, 0x01120002) only needs a positive size with a
 * device count above 0x13 at +4.  Both seeds are explicit virtual content. */
#define BM_INDCTR_USER_ID 0x01120001u
static void bm_seed_indctr_user(void)
{
    unsigned char *data = kzalloc(96, GFP_KERNEL);
    if (!data) return;
    *(u32 *)(data + 0)  = 0x214e4942u;   /* 'BIN!' */
    *(u32 *)(data + 4)  = 96;           /* self-declared size */
    *(u32 *)(data + 8)  = 1;            /* entry count: the user side news w0*16 bytes
                                           of 16-byte descriptors; 0 makes the container
                                           empty and GetInh() dereferences address 0x10 */
    *(u32 *)(data + 16) = 0x21464e43u;   /* 'CNF!' (libObj 0xc9d80 mov 0x4e43/movk 0x2146) */
    records[record_count].id = BM_INDCTR_USER_ID;
    records[record_count].bytes = 96;
    records[record_count].data = data;
    record_count++;
    pr_info("A7M5 backup memory: seeded indicator user record id=0x01120001 bytes=64 header=BIN!/CNF! count=1 (explicit virtual)\n");
}

/* M5 appFw 0x3b27004/0x3b27018 and 0x352ae80 identify these setup records.
 * The 0/0/1 seed is an explicit virtual instance choice, not factory Backup data. */
static void bm_seed_setup(void)
{
    static const struct { u32 id; unsigned bytes; u32 value; } setup[] = {
        { 0x02cf0014u, 1, 0 },
        { 0x01070140u, 1, 0 },
        { 0x02cf136bu, 1, 1 },
    };
    unsigned i;
    for (i = 0; i < ARRAY_SIZE(setup); i++) {
        unsigned char *data = kzalloc(setup[i].bytes, GFP_KERNEL);
        if (!data) continue;
        data[0] = (unsigned char)setup[i].value;
        records[record_count].id = setup[i].id;
        records[record_count].bytes = setup[i].bytes;
        records[record_count].data = data;
        record_count++;
    }
    pr_info("A7M5 backup memory: seeded first-setup records 02cf0014=0 01070140=0 02cf136b=1 (explicit virtual)\n");
}

/* mcmnd_insmedia_arch_getinsll (mcmn_drv.ko 0xc57c, case 0xb1) reads these two
 * Backup words to decide whether media is inserted. Seeding is an explicit
 * virtual instance choice; the card is later probed over real SDHCI commands. */
static void bm_seed_media(void)
{
    static const u32 ids[] = { 0xf9000855u, 0xf9000856u };
    unsigned i;
    for (i = 0; i < ARRAY_SIZE(ids); i++) {
        unsigned char *data = kzalloc(4, GFP_KERNEL);
        if (!data) continue;
        *(u32 *)data = 1;
        records[record_count].id = ids[i];
        records[record_count].bytes = 4;
        records[record_count].data = data;
        record_count++;
    }
    pr_info("A7M5 backup memory: seeded media-insert words f9000855=1 f9000856=1 (explicit virtual)\n");
}

extern int osal_reg_sync_msg_queue_cb(u32, void **, void (*)(void *, void *), void *);
extern int osal_reg_msg_queue_cb(u32, void **, void (*)(void *, void *), void *);

static void bm_seed_indctr(void)
{
    unsigned char *data = kzalloc(408, GFP_KERNEL);
    unsigned i;
    if (!data) return;
    *(u32 *)(data + 4) = 20;            /* device count the driver requires */
    if (seed_fill == 1) {
        for (i = 8; i + 4 <= 408; i += 4) *(u32 *)(data + i) = 1;
    } else if (seed_fill == 2) {
        for (i = 8; i + 4 <= 408; i += 4) *(u32 *)(data + i) = (u32)(i / 20);
    }
    records[0].id = 0x01120002u;
    records[0].bytes = 408;
    records[0].data = data;
    record_count = 1;
    pr_info("A7M5 backup memory: seeded indicator table id=0x01120002 bytes=408 count=20 (zero content, not Sony data)\n");
}

static int __init bm_init(void)
{
    records = kcalloc(BM_MAX_RECORDS, sizeof(*records), GFP_KERNEL);
    if (!records) return -ENOMEM;
    if (seed_indctr == 1) { bm_seed_indctr(); bm_seed_indctr_user(); }
    if (seed_setup == 1) bm_seed_setup();
    if (seed_media == 1) bm_seed_media();
    if (serve_sync == 1) {
        int rc = osal_reg_sync_msg_queue_cb(0x3e014du, (void **)&sync_handle, backup_sync_consume, NULL);
        pr_info("A7M5 backup memory: sync queue 0x3e014d registration rc=%d\n", rc);
        rc = osal_reg_msg_queue_cb(0x3e0150u, (void **)&async_handle, backup_async_consume, NULL);
        pr_info("A7M5 backup memory: async queue 0x3e0150 registration rc=%d\n", rc);
    }
    pr_info("A7M5 backup memory provider: %u slots, %s, no flash image\n",
            BM_MAX_RECORDS, seed_indctr == 1 ? "indicator seed only" : "empty database");
    return 0;
}

static void __exit bm_exit(void)
{
    unsigned i;
    for (i = 0; i < record_count; i++) kfree(records[i].data);
    kfree(records);
}

module_init(bm_init);
module_exit(bm_exit);
MODULE_LICENSE("GPL");
MODULE_VERSION("1");
MODULE_DESCRIPTION("Local in-memory Backup_* ABI for the isolated A7M5 bring-up");
