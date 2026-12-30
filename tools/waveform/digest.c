// SPDX-License-Identifier: GPL-3.0-or-later
// Reuse the firmware's page expansion, PBCH overlay and hash, with 0 Hz correction.
#include <assert.h>
#include <stdio.h>
#include "replay.h"

int main(void) {
    static uint32_t a[A_WORDS], b[B_WORDS];
    playback p;
    assert(set_tx_hz(0) && preload(&p, a, b));
    stage_lead(&p, 0);
    printf("#define DIGEST_HZ (%d)\n", tx_hz());
    puts("static const uint32_t expected_digest[HALF_COUNT] = {");
    for (unsigned h = 0; h < HALF_COUNT; h++) {
        stage_tail(&p, h);
        assert(verify(&p, h));
        if (h % 8 == 0)
            fputs("    ", stdout);
        uint32_t value = bank_digest(&p);
        printf("%uu,", value);
        if (h % 8 == 7)
            putchar('\n');
        else
            fputs(value < 1000000000u ? "  " : " ", stdout);
        if (!(h & 1))
            render_pbch((h + 2) / 2);
        stage_base(&p, h + 1);
        if (h & 1)
            overlay(&p);
    }
    puts("};");
    return fflush(stdout) != 0;
}
