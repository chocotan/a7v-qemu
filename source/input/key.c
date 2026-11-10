#define _POSIX_C_SOURCE 200809L
#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "sender.h"

static volatile sig_atomic_t interrupted;
static void interrupt_key(int signal_number) { interrupted = signal_number; }
static int wait_50ms(void)
{
    if (interrupted) { errno = EINTR; return -1; }
    const struct timespec delay = {0, 50000000};
    return nanosleep(&delay, NULL);
}
static void log_edge(const char *key, const char *state, const struct m5_edge_result *r)
{
    printf("M5_KEY_EDGE key=%s state=%s result=%d allocation_rc=%d send_rc=%d cleanup_rc=%d ownership=%d ptr=%p submitted=%d\n",
           key, state, r->result, r->allocation_rc, r->send_rc, r->cleanup_rc,
           r->owner, r->message, r->owner == M5_TRANSFERRED);
}
static int run(int argc, char **argv)
{
    static const struct { const char *name; uint32_t code; } keys[] = {
        {"MENU",0x1ab},{"ENTER",0x1ac},{"UP",3},{"DOWN",0x30},{"LEFT",0x15},{"RIGHT",0x1af}
    };
    const char *action = argc == 2 ? "tap" : argc == 3 ? argv[1] : "";
    const char *key = argc == 2 ? argv[1] : argc == 3 ? argv[2] : "";
    uint32_t code = 0;
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        if (!strcmp(key, keys[i].name)) code = keys[i].code;
    if (!code || (strcmp(action,"tap") && strcmp(action,"on") && strcmp(action,"off"))) {
        fputs("usage: a7m5-key [tap|on|off] MENU|ENTER|UP|DOWN|LEFT|RIGHT\n", stderr);
        return 2;
    }
    struct sigaction handler = {0};
    handler.sa_handler = interrupt_key;
    if (sigemptyset(&handler.sa_mask) || sigaction(SIGINT,&handler,NULL) ||
        sigaction(SIGTERM,&handler,NULL)) return 3;
    /* The original DSO's init_array performs its real ioctl/mmap initialization. */
    void *library = dlopen("/usr/lib/libosal_uipc.so", RTLD_NOW | RTLD_LOCAL);
    if (!library) { fprintf(stderr,"M5_KEY_LOAD_FAILED %s\n",dlerror()); return 3; }
    struct m5_native_sender api;
#define RESOLVE(field, symbol_name) do { \
    void *symbol = dlsym(library, symbol_name); \
    if (!symbol) { fprintf(stderr,"M5_KEY_SYMBOL_FAILED %s\n",symbol_name); return 3; } \
    _Static_assert(sizeof api.field == sizeof symbol, "native pointer width"); \
    memcpy(&api.field, &symbol, sizeof symbol); \
} while (0)
    RESOLVE(allocate,"osal_valloc_msg_wait");
    RESOLVE(set_source,"osal_set_msg_src");
    RESOLVE(send,"osal_snd_msg");
    RESOLVE(free_message,"osal_free_msg");
#undef RESOLVE
    puts("M5_KEY_NATIVE_LOADED ctor=original native_ready=unverified");
    if (interrupted) return 7;
    int rc;
    if (!strcmp(action,"tap")) {
        struct m5_pair_result result;
        rc = m5_key_pair(&api, code, wait_50ms, &result);
        log_edge(key,"on",&result.on);
        if (result.off_attempted) log_edge(key,"off",&result.off);
        printf("M5_KEY_PAIR result=%d wait_rc=%d wait_errno=%d off_attempted=%d release_uncertain=%d ap_consumption=unverified\n",
               rc,result.wait_rc,result.wait_errno,result.off_attempted,
               result.on.owner == M5_TRANSFERRED && result.off.owner != M5_TRANSFERRED);
    } else {
        struct m5_edge_result result;
        int down = !strcmp(action,"on");
        rc = m5_key_edge(&api, code, down, &result);
        log_edge(key,action,&result);
        printf("M5_KEY_SINGLE result=%d release_required=%d release_uncertain=%d ap_consumption=unverified\n",rc,
               down && result.owner == M5_TRANSFERRED,
               !down && result.owner != M5_TRANSFERRED);
    }
    /* Keep the native DSO alive until process exit; it owns kernel mappings. */
    return rc;
}
extern int __libc_start_main(int (*)(int,char **), int,char **,
                            void (*)(void),void (*)(void),void (*)(void),void *);
__asm__(".global _start\n.type _start,%function\n_start:\nmov x0,sp\nbl entry\nbrk #0\n");
__attribute__((noreturn)) void entry(unsigned long *stack)
{
    __libc_start_main(run,(int)stack[0],(char **)(stack+1),0,0,0,stack);
    __builtin_trap();
}
