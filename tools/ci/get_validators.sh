#!/usr/bin/env bash
# Downloads pinned pluginval and clap-validator binaries for the current OS into $1.
# Prints the paths as GitHub Actions env assignments (PLUGINVAL=..., CLAP_VALIDATOR=...).
set -euo pipefail

PLUGINVAL_VERSION="${PLUGINVAL_VERSION:-v1.0.4}"
CLAP_VALIDATOR_VERSION="${CLAP_VALIDATOR_VERSION:-0.3.2}"
OUT="${1:-.tools}"
mkdir -p "$OUT/pluginval" "$OUT/clap-validator"

# Extract a .zip with unzip when available, else Python's zipfile module
# (recent windows-latest images no longer ship unzip in Git Bash).
extract_zip() {
    if command -v unzip >/dev/null 2>&1; then
        unzip -oq "$1" -d "$2"
    else
        PY="$(command -v python3 || command -v python)"
        "$PY" -m zipfile -e "$1" "$2"
    fi
}

case "$(uname -s)" in
    Linux*)  PV_ZIP=pluginval_Linux.zip;   CV_PKG="clap-validator-$CLAP_VALIDATOR_VERSION-ubuntu-18.04.tar.gz" ;;
    Darwin*) PV_ZIP=pluginval_macOS.zip;   CV_PKG="clap-validator-$CLAP_VALIDATOR_VERSION-macos-universal.tar.gz" ;;
    *)       PV_ZIP=pluginval_Windows.zip; CV_PKG="clap-validator-$CLAP_VALIDATOR_VERSION-windows.zip" ;;
esac

curl -fsSL -o "$OUT/pv.zip" "https://github.com/Tracktion/pluginval/releases/download/$PLUGINVAL_VERSION/$PV_ZIP"
extract_zip "$OUT/pv.zip" "$OUT/pluginval"

curl -fsSL -o "$OUT/$CV_PKG" "https://github.com/free-audio/clap-validator/releases/download/$CLAP_VALIDATOR_VERSION/$CV_PKG"
case "$CV_PKG" in
    *.zip) extract_zip "$OUT/$CV_PKG" "$OUT/clap-validator" ;;
    *)     tar xzf "$OUT/$CV_PKG" -C "$OUT/clap-validator" ;;
esac

PV="$(find "$OUT/pluginval" -type f \( -name pluginval -o -name pluginval.exe \) | head -n 1)"
CV="$(find "$OUT/clap-validator" -type f \( -name clap-validator -o -name clap-validator.exe \) | head -n 1)"
chmod +x "$PV" "$CV" || true
abs() { echo "$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; }
echo "PLUGINVAL=$(abs "$PV")"
echo "CLAP_VALIDATOR=$(abs "$CV")"
