#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
root=${BUILD_ROOT:-build}
mode=${1:-all}
ids=(-DUSB_VID="${USB_VID:-0xCAFE}" -DUSB_PID="${USB_PID:-0x4001}")

build_and_test() {
    local out="$root/$1"
    shift
    cmake -S . -B "$out" -G Ninja -DCMAKE_BUILD_TYPE=Debug "$@"
    cmake --build "$out"
    ctest --test-dir "$out" --output-on-failure --no-tests=error
}

if (( $# > 1 )) || [[ ! $mode =~ ^(host|minimal|io-diag|nor-diag|usb-diag|all)$ ]]; then
    echo "Usage: $0 [host|minimal|io-diag|nor-diag|usb-diag|all]" >&2
    exit 2
fi

if [[ $mode == host || $mode == all ]]; then
    build_and_test host "${ids[@]}"
fi
for image in minimal io-diag nor-diag usb-diag; do
    if [[ $mode == "$image" || $mode == all ]]; then
        args=(-DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/arm-none-eabi.cmake" -DREV0_IMAGE="$image")
        if [[ $image == usb-diag ]]; then
            args+=("${ids[@]}")
        fi
        build_and_test "$image" "${args[@]}"
        sha256sum "$root/$image/$image.bin"
    fi
done
