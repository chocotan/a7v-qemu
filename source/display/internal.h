#ifndef A7M5_DISPLAY_INTERNAL_H
#define A7M5_DISPLAY_INTERNAL_H
#include "display.h"
#define DISPLAY_QUEUE 0x828808e1u
#define DISPLAY_MAX_TICKETS 16
struct display_ticket;
struct display_io {
    void *user;
    int (*map)(void *, uint64_t, size_t, int, struct a7m5_ui_map *);
    int (*unmap)(void *, struct a7m5_ui_map *);
    int (*done)(void *, uintptr_t owner, uint64_t epoch);
};
struct display_core {
    pthread_mutex_t mutex, lcd_mutex;
    pthread_cond_t changed;
    struct display_io io;
    struct a7m5_display_stats stats;
    struct a7m5_ui_range lcd;
    struct a7m5_ui_range ram[A7M5_UI_MAX_RANGES], dmm[A7M5_UI_MAX_RANGES];
    size_t ram_count, dmm_count;
    struct a7m5_ui_map retained[4];
    size_t retained_count;
    size_t slot_bytes;
    uint64_t epoch, lcd_sequence;
    uintptr_t registered_processor, registered_callback;
    uint64_t registration;
    struct display_ticket *waiting;
    int initialized;
};
int display_core_init(struct display_core *, const struct a7m5_display_profile *, const struct display_io *);
int display_core_destroy(struct display_core *); /* refuses outstanding tickets */
void display_fault(struct display_core *, const char *);
struct display_ticket *display_prepare(struct display_core *, uintptr_t, const struct fc_update *,
                                       const struct fc_pixels *, unsigned char *owned_pixels);
/* prepare owns pixels on success only; each returned ticket owns one reference. */
int display_bind(struct display_core *, struct display_ticket *, uintptr_t native_message,
                 uint32_t destination, uint32_t source, const void *, size_t);
void display_sent(struct display_core *, struct display_ticket *, int send_status);
struct display_ticket *display_transfer(struct display_core *, uintptr_t native_message,
                                       uintptr_t dataflow_object, uint32_t queue, uint32_t source,
                                       const void *copied_body, size_t);
void display_receiver_freed(struct display_core *, struct display_ticket *, int free_status);
void display_drop(struct display_core *, struct display_ticket *);
int display_register(struct display_core *, uintptr_t processor, uintptr_t actual_callback, uintptr_t expected);
int display_consume(struct display_core *, struct display_ticket *, uintptr_t dataflow_object,
                    uintptr_t processor, uintptr_t callback, uintptr_t callback_owner,
                    uint32_t source, const void *body, size_t);
int display_observe(struct display_core *, uintptr_t, const struct fc_update *, const struct fc_pixels *, unsigned char *);
int display_publish(struct display_core *, uint64_t epoch, const struct fc_pixels *, const unsigned char *);
#endif
