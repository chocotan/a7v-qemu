/* Explicit local-VM UI install before the original grm_init, not an AP entry replacement. */
#define _GNU_SOURCE
#include "../display/display.h"
#include "../display/mp-frame.h"
#include "../ui/sha256.h"
#include "../ui/worker-queue.h"
#include <sys/mman.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <stddef.h>
#include "ui-profile-generated.h"

#ifdef __aarch64__
extern int __fxstat(int, int, struct stat *);
#define identity_fstat(fd, st) __fxstat(0, fd, st)
_Static_assert(sizeof(struct stat)==128 && offsetof(struct stat,st_size)==48 &&
               offsetof(struct stat,st_mode)==16, "original glibc stat ABI");
#else
#define identity_fstat fstat
#endif

static void retain_recovery_state(int rc)
{
    if (rc == 6) {
        /* Keep all handles and process state if page-protection recovery is pending. */
        for (;;) pause();
    }
}

static int reservation_present(const char *required)
{
    char command[8192];
    int fd = open("/proc/cmdline", O_RDONLY);
    if (fd < 0) return 0;
    ssize_t n = read(fd, command, sizeof(command) - 1);
    close(fd);
    if (n <= 0 || n >= (ssize_t)sizeof(command) - 1) return 0;
    command[n] = 0;
    char *token = strstr(command, required);
    size_t bytes = strlen(required);
    return token && (token == command || token[-1] == ' ') &&
           (!token[bytes] || token[bytes] == ' ' || token[bytes] == '\n');
}

static int ui_model_valid(void)
{
    char model[64];
    static const char expected[] = "A7M5 isolated QEMU bring-up";
    int fd = open("/sys/firmware/devicetree/base/model", O_RDONLY);
    if (fd < 0) return 0;
    ssize_t count = read(fd, model, sizeof(model));
    close(fd);
    return count == sizeof(expected) && !memcmp(model, expected, sizeof(expected));
}

int a7m5_bootstrap_instance_identity(uint32_t id, void *output, int count, int *result)
{
    if (id != 0x00a50000 || !result) return 0;
    *result = -1;
    if (!output || count != 6 || !ui_model_valid()) return 1;
    int fd = open("/tmp/a7m5-ui/instance.mac", O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return 1;
    struct stat info;
    unsigned char mac[6], extra;
    int valid = !identity_fstat(fd, &info) && S_ISREG(info.st_mode) && info.st_size == 6;
    if (valid) valid = read(fd, mac, 6) == 6 && read(fd, &extra, 1) == 0 && (mac[0] & 3) == 2;
    if (close(fd)) valid = 0;
    if (!valid) return 1;
    memcpy(output, mac, 6);
    *result = 6;
    dprintf(2, "M5_INSTANCE_IDENTITY id=%#x returned=6 source=local_virtual_instance_file factory=0 nic=none\n", id);
    return 1;
}

int a7m5_bootstrap_mpr_resource(uint32_t id, void *output, int count, int *result)
{
    if (!result) return 0;
    for (size_t i = 0; i < sizeof(ui_mpr_resources) / sizeof(ui_mpr_resources[0]); ++i) {
        if (ui_mpr_resources[i].id != id) continue;
        *result = -1;
        if (!output || count != 8 || !ui_model_valid()) return 1;
        for (size_t j = 0; j < sizeof(ui_mpr_tokens) / sizeof(ui_mpr_tokens[0]); ++j)
            if (!reservation_present(ui_mpr_tokens[j])) return 1;
        memcpy(output, &ui_mpr_resources[i].value, 8);
        *result = 8;
        dprintf(2, "M5_MPR_RESOURCE id=%#x value=%#lx returned=8 cold_init_only=1\n",
                id, (unsigned long)ui_mpr_resources[i].value);
        return 1;
    }
    return 0;
}

uint64_t a7m5_bootstrap_cache_resource(uint32_t id)
{
    if ((id!=0xfa0191 && id!=0xfa0192) || !ui_model_valid() || !reservation_present(UI_CACHE_TOKEN)) return 0;
    uint64_t value=id==0xfa0191 ? UI_CACHE_BEGIN:UI_CACHE_BYTES;
    dprintf(2,"M5_UI_CACHE_RESOURCE id=%#x value=%#lx reserved=1 profile=virtual-ui-cache16-v1 not_Sony_data=1 original_arena_table_modified=0\n",
            id,(unsigned long)value);
    return value;
}

uint64_t a7m5_bootstrap_board_resource(uint32_t id)
{
    if (!reservation_present(UI_MP_TOKEN)) return 0;
    uint64_t value = id == 0xfa01a3 ? UI_BOARD_BEGIN : id == 0xfa01a4 ? UI_BOARD_BYTES : 0;
    if (value) dprintf(2, "M5_BOARD_RESOURCE id=%#x value=%#lx reserved=1\n", id, (unsigned long)value);
    return value;
}

int a7m5_bootstrap_mp_resource(uint32_t id, void *output, int count)
{
    if (!output || count != 8 || (id != 0xfa0254 && id != 0xfa0255) ||
        !reservation_present(UI_MP_TOKEN)) return -1;
    int fd = open("/dev/mem", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    void *p = mmap(NULL, UI_MP_BYTES, PROT_READ, MAP_SHARED, fd, UI_MP_BEGIN);
    close(fd);
    if (p == MAP_FAILED) return -1;
    unsigned char hash[32];
    ui_sha256(p, UI_MP_BYTES, hash);
    int valid = !memcmp(hash, ui_mp_sha256, sizeof(hash));
    if (munmap(p, UI_MP_BYTES) || !valid) return -1;
    uint64_t value = id == 0xfa0254 ? UI_MP_BEGIN : UI_MP_BYTES;
    memcpy(output, &value, sizeof(value));
    dprintf(2, "M5_MP_RESOURCE id=%#x count=8 returned=8 value=%#lx CPIR_sha_verified=1\n",
            id, (unsigned long)value);
    return 8;
}

int a7m5_bootstrap_install_ui(void *original_grm_init)
{
    static int installed;
    static void *held_gpe, *held_obj, *held_ui, *held_display, *held_dataflow;
    if (installed) return 0;
    if (!ui_model_valid()) return 5;
    if (!reservation_present(UI_DMM_TOKEN) || !reservation_present(UI_MP_TOKEN) ||
        !reservation_present(UI_GPE_RAM_TOKEN)) {
        dprintf(2, "M5_BOOTSTRAP_UI functional DMM/MP/virtual GPE backing absent\n"); return 5;
    }
    held_obj = dlopen("/usr/lib/libObj.so", RTLD_NOW | RTLD_NOLOAD);
    if (!held_obj || dlsym(held_obj, "grm_init") != original_grm_init) {
        dprintf(2, "M5_BOOTSTRAP_UI original grm_init mapping differs\n");
        return 5;
    }
    /* libObj loads GPE at runtime, so it need not be resident at the grm_init boundary. */
    held_gpe = dlopen("/usr/lib/libgpe.so", RTLD_NOW | RTLD_GLOBAL);
    if (!held_gpe) { dprintf(2, "M5_BOOTSTRAP_UI libgpe load failed: %s\n", dlerror()); return 5; }
    held_ui = dlopen("/tmp/a7m5-ui/liba7m5-ui.so", RTLD_NOW | RTLD_LOCAL);
    if (!held_ui) { dprintf(2, "M5_BOOTSTRAP_UI backend load failed: %s\n", dlerror()); return 5; }
    typedef int (*installer)(const struct a7m5_ui_profile *, void *, void *);
    installer install;
    void *symbol = dlsym(held_ui, "a7m5_ui_install");
    memcpy(&install, &symbol, sizeof(install));
    if (!install) return 5;
    struct a7m5_ui_profile profile = {
        .ram = ui_ram, .ram_count = sizeof(ui_ram) / sizeof(ui_ram[0]),
        .dmm = ui_dmm, .dmm_count = sizeof(ui_dmm) / sizeof(ui_dmm[0]),
        .callbacks = NULL, .callback_count = 0, .log_fd = 2
    };
    int rc = install(&profile, held_gpe, held_obj);
    dprintf(2, "M5_BOOTSTRAP_UI install rc=%d\n", rc);
    retain_recovery_state(rc);
    if (rc) return rc;
    const char *display = getenv("A7M5_UI_DISPLAY");
    if (display && !strcmp(display, "1")) {
        if (!reservation_present(UI_LCD_TOKEN)) { dprintf(2, "M5_BOOTSTRAP_LCD exclusive reservation absent\n"); return 5; }
        held_dataflow = dlopen("/usr/lib/dataflowInfraFramework.so", RTLD_LAZY | RTLD_NOLOAD);
        held_display = dlopen("/tmp/a7m5-ui/liba7m5-display.so", RTLD_NOW | RTLD_LOCAL);
        if (!held_dataflow || !held_display) {
            dprintf(2, "M5_BOOTSTRAP_LCD load failed: %s\n", dlerror()); return 5;
        }
        typedef int (*display_installer)(const struct a7m5_display_profile *, void *, void *);
        display_installer attach;
        symbol = dlsym(held_display, "a7m5_display_install");
        memcpy(&attach, &symbol, sizeof(attach));
        if (!attach) return 5;
        struct a7m5_display_profile p = {
            .mode = A7M5_DISPLAY_FUNCTIONAL_LCD,
            .ram = ui_ram, .ram_count = sizeof(ui_ram) / sizeof(ui_ram[0]),
            .dmm = ui_dmm, .dmm_count = sizeof(ui_dmm) / sizeof(ui_dmm[0]),
            .lcd = ui_lcd, .log_fd = 2
        };
        rc = attach(&p, held_obj, held_dataflow);
        dprintf(2, "M5_BOOTSTRAP_LCD install rc=%d\n", rc);
        retain_recovery_state(rc);
        if (rc) return rc;
    }
    const char *queue_profile = getenv("A7M5_UI_SOFTWARE_GPE");
    if (queue_profile) {
        int (*start_queue)(const char *);
        symbol = dlsym(held_ui, "a7m5_ui_start_queue");
        memcpy(&start_queue, &symbol, sizeof(start_queue));
        if (!start_queue || (strcmp(queue_profile, A7M5_UI_QUEUE_PROFILE) &&
                            strcmp(queue_profile, A7M5_UI_PANEL_PROFILE) &&
                            strcmp(queue_profile, A7M5_UI_DUAL_PROFILE))) return 5;
        rc = start_queue(queue_profile);
        dprintf(2, "M5_BOOTSTRAP_UI software_queue=%s rc=%d original_LIRO=0\n", queue_profile, rc);
        if (rc) return rc;
    }
    const char *mp_profile = getenv("A7M5_UI_MP_SCANOUT");
    if (mp_profile) {
        int (*start_mp)(const char *);
        if (!held_display || !queue_profile || strcmp(queue_profile,A7M5_UI_DUAL_PROFILE) ||
            strcmp(mp_profile,MP_FRAME_PROFILE)) return 5;
        symbol=dlsym(held_display,"a7m5_display_start_mp"); memcpy(&start_mp,&symbol,sizeof start_mp);
        if (!start_mp || (rc=start_mp(mp_profile))) return 5;
        dprintf(2,"M5_BOOTSTRAP_LCD MP_scanout=%s rc=0 original_LIRO=0\n",mp_profile);
    }
    installed = 1;
    return 0;
}
