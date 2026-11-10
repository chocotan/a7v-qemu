#define _GNU_SOURCE
#include "abi.h"
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static unsigned checks,protect_calls,borrow_unmaps;
static uint64_t fail_protect;
static int fail_close,fail_stat,borrow_fd=-1;
static void *borrow_address;
#define CHECK(x) do { checks++; if(!(x)) { fprintf(stderr,"PADDING_FAIL line=%d %s errno=%d\n",__LINE__,#x,errno); abort(); } } while(0)
#define BEGIN 0x2a1000UL
#define END 0x2b0000UL
struct fixture { struct ui_image im; unsigned char *arena,*page,*rw_alias; size_t arena_bytes; unsigned char original[4096],file_bytes[4096]; };
int __real_mprotect(void *,size_t,int);
int __real_munmap(void *,size_t);
int __real_close(int);
int __real_fstat(int,struct stat *);
int __wrap_fstat(int fd,struct stat *st)
{
    if(fd==borrow_fd && fail_stat) { fail_stat=0; errno=EIO; return -1; }
    return __real_fstat(fd,st);
}
int __wrap_mprotect(void *p,size_t n,int prot)
{
    CHECK((prot&(PROT_WRITE|PROT_EXEC))!=(PROT_WRITE|PROT_EXEC));
    protect_calls++;
    if(protect_calls<=64 && (fail_protect&(1ULL<<(protect_calls-1)))) { errno=EPERM; return -1; }
    return __real_mprotect(p,n,prot);
}
int __wrap_munmap(void *p,size_t n)
{
    if(p==borrow_address && n==4096) borrow_unmaps++;
    return __real_munmap(p,n);
}
int __wrap_close(int fd)
{
    if(fd==borrow_fd && fail_close) { fail_close=0; errno=EINTR; return -1; }
    return __real_close(fd);
}
static int protection(void *address,char out[5],unsigned long *inode,unsigned long *offset)
{
    FILE *f=fopen("/proc/self/maps","re"); CHECK(f);
    char line[1024]; unsigned long begin,end,off,ino; unsigned ma,mi; int found=0;
    while(fgets(line,sizeof line,f)) {
        if(sscanf(line,"%lx-%lx %4s %lx %x:%x %lu",&begin,&end,out,&off,&ma,&mi,&ino)==7 &&
           (uintptr_t)address>=begin && (uintptr_t)address<end) {
            if(inode) *inode=ino;
            if(offset) *offset=off+(uintptr_t)address-begin;
            found=1; break;
        }
    }
    CHECK(!fclose(f)); return found;
}
static void reset_padding(struct fixture *f,int flags,int fd)
{
    CHECK(mmap(f->page,END-BEGIN,PROT_NONE,flags|MAP_FIXED,fd,fd<0?0:BEGIN)==f->page);
    if(flags&MAP_ANONYMOUS || !(flags&MAP_PRIVATE)) return;
    CHECK(!mprotect(f->page,4096,PROT_READ|PROT_WRITE));
    memcpy(f->page,f->original,4096); CHECK(!mprotect(f->page,4096,PROT_NONE));
}
static void setup(struct fixture *f,const char *path)
{
    memset(f,0,sizeof *f); f->im.fd=open(path,O_RDONLY|O_CLOEXEC); CHECK(f->im.fd>=0);
    struct stat st; CHECK(!fstat(f->im.fd,&st)); f->im.bytes=(size_t)st.st_size;
    f->im.file=mmap(0,f->im.bytes,PROT_READ,MAP_PRIVATE,f->im.fd,0); CHECK(f->im.file!=MAP_FAILED);
    CHECK(!display_verify_file(path,0));
    f->arena_bytes=0x10000000;
    f->arena=mmap(0,f->arena_bytes,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); CHECK(f->arena!=MAP_FAILED);
    f->im.base=(((uintptr_t)f->arena+0x07f00000+0xffff)&~0xffffUL)+0x3000;
    const Elf64_Ehdr *h=f->im.file;
    for(unsigned i=0;i<h->e_phnum;i++) {
        const Elf64_Phdr *p=(const void *)((char *)f->im.file+h->e_phoff+i*h->e_phentsize);
        if(p->p_type!=PT_LOAD) continue;
        uintptr_t start=f->im.base+(p->p_vaddr&~4095ULL);
        uint64_t offset=p->p_offset&~4095ULL;
        size_t bytes=((p->p_vaddr&4095)+p->p_filesz+4095)&~4095ULL;
        int prot=PROT_READ|((p->p_flags&PF_X)?PROT_EXEC:PROT_WRITE);
        CHECK(mmap((void *)start,bytes,prot,MAP_PRIVATE|MAP_FIXED,f->im.fd,(off_t)offset)==(void *)start);
        if(p->p_flags&PF_W) f->rw_alias=(void *)(start+BEGIN-offset);
    }
    f->page=(void *)(f->im.base+BEGIN); borrow_address=f->page;
    for(size_t i=0;i<4096;i++) f->original[i]=(unsigned char)(i*37+19);
    CHECK(pread(f->im.fd,f->file_bytes,4096,BEGIN)==4096);
    reset_padding(f,MAP_PRIVATE,f->im.fd);
    protect_calls=0; fail_protect=0; fail_close=0; borrow_fd=-1;
}
static void restored(struct fixture *f)
{
    char perms[5]; unsigned long ino,off; struct stat st;
    CHECK(!fstat(f->im.fd,&st));
    CHECK(protection(f->page,perms,&ino,&off) && !strcmp(perms,"---p") && ino==st.st_ino && off==BEGIN);
    CHECK(!mprotect(f->page,4096,PROT_READ));
    CHECK(!memcmp(f->page,f->original,4096));
    CHECK(!mprotect(f->page,4096,PROT_NONE));
    CHECK(!memcmp(f->rw_alias,f->file_bytes,4096));
    unsigned char bytes[4096]; CHECK(pread(f->im.fd,bytes,4096,BEGIN)==4096 && !memcmp(bytes,f->file_bytes,4096));
    CHECK(!borrow_unmaps);
}
static void finish(struct fixture *f)
{
    fail_protect=0; fail_close=0; borrow_fd=-1;
    restored(f); CHECK(!munmap(f->arena,f->arena_bytes));
    CHECK(!munmap(f->im.file,f->im.bytes)); CHECK(!close(f->im.fd)); borrow_address=0;
}
__attribute__((aligned(16))) static void target(void) { }
static int install(struct fixture *f,struct display_code *code,const struct display_borrow *plan)
{
    uintptr_t site=f->im.base+0x102c80,to=(uintptr_t)target; uint32_t original=0x97fffb71;
    return display_code_install(code,&site,&original,&to,1,plan);
}
static void successful_restore(struct fixture *f,struct display_code *c)
{
    int fd=c->borrowed.fd;
    CHECK(!display_code_restore(c) && !c->live && !c->borrowed.active);
    CHECK(fcntl(fd,F_GETFD)==-1 && errno==EBADF);
    CHECK(*(uint32_t *)(f->im.base+0x102c80)==0x97fffb71); restored(f);
}
int main(int argc,char **argv)
{
    CHECK(argc==2);
    struct fixture f; setup(&f,argv[1]);
    struct display_borrow plan={&f.im,0,BEGIN,END}; struct display_code c={0};
    CHECK(!install(&f,&c,&plan));
    CHECK(c.live && c.borrowed.active && c.trampoline_count==1 && c.trampolines[0]==f.page);
    CHECK(!memcmp(c.borrowed.before,f.original,4096));
    uint32_t stub[2]={0x58000050,0xd61f0200}; uintptr_t actual;
    CHECK(!memcmp(f.page,stub,8)); memcpy(&actual,f.page+8,8); CHECK(actual==(uintptr_t)target);
    char perms[5]; CHECK(protection(f.page,perms,0,0) && !strcmp(perms,"r-xp"));
    CHECK(!memcmp(f.rw_alias,f.file_bytes,4096)); successful_restore(&f,&c);

    /* Explicit site, range, root SHA/RX and private backing boundaries. */
    uintptr_t site=f.im.base+BEGIN,to=(uintptr_t)target; uint32_t original=0;
    CHECK(display_code_install(&c,&site,&original,&to,1,&plan)==5 && !c.live);
    struct display_borrow bad=plan; bad.begin+=4096; CHECK(install(&f,&c,&bad)==5);
    struct ui_image wrong=f.im; wrong.base+=4096; bad=plan; bad.owner=&wrong; CHECK(install(&f,&c,&bad)==5);
    CHECK(!mprotect(f.im.file,f.im.bytes,PROT_READ|PROT_WRITE));
    ((unsigned char *)f.im.file)[f.im.bytes-1]^=1;
    CHECK(!mprotect(f.im.file,f.im.bytes,PROT_READ)); CHECK(install(&f,&c,&plan)==5);
    CHECK(!mprotect(f.im.file,f.im.bytes,PROT_READ|PROT_WRITE));
    ((unsigned char *)f.im.file)[f.im.bytes-1]^=1; CHECK(!mprotect(f.im.file,f.im.bytes,PROT_READ));
    CHECK(!mprotect(f.page,4096,PROT_READ)); CHECK(install(&f,&c,&plan)==5);
    CHECK(protection(f.page,perms,0,0) && !strcmp(perms,"r--p")); CHECK(!mprotect(f.page,4096,PROT_NONE));
    reset_padding(&f,MAP_PRIVATE|MAP_ANONYMOUS,-1); CHECK(install(&f,&c,&plan)==5 && !c.live);
    int foreign=memfd_create("display-padding-negative",MFD_CLOEXEC); CHECK(foreign>=0 && !ftruncate(foreign,END));
    struct stat foreign_stat,owner_stat; CHECK(!fstat(foreign,&foreign_stat) && !fstat(f.im.fd,&owner_stat));
    CHECK(foreign_stat.st_dev!=owner_stat.st_dev || foreign_stat.st_ino!=owner_stat.st_ino);
    reset_padding(&f,MAP_PRIVATE,foreign); CHECK(install(&f,&c,&plan)==5 && !c.live);
    CHECK(!close(foreign));
    reset_padding(&f,MAP_SHARED,f.im.fd); CHECK(install(&f,&c,&plan)==5 && !c.live);
    CHECK(protection(f.page,perms,0,0) && !strcmp(perms,"---s"));
    reset_padding(&f,MAP_PRIVATE,f.im.fd); restored(&f);

    /* Install failure plus a failed PROT_NONE rollback must retain the saved page and fd. */
    protect_calls=0; fail_protect=(1ULL<<2)|(1ULL<<4);
    CHECK(install(&f,&c,&plan)==6 && c.live && c.borrowed.active);
    CHECK(fcntl(c.borrowed.fd,F_GETFD)>=0);
    fail_protect=0; successful_restore(&f,&c);
    /* Original code RX restoration failure, then borrowed-page NONE restoration failure. */
    for(unsigned phase=0;phase<2;phase++) {
        protect_calls=0; CHECK(!install(&f,&c,&plan));
        protect_calls=0; fail_protect=1ULL<<(phase?3:1);
        CHECK(display_code_restore(&c)==6 && c.live && c.borrowed.active);
        fail_protect=0; successful_restore(&f,&c);
    }
    /* Do not report restored while closing the retained original-file descriptor failed. */
    protect_calls=0; CHECK(!install(&f,&c,&plan)); borrow_fd=c.borrowed.fd; fail_close=1;
    CHECK(display_code_restore(&c)==6 && c.live && c.borrowed.restored && fcntl(borrow_fd,F_GETFD)>=0);
    successful_restore(&f,&c); borrow_fd=-1;
    protect_calls=0; CHECK(!install(&f,&c,&plan)); borrow_fd=c.borrowed.fd; fail_stat=1;
    CHECK(display_code_restore(&c)==6 && errno==EIO && c.live && c.borrowed.active);
    successful_restore(&f,&c); borrow_fd=-1;
    /* Foreign modifications are retained/rejected, not overwritten during recovery. */
    CHECK(!install(&f,&c,&plan)); CHECK(!mprotect(f.page,4096,PROT_READ|PROT_WRITE)); f.page[100]^=1;
    CHECK(!mprotect(f.page,4096,PROT_READ|PROT_EXEC)); CHECK(display_code_restore(&c)==6 && c.live);
    CHECK(f.page[100]!=c.borrowed.expected[100]); f.page[100]=c.borrowed.expected[100];
    successful_restore(&f,&c); finish(&f);
    CHECK(!display_verify_file(argv[1],0));
    printf("PADDING_HOST_PASS assertions=%u borrowed_pages=1 borrowed_munmap=0 original_file_unchanged=1 guest_run=0\n",checks);
    return 0;
}
