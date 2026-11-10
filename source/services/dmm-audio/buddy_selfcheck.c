// SPDX-License-Identifier: GPL-2.0-only
/* Host-only allocator/page fixtures; production init and view functions are extracted unchanged. */
#define _GNU_SOURCE
#include <errno.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include "core.h"
typedef da_u64 u64;
static unsigned checks;
#define CHECK(x) do { checks++; if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); abort(); } } while (0)
#define __init
#define PAGE_SIZE 4096u
#define PAGE_SHIFT 12
#define BITS_PER_LONG 64
#define CONFIG_MEMORY_HOTPLUG 0
#define CONFIG_FORCE_MAX_ZONEORDER 12
#define IS_ENABLED(x) (x)
#define BUILD_BUG_ON(x) _Static_assert(!(x),#x)
#define THIS_MODULE NULL
#define READ_ONCE(x) (*(volatile __typeof__(x) *)&(x))
#define GFP_KERNEL 1u
#define __GFP_ZERO 2u
static char logs[65536];
static size_t log_bytes;
static void host_log(const char *format,...)
{
    va_list args; va_start(args,format);
    int n=vsnprintf(logs+log_bytes,sizeof(logs)-log_bytes,format,args); va_end(args);
    CHECK(n>=0 && (size_t)n<sizeof(logs)-log_bytes); log_bytes+=(size_t)n;
}
#define pr_info host_log
struct da_public_ops { void *async,*sync; };
struct miscdevice { int unused; };
struct page { unsigned index; };
static struct page pages[DA_RESERVED/PAGE_SIZE];
static struct miscdevice audio_device;
static struct da_state state;
static void *ddr_backing;
static u64 ddr_base;
static struct da_span initrd_span;
static bool service_ready;
static unsigned vmas[DA_SLOTS],assets_hashed,asset_calls,guard_calls,init_calls,misc_calls,pins;
static unsigned alloc_calls,free_calls;
static int isolated_only=1,asset_rc,guard_rc,allocator_rc,misc_rc,oom,page_fault;
static unsigned fault_page;
static long bad_zero=-1;
static char *model_tag=DA_MODEL;
static u64 random_value=1,fixture_physical=0x280123000ULL;
static int backing_fd=-1;
static void *allocation;
static int runtime_assets(void) { asset_calls++; assets_hashed=asset_rc ? 0 : 8; return asset_rc; }
static int machine_guard(void)
{
    guard_calls++; initrd_span=(struct da_span){0x2b0000000ULL,0x20c2a200}; return guard_rc;
}
static void *alloc_pages_exact(size_t bytes,unsigned flags)
{
    CHECK(bytes==DA_RESERVED && flags==(GFP_KERNEL|__GFP_ZERO) && !allocation);
    alloc_calls++; if (oom) return NULL;
    backing_fd=memfd_create("host-owned-pages-fixture",MFD_CLOEXEC); CHECK(backing_fd>=0);
    CHECK(!ftruncate(backing_fd,(off_t)bytes));
    allocation=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,backing_fd,0); CHECK(allocation!=MAP_FAILED);
    for (unsigned i=0;i<DA_RESERVED/PAGE_SIZE;i++) pages[i].index=i;
    if (bad_zero>=0) { CHECK((unsigned long)bad_zero<bytes); ((unsigned char *)allocation)[bad_zero]=1; }
    return allocation;
}
static void free_pages_exact(void *view,size_t bytes)
{
    CHECK(view==allocation && bytes==DA_RESERVED && allocation);
    CHECK(!munmap(allocation,bytes) && !close(backing_fd)); allocation=NULL; backing_fd=-1; free_calls++;
}
static struct page *virt_to_page(void *view)
{
    size_t offset=(unsigned char *)view-(unsigned char *)allocation;
    CHECK(offset<DA_RESERVED);
    unsigned index=(unsigned)(offset/PAGE_SIZE);
    if (page_fault==5 && index==fault_page) index^=1;
    return &pages[index];
}
static unsigned long page_to_pfn(struct page *page)
{ return (unsigned long)(fixture_physical>>PAGE_SHIFT)+page->index; }
static struct page *pfn_to_page(unsigned long pfn)
{
    unsigned long index=pfn-(unsigned long)(fixture_physical>>PAGE_SHIFT);
    CHECK(index<DA_RESERVED/PAGE_SIZE); return &pages[index];
}
static int pfn_in_present_section(unsigned long pfn)
{ return !(page_fault==1 && pfn_to_page(pfn)->index==fault_page); }
static struct page *__pfn_to_section(unsigned long pfn) { return pfn_to_page(pfn); }
static int early_section(struct page *page) { return !(page_fault==2 && page->index==fault_page); }
static int valid_section(struct page *page) { return !(page_fault==3 && page->index==fault_page); }
static int PageReserved(struct page *page) { return page_fault==4 && page->index==fault_page; }
static void get_random_bytes(void *out,size_t bytes) { CHECK(bytes==sizeof(random_value)); memcpy(out,&random_value,bytes); }
static int traced_initialize(struct da_state *s,u64 instance,const char *model,unsigned mode,
                             u64 base,u64 bytes,const struct da_span *forbidden,unsigned count)
{
    init_calls++; if (allocator_rc) return allocator_rc;
    return da_initialize(s,instance,model,mode,base,bytes,forbidden,count);
}
static int misc_register(struct miscdevice *dev) { CHECK(dev==&audio_device); misc_calls++; return misc_rc; }
static void __module_get(void *module) { CHECK(!module); pins++; }
#define da_initialize traced_initialize
#include "audio_init_extracted.h"
#undef da_initialize
#include "audio_views_extracted.h"
static int enter(void) { return 0; }
static int leave(int rc) { return rc; }
#include "audio_identity_extracted.h"

static void reset(void)
{
    CHECK(!allocation && !ddr_backing);
    memset(&state,0,sizeof(state)); memset(vmas,0,sizeof(vmas));
    ddr_base=0; service_ready=false; log_bytes=0; logs[0]=0;
    asset_calls=guard_calls=init_calls=misc_calls=pins=assets_hashed=alloc_calls=free_calls=0;
    isolated_only=1; model_tag=DA_MODEL; random_value=1; fixture_physical=0x280123000ULL;
    asset_rc=guard_rc=allocator_rc=misc_rc=oom=page_fault=0; bad_zero=-1; fault_page=0;
}
static void teardown_success(void)
{
    CHECK(service_ready && pins==1 && ddr_backing && alloc_calls==free_calls+1);
    /* Fixture teardown only: successful native instances keep their permanent self-pin. */
    free_pages_exact(ddr_backing,DA_RESERVED); ddr_backing=NULL; reset();
}
static void init_failures(void)
{
    for (unsigned kind=0;kind<18;kind++) {
        int expected=-EINVAL; reset();
        switch (kind) {
        case 0:isolated_only=0;break;
        case 1:model_tag="wrong";break;
        case 2:asset_rc=-EIO;expected=-EIO;break;
        case 3:guard_rc=-ENODEV;expected=-ENODEV;break;
        case 4:oom=1;expected=-ENOMEM;break;
        case 5:fixture_physical=DA_DDR_BEGIN-PAGE_SIZE;expected=-ERANGE;break;
        case 6:fixture_physical=DA_DDR_END-DA_RESERVED+PAGE_SIZE;expected=-ERANGE;break;
        case 7:fixture_physical=~0ULL-PAGE_SIZE+1;expected=-ERANGE;break;
        case 8:fixture_physical=0x2cf800000ULL;page_fault=4;fault_page=0;expected=-EPERM;break;
        case 9:bad_zero=0;expected=-EIO;break;
        case 10:bad_zero=DA_RESERVED-1;expected=-EIO;break;
        case 11:random_value=0;expected=-EAGAIN;break;
        case 12:allocator_rc=-EIO;expected=-EIO;break;
        case 13:misc_rc=-EBUSY;expected=-EBUSY;break;
        case 14:page_fault=1;fault_page=DA_RESERVED/PAGE_SIZE-1;expected=-EPERM;break;
        case 15:page_fault=2;fault_page=DA_RESERVED/PAGE_SIZE-1;expected=-EPERM;break;
        case 16:page_fault=3;fault_page=DA_RESERVED/PAGE_SIZE-1;expected=-EPERM;break;
        case 17:page_fault=4;fault_page=DA_RESERVED/PAGE_SIZE-1;expected=-EPERM;break;
        }
        for (unsigned retry=0;retry<2;retry++) {
            CHECK(audio_init()==expected);
            CHECK(!allocation && !ddr_backing && !ddr_base && !service_ready && !pins && !state.initialized);
            CHECK(!state.base && !state.span_bytes && !state.slot[0].view && !state.slot[1].view);
            if (kind<4) CHECK(!alloc_calls && !free_calls);
            else if (kind==4) CHECK(alloc_calls==retry+1 && !free_calls);
            else CHECK(alloc_calls==retry+1 && free_calls==retry+1);
            CHECK(strstr(logs,"stage=return rc=-") && strstr(logs,"owned_allocation_live=0") &&
                  !strstr(logs,"M5_DMM_AUDIO_ALLOCATOR"));
        }
        reset(); CHECK(!audio_init()); teardown_success();
    }
    reset(); page_fault=5; fault_page=17;
    CHECK(audio_init()==-EPERM && !allocation && free_calls==1 && !state.initialized && !pins);
    reset();
}
static void views_and_identity(void)
{
    static const u64 bases[]={DA_DDR_BEGIN,0x280123000ULL,0x2cf800000ULL,0x2cf000000ULL,DA_DDR_END-DA_RESERVED};
    const struct da_ops ops={.map=map_backing,.unmap=unmap_backing};
    struct da_actor actor={7,1,11,12,13,14,15};
    for (unsigned b=0;b<sizeof(bases)/sizeof(bases[0]);b++) {
        struct da_lease first,second; struct da_identity id; void *view=NULL;
        reset(); fixture_physical=bases[b]; CHECK(!audio_init());
        CHECK(ddr_base==bases[b] && state.base==ddr_base && state.span_bytes==DA_RESERVED);
        CHECK(strstr(logs,"reserved=0") && strstr(logs,"system_ram_claim=0") && strstr(logs,"zero_readback_bytes=0x402000"));
        if (bases[b]==0x2cf800000ULL || bases[b]==0x2cf000000ULL) CHECK(strstr(logs,"former_initrd_overlap=1"));
        CHECK(!a7m5_dmm_audio_identity(&id) && sizeof(id)==80 && id.abi==3 && id.physical==state.base);
        CHECK(id.instance==state.instance && id.span_bytes==DA_RESERVED && id.flags==DA_ID_READY && !(id.flags&1u));
        CHECK(map_backing(NULL,state.base-1,DA_VIEW,&view)==-EINVAL && !view);
        CHECK(map_backing(NULL,state.base+1,DA_VIEW,&view)==-EINVAL && !view);
        CHECK(map_backing(NULL,state.base+DA_RESERVED,DA_VIEW,&view)==-EINVAL && !view);
        CHECK(map_backing(NULL,state.base,DA_VIEW-1,&view)==-EINVAL && !view);
        CHECK(!da_claim(&state,&actor,&ops,NULL,&first) && !da_claim(&state,&actor,&ops,NULL,&second));
        CHECK(first.physical==bases[b] && second.physical==bases[b]+DA_VIEW && first.bytes==DA_VIEW);
        CHECK(state.slot[0].view==ddr_backing && state.slot[1].view==(unsigned char *)ddr_backing+DA_VIEW);
        unsigned char *alias=mmap(NULL,DA_RESERVED,PROT_READ|PROT_WRITE,MAP_SHARED,backing_fd,0);
        CHECK(alias!=MAP_FAILED);
        unsigned char sample=0xd3,readback=0;
        CHECK(!da_write(&state,&actor,&second,DA_VIEW-1,&sample,1) && alias[DA_RESERVED-1]==sample);
        alias[0]=0x6b; CHECK(!da_read(&state,&actor,&first,0,&readback,1) && readback==0x6b);
        vmas[0]=1; CHECK(da_release_unpublished(&state,&actor,&first,&ops,NULL)==-EBUSY);
        CHECK(!free_calls && state.slot[0].active && allocation);
        /* This failed release deliberately stops the state; a second isolated fixture covers the clean path. */
        CHECK(!munmap(alias,DA_RESERVED)); teardown_success();
        fixture_physical=bases[b]; CHECK(!audio_init());
        CHECK(!da_claim(&state,&actor,&ops,NULL,&first) && !da_claim(&state,&actor,&ops,NULL,&second));
        CHECK(!da_release_unpublished(&state,&actor,&first,&ops,NULL));
        CHECK(!da_release_unpublished(&state,&actor,&second,&ops,NULL));
        CHECK(!free_calls && allocation && alloc_calls==1);
        CHECK(!da_claim(&state,&actor,&ops,NULL,&first) && first.physical==bases[b] && first.handle==0x8800);
        teardown_success();
    }
}
int main(void)
{
    init_failures(); views_and_identity();
    printf("DMM_BUDDY_HOST_PASS {\"checks\":%u,\"audio_init_extracted\":true,\"owned_pages_guards_extracted\":true,"
           "\"host_memfd_backing\":true,\"native_executed\":false,\"vm_started\":false}\n",checks);
    return 0;
}
