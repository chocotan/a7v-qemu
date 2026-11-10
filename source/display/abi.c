#define _GNU_SOURCE
#include "abi.h"
#include "../ui/sha256.h"
#include "display-abi-generated.h"
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <link.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#ifdef __aarch64__
extern int __fxstat(int,int,struct stat *);
#define getstat(fd,s) __fxstat(0,fd,s)
_Static_assert(sizeof(struct stat)==128 && offsetof(struct stat,st_size)==48 &&
    offsetof(struct stat,st_mode)==16 && offsetof(struct stat,st_ino)==8,"original glibc 2.31 stat ABI");
#else
#define getstat fstat
#endif
static const struct ui_spec *specs(unsigned i)
{ return i==0?&display_spec_0:i==1?&display_spec_1:i==2?&display_spec_2:0; }
void display_image_close(struct ui_image *im)
{
    if(im->file) munmap(im->file,im->bytes);
    if(im->fd>=0) close(im->fd);
    memset(im,0,sizeof *im); im->fd=-1;
}
static int file_open(const char *path,const struct ui_spec *s,struct ui_image *out)
{
    memset(out,0,sizeof *out); out->fd=-1;
    if(!s || !path) return 5;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW); struct stat st;
    if(fd<0) return 5;
    if(getstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size!=(off_t)s->bytes) { close(fd); return 5; }
    void *p=mmap(0,s->bytes,PROT_READ,MAP_PRIVATE,fd,0);
    if(p==MAP_FAILED) { close(fd); return 5; }
    unsigned char digest[32]; char hex[65]; ui_sha256(p,s->bytes,digest);
    for(unsigned i=0;i<32;i++) snprintf(hex+i*2,3,"%02x",digest[i]);
    const Elf64_Ehdr *h=p;
    int ok=!strcmp(hex,s->sha) && !memcmp(h->e_ident,"\177ELF\2\1",6) && h->e_machine==EM_AARCH64 && h->e_type==ET_DYN;
    for(size_t i=0;ok && i<s->pin_count;i++) {
        const struct ui_pin *pin=s->pins+i;
        ok=pin->va<=s->executable_bytes && pin->bytes<=s->executable_bytes-pin->va &&
            !memcmp((const char *)p+pin->va,pin->data,pin->bytes);
    }
    if(!ok) { munmap(p,s->bytes); close(fd); return 5; }
    *out=(struct ui_image){0,p,s->bytes,fd,s}; return 0;
}
int display_verify_file(const char *path,unsigned kind)
{
    struct ui_image im={.fd=-1}; int rc=file_open(path,specs(kind),&im);
    if(!rc) display_image_close(&im);
    return rc;
}
extern int display_sscanf(const char *,const char *,...) __asm__("__isoc99_sscanf");
static int original_mapping(uintptr_t base,size_t bytes,const struct stat *st)
{
    FILE *f=fopen("/proc/self/maps","re"); if(!f) return 0;
    char line[1024],perms[5]; unsigned long begin,end,offset,inode; unsigned ma,mi;
    uintptr_t cursor=base,finish=base+bytes;
    while(fgets(line,sizeof line,f)) {
        if(display_sscanf(line,"%lx-%lx %4s %lx %x:%x %lu",&begin,&end,perms,&offset,&ma,&mi,&inode)!=7 || cursor<begin || cursor>=end) continue;
        if(strcmp(perms,"r-xp") || inode!=st->st_ino || ma!=major(st->st_dev) || mi!=minor(st->st_dev) ||
           offset+cursor-begin!=cursor-base) break;
        cursor=end<finish?end:finish;
        if(cursor==finish) break;
    }
    fclose(f); return cursor==finish;
}
int display_image_open(void *handle,const struct ui_spec *s,struct ui_image *out)
{
    struct link_map *lm=0;
    if(!handle || dlinfo(handle,RTLD_DI_LINKMAP,&lm) || !lm || !lm->l_addr || file_open(lm->l_name,s,out)) return 5;
    uintptr_t base=(uintptr_t)lm->l_addr;
    if(base>UINTPTR_MAX-s->executable_bytes) { display_image_close(out); return 5; }
    struct stat original;
    int ok=!getstat(out->fd,&original) && original_mapping(base,s->executable_bytes,&original) &&
        ui_memory((void *)base,s->executable_bytes,PROT_READ|PROT_EXEC) &&
        !ui_memory((void *)base,s->executable_bytes,PROT_WRITE) &&
        (uintptr_t)dlsym(handle,s->anchor)==base+s->anchor_va &&
        !memcmp((void *)base,out->file,s->executable_bytes);
    if(!ok) { display_image_close(out); return 5; }
    out->base=base; return 0;
}
int display_bl(uintptr_t site,uintptr_t target,uint32_t *word)
{
    if(!word || (site|target)&3) return 5;
    if(target>=site) { if(target-site>=0x8000000) return 5; *word=0x94000000u|(uint32_t)((target-site)/4); }
    else { if(site-target>0x8000000) return 5; *word=0x94000000u|((uint32_t)(-(int64_t)((site-target)/4))&0x03ffffffu); }
    return 0;
}
static void sync_code(void *start,size_t bytes)
{
#ifdef __aarch64__
    uintptr_t ctr; __asm__ volatile("mrs %0, ctr_el0":"=r"(ctr));
    size_t data_line=4UL<<((ctr>>16)&15),instruction_line=4UL<<(ctr&15);
    uintptr_t begin=(uintptr_t)start,end=begin+bytes;
    for(uintptr_t p=begin&~(data_line-1);p<end;p+=data_line) __asm__ volatile("dc cvau,%0"::"r"(p):"memory");
    __asm__ volatile("dsb ish":::"memory");
    for(uintptr_t p=begin&~(instruction_line-1);p<end;p+=instruction_line) __asm__ volatile("ic ivau,%0"::"r"(p):"memory");
    __asm__ volatile("dsb ish\n\tisb":::"memory");
#else
    __builtin___clear_cache(start,(char *)start+bytes);
#endif
}
static void *map_gap(uintptr_t begin,uintptr_t end)
{
    if(end<begin || end-begin<4096) return 0;
    for(unsigned attempt=0;attempt<32 && end-begin>=4096;attempt++,begin+=4096) {
        void *p=mmap((void *)begin,4096,PROT_READ|PROT_WRITE,
                     MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
        if(p!=MAP_FAILED) return p;
        if(errno!=EEXIST) break;
    }
    return 0;
}
static void *near_page(uintptr_t site)
{
    uintptr_t base=site&~4095UL;
    if(base<0x7800000 || base>UINTPTR_MAX-0x7800000) return 0;
    uintptr_t cursor=base-0x7800000,limit=base+0x7800000;
    FILE *maps=fopen("/proc/self/maps","re");
    if(!maps) return 0;
    char line[1024]; unsigned long begin,end; void *found=0;
    while(fgets(line,sizeof line,maps)) {
        if(display_sscanf(line,"%lx-%lx",&begin,&end)!=2 || end<=cursor) continue;
        uintptr_t gap_end=begin<limit?begin:limit;
        if(gap_end>cursor && (found=map_gap(cursor,gap_end))) break;
        if(begin>=limit) break;
        cursor=end;
        if(cursor>=limit) break;
    }
    if(!found && cursor<limit) found=map_gap(cursor,limit);
    fclose(maps);
    return found;
}
/* A borrow is authority over one declared libObj reservation, never over a discovered VMA. */
static int file_mapping(uintptr_t at,size_t bytes,const struct stat *st,uint64_t offset,const char *permissions)
{
    if(!at || !bytes || at>UINTPTR_MAX-bytes) return 0;
    FILE *f=fopen("/proc/self/maps","re"); if(!f) return 0;
    char line[1024],perms[5]; unsigned long begin,end,off,inode; unsigned ma,mi;
    uintptr_t cursor=at,finish=at+bytes;
    while(fgets(line,sizeof line,f)) {
        if(display_sscanf(line,"%lx-%lx %4s %lx %x:%x %lu",&begin,&end,perms,&off,&ma,&mi,&inode)!=7 || cursor<begin || cursor>=end) continue;
        int protection_ok=permissions?!strcmp(perms,permissions):
            (!strcmp(perms,"---p") || !strcmp(perms,"r--p") || !strcmp(perms,"rw-p") || !strcmp(perms,"r-xp"));
        if(!protection_ok || inode!=st->st_ino || ma!=major(st->st_dev) || mi!=minor(st->st_dev) ||
           off+cursor-begin!=offset+cursor-at) break;
        cursor=end<finish?end:finish;
        if(cursor==finish) break;
    }
    fclose(f); return cursor==finish;
}
static int verified_owner(const struct ui_image *im,unsigned kind,struct stat *st)
{
    const struct ui_spec *s=specs(kind);
    if(!im || kind>1 || !im->base || (im->base&4095) || im->bytes!=s->bytes ||
       im->base>UINTPTR_MAX-s->bytes || getstat(im->fd,st) || !S_ISREG(st->st_mode) || st->st_size!=(off_t)s->bytes ||
       !file_mapping((uintptr_t)im->file,im->bytes,st,0,"r--p") ||
       !original_mapping(im->base,s->executable_bytes,st) ||
       memcmp((void *)im->base,im->file,s->executable_bytes)) return 0;
    unsigned char digest[32]; char hex[65]; ui_sha256(im->file,im->bytes,digest);
    for(unsigned i=0;i<32;i++) snprintf(hex+i*2,3,"%02x",digest[i]);
    return !strcmp(hex,s->sha);
}
static int padding_layout(const struct ui_image *im,uintptr_t begin,uintptr_t end)
{
    const Elf64_Ehdr *h=im->file;
    if(h->e_phentsize!=sizeof(Elf64_Phdr) || h->e_phoff>im->bytes ||
       h->e_phnum>(im->bytes-h->e_phoff)/sizeof(Elf64_Phdr)) return 0;
    unsigned loads=0; uint64_t rx_end=0,rw_begin=UINT64_MAX;
    for(unsigned i=0;i<h->e_phnum;i++) {
        const Elf64_Phdr *p=(const void *)((const char *)im->file+h->e_phoff+i*sizeof *p);
        if(p->p_type!=PT_LOAD) continue;
        loads++;
        if(p->p_align!=0x10000 || p->p_vaddr>UINT64_MAX-p->p_memsz ||
           (begin<p->p_vaddr+p->p_memsz && p->p_vaddr<end)) return 0;
        if(p->p_flags==(PF_R|PF_X) && !p->p_vaddr && !p->p_offset && p->p_filesz==p->p_memsz) rx_end=p->p_memsz;
        else if(p->p_flags==(PF_R|PF_W)) rw_begin=p->p_vaddr;
        else return 0;
    }
    return loads==2 && rx_end==display_spec_0.executable_bytes &&
        begin==((rx_end+4095)&~4095ULL) && end==(rw_begin&~4095ULL);
}
static int borrow_plan(const struct display_borrow *b,const uintptr_t *sites,size_t count)
{
    struct stat st;
    if(!b || b->begin!=DISPLAY_OBJ_PADDING_BEGIN || b->end!=DISPLAY_OBJ_PADDING_END ||
       b->end-b->begin<4096 || !verified_owner(b->owner,0,&st) ||
       !padding_layout(b->owner,b->begin,b->end)) return 0;
    if(b->dataflow && !verified_owner(b->dataflow,1,&st)) return 0;
    const uintptr_t obj_sites[]={0x102c80,0x102fe4,0x10182c,0x107f08,0x1050c8};
    for(size_t i=0;i<count;i++) {
        int known=0;
        for(size_t j=0;j<sizeof obj_sites/sizeof *obj_sites;j++) if(sites[i]==b->owner->base+obj_sites[j]) known=1;
        if(b->dataflow && sites[i]==b->dataflow->base+0x35410) known=1;
        if(!known) return 0;
    }
    return 1;
}
static void *borrow_page(struct display_code *c,const struct display_borrow *plan,uintptr_t site,size_t stub_offset)
{
    if(!plan || c->borrowed.active || stub_offset>4096-16) return 0;
    uintptr_t page=plan->owner->base+plan->begin; uint32_t branch;
    struct stat st;
    if(display_bl(site,page+stub_offset,&branch) || getstat(plan->owner->fd,&st) ||
       !file_mapping(page,4096,&st,plan->begin,"---p")) { errno=ESTALE; return 0; }
    int fd=fcntl(plan->owner->fd,F_DUPFD_CLOEXEC,3); if(fd<0) return 0;
    struct display_borrowed *b=&c->borrowed;
    b->active=1; b->fd=fd; b->page=(void *)page; b->offset=plan->begin; b->device=st.st_dev; b->inode=st.st_ino;
    if(mprotect(b->page,4096,PROT_READ)) return 0;
    memcpy(b->before,b->page,4096); memcpy(b->expected,b->before,4096); b->saved=1;
    if(mprotect(b->page,4096,PROT_READ|PROT_WRITE)) return 0;
    dprintf(2,"A7M5_DISPLAY_PADDING_BORROW owner=libObj page=%#lx offset=%#lx pages=1\n",(unsigned long)page,(unsigned long)b->offset);
    return b->page;
}
static int restore_borrow(struct display_borrowed *b)
{
    if(!b->active) return 0;
    struct stat st;
    if(getstat(b->fd,&st)) return 6;
    if(st.st_dev!=b->device || st.st_ino!=b->inode ||
       !file_mapping((uintptr_t)b->page,4096,&st,b->offset,b->restored?"---p":0)) { errno=ESTALE; return 6; }
    if(!b->restored) {
        if(b->saved) {
            if(mprotect(b->page,4096,PROT_READ|PROT_WRITE)) return 6;
            if(memcmp(b->page,b->expected,4096)) { errno=ESTALE; return 6; }
            memcpy(b->page,b->before,4096); sync_code(b->page,4096);
            if(memcmp(b->page,b->before,4096)) { errno=EIO; return 6; }
            memcpy(b->expected,b->before,4096);
        }
        if(mprotect(b->page,4096,PROT_NONE)) return 6;
        if(!file_mapping((uintptr_t)b->page,4096,&st,b->offset,"---p")) { errno=ESTALE; return 6; }
        b->restored=1;
    }
    if(close(b->fd)) return 6;
    memset(b,0,sizeof *b); return 0;
}
static int release_trampolines(struct display_code *c)
{
    for(size_t i=0;i<c->trampoline_count;i++) if(c->trampolines[i]) {
        if(c->borrowed.active && c->trampolines[i]==c->borrowed.page) {
            if(restore_borrow(&c->borrowed)) goto recovery;
        } else if(munmap(c->trampolines[i],4096)) goto recovery;
        c->trampolines[i]=0;
    }
    if(restore_borrow(&c->borrowed)) goto recovery; /* borrow preparation may have failed before insertion */
    return 0;
 recovery:
    c->live=1;
    dprintf(2,"A7M5_DISPLAY_PADDING_RECOVERY errno=%d borrowed=%d\n",errno,c->borrowed.active);
    return 6;
}
static int change(struct display_code *c,int restore)
{
    for(size_t i=0;i<c->count;i++) {
        uint32_t current=__atomic_load_n(c->patches[i].at,__ATOMIC_ACQUIRE);
        if(current!=c->patches[i].original && (!restore || current!=c->patches[i].installed)) return 5;
    }
    size_t writable=0;
    for(;writable<c->page_count;writable++) if(mprotect((void *)c->pages[writable],4096,PROT_READ|PROT_WRITE)) break;
    if(writable!=c->page_count) {
        int rc=5;
        while(writable) if(mprotect((void *)c->pages[--writable],4096,PROT_READ|PROT_EXEC)) rc=6;
        return rc;
    }
    c->live=1;
    for(size_t i=0;i<c->count;i++) {
        __atomic_store_n(c->patches[i].at,restore?c->patches[i].original:c->patches[i].installed,__ATOMIC_RELEASE);
        sync_code(c->patches[i].at,4);
    }
    int rc=0;
    for(size_t i=0;i<c->page_count;i++) if(mprotect((void *)c->pages[i],4096,PROT_READ|PROT_EXEC)) rc=6;
    return rc;
}
int display_code_install(struct display_code *c,const uintptr_t *sites,const uint32_t *originals,const uintptr_t *targets,size_t count,
                         const struct display_borrow *borrow)
{
    if(!c || c->live || !sites || !originals || !targets || !count || count>6 || sysconf(_SC_PAGESIZE)!=4096) return 5;
    if(borrow && !borrow_plan(borrow,sites,count)) {
        dprintf(2,"A7M5_DISPLAY_PATCH_REJECT reason=padding-owner-PT_LOAD-SHA-RX-or-site\n"); return 5;
    }
    memset(c,0,sizeof *c);
    for(size_t i=0;i<count;i++) {
        if((sites[i]&3) || !ui_memory((void *)sites[i],4,PROT_READ|PROT_EXEC) ||
           ui_memory((void *)sites[i],4,PROT_WRITE) || *(uint32_t *)sites[i]!=originals[i] ||
           !ui_memory((void *)targets[i],4,PROT_EXEC)) {
            dprintf(2,"A7M5_DISPLAY_PATCH_REJECT index=%zu reason=site-or-target-or-original site=%#lx target=%#lx\n",i,(unsigned long)sites[i],(unsigned long)targets[i]);
            goto fail;
        }
        uintptr_t page=sites[i]&~4095UL;
        size_t j=0; while(j<c->page_count && c->pages[j]!=page) j++;
        if(j==c->page_count) c->pages[c->page_count++]=page;
        uint32_t branch=0; void *trampoline=0;
        for(j=0;j<c->trampoline_count;j++) if(!display_bl(sites[i],(uintptr_t)c->trampolines[j]+i*16,&branch)) { trampoline=c->trampolines[j]; break; }
        if(!trampoline) {
            if(c->trampoline_count==2) goto fail;
            trampoline=near_page(sites[i]);
            if(!trampoline) trampoline=borrow_page(c,borrow,sites[i],i*16);
            if(!trampoline) {
                dprintf(2,"A7M5_DISPLAY_PATCH_REJECT index=%zu reason=near-page site=%#lx errno=%d\n",i,(unsigned long)sites[i],errno);
                goto fail;
            }
            c->trampolines[c->trampoline_count++]=trampoline;
        }
        unsigned char *stub=(unsigned char *)trampoline+i*16;
        uint32_t instructions[2]={0x58000050,0xd61f0200}; /* ldr x16,literal+8; br x16 */
        memcpy(stub,instructions,8); memcpy(stub+8,targets+i,8); sync_code(stub,16);
        if(c->borrowed.active && trampoline==c->borrowed.page) memcpy(c->borrowed.expected+i*16,stub,16);
        if(display_bl(sites[i],(uintptr_t)stub,&branch)) goto fail;
        c->patches[c->count++]=(struct display_patch){(uint32_t *)sites[i],originals[i],branch};
    }
    for(size_t i=0;i<c->trampoline_count;i++) if(mprotect(c->trampolines[i],4096,PROT_READ|PROT_EXEC)) goto fail;
    { int rc=change(c,0); if(rc==6) c->live=1; if(rc!=5) return rc;
      dprintf(2,"A7M5_DISPLAY_PATCH_REJECT reason=page-permissions errno=%d\n",errno); }
 fail:
    if(release_trampolines(c)) return 6;
    memset(c,0,sizeof *c); return 5;
}
int display_code_restore(struct display_code *c)
{
    if(!c || !c->live) return 5;
    int rc=change(c,1); if(rc) return rc;
    if(release_trampolines(c)) return 6;
    memset(c,0,sizeof *c); return 0;
}
