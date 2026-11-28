#!/bin/sh
# Installs the autorouter used by hw/gen/route_board.py into tools/router/ (about 250 MB):
# Freerouting 2.5.0 and an Eclipse Temurin 25 Java runtime. Only needed to re-route the board.
set -eu
ROUTER="$(cd "$(dirname "$0")" && pwd)/router"
FREEROUTING_URL="https://github.com/freerouting/freerouting/releases/download/v2.5.0/freerouting-2.5.0.jar"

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

mkdir -p "$ROUTER"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
echo "downloading the Java runtime ($os/$arch)"
curl -fL --retry 3 -o "$tmp/jre.tar.gz" "$JRE_URL"
rm -rf "$ROUTER"/jdk-*
tar -xzf "$tmp/jre.tar.gz" -C "$ROUTER"
echo "downloading Freerouting"
curl -fL --retry 3 -o "$ROUTER/freerouting.jar" "$FREEROUTING_URL"
java="$(ls "$ROUTER"/jdk-*/Contents/Home/bin/java "$ROUTER"/jdk-*/bin/java 2>/dev/null | head -n 1)"
"$java" -version
echo "installed in $ROUTER"
