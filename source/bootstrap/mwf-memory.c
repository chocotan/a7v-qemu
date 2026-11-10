/* UI-only monitor RAM provider for the pinned CXD90201 / libMWF build.
 * The original MonDrv::Init maps these two resource properties through /dev/mem.
 * This is not an implementation or replacement of the Backup settings database.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/uio.h>
#include <sys/syscall.h>
#include <errno.h>
#include <fcntl.h>
#include <link.h>
#include <stdio.h>
#include <sys/mman.h>
#include "../ui/sha256.h"
#include "input-config.h"
#include "../services/ui-setup/monitor.h"

static int setup_backup(unsigned op,uint32_t id,uint32_t subsystem,void *data,int bytes)
{
    if (!a7m5_setup_monitor_backup) { errno=ENOSYS; return -1; }
    return a7m5_setup_monitor_backup(op,id,subsystem,data,bytes);
}

static void arm_loader_observer(void);
extern int a7m5_bootstrap_install_ui(void *) __attribute__((weak));
extern int a7m5_bootstrap_mp_resource(uint32_t, void *, int) __attribute__((weak));
extern uint64_t a7m5_bootstrap_board_resource(uint32_t) __attribute__((weak));
extern uint64_t a7m5_bootstrap_cache_resource(uint32_t) __attribute__((weak));
extern int a7m5_bootstrap_mpr_resource(uint32_t, void *, int, int *) __attribute__((weak));
extern int a7m5_bootstrap_instance_identity(uint32_t, void *, int, int *) __attribute__((weak));

int a7m5_monitor_resource(uint32_t id, uint64_t *value)
{
    if (!value) return 0;
    switch (id) {
    case 0x00fa0028: *value = UINT64_C(0x201000000); return 1;
    case 0x00fa005d: *value = UINT64_C(0x01000000); return 1;
    default: return 0;
    }
}

uint64_t Backup_read_8Byte(uint32_t id)
{
    typedef uint64_t (*reader)(uint32_t);
    static _Atomic(reader) native;
    reader original = atomic_load_explicit(&native, memory_order_acquire);
    uint64_t value;
    const char *enabled = getenv("A7M5_UI_MONITOR_RAM");
    const char *board = getenv("A7M5_UI_BOARD_RAM");
    const char *cache=getenv("A7M5_UI_CACHE_RAM");
    if (cache && !strcmp(cache,"virtual-ui-cache16-v1") && (id==0xfa0191 || id==0xfa0192))
        return a7m5_bootstrap_cache_resource ? a7m5_bootstrap_cache_resource(id):0;
    if (board && !strcmp(board, "1") && (id == 0xfa01a3 || id == 0xfa01a4))
        return a7m5_bootstrap_board_resource ? a7m5_bootstrap_board_resource(id) : 0;
    if (enabled && strcmp(enabled, "1") == 0 && a7m5_monitor_resource(id, &value)) {
        int saved_errno = errno;
        arm_loader_observer();
        static const char message[] = "A7M5_UI_MONITOR_RAM global shared RAM resource supplied\n";
        (void)write(2, message, sizeof(message) - 1);
        errno = saved_errno;
        return value;
    }
    if (!original) {
        void *symbol = dlsym(RTLD_NEXT, "Backup_read_8Byte");
        memcpy(&original, &symbol, sizeof(original));
        if (!original) {
            static const char message[] = "A7M5_UI_MONITOR_RAM missing native Backup reader\n";
            (void)write(2, message, sizeof(message) - 1);
            _exit(126);
        }
        atomic_store_explicit(&native, original, memory_order_release);
    }
    return original(id);
}

static void trace_backup_api(const char *operation, uint32_t id, int bytes, int result, void *caller)
{
    static __thread unsigned records;
    int saved_errno = errno;
    const char *flag = getenv("A7M5_UI_TRACE_BACKUP");
    if (flag && !strcmp(flag, "1") && records < 256) {
        unsigned sequence = records++;
        Dl_info info = {0};
        dladdr(caller, &info);
        dprintf(2, "M5_BACKUP_API %s pid=%ld tid=%ld n=%u id=%08x bytes=%d rc=%d errno=%d observed=0 provider=native caller=%s+%lx\n",
                operation, (long)getpid(), syscall(SYS_gettid), sequence, id, bytes, result, saved_errno,
                info.dli_fname ? info.dli_fname : "?",
                info.dli_fbase ? (unsigned long)((uintptr_t)caller - (uintptr_t)info.dli_fbase) : 0UL);
    }
    errno = saved_errno;
}

int Backup_nread(uint32_t id, void *output, int count)
{
    if (m5_setup_selected() && m5_setup_id(id))
        return setup_backup(M5_SETUP_READ,id,0,output,count);
    typedef int (*reader)(uint32_t, void *, int);
    static _Atomic(reader) native;
    const char *enabled = getenv("A7M5_UI_MP_RESOURCES");
    if (enabled && !strcmp(enabled, "1") && (id == 0xfa0254 || id == 0xfa0255))
        return a7m5_bootstrap_mp_resource ? a7m5_bootstrap_mp_resource(id, output, count) : -1;
    const char *mpr = getenv("A7M5_UI_MPR_RAM");
    if (mpr && !strcmp(mpr, "1") && a7m5_bootstrap_mpr_resource) {
        int result;
        if (a7m5_bootstrap_mpr_resource(id, output, count, &result)) return result;
    }
    const char *identity = getenv("A7M5_UI_INSTANCE_IDENTITY");
    if (identity && !strcmp(identity, "1") && a7m5_bootstrap_instance_identity) {
        int result;
        if (a7m5_bootstrap_instance_identity(id, output, count, &result)) {
            int saved_errno = errno;
            if (result == 6) {
                Dl_info info = {0};
                void *caller = __builtin_return_address(0);
                dladdr(caller, &info);
                dprintf(2, "M5_INSTANCE_IDENTITY_CALLER id=%#x bytes=6 output=%p caller=%s+%lx\n",
                        id, output, info.dli_fname ? info.dli_fname : "?",
                        info.dli_fbase ? (unsigned long)((uintptr_t)caller - (uintptr_t)info.dli_fbase) : 0UL);
            }
            errno = saved_errno;
            return result;
        }
    }
    reader original = atomic_load_explicit(&native, memory_order_acquire);
    if (!original) {
        void *symbol = dlsym(RTLD_NEXT, "Backup_nread");
        memcpy(&original, &symbol, sizeof(original));
        if (!original) _exit(126);
        atomic_store_explicit(&native, original, memory_order_release);
    }
    int result = original(id, output, count);
    trace_backup_api("NREAD", id, count, result, __builtin_return_address(0));
    return result;
}

static void trace_input_config(const char *operation, uint32_t id, void *output, int result, void *caller)
{
    static _Atomic unsigned records;
    const char *flag = getenv("A7M5_UI_TRACE_INPUT_CONFIG");
    if (id != 0x007a0001 || !flag || strcmp(flag, "1") || atomic_fetch_add(&records, 1) >= 16) return;
    int saved_errno = errno;
    Dl_info info = {0};
    dladdr(caller, &info);
    dprintf(2, "M5_INPUT_CONFIG %s pid=%ld tid=%ld id=%#x rc=%d output=%p observed=0 caller=%s+%lx\n",
            operation, (long)getpid(), syscall(SYS_gettid), id, result, output,
            info.dli_fname ? info.dli_fname : "?",
            info.dli_fbase ? (unsigned long)((uintptr_t)caller - (uintptr_t)info.dli_fbase) : 0UL);
    errno = saved_errno;
}

int Backup_get_datasize(uint32_t id)
{
    if (m5_setup_selected() && m5_setup_id(id))
        return setup_backup(M5_SETUP_SIZE,id,0,NULL,0);
    typedef int (*reader)(uint32_t);
    static _Atomic(reader) native;
    int saved_errno = errno;
    reader original = atomic_load_explicit(&native, memory_order_acquire);
    if (!original) {
        void *symbol = dlsym(RTLD_NEXT, "Backup_get_datasize");
        memcpy(&original, &symbol, sizeof(original));
        if (!original) _exit(126);
        atomic_store_explicit(&native, original, memory_order_release);
    }
    errno = saved_errno;
    const char *profile = getenv("A7M5_UI_INPUT_CONFIG");
    int result = id == 0x007a0001 && profile ? a7m5_input_config_size(profile, id) : original(id);
    saved_errno = errno;
    trace_input_config("SIZE", id, NULL, result, __builtin_return_address(0));
    if (id != 0x007a0001 || !profile)
        trace_backup_api("SIZE", id, 0, result, __builtin_return_address(0));
    errno = saved_errno;
    return result;
}

int Backup_read(uint32_t id, void *output)
{
    if (m5_setup_selected() && m5_setup_id(id))
        return setup_backup(M5_SETUP_READ,id,0,output,1);
    typedef int (*reader)(uint32_t, void *);
    static _Atomic(reader) native;
    int saved_errno = errno;
    reader original = atomic_load_explicit(&native, memory_order_acquire);
    if (!original) {
        void *symbol = dlsym(RTLD_NEXT, "Backup_read");
        memcpy(&original, &symbol, sizeof(original));
        if (!original) _exit(126);
        atomic_store_explicit(&native, original, memory_order_release);
    }
    errno = saved_errno;
    const char *profile = getenv("A7M5_UI_INPUT_CONFIG");
    int result = id == 0x007a0001 && profile ? a7m5_input_config_read(profile, id, output) : original(id, output);
    saved_errno = errno;
    trace_input_config("READ", id, output, result, __builtin_return_address(0));
    if (id != 0x007a0001 || !profile)
        trace_backup_api("READ", id, -1, result, __builtin_return_address(0));
    errno = saved_errno;
    return result;
}

int Backup_write(uint32_t subsystem,uint32_t id,const void *input)
{
    typedef int (*writer)(uint32_t,uint32_t,const void *);
    static _Atomic(writer) native;
    writer original;
    int saved_errno=errno;
    if (m5_setup_selected() && m5_setup_id(id))
        return setup_backup(M5_SETUP_WRITE,id,subsystem,(void *)input,1);
    original=atomic_load_explicit(&native,memory_order_acquire);
    if (!original) {
        void *symbol=dlsym(RTLD_NEXT,"Backup_write");
        memcpy(&original,&symbol,sizeof(original));
        if (!original) _exit(126);
        atomic_store_explicit(&native,original,memory_order_release);
    }
    errno=saved_errno;
    return original(subsystem,id,input);
}
int osal_snd_sync_direct(uint32_t qid,void *envelope)
{
    typedef int (*sender)(uint32_t,void *);
    static _Atomic(sender) native;
    sender original=atomic_load_explicit(&native,memory_order_acquire);
    int saved_errno=errno;
    if (!original) {
        void *symbol=dlsym(RTLD_NEXT,"osal_snd_sync_direct");
        memcpy(&original,&symbol,sizeof(original));
        if (!original) _exit(126);
        atomic_store_explicit(&native,original,memory_order_release);
    }
    errno=saved_errno;
    if (m5_setup_selected() && qid==A7M5_UI_SETUP_DATE_QID) {
        if (!a7m5_setup_monitor_direct) { errno=ENOSYS; return M5_SETUP_SONY_ERROR; }
        return a7m5_setup_monitor_direct(envelope,original);
    }
    return original(qid,envelope);
}

typedef void *(*lookup_fn)(void *, const char *);
static lookup_fn native_lookup(void)
{
    static _Atomic(lookup_fn) saved;
    lookup_fn function = atomic_load_explicit(&saved, memory_order_acquire);
    if (!function) {
#if defined(__aarch64__)
        void *symbol = dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.17");
#else
        void *symbol = dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.2.5");
#endif
        memcpy(&function, &symbol, sizeof(function));
        if (!function) _exit(126);
        atomic_store_explicit(&saved, function, memory_order_release);
    }
    return function;
}

static void *observe_lookup(void *handle, const char *name)
{
    void *result = native_lookup()(handle, name);
    const char *enabled = getenv("A7M5_UI_TRACE_LOADER");
    Dl_info info;
    if (enabled && strcmp(enabled, "1") == 0 && dladdr(__builtin_return_address(0), &info) && info.dli_fname) {
        const char *base = strrchr(info.dli_fname, '/');
        base = base ? base + 1 : info.dli_fname;
        if (strcmp(base, "im.elf") == 0 || strcmp(base, "libIMDB.so") == 0) {
            char hex[16];
            uintptr_t address = (uintptr_t)result;
            for (unsigned i = 0; i < 16; ++i) hex[15 - i] = "0123456789abcdef"[(address >> (i * 4)) & 15];
            struct iovec line[] = {{"M5_NATIVE_LOOKUP ", 17}, {(void *)name, strlen(name)},
                                  {" -> 0x", 6}, {hex, sizeof(hex)}, {"\n", 1}};
            (void)writev(2, line, sizeof(line) / sizeof(line[0]));
        }
    }
    const char *ui = getenv("A7M5_UI_INSTALL");
    if (result && !strcmp(name, "grm_init") && ui && !strcmp(ui, "1")) {
        if (!a7m5_bootstrap_install_ui || a7m5_bootstrap_install_ui(result)) {
            static const char failure[] = "M5_BOOTSTRAP_UI refused before original grm_init\n";
            (void)write(2, failure, sizeof(failure) - 1);
            _exit(127);
        }
    }
    return result;
}

static int main_image(struct dl_phdr_info *info, size_t size, void *out)
{
    (void)size;
    if (!info->dlpi_name || !info->dlpi_name[0]) {
        *(uintptr_t *)out = info->dlpi_addr;
        return 1;
    }
    return 0;
}

static void arm_loader_observer(void)
{
    static _Atomic int attempted;
    const char *flag = getenv("A7M5_UI_TRACE_LOADER");
    if (!flag || strcmp(flag, "1")) return;
    int zero = 0;
    if (!atomic_compare_exchange_strong(&attempted, &zero, 1)) return;
    char path[128];
    ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (length <= 0 || length >= (ssize_t)sizeof(path) - 1) return;
    path[length] = 0;
    if (strcmp(path, "/usr/bin/im.elf")) return;
    static const unsigned char expected[] = {
        0x72,0x2b,0xf6,0xba,0x48,0x64,0xdd,0xba,0xa8,0xe6,0x45,0x5e,0x9c,0x60,0xd7,0xb4,
        0x12,0x96,0x15,0x68,0xb9,0xce,0x26,0x54,0xf7,0xa6,0x80,0xe4,0x83,0x29,0x0d,0x00};
    int fd = open("/proc/self/exe", O_RDONLY);
    if (fd < 0) goto bad;
    off_t bytes = lseek(fd, 0, SEEK_END);
    if (bytes <= 0 || bytes > 1048576 || lseek(fd, 0, SEEK_SET)) { close(fd); goto bad; }
    unsigned char *input = malloc((size_t)bytes), hash[32];
    if (!input) { close(fd); goto bad; }
    size_t done = 0;
    while (done < (size_t)bytes) {
        ssize_t n = read(fd, input + done, (size_t)bytes - done);
        if (n <= 0) break;
        done += (size_t)n;
    }
    close(fd);
    ui_sha256(input, done, hash);
    free(input);
    if (done != (size_t)bytes || memcmp(hash, expected, sizeof(hash))) goto bad;
    uintptr_t base = 0;
    dl_iterate_phdr(main_image, &base);
    if (!base) goto bad;
    static const unsigned char pin[] = {0xcd,0xee,0xff,0x97,0xf5,0x03,0x00,0xaa};
    uintptr_t *slot = (uintptr_t *)(base + 0x1bd80);
    if (memcmp((void *)(base + 0x6fcc), pin, sizeof(pin)) || *slot != (uintptr_t)native_lookup()) goto bad;
    FILE *maps = fopen("/proc/self/maps", "r");
    if (!maps) goto bad;
    char line[512], permissions[5];
    unsigned long begin, end;
    int protection = -1;
    extern int old_sscanf(const char *, const char *, ...) __asm__("__isoc99_sscanf");
    while (fgets(line, sizeof(line), maps)) {
        if (old_sscanf(line, "%lx-%lx %4s", &begin, &end, permissions) == 3 &&
            (uintptr_t)slot >= begin && (uintptr_t)slot + 8 <= end) {
            protection = (permissions[0] == 'r' ? PROT_READ : 0) |
                         (permissions[1] == 'w' ? PROT_WRITE : 0) |
                         (permissions[2] == 'x' ? PROT_EXEC : 0);
            break;
        }
    }
    fclose(maps);
    if (protection < 0) goto bad;
    void *page = (void *)((uintptr_t)slot & ~4095UL);
    if (mprotect(page, 4096, protection | PROT_WRITE)) goto bad;
    *slot = (uintptr_t)observe_lookup;
    if (*slot != (uintptr_t)observe_lookup || mprotect(page, 4096, protection)) {
        static const char message[] = "M5_LOADER_OBSERVER protection recovery required\n";
        (void)write(2, message, sizeof(message) - 1);
        _exit(125);
    }
    (void)write(2, "M5_LOADER_OBSERVER im-only armed\n", 33);
    return;
bad:
    (void)write(2, "M5_LOADER_OBSERVER refused\n", 27);
}

#ifdef A7M5_MONITOR_TEST
#include <assert.h>
#include <stdio.h>
int main(void)
{
    uint64_t value = 0;
    assert(a7m5_monitor_resource(0x00fa0028, &value) && value == UINT64_C(0x201000000));
    assert(a7m5_monitor_resource(0x00fa005d, &value) && value == UINT64_C(0x1000000));
    assert(UINT64_C(0x201000000) + value == UINT64_C(0x202000000));
    value = 0x11223344;
    assert(!a7m5_monitor_resource(0x00fa0027, &value) && value == 0x11223344);
    assert(!a7m5_monitor_resource(0x00fa007c, &value) && value == 0x11223344);
    assert(!a7m5_monitor_resource(0x00fa0028, NULL));
    assert(dlsym(RTLD_DEFAULT, "getenv") != NULL);
    assert(dlsym(RTLD_DEFAULT, "__m5_no_such_native_symbol_20261107") == NULL);
    puts("M5_MONITOR_RESOURCE_HOST_PASS");
    return 0;
}
#endif
