#ifndef M5_INPUT_ABI_H
#define M5_INPUT_ABI_H
#include <stddef.h>
#include <stdint.h>

#define M5_ORIGINAL_INPUT_QUEUE UINT32_C(0x005503e0)
struct m5_infra_input_event32 {
    uint32_t event_code;
    int16_t tp_x, tp_y;
    int32_t status, prev_status, ex_info, repeat, from_type;
    uint8_t inh, opaque_tail[3];
};
_Static_assert(sizeof(struct m5_infra_input_event32) == 32, "M5 event size");
_Static_assert(offsetof(struct m5_infra_input_event32, tp_x) == 4, "M5 touch X");
_Static_assert(offsetof(struct m5_infra_input_event32, tp_y) == 6, "M5 touch Y");
_Static_assert(offsetof(struct m5_infra_input_event32, status) == 8, "M5 status");
_Static_assert(offsetof(struct m5_infra_input_event32, prev_status) == 12, "M5 previous");
_Static_assert(offsetof(struct m5_infra_input_event32, ex_info) == 16, "M5 extra");
_Static_assert(offsetof(struct m5_infra_input_event32, repeat) == 20, "M5 repeat");
_Static_assert(offsetof(struct m5_infra_input_event32, from_type) == 24, "M5 source type");
_Static_assert(offsetof(struct m5_infra_input_event32, inh) == 28, "M5 inhibition");
_Static_assert(offsetof(struct m5_infra_input_event32, opaque_tail) == 29, "M5 opaque tail");

/* M5 libosal_uipc a50fbb05...: W0 queue, X1 pointer, W2/W3 scalars. */
typedef int (*m5_alloc_fn)(uint32_t, void **, uint32_t, int32_t);
typedef void (*m5_source_fn)(void *, uint32_t);
typedef int (*m5_send_fn)(uint32_t, void *);
typedef int (*m5_receive_fn)(uint32_t, void **, int32_t);
typedef uint32_t (*m5_message_u32_fn)(void *);
struct m5_native_sender {
    m5_alloc_fn allocate;
    m5_source_fn set_source;
    m5_send_fn send;
    m5_send_fn free_message;
};
#endif
