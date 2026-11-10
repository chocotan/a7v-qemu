"""The virtual UPM factor store must answer only the modelled commands in place."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_upm_factor_store_echoes_commands_and_rejects_unknown(tmp_path):
    main = tmp_path / 'main.c'
    main.write_text(r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "factor_contract.h"

static void set_pattern(unsigned char *body, unsigned char seed)
{
    for (unsigned i = 0; i < FC_BYTES; ++i) body[i] = (unsigned char)(seed + i);
}

int main(void)
{
    struct fc_state state;
    unsigned char body[FC_BYTES];
    unsigned char saved[FC_BYTES];

    fc_init(&state, 0);
    assert(state.default_index == 0 && state.revision == 0);

    /* GET on the empty store: the command word is echoed, the record stays zero. */
    memset(body, 0, sizeof body);
    *(uint32_t *)body = FC_GET;
    body[28] = 1;
    assert(fc_dispatch(&state, body, FC_BYTES) == 0);
    assert(*(uint32_t *)body == FC_GET && state.gets == 1 && state.revision == 0);
    for (unsigned i = 4; i < FC_BYTES; ++i) assert(!body[i]);

    /* SET stores exactly the 68 record bytes for the selected slot and echoes them. */
    set_pattern(body, 0x11);
    *(uint32_t *)body = FC_SET;
    body[28] = 2;
    assert(fc_dispatch(&state, body, FC_BYTES) == 0);
    assert(state.sets == 1 && state.revision == 1 && state.last_selection == 1);
    unsigned char stored[FC_RECORD];
    memcpy(stored, body + 4, FC_RECORD);
    assert(stored[0] == 0x15 && stored[FC_RECORD - 1] == (unsigned char)(0x11 + FC_BYTES - 1));

    /* A different slot keeps its own record; the stored one survives a GET. */
    memset(body, 0, sizeof body);
    *(uint32_t *)body = FC_GET;
    body[28] = 0;
    assert(fc_dispatch(&state, body, FC_BYTES) == 0);
    for (unsigned i = 4; i < FC_BYTES; ++i) assert(!body[i]);
    body[28] = 2;
    assert(fc_dispatch(&state, body, FC_BYTES) == 0);
    assert(!memcmp(body + 4, stored, FC_RECORD));

    /* Any other selection value falls back to the module default slot. */
    set_pattern(body, 0x22);
    *(uint32_t *)body = FC_SET_EX;
    body[28] = 7;
    assert(fc_dispatch(&state, body, FC_BYTES) == 0);
    assert(state.last_selection == 0 && state.default_written == 1);
    memset(body, 0, sizeof body);
    *(uint32_t *)body = FC_GET;
    body[28] = 0;
    assert(fc_dispatch(&state, body, FC_BYTES) == 0);
    assert(body[4] == 0x26 && state.revision == 2 && state.sets == 2);

    /* Sizes and commands outside the original dispatch are refused, left untouched. */
    for (size_t bytes = 0; bytes <= FC_BYTES + 4; ++bytes) {
        if (bytes == FC_BYTES) continue;
        set_pattern(body, 0x55);
        memcpy(saved, body, sizeof saved);
        assert(fc_dispatch(&state, body, bytes) == -EINVAL);
        assert(!memcmp(body, saved, sizeof saved));
    }
    for (uint32_t command = 0; command < 4; ++command) {
        set_pattern(body, 0x66);
        *(uint32_t *)body = 0x9200011cu + command;
        memcpy(saved, body, sizeof saved);
        assert(fc_dispatch(&state, body, FC_BYTES) == -EINVAL);
        assert(!memcmp(body, saved, sizeof saved));
    }
    assert(fc_dispatch(&state, NULL, FC_BYTES) == -EINVAL);
    assert(state.rejected == 76 + 4 + 1 && state.requests == 6 + 76 + 4 + 1);
    printf("FACTOR_OK requests=%llu gets=%llu sets=%llu rejected=%llu revision=%u\n",
           (unsigned long long)state.requests, (unsigned long long)state.gets,
           (unsigned long long)state.sets, (unsigned long long)state.rejected, state.revision);
    return 0;
}
''')
    binary = tmp_path / 'factor'
    subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-I',
                    str(ROOT / 'source/services/upm'), str(main),
                    str(ROOT / 'source/services/upm/factor_contract.c'), '-o', str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, check=True, text=True)
    assert 'FACTOR_OK requests=87 gets=4 sets=2 rejected=81 revision=2' in result.stdout


def test_upm_heat_channel_keeps_a_virtual_table(tmp_path):
    main = tmp_path / 'heat.c'
    main.write_text(r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "factor_contract.h"

int main(void)
{
    struct heat_state state;
    uint32_t body[4] = {0};
    heat_init(&state);

    body[0] = HEAT_GET_ALL;                       /* 8B request, the original AP step */
    assert(heat_dispatch(&state, body, HEAT_BYTES) == 0);
    assert(state.requests == 1 && state.gets == 1 && state.notifications_not_sent == 9);
    assert(state.revision == 0);

    body[0] = HEAT_GET; body[1] = 3;              /* no room for the reply word */
    memset(body + 2, 0, 8);
    assert(heat_dispatch(&state, body, HEAT_BYTES) == 0);
    assert(!body[2] && state.last_index == 3);

    /* The observed wire body is exactly 8B; other sizes are refused, not resized. */
    body[0] = HEAT_SET; body[1] = 2; body[2] = 0x1234;
    assert(heat_dispatch(&state, body, 12) == -EINVAL);
    body[0] = HEAT_GET; body[1] = 2;
    assert(heat_dispatch(&state, body, 12) == -EINVAL);
    assert(state.last_index == 3);   /* rejected before any table access */

    body[0] = 0x920119;                           /* not in the original dispatch */
    assert(heat_dispatch(&state, body, HEAT_BYTES) == -EINVAL);
    body[0] = HEAT_GET;
    assert(heat_dispatch(&state, body, 16) == -EINVAL);
    assert(heat_dispatch(&state, NULL, HEAT_BYTES) == -EINVAL);
    assert(state.rejected == 5 && state.requests == 7 && state.notifications_not_sent == 9);
    printf("HEAT_OK requests=%llu gets=%llu sets=%llu rejected=%llu revision=%u\n",
           (unsigned long long)state.requests, (unsigned long long)state.gets,
           (unsigned long long)state.sets, (unsigned long long)state.rejected, state.revision);
    return 0;
}
''')
    binary = tmp_path / 'heat'
    subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-I',
                    str(ROOT / 'source/services/upm'), str(main),
                    str(ROOT / 'source/services/upm/factor_contract.c'), '-o', str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, check=True, text=True)
    assert 'HEAT_OK requests=7 gets=2 sets=0 rejected=5 revision=0' in result.stdout


def test_upm_extra_channels_accept_only_modelled_commands(tmp_path):
    main = tmp_path / 'extra.c'
    main.write_text(r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "factor_contract.h"

int main(void)
{
    struct fe_state state;
    uint32_t body[4] = {0};
    fe_init(&state);
    body[0] = 0x920112; body[1] = 0x11;
    assert(fe_dispatch(&state, FE_QID_LENS, body, 12) == 0);
    assert(body[0] == 0x920112 && state.last_bytes == 12 && state.revision == 1);
    body[0] = 0x920202; body[1] = 7;
    assert(fe_dispatch(&state, FE_QID_MSS, body, 16) == 0);
    assert(state.last_qid == FE_QID_MSS && state.revision == 2);
    body[0] = 0x920202;
    assert(fe_dispatch(&state, 0x809243d8u, body, 16) == -EINVAL);  /* other qids stay refused */
    body[0] = 0x920119;
    assert(fe_dispatch(&state, FE_QID_MSS, body, 16) == -EINVAL);
    assert(fe_dispatch(&state, FE_QID_MSS, body, 4) == -EINVAL);
    assert(fe_dispatch(&state, FE_QID_MSS, body, 20) == -EINVAL);
    body[0] = 0x920118; body[1] = 5; body[2] = 5;   /* mss handle request: status only */
    assert(fe_dispatch(&state, FE_QID_MSS, body, 16) == 0);
    assert(body[0] == 0 && body[1] == 0 && body[2] == 0);
    body[0] = 0x920118;
    assert(fe_dispatch(&state, FE_QID_LENS, body, 16) == -EINVAL);
    assert(state.rejected == 5 && state.requests == 8 && state.notifications_not_sent == 3);
    printf("EXTRA_OK requests=%llu rejected=%llu revision=%u\n",
           (unsigned long long)state.requests, (unsigned long long)state.rejected, state.revision);
    return 0;
}
''')
    binary = tmp_path / 'extra'
    subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-I',
                    str(ROOT / 'source/services/upm'), str(main),
                    str(ROOT / 'source/services/upm/factor_contract.c'), '-o', str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, check=True, text=True)
    assert 'EXTRA_OK requests=8 rejected=5 revision=3' in result.stdout
