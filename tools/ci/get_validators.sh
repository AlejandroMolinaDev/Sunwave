#!/usr/bin/env bash
# Downloads pinned pluginval and clap-validator binaries for the current OS into $1.
# Prints the paths as GitHub Actions env assignments (PLUGINVAL=..., CLAP_VALIDATOR=...).
set -euo pipefail

PLUGINVAL_VERSION="${PLUGINVAL_VERSION:-v1.0.4}"
CLAP_VALIDATOR_VERSION="${CLAP_VALIDATOR_VERSION:-0.3.2}"
OUT="${1:-.tools}"
mkdir -p "$OUT/pluginval" "$OUT/clap-validator"

case "$(uname -s)" in
    Linux*)  PV_ZIP=pluginval_Linux.zip;   CV_PKG="clap-validator-$CLAP_VALIDATOR_VERSION-ubuntu-18.04.tar.gz" ;;
    Darwin*) PV_ZIP=pluginval_macOS.zip;   CV_PKG="clap-validator-$CLAP_VALIDATOR_VERSION-macos-universal.tar.gz" ;;
    *)       PV_ZIP=pluginval_Windows.zip; CV_PKG="clap-validator-$CLAP_VALIDATOR_VERSION-windows.zip" ;;
esac

curl -fsSL -o "$OUT/pv.zip" "https://github.com/Tracktion/pluginval/releases/download/$PLUGINVAL_VERSION/$PV_ZIP"
unzip -oq "$OUT/pv.zip" -d "$OUT/pluginval"

curl -fsSL -o "$OUT/$CV_PKG" "https://github.com/free-audio/clap-validator/releases/download/$CLAP_VALIDATOR_VERSION/$CV_PKG"
case "$CV_PKG" in
    *.zip) unzip -oq "$OUT/$CV_PKG" -d "$OUT/clap-validator" ;;
    *)     tar xzf "$OUT/$CV_PKG" -C "$OUT/clap-validator" ;;
esac

PV="$(find "$OUT/pluginval" -type f \( -name pluginval -o -name pluginval.exe \) | head -n 1)"
CV="$(find "$OUT/clap-validator" -type f \( -name clap-validator -o -name clap-validator.exe \) | head -n 1)"
chmod +x "$PV" "$CV" || true
abs() { echo "$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; }
echo "PLUGINVAL=$(abs "$PV")"
echo "CLAP_VALIDATOR=$(abs "$CV")"
