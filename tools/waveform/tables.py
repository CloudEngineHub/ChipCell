# SPDX-License-Identifier: GPL-3.0-or-later
"""Pack the reference grids and emit ChipCell's fixed-profile C headers."""

from contextlib import contextmanager
from pathlib import Path

import numpy as np
from broadcast import waveform
from scipy.signal import resample_poly

COMMENTS = {
    "ack_sf8": """// PCI 42, SF8 slot 0, PUCCH 1a, resource 12, positive ACK.""",
    "complete_sf": """// PCI 42, C-RNTI 0x1234. SF1 grant NDI=0. SF4 DL HARQ PID=1,
// 21 02 1f | ACK_SN << 2 | zero padding. Ten affine ACK_SN masks.""",
    "data_sf7": """// SF7 3 PRBs, MCS4, 208-bit UL data. Turbo K=232.""",
    "dcch_sf4": """// PCI 42 PID1 NDI=0, SF4 C-RNTI 1234, 144-bit TB basis, LSB first per byte.""",
    "drb_sf4": """// SF4, PCI 42, C-RNTI 0x1234, PID 1, 8 PRB at 8, MCS 9, RV 0.
// QPSK signs after rate matching and scrambling. One row per TB bit (LSB first).""",
    "msg3_sf7": """// PCI 42, SF7, 3 PRBs, RV0, TC-RNTI 0x1234, 80-bit turbo block.""",
    "rar_sf9": """// SF9, PCI 42, CFI 2, RA-RNTI 4. Fixed CRS/PCFICH/DCI 1A and affine
// QPSK sign masks for the 3-PRB RAR with the lab grant in rar.h.""",
    "rv_sf7": """// K=80, 3 PRB. RV0 deinterleaver index to RV1/2/3, TS 36.212 5.1.4.1.""",
    "setup_sf4": """// TDD 1, PCI 42, PRBs 11..13, TC-RNTI 0x1234. SF4 DCI 1A, CFI 2,
// MCS 2, RV0. SF1 normal-duration PHICH for SF7, nDMRS=0.
// MAC 3f 3f 3c 00 | 6 octets from Msg3 | 60 12 9b 90 19 00 01 90 (dsr-TransMax n64).""",
    "sr_sf7": """// PCI 42 / TDD 1 / 25 RB. PUCCH format 1 resource 0, SR index 12.
// SF1 CFI 2 DCI 0 for 0x1234, RB 11..13 MCS 0 NDI 1 DAI 3.""",
}


@contextmanager
def header(name):
    with Path(name + ".h").open("w") as f:
        print("// SPDX-License-Identifier: GPL-3.0-or-later", COMMENTS[name], sep="\n", file=f)
        yield f


def lines(f, a, width, indent):
    for i in range(0, len(a), width):
        print(" " * indent + ", ".join(map(str, a[i : i + width])) + ",", file=f)


def table(f, typ, name, a, aligned=True):
    a = np.asarray(a).ravel()
    suffix = f"[{a.size}] __attribute__((aligned(16)))" if aligned else "[]"
    print(f"static const {typ} {name}{suffix} = {{", file=f)
    lines(f, a, 16 if aligned else 12, 4)
    print("};", file=f)


def matrix(f, typ, name, rows, width):
    print(f"static const {typ} {name}[{len(rows)}][{len(rows[0])}] = {{", file=f)
    for row in rows:
        print("    {", file=f)
        lines(f, row, width, 8)
        print("    },", file=f)
    print("};", file=f)


def grids(name):
    return np.fromfile(name + ".cf32", "<c8").reshape(-1, 14, 300)


def wave(grid, scale):
    x = np.zeros((14, 512), complex)
    x[:, -150:] = grid[:, :150]
    x[:, 1:151] = grid[:, 150:]
    x = np.fft.ifft(x) * 512 * 0.01 * scale
    cp = [np.r_[row[-(40 if i % 7 == 0 else 36) :], row] for i, row in enumerate(x)]
    return resample_poly(np.concatenate(cp), 25, 12, window=("kaiser", 9.0)).astype("<c8").view("f4")


def control(grid, scale):
    # First two OFDM symbols, including CP, in signed interleaved I/Q.
    a = np.rint(wave(grid, scale)[:4584] / 3)
    assert abs(a).max() < 128
    return a.astype("i1")


def masks(name, scale):
    g = grids(name)
    pd = g[1:] - g[0]
    idx = np.nonzero(pd[0])
    wide = name.startswith("drb")
    assert len(idx[0]) == (1104 if wide else 414) and not pd[:, :2].any()
    re = pd[:, idx[0], idx[1]].copy(order="C")
    assert re.all() and np.count_nonzero(pd) == re.size
    bits = np.packbits(np.signbit(re.view("f4")), axis=1)
    # First row is the reference TB. Subsequent rows toggle one input bit.
    if name == "rar":
        basis = bits[1 << np.arange(11)]
    elif wide:
        basis = bits[1:-1]
    else:
        basis = bits[1:]
    rows = np.r_[bits[:1], basis ^ bits[0]]
    if wide:
        assert np.array_equal(np.bitwise_xor.reduce(rows, axis=0), bits[-1])
    return control(g[0], scale), rows


def downlink(scale, grants):
    base, rows = masks("rar", scale)
    with header("rar_sf9") as f:
        print(f"#define RAR_SCALE {scale * 0.01 / np.sqrt(2):.9f}f", file=f)
        table(f, "uint8_t", "rar_masks", rows)
        table(f, "int8_t", "rar_base", base)
    base, rows = masks("setup", scale)
    with header("setup_sf4") as f:
        table(f, "uint8_t", "setup_masks", rows)
        table(f, "int8_t", "setup_base", base)
        nack, ack = grids("phich")
        delta = np.rint(wave((ack - nack) / 2, scale)[:2304])
        assert abs(delta).max() < 128
        table(f, "int8_t", "phich_delta", delta.astype("i1"))
    base, rows = masks("status", scale)
    with header("complete_sf") as f:
        table(f, "int8_t", "grant_zero", grants[0])
        table(f, "int8_t", "status_control", base)
        table(f, "uint8_t", "status_masks", rows)
    base, rows = masks("dcch", scale)
    with header("dcch_sf4") as f:
        table(f, "int8_t", "dcch_zero", base)
        table(f, "uint8_t", "dcch_masks", rows)
    with header("drb_sf4") as f:
        base, rows = masks("drb0", scale)
        table(f, "int8_t", "drb_ctrl0", base)
        table(f, "uint32_t", "drb_masks", rows.copy(order="C").view("<u4"))
        base, other = masks("drb1", scale)
        assert np.array_equal(rows, other)
        table(f, "int8_t", "drb_ctrl1", base)


def pucch(name, symbols):
    a = resample_poly(np.fromfile(name + ".cf32", "<c8"), 25, 12, window=("kaiser", 9))
    k = np.arange(symbols)
    # Sample 64 points per symbol at 1 Msps, skipping CP and two samples.
    start = ((k // 7 * 960 + k % 7 * 137 + 10) * 25 + 1) // 3 + 32
    v = a[start[:, None] + np.arange(64) * 16]
    return np.rint(v.copy().view("f4") * 120 / abs(v).max()).astype("i1")


def mapping(k, rv):
    # TS 36.212 §5.1.4.1. Circular buffer with three interleaved streams.
    rows = (k + 4 + 31) // 32
    padded = 32 * rows
    skip = padded - k - 4
    start = rows * (2 * rv * 12 + 2)
    idx = []
    for j in range(start, start + 3 * padded):
        t = j % (3 * padded)
        p = t if t < padded else (t - padded) // 2
        col = int(f"{p // rows:05b}"[::-1], 2)
        v = (col + 32 * (p % rows) + (t >= padded and t % 2)) % padded
        if v >= skip:
            idx.append((v - skip) * 3 + (0 if t < padded else 1 + t % 2))
    assert len(set(idx)) == len(idx) == 3 * (k + 4)
    return np.array(idx)


def soft_bits(k):
    maps = [mapping(k, i) for i in range(4)]
    # Combine deinterleaving and SF7 Gold-sequence polarity in one signed index.
    a, b = 1, (0x1234 << 14) + (7 << 9) + 42
    dest = []
    for n in range(1600 + 864):
        if n >= 1600:
            j = n - 1600
            pos = (j % 72 // 2) * 24 + j // 72 * 2 + j % 2
            dest.append((maps[0][pos % len(maps[0])] + 1) * (1 if (a ^ b) & 1 else -1))
        a = (a >> 1) | (((a ^ (a >> 3)) & 1) << 30)
        b = (b >> 1) | (((b ^ (b >> 1) ^ (b >> 2) ^ (b >> 3)) & 1) << 30)
    return dest, np.array(maps[1:])[:, np.argsort(maps[0])]


def uplink(grants):
    with header("ack_sf8") as f:
        matrix(f, "int8_t", "ack_template", pucch("ack", 7), 16)
    with header("sr_sf7") as f:
        table(f, "int8_t", "sr_template", pucch("sr", 13))
        table(f, "int8_t", "grant_control", grants[1])
    dest, rv = soft_bits(80)
    with header("msg3_sf7") as f:
        table(f, "int16_t", "soft_map", dest, False)
        j = np.arange(80)
        table(f, "uint8_t", "qpp", (11 * j + 20 * j * j) % 80, False)
        pilots = grids("pusch")[0, [3, 10], 132:168]
        roots = np.exp(2j * np.pi * np.arange(36) / 36).astype("c8")
        for name, v in [("dmrs", pilots), ("idft", roots)]:
            table(f, "int16_t", name, np.rint(v.copy().view("f4") * 16384).astype("i2"), False)
    with header("rv_sf7") as f:
        matrix(f, "uint8_t", "rv_index", rv, 14)
    dest, rv = soft_bits(232)
    with header("data_sf7") as f:
        table(f, "int16_t", "data_map", dest)
        j = np.arange(232)
        table(f, "uint8_t", "data_qpp", (85 * j + 58 * j * j) % 232)
        for ndi in (0, 1):
            table(f, "int8_t", f"data_grant{ndi}", grants[2 + ndi])
        matrix(f, "uint16_t", "data_rv", rv, 12)


if __name__ == "__main__":
    with Path("dl.h").open("w") as f:
        waveform(f)
    # Control templates historically used a different FFTW plan.
    src = np.fromfile("control.cf32", "<c8").reshape(16, -1)
    z = resample_poly(src, 25, 12, axis=1, window=("kaiser", 9.0))
    scale = 335 / max(abs(z.real).max(), abs(z.imag).max())
    grants = [control(grid, scale) for grid in grids("grants")]
    downlink(scale, grants)
    uplink(grants)
