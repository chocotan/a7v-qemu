#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <dlfcn.h>

extern int __libc_start_main(int (*)(int,char**),int,char**,void(*)(void),void(*)(void),void(*)(void),void*);
static int probe_main(int argc, char **argv) {
    (void)argc; (void)argv;
    setvbuf(stdout,NULL,_IONBF,0);
    puts("GOT_SYSTEM_BEGIN");
    dlopen("/usr/lib/aarch64-linux-gnu/libcrypto.so.3", RTLD_LAZY|RTLD_GLOBAL);
    dlopen("/usr/lib/aarch64-linux-gnu/libssl.so.3", RTLD_LAZY|RTLD_GLOBAL);
    void *h = dlopen("/usr/lib/libmpr.so", RTLD_LAZY|RTLD_GLOBAL);
    if (!h) { printf("DLOPEN_FAIL %s\n", dlerror()); return 2; }
    puts("DLOPEN_OK");
    void *anchor = dlsym(h, "_ZN4sidb4LoadEjcNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES5_bb");
    if (!anchor) { printf("DLSYM_ANCHOR_FAIL %s\n", dlerror()); return 3; }
    Dl_info di;
    if (!dladdr(anchor,&di) || !di.dli_fbase) { puts("DLADDR_FAIL"); return 4; }
    unsigned char *base=(unsigned char*)di.dli_fbase;
    void *sys = dlsym(RTLD_DEFAULT,"system");
    if (!sys) { puts("DLSYM_SYSTEM_FAIL"); return 5; }
    printf("BASE=%p SYSTEM=%p\n",(void*)base,sys);
    memcpy(base+0x42d4b0,&sys,8);  // strnlen@GOT
    puts("GOT_WRITTEN");
    unsigned a=0,b=0;
    typedef int (*fn_t)(unsigned,const char*,unsigned*,unsigned*);
    fn_t fn=(fn_t)(base+0x1f2a78); // sub_1f2a78: starts with strnlen
    int r=fn(1,"busybox cat /proc/self/status",&a,&b);
    printf("FN_RET=%d a=%u b=%u\n",r,a,b);
    puts("GOT_SYSTEM_END");
    return 0;
}
__asm__(".global _start\n.type _start, %function\n_start:\nmov x0, sp\nbl entry\nbrk #0\n");
__attribute__((noreturn)) void entry(unsigned long *stack){__libc_start_main(probe_main,(int)stack[0],(char**)(stack+1),NULL,NULL,NULL,stack);__builtin_trap();}
