#define _GNU_SOURCE
#include "firmware-abi.h"
#include "sha256.h"
#include "abi-generated.h"
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#ifdef __aarch64__
/* Original libc+c3380 rejects __fxstat versions other than zero. */
extern int __fxstat(int,int,struct stat *);
#define ui_fstat(fd,st) __fxstat(0,fd,st)
_Static_assert(sizeof(struct stat)==128 && offsetof(struct stat,st_size)==48 &&
               offsetof(struct stat,st_mode)==16 && offsetof(struct stat,st_ino)==8,
               "glibc 2.31 AArch64 stat ABI");
#else
#define ui_fstat fstat
#endif
/* Cross headers may redirect sscanf to glibc 2.38's __isoc23_sscanf. */
extern int ui_sscanf(const char *,const char *,...) __asm__("__isoc99_sscanf");

static const struct ui_spec *spec(unsigned i) { return i==0?&gpe_spec:i==1?&obj_spec:i==2?&osal_spec:0; }
static int file_open(const char *path,unsigned kind,struct ui_image *out)
{
    memset(out,0,sizeof *out); out->fd=-1;
    const struct ui_spec *s=spec(kind);
    if(!s || !path) return 5;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0) return 5;
    struct stat st;
    if(ui_fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size!=(off_t)s->bytes) { close(fd); return 5; }
    void *file=mmap(0,s->bytes,PROT_READ,MAP_PRIVATE,fd,0);
    if(file==MAP_FAILED) { close(fd); return 5; }
    unsigned char digest[32]; char hex[65];
    ui_sha256(file,s->bytes,digest);
    for(unsigned i=0;i<32;i++) snprintf(hex+i*2,3,"%02x",digest[i]);
    const Elf64_Ehdr *h=file;
    if(strcmp(hex,s->sha) || memcmp(h->e_ident,"\177ELF\002\001",6) || h->e_type!=ET_DYN || h->e_machine!=EM_AARCH64) {
        munmap(file,s->bytes); close(fd); return 5;
    }
    /* All current pinned code VAs are in the first, file-backed RX PT_LOAD at offset zero. */
    for(size_t i=0;i<s->pin_count;i++) {
        const struct ui_pin *p=s->pins+i;
        if(p->va>s->executable_bytes || p->bytes>s->executable_bytes-p->va ||
           memcmp((const char *)file+p->va,p->data,p->bytes)) { munmap(file,s->bytes); close(fd); return 5; }
    }
    out->fd=fd; out->file=file; out->bytes=s->bytes; out->spec=s;
    return 0;
}
int a7m5_ui_verify_file(const char *path,unsigned kind)
{
    struct ui_image image;
    int rc=file_open(path,kind,&image);
    if(!rc) ui_image_close(&image);
    return rc;
}
void ui_image_close(struct ui_image *p)
{
    if(p->file) munmap(p->file,p->bytes);
    if(p->fd>=0) close(p->fd);
    memset(p,0,sizeof *p); p->fd=-1;
}
static int mapping(uintptr_t address,size_t length,int required,int *protection,
                    unsigned long *inode,unsigned *dev_major,unsigned *dev_minor)
{
    if(!address || !length || address>UINTPTR_MAX-length) return 0;
    FILE *f=fopen("/proc/self/maps","re");
    if(!f) return 0;
    char line[1024],perms[5];
    unsigned long begin,end,off,ino; unsigned ma,mi;
    uintptr_t cursor=address,finish=address+length;
    int first=1,ok=0,firstprot=0;
    while(fgets(line,sizeof line,f)) {
        if(ui_sscanf(line,"%lx-%lx %4s %lx %x:%x %lu",&begin,&end,perms,&off,&ma,&mi,&ino)!=7 ||
           cursor<begin || cursor>=end) continue;
        int prot=(perms[0]=='r'?PROT_READ:0)|(perms[1]=='w'?PROT_WRITE:0)|(perms[2]=='x'?PROT_EXEC:0);
        if((prot&required)!=required) break;
        if(first) {
            firstprot=prot;
            if(inode) *inode=ino;
            if(dev_major) *dev_major=ma;
            if(dev_minor) *dev_minor=mi;
            first=0;
        } else if(protection && prot!=firstprot) break;
        cursor=end<finish?end:finish;
        if(cursor==finish) { ok=1; break; }
    }
    fclose(f);
    if(ok && protection) *protection=firstprot;
    return ok;
}
int ui_memory(const void *p,size_t size,int protection)
{
    return mapping((uintptr_t)p,size,protection,0,0,0,0);
}
int ui_image_open(void *handle,unsigned kind,struct ui_image *out)
{
    const struct ui_spec *s=spec(kind);
    struct link_map *lm=0;
    if(!s || !handle || dlinfo(handle,RTLD_DI_LINKMAP,&lm) || !lm || !lm->l_addr ||
       file_open(lm->l_name,kind,out)) return 5;
    out->base=(uintptr_t)lm->l_addr;
    struct stat st; unsigned long ino=0; unsigned ma=0,mi=0;
    if(ui_fstat(out->fd,&st) ||
       !mapping(out->base,s->executable_bytes,PROT_READ|PROT_EXEC,0,&ino,&ma,&mi) ||
       ino!=st.st_ino || ma!=major(st.st_dev) || mi!=minor(st.st_dev) ||
       (uintptr_t)dlsym(handle,s->anchor)!=out->base+s->anchor_va ||
       memcmp((const void *)out->base,out->file,s->executable_bytes)) goto bad;
    for(size_t i=0;i<s->slot_count;i++) {
        const struct ui_slot *p=s->slots+i;
        const uintptr_t *slot=(const void *)(out->base+p->va);
        if(!ui_memory(slot,8,PROT_READ) || *slot!=out->base+p->original) goto bad;
    }
    if(kind==1) {
        const uintptr_t *png=(const void *)(out->base+UI_OBJ_PNG_SLOT);
        const uintptr_t *getter=(const void *)(out->base+UI_OBJ_MEMORY_STREAM_VPTR+0x58);
        if(!ui_memory(png,8,PROT_READ) || !ui_memory(getter,8,PROT_READ) ||
           *png!=out->base+UI_OBJ_PNG_DECODE || *getter!=out->base+UI_OBJ_MEMORY_STREAM_GETTER) goto bad;
    }
    return 0;
bad:
    ui_image_close(out); return 5;
}
int ui_patch_words(const struct ui_patch *words,size_t count,int undo)
{
    static uintptr_t saved_pages[2];
    static int saved_prot[2];
    static size_t saved_count;
    uintptr_t pages[2]={0}; int prot[2]={0}; size_t n=0;
    if(!words || count!=9 || sysconf(_SC_PAGESIZE)!=4096 || (!undo && saved_count)) return 5;
    int already_original=undo;
    for(size_t i=0;i<count;i++) if(!ui_memory(words[i].slot,8,PROT_READ) || *words[i].slot!=words[i].original) already_original=0;
    for(size_t i=0;i<count;i++) {
        const struct ui_patch *w=words+i;
        if(((uintptr_t)w->slot&7) || !ui_memory(w->slot,8,PROT_READ) ||
           *w->slot!=(undo && !already_original?w->replacement:w->original)) return 5;
        uintptr_t page=(uintptr_t)w->slot&~4095UL;
        size_t j=0; while(j<n && pages[j]!=page) j++;
        if(j==n) {
            if(n==2 || !mapping(page,4096,PROT_READ,prot+n,0,0,0) || (prot[n]&PROT_EXEC)) return 5;
            pages[n++]=page;
        }
    }
    if(undo) {
        if(n!=saved_count) return 5;
        for(size_t i=0;i<n;i++) { if(pages[i]!=saved_pages[i]) return 5; prot[i]=saved_prot[i]; }
    } else {
        saved_count=n;
        memcpy(saved_pages,pages,sizeof pages); memcpy(saved_prot,prot,sizeof prot);
    }
    size_t writable=0;
    for(;writable<n;writable++) if(mprotect((void *)pages[writable],4096,PROT_READ|PROT_WRITE)) break;
    if(writable!=n) {
        int rc=5;
        while(writable) { writable--; if(mprotect((void *)pages[writable],4096,prot[writable])) rc=6; }
        if(rc==5 && !undo) saved_count=0;
        return rc;
    }
    for(size_t i=0;i<count;i++)
        __atomic_store_n(words[i].slot,undo?words[i].original:words[i].replacement,__ATOMIC_RELEASE);
    int rc=0;
    for(size_t i=0;i<n;i++) if(mprotect((void *)pages[i],4096,prot[i])) rc=6;
    if(!rc && undo) saved_count=0;
    /* rc=6 retains all live state and the DSO so the quiescent caller can retry recovery. */
    return rc;
}
