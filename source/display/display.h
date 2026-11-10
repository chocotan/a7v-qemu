#ifndef A7M5_DISPLAY_H
#define A7M5_DISPLAY_H
#include "../ui/backend.h"
#include "frame_consumer.h"

/* No constructor/interposer. Install GPE first; uninstall display first.
 * All threads touching patched code must be quiescent for install/uninstall.
 * Caller retains this DSO through successful uninstall, especially return=6. */
enum a7m5_display_mode { A7M5_DISPLAY_OBSERVER=1, A7M5_DISPLAY_FUNCTIONAL_LCD=2 };
struct a7m5_display_profile {
    enum a7m5_display_mode mode;
    const struct a7m5_ui_range *ram, *dmm;
    size_t ram_count, dmm_count;
    struct a7m5_ui_range lcd; /* separate, exclusively reserved, page-aligned RAM; disjoint from DMM */
    int log_fd;
};
struct a7m5_display_stats {
    uint64_t prepared, bound, transferred, published, completed, rejected, outstanding;
    const char *failure; /* first failure retained, read while quiescent */
};
int a7m5_display_install(const struct a7m5_display_profile *, void *obj_handle, void *dataflow_handle);
int a7m5_display_uninstall(void); /* 5 rejected; 6 recovery required: retain DSO and handles */
int a7m5_display_start_mp(const char *profile); /* explicit process-lifetime original MP frame queue */
/* Producer/receiver threads must call before exit if they stop between hooks. Never frees native messages. */
void a7m5_display_thread_leave(void);
int a7m5_display_get_stats(struct a7m5_display_stats *);

/* Shared virtual LCD: 4096-byte header then two equal page-aligned pixel slots.
 * sequence is odd while writing and even/nonzero when committed. Readers read
 * sequence, metadata+selected pixels, sequence again; require same even value and SHA256.
 * All fields little-endian; format=1 is original GRM RGBA4444; padding retained. */
struct a7m5_display_lcd_header {
    char magic[8]; /* M5LCD001 */
    uint64_t sequence, epoch, bitmap, source_physical;
    uint32_t width, height, row_pixels, format;
    uint64_t pixel_bytes, slot_physical;
    unsigned char sha256[32];
    uint32_t slot, reserved;
};
_Static_assert(sizeof(struct a7m5_display_lcd_header)==112 && sizeof(uintptr_t)==8 &&
    offsetof(struct a7m5_display_lcd_header,sequence)==8 &&
    offsetof(struct a7m5_display_lcd_header,slot_physical)==64 &&
    offsetof(struct a7m5_display_lcd_header,sha256)==72, "LCD wire header ABI");
#endif
