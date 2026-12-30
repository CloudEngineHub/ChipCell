// SPDX-License-Identifier: AGPL-3.0-or-later
// Fixed ChipCell profile. All payloads here are synthetic.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "srsran/srsran.h"
#include "srsran/phy/enb/enb_dl.h"
#include "srsran/phy/ue/ue_ul.h"
#include "srsran/phy/phch/ra_dl.h"
#include "srsran/phy/phch/ra_ul.h"
#include "rar.h"

static srsran_enb_dl_t enb;
static srsran_ue_ul_t ul;
static srsran_softbuffer_tx_t tx;
static srsran_cell_t cell = {.id = 42,
                             .nof_ports = 1,
                             .nof_prb = 25,
                             .cp = SRSRAN_CP_NORM,
                             .phich_resources = SRSRAN_PHICH_R_1_6,
                             .phich_length = SRSRAN_PHICH_NORM,
                             .frame_type = SRSRAN_TDD};
static cf_t samples[4][7680] __attribute__((aligned(64)));
static cf_t *out[4] = {samples[0], samples[1], samples[2], samples[3]};
static srsran_dl_sf_cfg_t sf = {.cfi = 2,
                                .tdd_config = {.configured = true, .sf_config = 1, .ss_config = 0}};
static uint8_t msg[256] __attribute__((aligned(64)));
static uint8_t setup[8];

static FILE *output(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    return f;
}
static void grid(FILE *f, const cf_t *g) { assert(fwrite(g, sizeof(*g), 4200, f) == 4200); }

enum channel { RAR, SETUP, STATUS, DCCH, DRB };
static void payload(enum channel kind, int n) {
    memset(msg, 0, sizeof msg);
    if (kind == RAR) {
        assert(rar_prepare(msg, n % 64, n / 64, RAR_LAB_CRNTI));
        return;
    }
    if (kind == STATUS) {
        unsigned sn = n ? 1u << (n - 1) : 0;
        msg[0] = 0x21;
        msg[1] = 2;
        msg[2] = 0x1f;
        msg[3] = sn >> 6;
        msg[4] = sn << 2;
        return;
    }
    if (kind == SETUP) {
        msg[0] = msg[1] = 0x3f;
        msg[2] = 0x3c;
        memcpy(msg + 10, setup, sizeof setup);
    }
    // Last DRB vector independently exercises the XOR of all basis rows.
    if (kind == DRB && n == 1257)
        memset(msg, 0xff, 157);
    else if (n)
        msg[(kind == SETUP ? 4 : 0) + (n - 1) / 8] = 1u << ((n - 1) % 8);
}
static void pdsch(const char *path, enum channel kind, bool ndi) {
    static const int count[] = {64 * 18, 49, 11, 145, 1258};
    FILE *f = output(path);
    sf.tti = kind == RAR ? 19 : 34;
    bool wide = kind == DRB;
    // First grid is the control region and pilots. Subtract it before packing signs.
    for (int n = -1; n < count[kind]; ++n) {
        srsran_enb_dl_put_base(&enb, &sf);
        srsran_dci_dl_t dci = {.rnti = kind == RAR ? RAR_RNTI : RAR_LAB_CRNTI,
                               .format = SRSRAN_DCI_FORMAT1A,
                               .location = {.L = 2, .ncce = 0},
                               .alloc_type = SRSRAN_RA_ALLOC_TYPE2,
                               .pid = kind != RAR && kind != SETUP,
                               .tpc_pucch = kind != RAR};
        dci.type2_alloc.riv = srsran_ra_type2_to_riv(wide ? 8 : 3, wide ? 8 : 11, 25);
        dci.type2_alloc.mode = SRSRAN_RA_TYPE2_LOC;
        dci.type2_alloc.n_prb1a = SRSRAN_RA_TYPE2_NPRB1A_3;
        dci.tb[0].mcs_idx = wide ? 9 : (kind == RAR ? 0 : 2);
        dci.tb[0].ndi = ndi;
        srsran_dci_cfg_t cfg = {0};
        assert(!srsran_enb_dl_put_pdcch_dl(&enb, &cfg, &dci));
        if (n >= 0) {
            srsran_pdsch_cfg_t pd = {.rnti = dci.rnti};
            assert(!srsran_ra_dl_dci_to_grant(&cell, &sf, SRSRAN_TM1, false, &dci, &pd.grant));
            assert(pd.grant.tb[0].tbs == (wide ? 1256 : kind == RAR ? 56 : 144));
            pd.softbuffers.tx[0] = &tx;
            srsran_softbuffer_tx_reset(&tx);
            uint8_t *data[2] = {msg, NULL};
            payload(kind, n);
            assert(!srsran_enb_dl_put_pdsch(&enb, &pd, data));
        }
        grid(f, enb.sf_symbols[0]);
    }
    assert(!fclose(f));
}
static void control(void) {
    sf.tti = 31;
    FILE *f = output("phich.cf32");
    for (int ack = 0; ack < 2; ack++) {
        srsran_enb_dl_put_base(&enb, &sf);
        srsran_phich_grant_t grant = {.n_prb_lowest = 11};
        srsran_enb_dl_put_phich(&enb, &grant, ack);
        grid(f, enb.sf_symbols[0]);
    }
    assert(!fclose(f));
    sf.tti = 51;
    f = output("grants.cf32");
    for (int i = 0; i < 4; i++) {
        srsran_enb_dl_put_base(&enb, &sf);
        srsran_dci_ul_t dci = {.format = SRSRAN_DCI_FORMAT0,
                               .rnti = RAR_LAB_CRNTI,
                               .location = {.L = 2, .ncce = 0},
                               .freq_hop_fl = SRSRAN_RA_PUSCH_HOP_DISABLED,
                               .tpc_pusch = 1,
                               .dai = 3,
                               .is_tdd = true};
        dci.type2_alloc.riv = srsran_ra_type2_to_riv(3, 11, 25);
        dci.tb.ndi = i & 1;
        dci.tb.mcs_idx = i < 2 ? 0 : 4;
        srsran_dci_cfg_t cfg = {0};
        srsran_dci_msg_t packed = {0};
        assert(!srsran_dci_msg_pack_pusch(&cell, &sf, &cfg, &dci, &packed));
        // This srsRAN revision omits TDD DAI when packing DCI 0.
        assert(packed.nof_bits >= 25);
        packed.payload[22] = packed.payload[23] = 1;
        assert(!srsran_pdcch_encode(&enb.pdcch, &sf, &packed, enb.sf_symbols));
        grid(f, enb.sf_symbols[0]);
    }
    assert(!fclose(f));
}
static void pucch(bool ack) {
    srsran_ul_sf_cfg_t us = {.tti = ack ? 48 : 47, .tdd_config = sf.tdd_config};
    srsran_ue_ul_cfg_t cfg = {0};
    srsran_pucch_cfg_t *p = &cfg.ul_cfg.pucch;
    *p = (srsran_pucch_cfg_t){
        .rnti = RAR_LAB_CRNTI, .delta_pucch_shift = 1, .N_pucch_1 = 12, .I_sr = 12, .sr_configured = true};
    srsran_pusch_data_t data = {0};
    if (ack) {
        p->sps_enabled = true;
        p->n_pucch_1[0] = 12;
        data.uci.ack.ack_value[0] = 1;
        p->uci_cfg.ack[0].nof_acks = 1;
        p->uci_cfg.ack[0].tdd_ack_M = 1;
    } else {
        data.uci.scheduling_request = true;
        p->uci_cfg.is_scheduling_request_tti = true;
    }
    assert(1 == srsran_ue_ul_encode(&ul, &us, &cfg, &data));
    assert(p->n_pucch == (ack ? 12 : 0));
    FILE *f = output(ack ? "ack.cf32" : "sr.cf32");
    assert(fwrite(samples[0], sizeof(cf_t), 7680, f) == 7680 && !fclose(f));
}
static void pilots(void) {
    srsran_ul_sf_cfg_t us = {.tti = 27, .tdd_config = sf.tdd_config};
    srsran_ue_ul_cfg_t cfg = {.grant_available = true};
    srsran_pusch_cfg_t *pusch = &cfg.ul_cfg.pusch;
    srsran_dci_ul_t dci = {.rnti = RAR_LAB_CRNTI, .freq_hop_fl = SRSRAN_RA_PUSCH_HOP_DISABLED};
    dci.type2_alloc.riv = srsran_ra_type2_to_riv(3, 11, 25);
    srsran_pusch_hopping_cfg_t hop = {.n_sb = 1, .hop_mode = 1};
    assert(!srsran_ra_ul_dci_to_grant(&cell, &us, &hop, &dci, &pusch->grant));
    pusch->rnti = RAR_LAB_CRNTI;
    pusch->softbuffers.tx = &tx;
    for (int i = 0; i < 2; i++)
        pusch->grant.n_prb_tilde[i] = 11;
    memset(msg, 0, sizeof msg);
    srsran_pusch_data_t data = {.ptr = msg};
    srsran_softbuffer_tx_reset(&tx);
    assert(1 == srsran_ue_ul_encode(&ul, &us, &cfg, &data));
    FILE *f = output("pusch.cf32");
    grid(f, ul.sf_symbols);
    assert(!fclose(f));
}
int main(void) {
    srsran_use_standard_symbol_size(true);
    FILE *f = fopen("setup.bin", "rb");
    assert(f && fread(setup, 1, sizeof setup, f) == sizeof setup && !fclose(f));
    assert(!srsran_enb_dl_init(&enb, out, 25) && !srsran_enb_dl_set_cell(&enb, cell));
    assert(!srsran_softbuffer_tx_init(&tx, 25));
    pdsch("rar.cf32", RAR, false);
    pdsch("setup.cf32", SETUP, true);
    pdsch("status.cf32", STATUS, true);
    pdsch("dcch.cf32", DCCH, false);
    pdsch("drb0.cf32", DRB, false);
    pdsch("drb1.cf32", DRB, true);
    control();
    srsran_enb_dl_free(&enb);
    assert(!srsran_ue_ul_init(&ul, samples[0], 25) && !srsran_ue_ul_set_cell(&ul, cell));
    pucch(false);
    pucch(true);
    pilots();
    srsran_ue_ul_free(&ul);
    srsran_softbuffer_tx_free(&tx);
}
