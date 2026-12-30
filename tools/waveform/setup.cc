// SPDX-License-Identifier: AGPL-3.0-or-later
#include "srsran/asn1/rrc/dl_ccch_msg.h"
#include <cstdio>
#include <cassert>
using namespace asn1;
using namespace asn1::rrc;
int main() {
    dl_ccch_msg_s ccch;
    auto &setup = ccch.msg.set_c1().set_rrc_conn_setup();
    setup.rrc_transaction_id = 0;
    auto &cfg = setup.crit_exts.set_c1().set_rrc_conn_setup_r8().rr_cfg_ded;
    cfg.srb_to_add_mod_list_present = true;
    cfg.srb_to_add_mod_list.resize(1);
    auto &s = cfg.srb_to_add_mod_list[0];
    s.srb_id = 1;
    s.rlc_cfg_present = s.lc_ch_cfg_present = true;
    s.rlc_cfg.set_default_value();
    s.lc_ch_cfg.set_default_value();
    cfg.mac_main_cfg_present = true;
    cfg.mac_main_cfg.set_default_value();
    cfg.phys_cfg_ded_present = true;
    auto &phy = cfg.phys_cfg_ded;
    phy.sched_request_cfg_present = true;
    auto &sr = phy.sched_request_cfg.set_setup();
    sr.sr_pucch_res_idx = 0;
    sr.sr_cfg_idx = 12;
    sr.dsr_trans_max = decltype(sr.dsr_trans_max)::n64;
    phy.pucch_cfg_ded_present = true;
    auto &p = phy.pucch_cfg_ded;
    p.ack_nack_repeat.set_release();
    p.tdd_ack_nack_feedback_mode_present = true;
    p.tdd_ack_nack_feedback_mode = decltype(p.tdd_ack_nack_feedback_mode)::bundling;
    uint8_t bytes[128] = {};
    bit_ref b(bytes, sizeof(bytes));
    assert(ccch.pack(b) == SRSASN_SUCCESS);
    printf("RRC %d bytes ", b.distance_bytes());
    for (int i = 0; i < b.distance_bytes(); i++)
        printf("%02x", bytes[i]);
    puts("");
    FILE *f = fopen("setup.bin", "wb");
    assert(f && b.distance_bytes() == 8 && fwrite(bytes, 1, 8, f) == 8);
    fclose(f);
}
