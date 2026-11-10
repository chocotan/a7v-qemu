/* SPDX-License-Identifier: GPL-2.0-only */
#define M5_SETUP_DEVICE_HOST
#include "device.c"

static unsigned checks,gets,puts_count,misc_add,misc_remove,stat_calls,reg_calls;
static int stat_rc,reg_rc,misc_rc,null_handle,original_udate,bad_hash,bad_copy_in,bad_copy_out;
static int asset_fault,live_bad_hash,original_mcmn;
static const char *fault_path;
static unsigned locale_opens,media_opens;
static int native_bytes=32;
static u32 native_source;
static struct m5_setup_queue queue;
static int rm_alloc_fail,rm_send_fail,rm_free_fail,rm_incoming_freed;
static unsigned rm_sent_count,rm_outstanding;
static struct { u32 qid,source;unsigned bytes;unsigned char data[124]; } rm_sent[8];
static void *rm_allocated;
static unsigned rm_allocated_bytes;
static u32 rm_allocated_source;
static struct task_struct task;
struct task_struct *current=&task;
void *of_root=(void *)1;
int mock_module;
static const u8 *live_digest;
static jmp_buf panic_target;
#define CHECK(x) do { assert(x); checks++; } while (0)
int nonseekable_open(struct inode *n,struct file *f) { (void)n;(void)f;return 0; }
void *kzalloc(size_t n,int flags) { (void)flags;return calloc(1,n); }
void *kmalloc(size_t n,int flags) { (void)flags;return malloc(n); }
void kfree(void *p) { free(p); }
struct inode *file_inode(struct file *p) { return &p->node; }
long long i_size_read(struct inode *n) { return n->size; }
struct file *filp_open(const char *path,int flags,int mode)
{
    struct file *f; unsigned i;
    (void)flags;(void)mode;
    if (!strcmp(path,"/sys/module/mcmn_drv")) {
        return original_mcmn ? calloc(1,sizeof(*f)):ERR_PTR(-ENOENT);
    }
    if (!strcmp(path,"/sys/module/udate")) {
        if (!original_udate) return ERR_PTR(-ENOENT);
        return calloc(1,sizeof(*f));
    }
    if (fault_path && !strcmp(path,fault_path) && asset_fault==1) return ERR_PTR(-ENOENT);
    f=calloc(1,sizeof(*f));assert(f);f->node.i_mode=S_IFREG;
    if (!strcmp(path,"/proc/self/exe")) { f->node.size=(long long)setup_im_bytes;f->digest=setup_im_sha; }
    else for (i=0;i<ARRAY_SIZE(setup_assets);i++) if (!strcmp(path,setup_assets[i].path)) {
        f->node.size=(long long)setup_assets[i].bytes;f->digest=setup_assets[i].sha;break;
    }
    if (!f->digest) for (i=0;i<ARRAY_SIZE(setup_locale_assets);i++)
        if (!strcmp(path,setup_locale_assets[i].path)) {
            f->node.size=(long long)setup_locale_assets[i].bytes;
            f->digest=setup_locale_assets[i].sha;locale_opens++;break;
        }
    if (!f->digest) for (i=0;i<ARRAY_SIZE(setup_media_assets);i++)
        if (!strcmp(path,setup_media_assets[i].path)) {
            f->node.size=(long long)setup_media_assets[i].bytes;
            f->digest=setup_media_assets[i].sha;media_opens++;break;
        }
    if (!f->digest) for (i=0;i<ARRAY_SIZE(setup_rm_assets);i++)
        if (!strcmp(path,setup_rm_assets[i].path)) {
            f->node.size=(long long)setup_rm_assets[i].bytes;f->digest=setup_rm_assets[i].sha;break;
        }
    assert(f->digest);live_digest=f->digest;
    live_bad_hash=fault_path && !strcmp(path,fault_path) && asset_fault==3;
    if (fault_path && !strcmp(path,fault_path) && asset_fault==2) f->node.size--;
    return f;
}
int filp_close(struct file *f,void *ctx) { (void)ctx;free(f);return 0; }
ssize_t kernel_read(struct file *f,void *p,size_t n,loff_t *at)
{
    size_t count=(size_t)(f->node.size-*at);
    if (count>n) count=n;
    memset(p,0,count);*at+=(loff_t)count;return (ssize_t)count;
}
void sha256_init(struct sha256_state *h) { (void)h; }
void sha256_update(struct sha256_state *h,const u8 *p,unsigned n) { (void)h;(void)p;(void)n; }
void sha256_final(struct sha256_state *h,u8 *p) { (void)h;memcpy(p,live_digest,32);if (bad_hash || live_bad_hash)p[0]^=1; }
const void *of_get_property(void *node,const char *name,int *n)
{
    (void)node;assert(!strcmp(name,"model"));*n=(int)sizeof("A7M5 isolated QEMU bring-up");
    return "A7M5 isolated QEMU bring-up";
}
int misc_register(struct miscdevice *d) { assert(d==&device);misc_add++;return misc_rc; }
void misc_deregister(struct miscdevice *d) { assert(d==&device);misc_remove++; }
void __module_get(void *m) { assert(m==THIS_MODULE);gets++; }
void module_put(void *m) { assert(m==THIS_MODULE);puts_count++; }
u64 get_jiffies_64(void)
{
    struct timespec t;assert(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (u64)t.tv_sec*1000+(u64)t.tv_nsec/1000000;
}
u64 jiffies64_to_msecs(u64 ticks) { return ticks; }
unsigned long copy_from_user(void *out,const void *in,size_t n)
{ if (bad_copy_in)return 1;memcpy(out,in,n);return 0; }
unsigned long copy_to_user(void *out,const void *in,size_t n)
{ if (bad_copy_out)return 1;memcpy(out,in,n);return 0; }
ssize_t simple_read_from_buffer(void *out,size_t count,loff_t *at,const void *in,size_t available)
{
    size_t n;
    if (*at<0) return -EINVAL;
    if ((u64)*at>=available) return 0;
    n=available-(size_t)*at;if (n>count)n=count;
    if (copy_to_user(out,(const char *)in+(size_t)*at,n)) return -EFAULT;
    *at+=(loff_t)n;return (ssize_t)n;
}
void panic(const char *why) { assert(strstr(why,"startup stopped"));longjmp(panic_target,1); }
int osal_reg_sync_msg_queue_cb(u32 qid,void **handle,void (*cb)(void *,void *),void *ctx)
{
    assert(qid==A7M5_UI_SETUP_DATE_QID && cb==clock_callback && ctx==&state);reg_calls++;
    *handle=null_handle ? NULL:&mock_module;return reg_rc;
}
int osal_stat_msgq(u32 qid,struct m5_setup_queue *s)
{
    stat_calls++;*s=queue;
    if (qid==0x01afe042U) s->async=1;
    else assert(qid==A7M5_UI_SETUP_DATE_QID || qid==M5_RM_QUEUE || qid==0x01afe044U);
    return stat_rc;
}
int osal_reg_msg_queue_cb(u32 qid,void **handle,void (*cb)(void *,void *),void *ctx)
{ assert(qid==M5_RM_QUEUE && cb==rm_callback && ctx==&state);*handle=&mock_module;return reg_rc; }
int osal_valloc_msg_wait(u32 qid,void **out,u32 bytes,int wait)
{
    assert(rm_incoming_freed && !rm_allocated && bytes<=124 && wait==1);
    assert(qid==0x01afe044U || qid==0x01afe042U);
    if (rm_alloc_fail) return -ENOMEM;
    rm_allocated=calloc(1,bytes);assert(rm_allocated);rm_allocated_bytes=bytes;
    rm_outstanding++;*out=rm_allocated;return 0;
}
void osal_set_msg_src(void *p,u32 source) { assert(p==rm_allocated);rm_allocated_source=source; }
int osal_snd_msg(u32 qid,void *p)
{
    assert(p==rm_allocated && rm_sent_count<ARRAY_SIZE(rm_sent));
    if (rm_send_fail) return -EIO;
    rm_sent[rm_sent_count].qid=qid;rm_sent[rm_sent_count].source=rm_allocated_source;
    rm_sent[rm_sent_count].bytes=rm_allocated_bytes;
    memcpy(rm_sent[rm_sent_count++].data,p,rm_allocated_bytes);
    free(p);rm_allocated=NULL;rm_outstanding--;return 0;
}
int osal_free_msg(u32 qid,void *p)
{
    if (rm_free_fail) return -EIO;
    if (qid==M5_RM_QUEUE) { assert(p);rm_incoming_freed=1; }
    else { assert(p==rm_allocated);free(p);rm_allocated=NULL;rm_outstanding--; }
    return 0;
}
int osal_msg_size(void *p) { assert(p);return p==rm_allocated ? (int)rm_allocated_bytes:native_bytes; }
u32 osal_get_msg_src(void *p) { assert(p);return p==rm_allocated ? rm_allocated_source:native_source; }
static void reset(void)
{
    static const unsigned int date[16]={0xea,7,11,7,12,0,0,0,0,0,0,0,1,0,0,0};
    assert(!session_count && sessions.next==&sessions);
    memset(&state,0,sizeof(state));memset(&queue,0,sizeof(queue));
    memset(&task,0,sizeof(task));task.group_leader=&task;task.mm=(void *)2;
    task.tgid=10;task.pid=11;task.start_time=10;task.start_boottime=20;task.self_exec_id=1;
    strcpy(task.comm,"im.elf");owner_task=NULL;registration=NULL;published=false;
    gets=puts_count=misc_add=misc_remove=stat_calls=reg_calls=0;
    stat_rc=reg_rc=misc_rc=null_handle=original_udate=bad_hash=bad_copy_in=bad_copy_out=0;
    ui_memory_only=1;profile=A7M5_UI_SETUP_PROFILE;clock_model=A7M5_UI_SETUP_CLOCK;generation=7;
    locale_profile=A7M5_UI_SETUP_LOCALE_DISABLED;locale_summer_name=0;
    media_profile=A7M5_UI_SETUP_MEDIA_DISABLED;
    media_opens=media_asset_guard_passed=0;
    asset_fault=live_bad_hash=original_mcmn=0;fault_path=NULL;locale_opens=locale_asset_guard_passed=0;
    fields_count=3;date_count=16;zone_count=8;
    initial_fields[0]=initial_fields[1]=0;initial_fields[2]=1;
    memcpy(initial_date,date,sizeof(date));memset(initial_zone,0,sizeof(initial_zone));
    native_bytes=32;native_source=0;
    assert(!rm_allocated && !rm_outstanding);
    rm_registration=NULL;rm_notify_qid=0;
    rm_requests=rm_configs=rm_notifications=rm_request_frees=rm_replies=rm_rejected=0;
    rm_retained_request=rm_retained_output=NULL;
    rm_alloc_fail=rm_send_fail=rm_free_fail=rm_incoming_freed=0;rm_sent_count=0;
    memset(rm_sent,0,sizeof(rm_sent));
}
static struct m5_setup_request request(unsigned op)
{
    struct m5_setup_request r={.version=1,.operation=op,.generation=7,.bytes=1,.id=A7M5_UI_SETUP_REQUEST};
    return r;
}
static int call(struct file *f,struct m5_setup_request *r)
{ return (int)device_ioctl(f,M5_SETUP_IOCTL,(unsigned long)r); }
static void device_empty_media_checks(void)
{
    unsigned char body[124];unsigned n;int fault;
    for (fault=0;fault<5;fault++) {
        reset();media_profile=A7M5_UI_SETUP_MEDIA_EMPTY;
        CHECK(!setup_init() && rm_registration && state.setup.media_empty);
        CHECK(state.setup.media_config[4]==0 && state.setup.media_config[5]==0xdf &&
              state.setup.media_config[68]==0x10 && state.setup.media_config[69]==0xdf);
        CHECK(state.setup.media_config[19]==4 && state.setup.media_config[83]==8);
        memset(body,0,sizeof(body));body[0]=9;body[4]=1;body[6]=100;rm_put32(body+8,0x01afe044U);
        native_bytes=124;
        if (fault==1) body[4]=2;
        if (fault==2) rm_alloc_fail=1;
        if (fault==3) rm_send_fail=1;
        if (fault==4) rm_free_fail=1;
        rm_callback(body,&state);
        CHECK(rm_requests==1 && !rm_outstanding);
        if (!fault) {
            CHECK(rm_sent_count==1 && rm_sent[0].bytes==124 && rm_sent[0].qid==0x01afe044U);
            CHECK(!rm_u32(rm_sent[0].data+12) && rm_configs==1 && rm_request_frees==1);
            CHECK(rm_u32(rm_sent[0].data+32)==1 && rm_u32(rm_sent[0].data+64)==2);
            for (n=24;n<124;n++) if (n!=32 && n!=64) CHECK(!rm_sent[0].data[n]);
            memset(body,0,28);body[0]=3;body[4]=1;body[6]=4;
            rm_put32(body+8,0x01afe044U);rm_put32(body+24,0x01afe042U);native_bytes=28;rm_incoming_freed=0;
            rm_callback(body,&state);
            CHECK(rm_sent_count==3 && rm_notify_qid==0x01afe042U && rm_notifications==1);
            CHECK(rm_sent[1].qid==0x01afe042U && rm_sent[1].source==0x01afe042U && rm_sent[1].bytes==7);
            CHECK(!memcmp(rm_sent[1].data,(unsigned char[]){2,0,0,3,0,0,0},7));
            CHECK(rm_sent[2].qid==0x01afe044U && rm_sent[2].bytes==24 && !rm_u32(rm_sent[2].data+12));
            CHECK(rm_request_frees==2 && rm_replies==2 && !state.fatal);
            task.self_exec_id++;rm_incoming_freed=0;
            rm_callback(body,&state);
            CHECK(rm_request_frees==3 && rm_replies==2 && rm_sent_count==3 && rm_rejected==1);
        } else if (fault==1) CHECK(rm_rejected==1 && !rm_configs);
        else CHECK(state.fatal && !rm_replies);
    }
    reset();media_profile=A7M5_UI_SETUP_MEDIA_EMPTY;queue.async=1;
    CHECK(setup_init()==-EBUSY && !misc_add && !rm_registration);
    reset();media_profile=A7M5_UI_SETUP_MEDIA_EMPTY;original_mcmn=1;
    CHECK(setup_init()==-EBUSY && !misc_add && !rm_registration);
}
static void device_locale_checks(void)
{
    struct file file={0};struct m5_setup_request r,saved;
    struct m5_ui_setup before;
    unsigned i,j,summer;
    reset();locale_profile="unknown";CHECK(setup_init()==-EINVAL && !gets && !reg_calls);
    reset();locale_profile=NULL;CHECK(setup_init()==-EINVAL && !gets && !reg_calls);
    for (i=0;i<4;i++) {
        reset();locale_profile=A7M5_UI_SETUP_LOCALE_ENGLISH;locale_summer_name=i==3 ? 256:i;
        if (i==1 || i==2) continue;
        CHECK(setup_init()==-EINVAL && !gets && !reg_calls && !locale_opens);
    }
    for (i=0;i<ARRAY_SIZE(setup_locale_assets);i++) for (j=1;j<=3;j++) {
        reset();locale_profile=A7M5_UI_SETUP_LOCALE_ENGLISH;locale_summer_name=1;
        fault_path=setup_locale_assets[i].path;asset_fault=(int)j;
        CHECK(setup_init()==(j==1 ? -ENOENT:-EINVAL));
        CHECK(!state.setup.initialized && !state.bound && !published && !gets && !misc_add && !reg_calls);
    }
    reset();fault_path=setup_locale_assets[0].path;asset_fault=1;locale_summer_name=999;
    CHECK(!setup_init() && !locale_opens && !state.setup.locale_enabled);
    CHECK(!device_open(NULL,&file));
    for (i=0;i<38;i++) {
        unsigned id=i<35 ? 0x010d008fU+i : i==35 ? 0x010d0189U : i==36 ? 0x02cf03ffU : 0x010d00bfU;
        for (j=M5_SETUP_SIZE;j<=M5_SETUP_WRITE;j++) {
            r=request(j);r.id=id;r.bytes=j==M5_SETUP_SIZE ? 0:1;saved=r;before=state.setup;
            CHECK(call(&file,&r)==-ENOENT && !memcmp(&r,&saved,sizeof(r)) && !memcmp(&before,&state.setup,sizeof(before)));
        }
    }
    CHECK(!state.bound && !state.locale_reads && !state.locale_writes);
    CHECK(!device_close(NULL,&file));
    for (summer=1;summer<=2;summer++) {
        reset();locale_profile=A7M5_UI_SETUP_LOCALE_ENGLISH;locale_summer_name=summer;
        CHECK(!setup_init() && state.setup.locale_enabled && locale_opens==11);
        CHECK(!state.locale_reads && !state.locale_writes && !state.setup.revision);
        CHECK(!device_open(NULL,&file));
        {
            char text[1024]={0},expected_raw[77];loff_t at=0;ssize_t n;
            struct m5_setup_native unchanged=state;
            strcpy(task.comm,"ash");
            n=device_read(&file,text,13,&at);CHECK(n==13 && at==13);
            n=device_read(&file,text+13,sizeof(text)-14,&at);CHECK(n>0);
            CHECK(device_read(&file,text,sizeof(text),&at)==0);
            for (i=0;i<38;i++) {
                unsigned v=i==0 ? 1:i==36 ? 0:i==37 ? summer:2;
                expected_raw[i*2]='0';expected_raw[i*2+1]=(char)('0'+v);
            }
            expected_raw[76]=0;
            CHECK(strstr(text,"locale_profile=ui-locale-english-v1 locale_enabled=1 locale_count=38 locale_current=0 locale_english=1"));
            CHECK(strstr(text,summer==1 ? "locale_summer_name=1":"locale_summer_name=2"));
            CHECK(strstr(text,expected_raw));
            CHECK(strstr(text,"locale_asset_guard_expected=11 locale_asset_guard_passed=11 locale_reads=0 locale_writes=0 locale_revision=0 generation=7\n"));
            CHECK(!memcmp(&unchanged,&state,sizeof(state)) && !task.refs && !state.bound);
            at=-1;CHECK(device_read(&file,text,sizeof(text),&at)==-EINVAL);
            at=0;bad_copy_out=1;CHECK(device_read(&file,text,sizeof(text),&at)==-EFAULT && !at);bad_copy_out=0;
            CHECK(!memcmp(&unchanged,&state,sizeof(state)));
            strcpy(task.comm,"im.elf");
        }
        for (i=0;i<38;i++) {
            unsigned id=i<35 ? 0x010d008fU+i : i==35 ? 0x010d0189U : i==36 ? 0x02cf03ffU : 0x010d00bfU;
            unsigned char expected=(unsigned char)(i==0 ? 1 : i==36 ? 0 : i==37 ? summer:2);
            m5_setup_u64 reads=state.locale_reads;
            r=request(M5_SETUP_SIZE);r.id=id;r.bytes=0;
            CHECK(!call(&file,&r) && r.result==1 && state.locale_reads==reads);
            r.operation=M5_SETUP_READ;r.bytes=1;r.data[0]=255;
            CHECK(!call(&file,&r) && r.result==1 && r.data[0]==expected && state.locale_reads==reads+1);
            before=state.setup;bad_copy_out=1;r.data[0]=255;saved=r;
            CHECK(call(&file,&r)==-EFAULT && !memcmp(&r,&saved,sizeof(r)) && state.locale_reads==reads+1);
            CHECK(!memcmp(&before,&state.setup,sizeof(before)));bad_copy_out=0;
            r.operation=M5_SETUP_WRITE;r.data[0]=expected;saved=r;
            if (i!=36) {
                CHECK(call(&file,&r)==-ENOENT && !memcmp(&r,&saved,sizeof(r)) && !memcmp(&before,&state.setup,sizeof(before)));
            } else {
                bad_copy_out=1;
                CHECK(call(&file,&r)==-EFAULT && !memcmp(&r,&saved,sizeof(r)) && !memcmp(&before,&state.setup,sizeof(before)) && !state.locale_writes);
                bad_copy_out=0;CHECK(!call(&file,&r) && state.setup.revision==before.revision+1 && state.locale_writes==1);
                before=state.setup;r.data[0]=1;saved=r;
                CHECK(call(&file,&r)==-EINVAL && !memcmp(&r,&saved,sizeof(r)) && !memcmp(&before,&state.setup,sizeof(before)) && state.locale_writes==1);
                r.operation=M5_SETUP_READ;r.data[0]=255;
                CHECK(!call(&file,&r) && r.data[0]==0);
            }
        }
        before=state.setup;
        for (i=0;i<7;i++) {
            r=request(M5_SETUP_READ);r.id=A7M5_UI_SETUP_LANGUAGE;r.data[0]=255;
            if (i==0)r.generation++;
            if (i==1)r.bytes++;
            if (i==2)r.reserved=1;
            if (i==3)r.version++;
            if (i==4)r.id=0x02cf000eU;
            if (i==5)r.id=0x02cf0004U;
            if (i==6)r.id=0x02cf0005U;
            saved=r;CHECK(call(&file,&r)<0 && !memcmp(&r,&saved,sizeof(r)) && !memcmp(&before,&state.setup,sizeof(before)));
        }
        for (i=0;i<4;i++) {
            r=request(M5_SETUP_READ);r.id=A7M5_UI_SETUP_LANGUAGE;saved=r;
            if (i==0)task.tgid++;
            if (i==1)task.self_exec_id++;
            if (i==2)task.mm=(void *)3;
            if (i==3)task.exit_state=1;
            CHECK(call(&file,&r)<0 && !memcmp(&r,&saved,sizeof(r)) && !memcmp(&before,&state.setup,sizeof(before)));
            task.tgid=10;task.self_exec_id=1;task.mm=(void *)2;task.exit_state=0;
        }
        CHECK(state.locale_reads==39 && state.locale_writes==1 && state.setup.revision==1);
        CHECK(state.bound && task.refs==1);
        CHECK(!device_close(NULL,&file));
    }
    reset();locale_profile=A7M5_UI_SETUP_LOCALE_ENGLISH;locale_summer_name=1;
    CHECK(!setup_init() && !device_open(NULL,&file));
    strcpy(task.comm,"other");r=request(M5_SETUP_READ);r.id=A7M5_UI_SETUP_LANGUAGE;saved=r;
    CHECK(call(&file,&r)==-EPERM && !state.bound && !memcmp(&r,&saved,sizeof(r)));
    strcpy(task.comm,"im.elf");bad_hash=1;
    CHECK(call(&file,&r)==-EINVAL && !state.bound && !memcmp(&r,&saved,sizeof(r)));
    CHECK(!device_close(NULL,&file));
}
static void device_media_checks(void)
{
    struct file file={0};struct m5_setup_request r,saved;
    struct m5_ui_setup before;
    unsigned i,j;
    reset();media_profile="unknown";CHECK(setup_init()==-EINVAL && !gets && !reg_calls);
    reset();media_profile=NULL;CHECK(setup_init()==-EINVAL && !gets && !reg_calls);
    for (i=0;i<ARRAY_SIZE(setup_media_assets);i++) for (j=1;j<=3;j++) {
        reset();media_profile=A7M5_UI_SETUP_MEDIA_SIMULATED;
        fault_path=setup_media_assets[i].path;asset_fault=(int)j;
        CHECK(setup_init()==(j==1 ? -ENOENT:-EINVAL));
        CHECK(!published && !state.setup.initialized && !gets && !misc_add && !reg_calls);
    }
    reset();fault_path=setup_media_assets[0].path;asset_fault=1;
    CHECK(!setup_init() && !media_opens && !state.setup.media_enabled && !media_asset_guard_passed);
    CHECK(!device_open(NULL,&file));
    r=request(M5_SETUP_MEDIA_READ);r.id=A7M5_UI_SETUP_MEDIA_BASE;r.bytes=32;saved=r;
    CHECK(call(&file,&r)==-ENOENT && !memcmp(&r,&saved,sizeof(r)) && !state.bound);
    CHECK(!device_close(NULL,&file));
    reset();media_profile=A7M5_UI_SETUP_MEDIA_SIMULATED;
    CHECK(!setup_init() && state.setup.media_enabled && media_opens==3 && media_asset_guard_passed==3);
    CHECK(!device_open(NULL,&file));
    strcpy(task.comm,"other");r=request(M5_SETUP_MEDIA_READ);r.id=A7M5_UI_SETUP_MEDIA_BASE;r.bytes=32;saved=r;
    CHECK(call(&file,&r)==-EPERM && !state.bound && !memcmp(&r,&saved,sizeof(r)) && !state.media_reads);
    strcpy(task.comm,"im.elf");
    for (i=0;i<4;i++) {
        r=request(M5_SETUP_MEDIA_READ);r.id=A7M5_UI_SETUP_MEDIA_BASE+i*32;r.bytes=32;
        CHECK(!call(&file,&r) && r.result==32 && !memcmp(r.data,state.setup.media_config+i*32,32));
    }
    CHECK(state.bound && task.refs==1 && state.media_reads==4 && state.media_bytes==128 && !state.setup.revision);
    r=request(M5_SETUP_READ);r.id=0x00cf0404U;
    CHECK(!call(&file,&r) && r.result==1 && r.data[0]==1 && state.media_reads==5 && state.media_bytes==129);
    before=state.setup;
    r=request(M5_SETUP_MEDIA_READ);r.id=A7M5_UI_SETUP_MEDIA_BASE;r.bytes=32;saved=r;bad_copy_out=1;
    CHECK(call(&file,&r)==-EFAULT && !memcmp(&r,&saved,sizeof(r)) && state.media_reads==5 && state.media_bytes==129);
    bad_copy_out=0;
    for (i=0;i<8;i++) {
        r=request(M5_SETUP_MEDIA_READ);r.id=A7M5_UI_SETUP_MEDIA_BASE;r.bytes=32;
        if (i==0)r.id++;
        if (i==1)r.bytes=31;
        if (i==2)r.generation++;
        if (i==3)r.qid=1;
        if (i==4)r.source=1;
        if (i==5)r.reserved=1;
        if (i==6){r.operation=M5_SETUP_WRITE;r.bytes=1;}
        if (i==7)r.version++;
        saved=r;CHECK(call(&file,&r)<0 && !memcmp(&r,&saved,sizeof(r)));
    }
    for (i=0;i<4;i++) {
        r=request(M5_SETUP_MEDIA_READ);r.id=A7M5_UI_SETUP_MEDIA_BASE;r.bytes=32;saved=r;
        if (i==0)task.tgid++;
        if (i==1)task.self_exec_id++;
        if (i==2)task.mm=(void *)3;
        if (i==3)task.exit_state=1;
        CHECK(call(&file,&r)<0 && !memcmp(&r,&saved,sizeof(r)));
        task.tgid=10;task.self_exec_id=1;task.mm=(void *)2;task.exit_state=0;
    }
    CHECK(state.media_reads==5 && state.media_bytes==129 && !memcmp(&before,&state.setup,sizeof(before)));
    {
        char text[1024]={0};loff_t at=0;
        CHECK(device_read(&file,text,sizeof(text)-1,&at)>0);
        CHECK(strstr(text,"media_profile=ui-media-simulated-v1 media_enabled=1 media_cfg_slots=2"));
        CHECK(strstr(text,"media_asset_guard_expected=3 media_asset_guard_passed=3 media_reads=5 media_bytes=129 generation=7\n"));
    }
    CHECK(!device_close(NULL,&file));
}
int main(void)
{
    struct file file={0}; struct m5_setup_request r;
    unsigned i;unsigned char buffer[64];struct m5_ui_setup before;
    device_locale_checks();
    device_media_checks();
    device_empty_media_checks();
    reset();ui_memory_only=0;CHECK(setup_init()==-EINVAL && !gets && !reg_calls);
    reset();profile="strict";CHECK(setup_init()==-EINVAL && !gets);
    reset();clock_model="physical";CHECK(setup_init()==-EINVAL);
    reset();generation=0;CHECK(setup_init()==-EINVAL);
    reset();fields_count=2;CHECK(setup_init()==-EINVAL);
    reset();initial_fields[0]=1;CHECK(setup_init()==-EINVAL);
    reset();initial_date[0]=256;CHECK(setup_init()==-EINVAL);
    reset();initial_date[12]=2;CHECK(setup_init()==-EINVAL);
    reset();initial_zone[0]=256;CHECK(setup_init()==-EINVAL);
    reset();original_udate=1;CHECK(setup_init()==-EBUSY && !reg_calls);
    reset();bad_hash=1;CHECK(setup_init()==-EINVAL && !reg_calls);
    for (i=0;i<5;i++) {
        reset();
        if (i==0)queue.queued=1;
        if (i==1)queue.async=1;
        if (i==2)queue.broadcast=1;
        if (i==3)queue.sync=1;
        if (i==4)stat_rc=-1;
        CHECK(setup_init()==-EBUSY && stat_calls==1 && !misc_add && !gets && !reg_calls);
    }
    reset();misc_rc=-ENOMEM;CHECK(setup_init()==-ENOMEM && misc_add==1 && !gets && !reg_calls);
    reset();reg_rc=-1024;
    CHECK(setup_init()==-EBUSY && reg_calls==1 && misc_remove==1 && gets==1 && puts_count==1 && !published);
    reset();null_handle=1;CHECK(!setup_init() && state.fatal && gets==1 && !puts_count);
    CHECK(device_open(NULL,&file)==-ENODEV);
    reset();CHECK(!setup_init() && published && !state.fatal && gets==1 && !puts_count);
    CHECK(!device_open(NULL,&file));
    r=request(M5_SETUP_READ);CHECK(!call(&file,&r) && r.result==1 && r.data[0]==0);
    before=state.setup;r=request(M5_SETUP_WRITE);r.data[0]=1;bad_copy_out=1;
    CHECK(call(&file,&r)==-EFAULT && !memcmp(&before,&state.setup,sizeof(before)));bad_copy_out=0;
    CHECK(!call(&file,&r) && state.setup.fields[0]==1 && r.result==1);
    r=request(M5_SETUP_READ);bad_copy_in=1;CHECK(call(&file,&r)==-EFAULT);bad_copy_in=0;
    r.generation=8;CHECK(call(&file,&r)==-EINVAL);
    CHECK(device_ioctl(&file,0,(unsigned long)&r)==-ENOTTY);
    r=request(M5_SETUP_CLOCK_BEGIN);r.id=0;r.bytes=32;r.qid=A7M5_UI_SETUP_DATE_QID;r.data[0]=2;
    strcpy(task.comm,"other");CHECK(call(&file,&r)==-EPERM && !state.bound);
    strcpy(task.comm,"im.elf");bad_hash=1;CHECK(call(&file,&r)==-EINVAL && !state.bound);bad_hash=0;
    CHECK(!call(&file,&r) && state.bound && task.refs==1);
    CHECK(call(&file,&r)==-EINVAL);
    memset(buffer,0xa5,sizeof(buffer));memcpy(buffer+16,r.data,32);
    clock_callback(buffer+16,&state);
    CHECK(!buffer[18] && !buffer[19] && buffer[20]==0xea && buffer[21]==7);
    for (i=0;i<16;i++)CHECK(buffer[i]==0xa5 && buffer[48+i]==0xa5);
    r.operation=M5_SETUP_CLOCK_END;r.result=0;CHECK(!call(&file,&r));
    r.operation=M5_SETUP_CLOCK_BEGIN;CHECK(!call(&file,&r));before=state.setup;
    memcpy(buffer+16,r.data,32);native_bytes=31;clock_callback(buffer+16,&state);
    CHECK(buffer[19]==0xfc && !memcmp(&before,&state.setup,sizeof(before)));
    r.operation=M5_SETUP_CLOCK_END;CHECK(!call(&file,&r));native_bytes=32;
    r.operation=M5_SETUP_CLOCK_BEGIN;CHECK(!call(&file,&r));
    r.operation=M5_SETUP_CLOCK_END;CHECK(call(&file,&r)==-EPROTO); /* No zero ACK without callback. */
    r.operation=M5_SETUP_CLOCK_BEGIN;CHECK(!call(&file,&r));
    task.start_time++;memcpy(buffer+16,r.data,32);clock_callback(buffer+16,&state);
    CHECK(buffer[19]==0xfc);task.start_time--;
    {
        struct task_struct replacement=task;
        replacement.group_leader=&task;replacement.start_time=999;
        current=&replacement;memcpy(buffer+16,r.data,32);clock_callback(buffer+16,&state);
        CHECK(buffer[19]==0xfc);
        r.operation=M5_SETUP_CLOCK_END;CHECK(call(&file,&r)==-EPERM);
        current=&task;
    }
    CHECK(!device_close(NULL,&file) && !session_count && gets==1 && !puts_count);
    native_bytes=2;memset(buffer,0x5a,64);
    if (!setjmp(panic_target)) { clock_callback(buffer+16,&state);assert(0); }
    CHECK(state.fatal && buffer[18]==0x5a);
    printf("UI_SETUP_DEVICE_HOST_PASS checks=%u init_faults=1 copyout_rollback=1 no_zero_ack=1 locale_count=38 assets11_negative33=1 counters_commit_only=1 kernel_IO_crypto_OSAL_doubles=1 vm_started=0\n",checks);
    return 0;
}
