#ifndef A7M5_UI_SETUP_H
#define A7M5_UI_SETUP_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stddef.h>
#endif

typedef unsigned char m5_setup_u8;
typedef unsigned short m5_setup_u16;
typedef unsigned int m5_setup_u32;
typedef unsigned long long m5_setup_u64;
typedef long long m5_setup_s64;

#define A7M5_UI_SETUP_PROFILE "ui-setup-functional-v1"
#define A7M5_UI_SETUP_CLOCK "virtual-clock-v1"
#define A7M5_UI_SETUP_LOCALE_DISABLED "disabled"
#define A7M5_UI_SETUP_LOCALE_ENGLISH "ui-locale-english-v1"
#define A7M5_UI_SETUP_DESTINATION_FIRST 0x010d008fU
#define A7M5_UI_SETUP_DESTINATION_LAST 0x010d00b1U
#define A7M5_UI_SETUP_DESTINATION_M5 0x010d0189U
#define A7M5_UI_SETUP_DESTINATIONS 36U
#define A7M5_UI_SETUP_LANGUAGE 0x02cf03ffU
#define A7M5_UI_SETUP_SUMMER_NAME 0x010d00bfU
#define A7M5_UI_SETUP_LOCALE_COUNT 38U
#define A7M5_UI_SETUP_ENGLISH 0U
/* Pure ID whitelist shared by standalone monitors; never an availability claim. */
static inline int m5_setup_locale_index(m5_setup_u32 id)
{
    if (id >= A7M5_UI_SETUP_DESTINATION_FIRST && id <= A7M5_UI_SETUP_DESTINATION_LAST)
        return (int)(id - A7M5_UI_SETUP_DESTINATION_FIRST);
    if (id == A7M5_UI_SETUP_DESTINATION_M5) return 35;
    if (id == A7M5_UI_SETUP_LANGUAGE) return 36;
    if (id == A7M5_UI_SETUP_SUMMER_NAME) return 37;
    return -1;
}
#define A7M5_UI_SETUP_MEDIA_DISABLED "disabled"
#define A7M5_UI_SETUP_MEDIA_SIMULATED "ui-media-simulated-v1"
#define A7M5_UI_SETUP_MEDIA_EMPTY "ui-media-empty-slots-v1"
#define A7M5_UI_SETUP_MEDIA_BASE 0x00cf0000U
#define A7M5_UI_SETUP_MEDIA_SLOTS 16U
#define A7M5_UI_SETUP_MEDIA_BYTES 64U
#define A7M5_UI_SETUP_MEDIA_CONFIGURED_SLOTS 2U
/* Virtual owner-assigned logical token; not a Sony factory media ID. */
#define A7M5_UI_SETUP_MEDIA_ID 0x7f4d0001U
#define A7M5_UI_SETUP_MEDIA_DEVICE 0xe100U
/* Original schema: 16x64 one-byte IDs plus the exact support inputs. */
static inline int m5_setup_media_index(m5_setup_u32 id)
{
    static const m5_setup_u32 support_ids[] = {
        0x00cf0400U,0x00cf0401U,0x00cf0402U,0x00cf0404U,0x00cf0405U,
        0x00cf0406U,0x00cf0407U,0x00cf0408U,0x00cf0409U,0x00cf040aU,
        0x00cf040bU,0x00cf040cU,0x00cf040dU,0x00cf040eU,
        0x010d006cU,0x010d0085U,0x0115005bU
    };
    unsigned i;
    if (id >= A7M5_UI_SETUP_MEDIA_BASE &&
        id - A7M5_UI_SETUP_MEDIA_BASE < A7M5_UI_SETUP_MEDIA_SLOTS*A7M5_UI_SETUP_MEDIA_BYTES)
        return (int)(id - A7M5_UI_SETUP_MEDIA_BASE);
    for (i=0;i<sizeof(support_ids)/sizeof(support_ids[0]);i++)
        if (id==support_ids[i]) return 1024+(int)i;
    return -1;
}
/* Pinned M5 appFw: 0x3b27004 reads the request, 0x3b27018 writes its mirror;
 * 0x352ae80 registers the guide flag. Read frequency alone does not identify a setting. */
#define A7M5_UI_SETUP_REQUEST 0x02cf0014U
#define A7M5_UI_SETUP_MIRROR 0x01070140U
#define A7M5_UI_SETUP_GUIDE 0x02cf136bU
#define A7M5_UI_SETUP_DATE_QID 0x0090013dU
#define A7M5_UI_SETUP_DATE_BYTES 48U
#define A7M5_UI_SETUP_DATE_PAYLOAD_BYTES 32U

enum m5_setup_result {
    M5_SETUP_OK = 0,
    M5_SETUP_INVALID = -1,
    M5_SETUP_UNSUPPORTED = -2,
    M5_SETUP_IO = -3,
    M5_SETUP_ROLLBACK = -4,
    M5_SETUP_GENERATION = -5
};

/* Caller zero-initializes storage and serializes every operation, including complete/
 * restore transactions. Storage belongs to one generation, never appFw.
 */
struct m5_ui_setup {
    m5_setup_u64 generation, revision, anchor_ns, last_ns;
    m5_setup_s64 utc_ms;
    int (*monotonic_ns)(void *, m5_setup_u64 *);
    void *clock_context;
    m5_setup_u8 fields[3], date[16], zone[8];
    unsigned initialized;
    m5_setup_u8 locale[A7M5_UI_SETUP_LOCALE_COUNT];
    unsigned locale_initialized, locale_enabled;
    m5_setup_u8 media_config[A7M5_UI_SETUP_MEDIA_BYTES*A7M5_UI_SETUP_MEDIA_CONFIGURED_SLOTS];
    unsigned media_empty;
    unsigned media_initialized, media_enabled;
};

/* Explicit initial values; no firmware default, RTC, bank seed or environment lookup. */
int a7m5_ui_setup_init(struct m5_ui_setup *, const char *profile,
                     m5_setup_u64 generation, const m5_setup_u8 fields[3],
                     const m5_setup_u8 date[16], const m5_setup_u8 zone[8],
                     int (*monotonic_ns)(void *, m5_setup_u64 *), void *context);
/* Stateless size remains limited to the three original guide fields. */
int a7m5_ui_setup_size(m5_setup_u32 id);
/* Base init disables locale. The first explicit choice is generation-fixed.
 * summer_name is required raw1/2 when enabled; raw1 selects virtual logical0,
 * raw2 logical1. Text/factory region semantics remain unknown. Disabled ignores it.
 */
int a7m5_ui_setup_locale_init(struct m5_ui_setup *, const char *locale_profile,
                            m5_setup_u64 generation, unsigned summer_name);
int a7m5_ui_setup_media_init(struct m5_ui_setup *, const char *media_profile,
                           m5_setup_u64 generation);
/* Fixed32B immutable config chunk; does not enumerate devices or signal readiness. */
int a7m5_ui_setup_media_chunk(struct m5_ui_setup *, m5_setup_u64 generation,
                            m5_setup_u32 first_id, void *, size_t bytes);
int a7m5_ui_setup_object_size(const struct m5_ui_setup *, m5_setup_u64 generation,
                             m5_setup_u32 id);
/* Exact lengths only; read/write success is the actual byte count (1). */
int a7m5_ui_setup_read(struct m5_ui_setup *, m5_setup_u64 generation,
                     m5_setup_u32 id, void *, size_t bytes);
int a7m5_ui_setup_write(struct m5_ui_setup *, m5_setup_u64 generation,
                      m5_setup_u32 id, const void *, size_t bytes);
/* In-place full48B user direct-sync envelope; no allocation, enqueue or free.
 * Handles data op2 and op0 reasons1/2. Other ops/reason4 are refused unchanged.
 */
int a7m5_ui_setup_date(struct m5_ui_setup *, m5_setup_u64 generation,
                     m5_setup_u32 qid, void *message, size_t bytes);
/* Native osal_snd_sync_direct strips16B before callback: use this32B entry.
 * Never subtract16 from a native body pointer: those bytes are OSAL metadata.
 * On failure, adapter must emit an explicit native error, never leave a zero ACK.
 */
int a7m5_ui_setup_date_payload(struct m5_ui_setup *, m5_setup_u64 generation,
                             m5_setup_u32 qid, void *payload, size_t bytes);

/* Adapter callbacks use exact-byte-count success for read/write, even if the native
 * Backup_write wrapper uses a different status convention. They must share storage.
 */
struct m5_setup_backup_io {
    void *context;
    m5_setup_u64 generation;
    int (*size)(void *, m5_setup_u32);
    int (*read)(void *, m5_setup_u32, void *, size_t);
    int (*write)(void *, m5_setup_u32, const void *, size_t);
};
struct m5_setup_undo {
    m5_setup_u64 generation;
    m5_setup_u8 fields[3];
    unsigned valid;
};
/* Read original bytes -> write0/0/1 -> exact readback; any failure restores all3.
 * Restore also reads back every original byte; rollback failure is a separate error.
 */
int a7m5_ui_setup_complete(const struct m5_setup_backup_io *, struct m5_setup_undo *);
int a7m5_ui_setup_restore(const struct m5_setup_backup_io *, struct m5_setup_undo *);

#endif
