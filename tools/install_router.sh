#!/bin/sh
# Installs the autorouter used by hw/gen/route_board.py into tools/router/ (about 250 MB):
# Freerouting 2.5.0 and an Eclipse Temurin 25 Java runtime. Only needed to re-route the board.
set -eu
ROUTER="$(cd "$(dirname "$0")" && pwd)/router"
FREEROUTING_URL="https://github.com/freerouting/freerouting/releases/download/v2.5.0/freerouting-2.5.0.jar"
# SHA-256 of every download, so a tampered or corrupted file is refused (GitHub's and Adoptium's
# published digests, checked 2026-12-03)
FREEROUTING_SHA256=f6f51bb02245e8e717f9359bd260cc9c5c0b1bc0acc8b7cb2cd5b8ffeb5de3c7

case "$(uname -s)" in
    Darwin) os=mac ;;
    Linux) os=linux ;;
    *) echo "unsupported system: $(uname -s)" >&2; exit 1 ;;
esac
case "$(uname -m)" in
    arm64|aarch64) arch=aarch64 ;;
    x86_64) arch=x64 ;;
    *) echo "unsupported processor: $(uname -m)" >&2; exit 1 ;;
esac
JRE_URL="https://api.adoptium.net/v3/binary/version/jdk-25.0.5%2B8/$os/$arch/jre/hotspot/normal/eclipse"
case "$os-$arch" in
    mac-aarch64)   JRE_SHA256=72ebd76b502c849e88dea39afae51baf5f82f2b5b1b6389c28ea707b20451bce ;;
    mac-x64)       JRE_SHA256=806902c796c670969b7b27df73b8f0fe0924a61bd65083aa53064115e49cab2d ;;
    linux-aarch64) JRE_SHA256=963931723891302ebb2687178532c3d793d71e2577cd058061c7efb396140a86 ;;
    linux-x64)     JRE_SHA256=6fac98f0c8202efc3135a9e9e42aa61963ec42d1c5cbb40caf231e7b14a24ef6 ;;
esac

verify() {    # verify FILE EXPECTED_SHA256
    if command -v sha256sum >/dev/null; then actual="$(sha256sum "$1" | cut -d' ' -f1)"
    else actual="$(shasum -a 256 "$1" | cut -d' ' -f1)"; fi
    if [ "$actual" != "$2" ]; then
        echo "checksum mismatch for $(basename "$1"): got $actual, expected $2" >&2
        exit 1
    fi
}

mkdir -p "$ROUTER"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
echo "downloading the Java runtime ($os/$arch)"
curl -fL --retry 3 -o "$tmp/jre.tar.gz" "$JRE_URL"
verify "$tmp/jre.tar.gz" "$JRE_SHA256"
rm -rf "$ROUTER"/jdk-*
tar -xzf "$tmp/jre.tar.gz" -C "$ROUTER"
echo "downloading Freerouting"
curl -fL --retry 3 -o "$tmp/freerouting.jar" "$FREEROUTING_URL"
verify "$tmp/freerouting.jar" "$FREEROUTING_SHA256"
mv "$tmp/freerouting.jar" "$ROUTER/freerouting.jar"
java="$(ls "$ROUTER"/jdk-*/Contents/Home/bin/java "$ROUTER"/jdk-*/bin/java 2>/dev/null | head -n 1)"
"$java" -version
echo "installed in $ROUTER"
