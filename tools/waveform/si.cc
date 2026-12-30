// SPDX-License-Identifier: AGPL-3.0-or-later
// Host-only BCCH-DL-SCH UPER generator.
#include "srsran/asn1/rrc/bcch_msg.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace asn1;
using namespace asn1::rrc;

static void make1(bcch_dl_sch_msg_s &bcch) {
    auto &s = bcch.msg.set_c1().set_sib_type1();
    auto &a = s.cell_access_related_info;
    a.plmn_id_list.resize(1);
    auto &entry = a.plmn_id_list[0];
    entry.cell_reserved_for_oper = decltype(entry.cell_reserved_for_oper)::not_reserved;
    auto &plmn = entry.plmn_id;
    plmn.mcc_present = true;
    plmn.mcc[0] = 0;
    plmn.mcc[1] = 0;
    plmn.mcc[2] = 1;
    plmn.mnc.resize(2);
    plmn.mnc[0] = 0;
    plmn.mnc[1] = 1;
    a.tac.from_number(1);
    a.cell_id.from_number(0x101);
    a.cell_barred = decltype(a.cell_barred)::not_barred;
    a.intra_freq_resel = decltype(a.intra_freq_resel)::allowed;
    s.cell_sel_info.q_rx_lev_min = -65;
    s.freq_band_ind = 41;
    s.tdd_cfg_present = true;
    s.tdd_cfg.sf_assign = tdd_cfg_s::sf_assign_e_::sa1;
    s.tdd_cfg.special_sf_patterns = tdd_cfg_s::special_sf_patterns_e_::ssp0;
    s.sched_info_list.resize(1);
    s.sched_info_list[0].si_periodicity = si_periodicity_r12_e::rf8;
    s.si_win_len = decltype(s.si_win_len)::ms5;
    s.sys_info_value_tag = 1;
}

static void make2(bcch_dl_sch_msg_s &bcch) {
    auto &si = bcch.msg.set_c1().set_sys_info().crit_exts.set_sys_info_r8();
    si.sib_type_and_info.resize(1);
    auto &s = si.sib_type_and_info[0].set_sib2();
    auto &r = s.rr_cfg_common;
    auto &ra = r.rach_cfg_common;
    ra.preamb_info.nof_ra_preambs = decltype(ra.preamb_info.nof_ra_preambs)::n64;
    ra.pwr_ramp_params.pwr_ramp_step = decltype(ra.pwr_ramp_params.pwr_ramp_step)::db2;
    ra.pwr_ramp_params.preamb_init_rx_target_pwr =
        decltype(ra.pwr_ramp_params.preamb_init_rx_target_pwr)::dbm_minus110;
    auto &sup = ra.ra_supervision_info;
    sup.preamb_trans_max = preamb_trans_max_e::n3;
    sup.ra_resp_win_size = decltype(sup.ra_resp_win_size)::sf10;
    sup.mac_contention_resolution_timer = decltype(sup.mac_contention_resolution_timer)::sf48;
    ra.max_harq_msg3_tx = 4;
    r.bcch_cfg.mod_period_coeff = decltype(r.bcch_cfg.mod_period_coeff)::n2;
    r.pcch_cfg.default_paging_cycle = decltype(r.pcch_cfg.default_paging_cycle)::rf128;
    r.pcch_cfg.nb = decltype(r.pcch_cfg.nb)::one_t;
    r.prach_cfg.root_seq_idx = 0;
    auto &p = r.prach_cfg.prach_cfg_info;
    p.prach_cfg_idx = 3;
    p.zero_correlation_zone_cfg = 1;
    p.prach_freq_offset = 9;
    r.pdsch_cfg_common.ref_sig_pwr = -30;
    r.pdsch_cfg_common.p_b = 0;
    auto &u = r.pusch_cfg_common.pusch_cfg_basic;
    u.hop_mode = decltype(u.hop_mode)::inter_sub_frame;
    r.pucch_cfg_common.delta_pucch_shift = decltype(r.pucch_cfg_common.delta_pucch_shift)::ds1;
    r.pucch_cfg_common.n1_pucch_an = 12;
    r.srs_ul_cfg_common.set_release();
    auto &pc = r.ul_pwr_ctrl_common;
    pc.p0_nominal_pusch = -100;
    pc.p0_nominal_pucch = -110;
    pc.alpha = alpha_r12_e::al1;
    auto &d = pc.delta_flist_pucch;
    d.delta_f_pucch_format1 = decltype(d.delta_f_pucch_format1)::delta_f0;
    d.delta_f_pucch_format1b = decltype(d.delta_f_pucch_format1b)::delta_f3;
    d.delta_f_pucch_format2 = decltype(d.delta_f_pucch_format2)::delta_f0;
    d.delta_f_pucch_format2a = decltype(d.delta_f_pucch_format2a)::delta_f0;
    d.delta_f_pucch_format2b = decltype(d.delta_f_pucch_format2b)::delta_f0;
    pc.delta_preamb_msg3 = 0;
    r.ul_cp_len = ul_cp_len_e::len1;
    auto &t = s.ue_timers_and_consts;
    t.t300 = decltype(t.t300)::ms1000;
    t.t301 = decltype(t.t301)::ms1000;
    t.t310 = decltype(t.t310)::ms1000;
    t.t311 = decltype(t.t311)::ms10000;
    t.n310 = decltype(t.n310)::n6;
    t.n311 = decltype(t.n311)::n1;
    s.time_align_timer_common = time_align_timer_e::sf1920;
}

int main() {
    for (int i = 1; i <= 2; i++) {
        bcch_dl_sch_msg_s msg;
        uint8_t buf[256] = {};
        if (i == 1)
            make1(msg);
        else
            make2(msg);
        bit_ref w(buf, sizeof buf);
        assert(msg.pack(w) == SRSASN_SUCCESS);
        FILE *f = fopen(i == 1 ? "sib1.tx" : "sib2.tx", "wb");
        assert(f && fwrite(buf, 1, w.distance_bytes(), f) == w.distance_bytes());
        assert(!fclose(f));
    }
}
