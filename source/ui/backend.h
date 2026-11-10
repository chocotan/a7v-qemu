#ifndef A7M5_UI_BACKEND_H
#define A7M5_UI_BACKEND_H
#include <stddef.h>
#include <stdint.h>
#include <pthread.h>

#define A7M5_UI_MAX_RANGES 32
#define A7M5_UI_MAX_CALLBACKS 16
#define A7M5_UI_MAX_SPAN 0x4000000UL
#define A7M5_UI_ERROR 5
struct a7m5_ui_range { uint64_t begin, end; }; /* end exclusive, page aligned */
struct a7m5_ui_profile {
    const struct a7m5_ui_range *ram, *dmm;
    size_t ram_count, dmm_count;
    const uintptr_t *callbacks; /* exact, independently verified callback entrypoints */
    size_t callback_count;
    int log_fd;
};
struct a7m5_ui_map {
    unsigned char *data;
    size_t capacity;
    void *mapping;
    size_t length;
};
struct a7m5_ui_io {
    void *user;
    int (*map)(void *, uint64_t, size_t, int write, struct a7m5_ui_map *);
    int (*unmap)(void *, struct a7m5_ui_map *);
    int (*send_draw_comp)(void *, uint32_t, const void *, size_t); /* nonzero success */
};
enum a7m5_ui_operation { A7M5_UI_FILL=0, A7M5_UI_BLIT=1, A7M5_UI_STRETCH=2,
    A7M5_UI_FRAMES=3, A7M5_UI_FLUSH=4, A7M5_UI_MULTI=7 };
struct a7m5_ui_callback { uint32_t sequence, reserved; uint64_t argument; };
struct a7m5_ui_error {
    uint32_t operation, sequence, source, item;
    const char *reason;
    size_t bytes;
    unsigned char parameters[0x318];
};
struct a7m5_ui_backend {
    pthread_mutex_t mutex;
    struct a7m5_ui_range ram[A7M5_UI_MAX_RANGES], dmm[A7M5_UI_MAX_RANGES];
    size_t ram_count, dmm_count;
    uintptr_t callbacks[A7M5_UI_MAX_CALLBACKS];
    size_t callback_count;
    struct a7m5_ui_io io;
    struct a7m5_ui_error error; /* first failure is retained; ordered Flush then fails closed */
    int initialized;
};
int a7m5_ui_backend_init(struct a7m5_ui_backend *, const struct a7m5_ui_profile *, const struct a7m5_ui_io *);
int a7m5_ui_backend_destroy(struct a7m5_ui_backend *); /* caller must quiesce workers */
int a7m5_ui_physical_ok(const struct a7m5_ui_backend *, uint64_t, size_t);
int a7m5_ui_submit(struct a7m5_ui_backend *, unsigned op, int gpe, int core,
                  uint32_t sequence, uint32_t source, const void *, size_t);

struct a7m5_lz_view {
    const unsigned char *input;
    size_t input_size, input_capacity;
    uint32_t format;
    uint16_t width, height;
};
struct a7m5_lz_image {
    unsigned char *bits;
    size_t capacity;
    uint32_t stride;
    uint16_t width, height;
};
struct a7m5_lz_io {
    void *user;
    int (*lock)(void *, struct a7m5_lz_image *); /* zero success; successful lock always paired */
    int (*unlock)(void *);
};
int a7m5_ui_lz_decode(const struct a7m5_lz_view *, const struct a7m5_lz_io *, const char **reason);

/* Explicit attach after RTLD_NOW loading, before AP drawing threads start. No constructor/interposer. */
int a7m5_ui_install(const struct a7m5_ui_profile *, void *gpe_handle, void *obj_handle);
int a7m5_ui_uninstall(void); /* caller must quiesce workers and retain both original handles */
/* Explicit resident software queue; caller retains DSOs through AP/process lifetime. */
int a7m5_ui_start_queue(const char *profile);
struct a7m5_ui_progress {
    uint64_t successful_workers, successful_barriers;
    uint64_t engine_workers[2], engine_barriers[2];
    unsigned active_workers, failed;
};
/* Display attaches after GPE install, and releases this pin before GPE uninstall. */
int a7m5_ui_display_retain(void);
int a7m5_ui_display_release(void);
int a7m5_ui_progress_wait(struct a7m5_ui_progress *, unsigned timeout_ms);
int a7m5_ui_raster_trylock(void); /* zero only while the real backend mutex is held */
int a7m5_ui_raster_unlock(void);

const struct a7m5_ui_error *a7m5_ui_last_error(void); /* read only while workers quiescent */
#endif
