#include <errno.h>
#include <string.h>
#include "sender.h"
#include "virtual_button_packet.h"

int m5_key_edge(const struct m5_native_sender *api, uint32_t code, int down,
                struct m5_edge_result *out)
{
    struct m5_infra_input_event32 packet;
    if (!out) return 2;
    *out = (struct m5_edge_result){.result = 2};
    if (!api || !api->allocate || !api->set_source || !api->send || !api->free_message ||
        m5_virtual_button_packet(&packet, code, down)) return 2;
    out->allocation_rc = api->allocate(M5_ORIGINAL_INPUT_QUEUE, &out->message, 32, 1);
    if (out->allocation_rc) {
        out->owner = out->message ? M5_OWNER_UNKNOWN : M5_NO_MESSAGE;
        return out->result = 4;
    }
    if (!out->message) return out->result = 8;
    out->owner = M5_CALLER_OWNS;
    memcpy(out->message, &packet, sizeof packet);
    api->set_source(out->message, M5_ORIGINAL_INPUT_QUEUE);
    out->send_rc = api->send(M5_ORIGINAL_INPUT_QUEUE, out->message);
    if (!out->send_rc) {
        out->owner = M5_TRANSFERRED;
        return out->result = 0;
    }
    out->cleanup_rc = api->free_message(M5_ORIGINAL_INPUT_QUEUE, out->message);
    if (!out->cleanup_rc) out->owner = M5_NO_MESSAGE;
    return out->result = out->cleanup_rc ? 6 : 5;
}

int m5_key_pair(const struct m5_native_sender *api, uint32_t code,
                int (*wait_50ms)(void), struct m5_pair_result *out)
{
    if (!out) return 2;
    *out = (struct m5_pair_result){0};
    if (!wait_50ms) return 2;
    int rc = m5_key_edge(api, code, 1, &out->on);
    if (rc) return rc;
    out->wait_rc = wait_50ms();
    out->wait_errno = out->wait_rc ? errno : 0;
    out->off_attempted = 1;
    rc = m5_key_edge(api, code, 0, &out->off);
    if (rc) return 9; /* ON was submitted, OFF was not: release remains uncertain. */
    return out->wait_rc ? 7 : 0;
}
