#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Regenerate in an isolated output directory. Only cmp reads the shipped tables.
set -euo pipefail
src=$(cd -- "$(dirname -- "$0")" && pwd -P)
root=$(cd "$src/../.." && pwd -P)
rev=6bcbd9e5bf8686aa7085202cd847c5ddd64a9c16
if (( $# > 2 )) || [[ ${1:-} == --help ]]; then
    echo "Usage: $0 [srsRAN_4G-source [build-directory]]"
    exit "$(( $# > 2 ))"
fi
unset PYTHONOPTIMIZE
python3 -c 'import sys, numpy, scipy
if sys.byteorder != "little" or (numpy.__version__, scipy.__version__) != ("1.26.4", "1.13.1"):
    sys.exit("Use a little-endian host with numpy==1.26.4 and scipy==1.13.1")'
build=$(realpath -m "${2:-$root/build-waveform}")
case "$build/" in "$root/main/"*|"$root/radio/"*) echo "Choose an external build directory" >&2; exit 2;; esac
mkdir -p "$build"
srs=${1:-$build/srsRAN_4G}
if (( $# == 0 )) && [[ ! -e $srs ]]; then
    git init -q "$srs"
    git -C "$srs" fetch --depth=1 https://github.com/srsran/srsRAN_4G.git "$rev"
    git -C "$srs" checkout --detach FETCH_HEAD
fi
srs=$(cd -- "$srs" && pwd -P)
if [[ $(git -C "$srs" rev-parse HEAD) != "$rev" ]] || ! git -C "$srs" diff --quiet HEAD --; then
    echo "Expected clean srsRAN_4G revision $rev" >&2
    exit 2
fi
cmake -S "$srs" -B "$build/native" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DENABLE_SRSUE=OFF -DENABLE_SRSENB=OFF -DENABLE_SRSEPC=OFF -DENABLE_GUI=OFF \
    -DENABLE_HARDSIM=OFF -DENABLE_UHD=OFF -DENABLE_SOAPYSDR=OFF -DENABLE_BLADERF=OFF \
    -DENABLE_ZEROMQ=OFF -DENABLE_WERROR=OFF -DENABLE_AVX512=OFF
cmake --build "$build/native" --parallel "${JOBS:-4}" --target srsran_phy rrc_asn1 asn1_utils srslog support
lib="$build/native/lib"
inc=(-I"$srs/lib/include" -I"$lib/include" -I"$root/main")
run=$(mktemp -d "$build/run.XXXXXXXX")
echo "Working in $run"
cd "$run"
for name in si setup; do
    g++ -std=gnu++17 -O1 "${inc[@]}" "$src/$name.cc" \
        "$lib"/src/{asn1/librrc_asn1,asn1/libasn1_utils,srslog/libsrslog,support/libsupport}.a \
        -lpthread -o "$name"
done
for name in reference grids; do
    gcc -std=gnu11 -O2 "${inc[@]}" "$src/$name.c" "$lib/src/phy/libsrsran_phy.a" \
        -lfftw3f -lm -lstdc++ -lpthread -o "$name"
done
export HOME="$run"
./si
./setup
# Reproduce the two historical FFTW decompositions without using the user's wisdom.
cp "$src/control.wisdom" .srsran_fftwisdom
./reference
mv base.cf32 control.cf32
cp "$src/broadcast.wisdom" .srsran_fftwisdom
./reference
./grids
python3 -B "$src/tables.py"
gcc -std=gnu11 -O3 -I"$run" -I"$root/main" -I"$root/radio" "$src/digest.c" \
    "$root/main/replay.c" "$root/radio/rf_copy.c" -lm -o digest
./digest > bank_digest.h
mkdir headers
mv -- *.h headers/
rm -- *.cf32
echo "Generated headers: $run/headers"
shopt -s nullglob
expected=("$root"/main/waveform/*.h)
generated=(headers/*.h)
matches=0
for file in "${generated[@]}"; do
    name=${file##*/}
    if cmp "$file" "$root/main/waveform/$name"; then
        echo "MATCH $name"
        ((matches+=1))
    fi
done
if (( ${#expected[@]} != 12 || ${#generated[@]} != 12 )); then
    echo "Expected 12 headers, found ${#expected[@]} in the repo and ${#generated[@]} generated" >&2
    exit 1
fi
echo "$matches/12 headers byte-identical"
[[ $matches == 12 ]]
