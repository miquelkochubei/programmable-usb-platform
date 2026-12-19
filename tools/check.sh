#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
root=${BUILD_ROOT:-build}
mode=${1:-all}
vid="${USB_VID:-0xCAFE}"

build_and_test() {
    local out="$root/$1"
    shift
    cmake -S . -B "$out" -G Ninja -DCMAKE_BUILD_TYPE=Debug "$@"
    cmake --build "$out"
    ctest --test-dir "$out" --output-on-failure --no-tests=error
}

if (( $# > 1 )) || [[ ! $mode =~ ^(host|minimal|io-diag|nor-diag|usb-diag|hid-lab|composite-lab|msc-lab|all)$ ]]; then
    echo "Usage: $0 [host|minimal|io-diag|nor-diag|usb-diag|hid-lab|composite-lab|msc-lab|all]" >&2
    exit 2
fi

if [[ $mode == host || $mode == all ]]; then
    build_and_test host -DUSB_VID="$vid" -DUSB_PID="${USB_PID:-0x4001}"
fi
for image in minimal io-diag nor-diag usb-diag hid-lab composite-lab msc-lab; do
    if [[ $mode == "$image" || $mode == all ]]; then
        args=(-DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/arm-none-eabi.cmake" -DREV0_IMAGE="$image")
        if [[ $image == usb-diag || $image == hid-lab || $image == composite-lab || $image == msc-lab ]]; then
            pid="${USB_PID:-0x4001}"
            if [[ $image == hid-lab ]]; then pid="${USB_PID:-0x4002}"; fi
            if [[ $image == msc-lab ]]; then pid="${USB_PID:-0x4004}"; fi
            if [[ $image == composite-lab ]]; then
                pid="${USB_PID:-0x4003}"
                if [[ ${MATCH_CDC_IDENTITY:-0} == 1 ]]; then
                    pid="${USB_PID:-0x4001}"
                    args+=(-DREV0_MATCH_CDC_IDENTITY=ON)
                else
                    args+=(-DREV0_MATCH_CDC_IDENTITY=OFF)
                fi
            fi
            args+=(-DUSB_VID="$vid" -DUSB_PID="$pid")
        fi
        build_and_test "$image" "${args[@]}"
        sha256sum "$root/$image/$image.bin"
    fi
done
