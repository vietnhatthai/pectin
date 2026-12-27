#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
firmware="${PECTIN_INPUTS:-$PWD/inputs}/firmware"
out="$PWD/build/tests/wifi"
mkdir -p "$out"
run() {
    local unit="$1"
    shift
    xcrun clang++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
        -fno-sanitize-recover=all -fno-omit-frame-pointer -Idrivers/wifi -Iplatform/bcm2712 \
        "tests/wifi/test_wifi_$unit.cpp" "$@" -o "$out/$unit"
}
run native_wcl drivers/wifi/wifi_native_{wcl_scan,wcl_join,scan_events}.cpp
"$out/native_wcl"
run native_skywalk drivers/wifi/wifi_native_skywalk.cpp
"$out/native_skywalk"
run native_wpa2 drivers/wifi/wifi_native_wpa2.cpp
"$out/native_wpa2"
run link drivers/wifi/cyw43455_link.cpp -iquote tests/wifi/host
"$out/link"
run sdio_link drivers/wifi/sdio_bcm2712.cpp -iquote tests/wifi/host
"$out/sdio_link"
run sdio
trees=()
for dtb in "$firmware"/bcm2712*.dtb; do
    target="$out/$(basename "$dtb")"
    cp "$dtb" "$target"
    fdtput -t bx "$target" "$(fdtget "$target" /aliases wifi0)" local-mac-address 02 50 34 55 00 01
    trees+=("$target")
done
"$out/sdio" "$firmware/brcmfmac43455-sdio.txt" "${trees[@]}"
