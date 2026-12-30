// SPDX-License-Identifier: AGPL-3.0-or-later
// SI on subframes with PHICH m_i = 0 in TDD configuration 1.
#include "srsran/phy/phch/ra_dl.h"
#include "srsran/phy/common/phy_common.h"

static srsran_regs_t no_phich;
static srsran_softbuffer_tx_t tx[2];
static uint8_t si[2][256] __attribute__((aligned(64)));
static int len[2];
static const int rv1[4] = {0, 2, 3, 1};

static int broadcast_at(int t) {
    if (t % 20 == 5)
        return 1;
    if (t % 80 == 0)
        return 2;
    return 0;
}

static void load_si(void) {
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(i ? "sib2.tx" : "sib1.tx", "rb");
        assert(f);
        len[i] = fread(si[i], 1, sizeof si[i], f);
        assert(len[i] > 0 && len[i] < sizeof si[i]);
        fclose(f);
    }
}

static void put_si(srsran_dl_sf_cfg_t *sf, int block) {
    int i = block - 1;
    int rv = i ? 0 : rv1[(sf->tti / 20) % 4];
    srsran_dci_dl_t dci = {.rnti = SRSRAN_SIRNTI,
                           .format = SRSRAN_DCI_FORMAT1A,
                           .location = {.L = 2, .ncce = 0},
                           .alloc_type = SRSRAN_RA_ALLOC_TYPE2};
    // Six localized PRBs outside the centre occupied by SSS / PBCH.
    dci.type2_alloc.riv = srsran_ra_type2_to_riv(6, 2, 25);
    dci.type2_alloc.mode = SRSRAN_RA_TYPE2_LOC;
    dci.type2_alloc.n_prb1a = SRSRAN_RA_TYPE2_NPRB1A_3;
    int m = 0;
    while (m < 26 && srsran_ra_tbs_from_idx(m, 3) < len[i] * 8)
        m++;
    assert(m < 26);
    dci.tb[0].mcs_idx = m;
    dci.tb[0].rv = rv;
    srsran_dci_cfg_t cfg = {0};
    srsran_pdcch_set_regs(&enb.pdcch, &no_phich);
    assert(!srsran_enb_dl_put_pdcch_dl(&enb, &cfg, &dci));
    srsran_pdsch_cfg_t pd = {.rnti = SRSRAN_SIRNTI};
    assert(!srsran_ra_dl_dci_to_grant(&cell, sf, SRSRAN_TM1, false, &dci, &pd.grant));
    assert(pd.grant.tb[0].tbs >= len[i] * 8 && pd.grant.tb[0].tbs <= sizeof si[i] * 8);
    pd.softbuffers.tx[0] = &tx[i];
    if (!rv)
        srsran_softbuffer_tx_reset(&tx[i]);
    uint8_t *data[2] = {si[i], NULL};
    assert(!srsran_enb_dl_put_pdsch(&enb, &pd, data));
}
