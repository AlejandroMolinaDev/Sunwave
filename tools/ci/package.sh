#!/usr/bin/env bash
# Collects the built plugins into dist/<artifact>/ with a short Spanish README, one folder per
# format plus dist/Sunwave-<OS>/ with every format and the user guide.
# On macOS each format is zipped with `ditto` to keep permissions, symlinks and
# the ad-hoc signature intact (GitHub artifacts drop file permissions).
#   tools/ci/package.sh <Windows|macOS> <artefacts dir>
set -euo pipefail

OS_NAME="$1"
ART="$2"
DIST="dist"
rm -rf "$DIST" && mkdir -p "$DIST"

case "$OS_NAME" in
    Windows) FORMATS="VST3 CLAP Standalone" ;;
    macOS)   FORMATS="VST3 AU CLAP Standalone" ;;
    *) echo "unknown OS $OS_NAME"; exit 1 ;;
esac

for fmt in $FORMATS; do
    name="Sunwave-$OS_NAME-$fmt"
    mkdir -p "$DIST/$name"
    cp "packaging/LEEME_$OS_NAME.txt" "$DIST/$name/LEEME.txt"
    if [ "$OS_NAME" = "macOS" ]; then
        bundle="$(find "$ART/$fmt" -maxdepth 1 -mindepth 1 -name 'Sunwave*' | head -n 1)"
        ditto -c -k --keepParent "$bundle" "$DIST/$name/$name.zip"
    else
        cp -R "$ART/$fmt/." "$DIST/$name/"
    fi
    echo "packaged $name"
done

# Everything together: the download the user guide points to.
all="$DIST/Sunwave-$OS_NAME"
mkdir -p "$all"
cp "packaging/LEEME_$OS_NAME.txt" "$all/LEEME.txt"
cp docs/GUIA_USUARIO_es.md THIRD_PARTY_LICENSES.md "$all/"
for fmt in $FORMATS; do
    if [ "$OS_NAME" = "macOS" ]; then
        cp "$DIST/Sunwave-$OS_NAME-$fmt/Sunwave-$OS_NAME-$fmt.zip" "$all/"
    else
        mkdir -p "$all/$fmt"
        cp -R "$ART/$fmt/." "$all/$fmt/"
    fi
done
echo "packaged Sunwave-$OS_NAME"
