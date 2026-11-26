#!/usr/bin/env bash
# Builds Steinberg's VST3 `validator` (pinned SDK tag) into $1 (default: .tools/vst3validator).
# Only the minimal SDK submodules are fetched; VSTGUI and examples are disabled.
set -euo pipefail

SDK_TAG="${VST3_SDK_TAG:-v3.8.0_build_66}"
OUT="${1:-.tools/vst3validator}"
WORK="$(mktemp -d)"

git clone -q --depth 1 --branch "$SDK_TAG" https://github.com/steinbergmedia/vst3sdk.git "$WORK/vst3sdk"
git -C "$WORK/vst3sdk" -c advice.detachedHead=false submodule update -q --init --depth 1 base cmake pluginterfaces public.sdk

cmake -S "$WORK/vst3sdk" -B "$WORK/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DSMTG_ENABLE_VSTGUI_SUPPORT=OFF -DSMTG_ENABLE_VST3_PLUGIN_EXAMPLES=OFF \
    -DSMTG_ENABLE_VST3_HOSTING_EXAMPLES=OFF -DSMTG_RUN_VST_VALIDATOR=OFF \
    -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" > /dev/null
cmake --build "$WORK/build" --target validator > /dev/null

mkdir -p "$OUT"
BIN="$(find "$WORK/build" -type f \( -name validator -o -name validator.exe \) | head -n 1)"
cp "$BIN" "$OUT/"
echo "VST3 validator ($SDK_TAG) -> $OUT/$(basename "$BIN")"
