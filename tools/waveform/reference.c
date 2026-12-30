// SPDX-License-Identifier: AGPL-3.0-or-later
// Host only. Independent LTE reference encoder, never linked into IDF.
#include <assert.h>
#include <complex.h>
#include <stdio.h>
#include <string.h>
#include "srsran/phy/enb/enb_dl.h"
#include "srsran/phy/sync/sss.h"
#include "srsran/phy/fec/turbo/turbocoder.h"
#include "srsran/phy/phch/prach.h"

static srsran_enb_dl_t enb;
static srsran_cell_t cell = {.id = 42,
                             .nof_ports = 1,
                             .nof_prb = 25,
                             .cp = SRSRAN_CP_NORM,
                             .phich_resources = SRSRAN_PHICH_R_1_6,
                             .phich_length = SRSRAN_PHICH_NORM,
                             .frame_type = SRSRAN_TDD};
static cf_t samples[4][7680] __attribute__((aligned(64)));
static cf_t *out[4] = {samples[0], samples[1], samples[2], samples[3]};
#include "bcch.h"

static void gen(void) {
    FILE *f = fopen("base.cf32", "wb");
    assert(f && !srsran_enb_dl_init(&enb, out, 25) && !srsran_enb_dl_set_cell(&enb, cell));
    assert(!srsran_regs_init_opts(&no_phich, cell, 0, false));
    for (int i = 0; i < 2; i++)
        assert(!srsran_softbuffer_tx_init(&tx[i], 25));
    // Serialize only the occupied PBCH subcarriers, without CRS or other channels.
    FILE *pb = fopen("pbch.cf32", "wb");
    assert(pb);
    for (int n = 0; n < 1024; n++) {
        uint8_t mib[24];
        memset(enb.sf_symbols[0], 0, 4200 * sizeof(cf_t));
        srsran_pbch_mib_pack(&cell, n, mib);
        assert(!srsran_pbch_encode(&enb.pbch, mib, enb.sf_symbols, n % 4));
        for (int j = 7; j <= 10; j++)
            assert(fwrite(enb.sf_symbols[0] + j * 300 + 114, sizeof(cf_t), 72, pb) == 72);
    }
    fclose(pb);
    for (int t = 0; t < 80; t++) {
        int sf = t % 10;
        if (sf % 5 == 2 || sf % 5 == 3) {
            memset(samples[0], 0, sizeof samples[0]);
        } else {
            srsran_dl_sf_cfg_t cfg = {
                .tti = t, .cfi = 2, .tdd_config = {.configured = true, .sf_config = 1, .ss_config = 0}};
            srsran_enb_dl_put_base(&enb, &cfg);
            cf_t *g = enb.sf_symbols[0];
            if (sf == 0) {
                // Mask PBCH but preserve the reference elements of antenna port 0.
                for (int j = 7; j <= 10; j++)
                    for (int k = 114; k < 186; k++)
                        if (j != 7 || k % 6 != cell.id % 6)
                            g[j * 300 + k] = 0;
            }
            // TS 36.211 6.11, TDD. Remove the upstream FDD default.
            if (sf % 5 == 0) {
                memset(g + 5 * 300, 0, 600 * sizeof(*g));
                for (int k = 0; k < 62; k++)
                    g[13 * 300 + 119 + k] = (sf ? enb.sss_signal5 : enb.sss_signal0)[k];
            }
            if (sf % 5 == 1) {
                memset(g + 3 * 300, 0, 11 * 300 * sizeof(*g));
                memcpy(g + 2 * 300 + 119, enb.pss_signal, 62 * sizeof(*g));
            }
            if (broadcast_at(t))
                put_si(&cfg, broadcast_at(t));
            srsran_enb_dl_gen_signal(&enb);
        }
        assert(fwrite(samples[0], sizeof(cf_t), 7680, f) == 7680);
    }
    fclose(f);
    srsran_enb_dl_free(&enb);
    srsran_regs_free(&no_phich);
    for (int i = 0; i < 2; i++)
        srsran_softbuffer_tx_free(&tx[i]);
}

int main(void) {
    srsran_use_standard_symbol_size(true);
    load_si();
    gen();
}
