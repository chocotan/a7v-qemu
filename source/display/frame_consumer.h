#ifndef A7M5_FRAME_CONSUMER_H
#define A7M5_FRAME_CONSUMER_H
#include <stddef.h>
#include <stdint.h>

/* Relative VAs in fixed-SHA libObj.so; validate display abi.json/RX guards before binding. */
#define FC_BITMAP_VPTR 0x2b3e58u
#define FC_PROXY_PREPARE 0x101a44u
#define FC_PROXY_SELECT 0x1016d8u
#define FC_PROXY_UPDATE 0x101a80u
#define FC_ADDREF 0x1091c4u
#define FC_RELEASE 0x1091d8u
#define FC_READ_LOCK 0x109174u
#define FC_READ_UNLOCK 0x109188u
#define FC_ALLOCATED_RECT 0x109094u
#define FC_PHYSICAL 0x10914cu
#define FC_ROW_PIXELS 0x109348u
#define FC_SIZE 0x1090d8u
#define FC_FORMAT 0x1090ecu

struct fc_rect { uint16_t x, y, width, height; };
struct fc_update {
    uint32_t output_target;
    uint16_t width, height;
    struct fc_rect target;
    uint64_t physical;
};
_Static_assert(sizeof(struct fc_rect) == 8, "original Rectangle ABI");
_Static_assert(sizeof(struct fc_update) == 24, "original VDTIF_UpdateOsdRecord ABI");
_Static_assert(offsetof(struct fc_update, physical) == 16, "original physical offset");

/* Standard GRM C wrappers return status=0, unlike the void C++ ref/unlock slots.
 * All pointer arguments are process-local original objects, not physical addresses. */
struct fc_native {
    uintptr_t libobj_base;
    void *(*select_bitmap)(void *proxy);
    int (*addref)(void *bitmap);
    int (*release)(void *bitmap);
    int (*read_lock)(void *bitmap, int32_t timeout_ms, const void **bits);
    int (*read_unlock)(void *bitmap);
    int (*allocated_rect)(void *bitmap, const struct fc_rect **rect);
    int (*physical)(void *bitmap, uint64_t *physical);
    int (*row_pixels)(void *bitmap, int16_t *row_pixels);
    int (*size)(void *bitmap, uint64_t *bytes);
    int (*format)(void *bitmap, uint32_t *format);
    int (*readable)(const void *, size_t);
    int (*try_raster)(void);
    int (*unlock_raster)(void);
};
struct fc_pixels {
    uintptr_t bitmap;
    uint64_t physical, bytes;
    uint32_t width, height, row_pixels, format;
};

/* Call synchronously in the original producer strand AFTER prepare succeeded and
 * BEFORE update. The caller keeps the original proxy/resource owner alive and
 * supplies independent output storage. AddRef pins the bitmap, not its external
 * DMM allocation. This helper has no submit/ACK/callback or queue ownership API.
 * On failure, destination bytes are unspecified; metadata remains unchanged.
 * shortcut: format=1 RGBA4444 only, extend after another original format is pinned. */
int fc_copy_proxy(const struct fc_native *api, void *borrowed_proxy,
                  const struct fc_update *prepared_record, void *destination,
                  size_t capacity, struct fc_pixels *metadata);
#endif
