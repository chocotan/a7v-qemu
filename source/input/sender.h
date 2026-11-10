#ifndef M5_KEY_SENDER_H
#define M5_KEY_SENDER_H
#include "input_abi.h"

enum m5_message_owner { M5_NO_MESSAGE, M5_CALLER_OWNS, M5_TRANSFERRED, M5_OWNER_UNKNOWN };
struct m5_edge_result {
    int result, allocation_rc, send_rc, cleanup_rc;
    enum m5_message_owner owner;
    void *message;
};
struct m5_pair_result {
    struct m5_edge_result on, off;
    int off_attempted, wait_rc, wait_errno;
};
/* Zero means submitted to native UIPC, never proof of AP consumption. */
int m5_key_edge(const struct m5_native_sender *, uint32_t, int, struct m5_edge_result *);
int m5_key_pair(const struct m5_native_sender *, uint32_t, int (*wait_50ms)(void),
                struct m5_pair_result *);
#endif
