# Regenerating ChipCell’s waveform tables

**English** · [简体中文](README.zh-CN.md) · [ChipCell](../../README.md)

Run [generate.sh](generate.sh) to rebuild all 12 headers in [main/waveform](../../main/waveform/) and compare them byte for byte with the checked-in files. The script writes to a new build directory and leaves the firmware untouched. Normal ESP-IDF builds already use the checked-in tables.

This is an offline calculation for the existing Band 41 profile, with PCI 42, 25 PRBs, TDD configuration 1 and special subframe configuration 0. It needs no board, phone, SIM credentials or RF equipment.

## Run from the ChipCell root

Use Bash on Ubuntu 24.04 x86-64 with AVX. The first run downloads a pinned [srsRAN 4G revision](https://github.com/srsran/srsRAN_4G/tree/6bcbd9e5bf8686aa7085202cd847c5ddd64a9c16) and builds the host libraries. Use Python 3.10–3.12 in a virtual environment.

```bash
sudo apt update
sudo apt install git build-essential ninja-build cmake pkg-config libfftw3-dev \
    libmbedtls-dev libboost-program-options-dev libsctp-dev libconfig++-dev python3-venv
python3 -m venv build-waveform/venv
source build-waveform/venv/bin/activate
python -m pip install numpy==1.26.4 scipy==1.13.1
./tools/waveform/generate.sh
```

The build defaults to four jobs. Set `JOBS=8` before the command to change it. If you already have a clean Git checkout at the pinned revision, you can run offline after installing the dependencies. Use a separate build directory for each checkout.

```bash
./tools/waveform/generate.sh /path/to/srsRAN_4G /tmp/chipcell-build
```

## Reading the result

The script prints the path to `run.XXXXXXXX/headers/` under the build directory, followed by one `MATCH` per file. Only **`12/12 headers byte-identical`** with exit status zero passes. A mismatch prints the first differing byte and line. Both files remain available for inspection. The generator reads the shipped headers only at the final comparison.

The reference run used Ubuntu 24.04 x86-64, GCC 13.3, Python 3.10.19 and FFTW 3.3.10. FFTW can pick different factorizations on different machines. A tiny floating-point change near a rounding boundary can change an IQ sample or a digest. [broadcast.wisdom](broadcast.wisdom) and [control.wisdom](control.wisdom) record the two original FFTW plans for broadcast samples and control scaling. The script uses a private FFTW cache. If your FFTW build cannot use these plans, try the reference environment. The comparison has no tolerance or automatic replacement.

## Where each table comes from

| Headers | Host calculation |
| --- | --- |
| `dl.h` | [si.cc](si.cc) encodes SIB1/2. [reference.c](reference.c) and [bcch.h](bcch.h) generate the 80 ms TDD schedule and 1,024 PBCH variants. [broadcast.py](broadcast.py) resamples 7.68 to 16 Msps and packs reusable 128-sample pages. |
| `bank_digest.h` | [digest.c](digest.c) builds against the **new** `dl.h` and uses [firmware playback code](../../main/replay.c) to hash 16 half-frames at zero frequency correction. |
| `rar_sf9.h`, `setup_sf4.h`, `complete_sf.h`, `dcch_sf4.h`, `drb_sf4.h` | [setup.cc](setup.cc) encodes RRCConnectionSetup with `dsr-TransMax = n64`. [grids.c](grids.c) generates control and payload grids. [tables.py](tables.py) packs the reference QPSK signs and the XOR difference for each variable bit. |
| `sr_sf7.h`, `ack_sf8.h` | Synthetic PUCCH scheduling request and ACK samples provide the correlation templates. The SR header also holds a DCI 0 grant. |
| `msg3_sf7.h`, `rv_sf7.h`, `data_sf7.h` | Synthetic uplink pilots, grant samples and calculated scrambling, interleaving and redundancy-version maps for the 80- and 232-bit turbo blocks. |

Changing the cell or grant requires coordinated edits to the generator and firmware. The comparison covers the published profile only. See [source and license notes](../../NOTICE.md) for the host tools and firmware.
