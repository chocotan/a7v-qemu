/* Guest self-check: real stream2 aliases, independent DDR readback, and restoration. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "stream2-profile-generated.h"

#define CHECK(expression) do { if (!(expression)) { \
    fprintf(stderr,"M5_STREAM2_NATIVE_FAIL line=%d errno=%d expression=%s\n", \
            __LINE__,errno,#expression); return 1; } } while (0)

static int local_scope(void)
{
    static const char expected[]="A7M5 isolated QEMU bring-up";
    char text[64];
    int fd=open("/sys/firmware/devicetree/base/model",O_RDONLY|O_CLOEXEC);
    if (fd<0) return 0;
    ssize_t count=read(fd,text,sizeof(text));
    int rc=close(fd);
    if (rc || count!=(ssize_t)sizeof(expected) || memcmp(text,expected,sizeof(expected))) return 0;
    fd=open("/sys/module/a7m5_stream2_memory/parameters/ui_memory_only",O_RDONLY|O_CLOEXEC);
    if (fd<0) return 0;
    count=read(fd,text,sizeof(text)); rc=close(fd);
    return !rc && count==2 && !memcmp(text,"1\n",2);
}
static int configure(int fd, uint64_t base, uint64_t bytes)
{
    uint64_t table[4] = {base,bytes,0,0};
    return ioctl(fd,0xc0047805UL,table);
}
static int check_domain(unsigned domain)
{
    uint64_t logical=stream2_domains[domain][0], physical=stream2_domains[domain][1];
    size_t bytes=(size_t)stream2_domains[domain][2];
    CHECK(bytes>=4096 && !(bytes%4096));
    int first=open("/dev/stream2",O_RDWR|O_SYNC|O_CLOEXEC);
    int second=open("/dev/stream2",O_RDWR|O_SYNC|O_CLOEXEC);
    int mem=open("/dev/mem",O_RDWR|O_SYNC|O_CLOEXEC);
    CHECK(first>=0 && second>=0 && mem>=0);
    CHECK(configure(first,logical,bytes)==0 && configure(second,logical,bytes)==0);
    unsigned char *a=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,first,0);
    unsigned char *b=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,second,0);
    unsigned char *p=mmap(NULL,4096,PROT_READ,MAP_SHARED,mem,(off_t)physical);
    unsigned char *q=mmap(NULL,4096,PROT_READ,MAP_SHARED,mem,(off_t)(physical+bytes-4096));
    CHECK(a!=MAP_FAILED && b!=MAP_FAILED && p!=MAP_FAILED && q!=MAP_FAILED && a!=b);
    unsigned char before[2][32], pattern[2][32];
    memcpy(before[0],a,32); memcpy(before[1],a+bytes-32,32);
    CHECK(!memcmp(before[0],p,32) && !memcmp(before[1],q+4096-32,32));
    for (unsigned i=0;i<32;i++) {
        pattern[0][i]=(unsigned char)(0x31+domain*17+i);
        pattern[1][i]=(unsigned char)(0xe3-domain*13-i);
    }
    memcpy(a,pattern[0],32); memcpy(b+bytes-32,pattern[1],32);
    __sync_synchronize();
    int matched=!memcmp(b,pattern[0],32) && !memcmp(a+bytes-32,pattern[1],32) &&
                !memcmp(p,pattern[0],32) && !memcmp(q+4096-32,pattern[1],32);
    /* Restore before checking the result, including a failed cross-channel comparison. */
    memcpy(a,before[0],32); memcpy(b+bytes-32,before[1],32);
    __sync_synchronize();
    CHECK(matched && !memcmp(a,before[0],32) && !memcmp(b,before[0],32) &&
          !memcmp(a+bytes-32,before[1],32) && !memcmp(b+bytes-32,before[1],32) &&
          !memcmp(p,before[0],32) && !memcmp(q+4096-32,before[1],32));
    if (!domain) {
        pid_t child=fork(); CHECK(child>=0);
        if (!child) {
            unsigned char residency;
            errno=0;
            int denied=configure(first,logical,bytes)==-1 && errno==EPERM;
            errno=0;
            int absent=mincore(a,4096,&residency)==-1 && errno==ENOMEM;
            _exit(denied && absent ? 0 : 9);
        }
        int status; CHECK(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
    }
    CHECK(close(first)==0 && close(second)==0 && close(mem)==0);
    CHECK(!memcmp(a,before[0],32) && !memcmp(b+bytes-32,before[1],32));
    CHECK(munmap(a,bytes)==0 && munmap(b,bytes)==0 && munmap(p,4096)==0 && munmap(q,4096)==0);
    printf("M5_STREAM2_NATIVE domain=%u logical=%#llx backing=%#llx bytes=%#llx aliases=2 physical_crosscheck=1 restored=1 fd_closed_before_unmap=1\n",
           domain,(unsigned long long)logical,(unsigned long long)physical,(unsigned long long)bytes);
    return 0;
}
static int run(int argc,char **argv)
{
    (void)argc; (void)argv;
    CHECK(local_scope());
    puts("M5_STREAM2_NATIVE_SCOPE isolated_model=1 ui_memory_only_module=1");
    for (unsigned i=0;i<3;i++) if (check_domain(i)) return 1;
    puts("M5_STREAM2_NATIVE_DONE domains=3 produced_bytes=192 cross_channel=1 restored=1 fork_fd_rejected=1 vma_dontcopy=1 original_mpr_consumed=0");
    return 0;
}
extern int __libc_start_main(int (*)(int,char **),int,char **,
                            void (*)(void),void (*)(void),void (*)(void),void *);
__asm__(".global _start\n.type _start,%function\n_start:\nmov x0,sp\nbl entry\nbrk #0\n");
__attribute__((noreturn)) void entry(unsigned long *stack)
{
    __libc_start_main(run,(int)stack[0],(char **)(stack+1),0,0,0,stack);
    __builtin_trap();
}
