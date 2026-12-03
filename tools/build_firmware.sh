#!/bin/bash
# Build the AirPuck firmware with the project-local ESP-IDF in tools/esp and collect a single
# flashable image in fw/dist/.
#
#   tools/build_firmware.sh install   one-time: fetch ESP-IDF v5.5.6 and its RISC-V toolchain (2.9 GB)
#   tools/build_firmware.sh build     build fw/ and write fw/dist/airpuck-revB-merged.bin
#   tools/build_firmware.sh clean     remove the build tree
#
# tools/esp is only needed while building and can be deleted afterwards.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd -P)"
export IDF_PATH="$ROOT/tools/esp/esp-idf"
export IDF_TOOLS_PATH="$ROOT/tools/esp/tools"
REV="revB"

case "${1:-build}" in
install)
    if [ ! -d "$IDF_PATH" ]; then
        git clone --depth 1 --branch v5.5.6 --recurse-submodules --shallow-submodules \
            https://github.com/espressif/esp-idf.git "$IDF_PATH"
    fi
    # the tag must still point at the commit this firmware was built and checked with
    IDF_COMMIT=880a203ae603d08a94d06aa01e0d6761958e5e9e
    actual="$(git -C "$IDF_PATH" rev-parse HEAD)"
    if [ "$actual" != "$IDF_COMMIT" ]; then
        echo "ESP-IDF v5.5.6 is at $actual, expected $IDF_COMMIT: refusing to build" >&2
        exit 1
    fi
    "$IDF_PATH/install.sh" esp32c6
    python3 "$IDF_PATH/tools/idf_tools.py" install ninja
    rm -rf "$IDF_TOOLS_PATH/dist"          # downloaded archives are not needed once unpacked
    ;;
build)
    # shellcheck disable=SC1091
    . "$IDF_PATH/export.sh" >/dev/null
    cd "$ROOT/fw"
    idf.py -B build reconfigure
    ninja -C build -j "${JOBS:-4}"
    mkdir -p dist
    (cd build && esptool.py --chip esp32c6 merge_bin -o "../dist/airpuck-$REV-merged.bin" @flash_args)
    cp build/airpuck.bin "dist/airpuck-$REV-app.bin"
    ls -l dist
    ;;
clean)
    rm -rf "$ROOT/fw/build" "$ROOT/fw/sdkconfig"
    ;;
*)
    echo "usage: $0 install|build|clean" >&2
    exit 2
    ;;
esac
