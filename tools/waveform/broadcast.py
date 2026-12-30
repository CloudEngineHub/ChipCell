# SPDX-License-Identifier: GPL-3.0-or-later
"""Run in the external build directory. No target-side FFT or FIR for static DL."""

import numpy as np
from scipy.signal import resample_poly


def array(f, typ, name, data, alignment=16):
    a = np.asarray(data).reshape(-1)
    print(f"static const {typ} {name}[{len(a)}] __attribute__((aligned({alignment})))={{", file=f)
    for j in range(0, len(a), 16):
        print(",".join(map(str, a[j : j + 16])), end=",\n", file=f)
    print("};", file=f)


def pack(z, scale):
    i = np.rint(z.real * scale).astype(np.int32)
    q = np.rint(z.imag * scale).astype(np.int32)
    return ((i & 1023) | ((q & 1023) << 10)).astype("<u4")


def unpack(x):
    return ((x.astype("i4") << 22) >> 22) + 1j * ((x.astype("i4") << 12) >> 22)


def dynamic_pbch(f, scale):
    # 72 active bins fit in a 128-point IFFT. Keep just one 1.92 Msps
    # complex int8 sequence per SFN. CP lengths scale exactly to 10 / 9.
    g = np.fromfile("pbch.cf32", "<c8").reshape(1024, 4, 72)
    bins = np.zeros((1024, 4, 128), complex)
    bins[:, :, 1:37] = g[:, :, 36:]
    bins[:, :, 0] = 0
    bins[:, :, -36:] = g[:, :, :36]
    x = np.fft.ifft(bins, axis=2) * 128 * 0.01 * scale
    x = np.concatenate(
        [np.concatenate([x[:, i, -cp:], x[:, i]], axis=1) for i, cp in enumerate((10, 9, 9, 9))], axis=1
    )
    assert x.shape == (1024, 549)
    step = max(np.abs(x.real).max(), np.abs(x.imag).max()) / 126
    quant = np.rint(x.astype("c8").view("f4") / step)
    assert np.max(np.abs(quant)) <= 127
    array(f, "int8_t", "mib_samples", np.pad(quant.astype("i1"), ((0, 0), (12, 14))))
    d = np.arange(-5, 7)[None, :] - np.arange(25)[:, None] / 25
    coeff = np.sinc(d) * np.kaiser(12, 6)[None, :]
    coeff = coeff / coeff.sum(axis=1)[:, None]
    taps = np.rint(coeff * step * 4096)
    assert abs(taps).max() < 32768
    array(f, "int16_t", "mib_filter", taps.astype("<i2"))


def waveform(f):
    src = np.fromfile("base.cf32", "<c8").reshape(16, -1)
    # 1 ms DL + 3 DwPTS symbols, then silent guard/UL, then sf4 or sf9.
    z = resample_poly(src, 25, 12, axis=1, window=("kaiser", 9.0))
    scale = 335 / max(abs(z.real).max(), abs(z.imag).max())
    print("// Fixed 25-RB TDD broadcast data. See docs/architecture.md and NOTICE.md.", file=f)
    dynamic_pbch(f, scale)
    raw = pack(z, scale)
    raw[:, 19584:64000] = 0
    raw[:, 64000 + 13824 :] = 0
    # Deduplicate native-sample pages. Page zero needs no flash reads.
    pages, ids = np.unique(raw.reshape(-1, 128), axis=0, return_inverse=True)
    assert not pages[0].any() and len(pages) < 65536
    ids = ids.reshape(16, -1)
    assert ids.shape == (16, 625)
    assert np.array_equal(pages[ids].reshape(raw.shape), raw)
    # Store the most reused pages in full and keep them resident on S31.
    # Less frequent sources are packed I8/Q8 and expanded into RF SRAM.
    freq = np.bincount(ids.ravel())
    freq[0] = 0
    rank = np.argsort(-freq, kind="stable")
    rank = np.r_[0, rank[rank != 0]]
    # The rare pages are streamed from flash. Keep them in playback order
    # so that each cache line is consumed once, including page boundaries.
    cache = 200
    _, first = np.unique(ids, return_index=True)
    rare = rank[cache + 1 :]
    rank[cache + 1 :] = rare[np.argsort(first[rare])]
    ids = np.argsort(rank)[ids]
    pages = pages[rank]
    array(f, "uint32_t", "pages", pages[: cache + 1])
    cold = unpack(pages[cache + 1 :])
    cold = np.rint(cold.astype("c8").view("f4") / 3)
    assert abs(cold).max() <= 127
    array(f, "int8_t", "cold", cold.astype("i1"), 64)
    array(f, "uint16_t", "schedule", ids)
