#!/usr/bin/env bash
# Collects the built plug-ins, apps and manuals into dist/poppsphere-bundle-<os>/<product>/
# usage: ci/package.sh <macOS|Windows|Linux> <build dir>
set -euo pipefail
OS="$1"; B="$2"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/dist/poppsphere-bundle-$OS"
rm -rf "$OUT"; mkdir -p "$OUT"

art() {   # artefact folder of a target (single- or multi-config generators)
    local sub="$1" tgt="$2"
    for d in "$B/$sub/${tgt}_artefacts/Release" "$B/$sub/${tgt}_artefacts"; do
        [ -d "$d/VST3" ] && { echo "$d"; return; }
    done
    echo "missing artefacts for $tgt" >&2; exit 1
}

product() {   # product sub-dir target manual-pdf
    local name="$1" sub="$2" tgt="$3" pdf="$4"
    local A; A="$(art "$sub" "$tgt")"
    local P="$OUT/$name"; mkdir -p "$P"
    cp -R "$A/VST3/$tgt.vst3" "$P/"
    [ -e "$A/CLAP/$tgt.clap" ] && cp -R "$A/CLAP/$tgt.clap" "$P/"     # (openfield only)
    case "$OS" in
        macOS)
            cp -R "$A/AU/$tgt.component" "$A/Standalone/$tgt.app" "$P/"
            for f in "$P"/*.app "$P"/*.component "$P"/*.vst3 "$P"/*.clap; do
                [ -e "$f" ] && codesign --force --deep -s - "$f"
            done ;;
        Windows)
            cp "$A/Standalone/$tgt.exe" "$P/" ;;
        Linux)
            cp "$A/Standalone/$tgt" "$P/"
            [ -d "$A/LV2/$tgt.lv2" ] && cp -R "$A/LV2/$tgt.lv2" "$P/" ;;
    esac
    cp "$ROOT/$pdf" "$P/$name Manual.pdf"
}

effect() {   # product target file-name: the effect build of a product ("openprocess fx"), plug-ins only, into the product's folder
    local name="$1" tgt="$2" file="$3"
    local A; A="$(art openprocess "$tgt")"
    local P="$OUT/$name"
    cp -R "$A/VST3/$file.vst3" "$P/"
    [ -e "$A/CLAP/$file.clap" ] && cp -R "$A/CLAP/$file.clap" "$P/"   # (openfield fx only)
    case "$OS" in
        macOS)
            cp -R "$A/AU/$file.component" "$P/"
            for f in "$P/$file.component" "$P/$file.vst3" "$P/$file.clap"; do
                [ -e "$f" ] && codesign --force --deep -s - "$f"
            done ;;
        Linux)
            [ -d "$A/LV2/$file.lv2" ] && cp -R "$A/LV2/$file.lv2" "$P/" ;;
    esac
    return 0
}

product openprocess openprocess openprocess "openprocess/docs/manual/openprocess Manual.pdf"
effect  openprocess openprocess_fx "openprocess fx"
product openfield  openprocess openfield  "openprocess/docs/manual-field/openfield Manual.pdf"
effect  openfield  openfield_fx "openfield fx"
product Quell       quell       Quell       "quell/docs/manual/manual.pdf"
cp "$ROOT/README.md" "$ROOT/LICENSE" "$OUT/"
cp "$ROOT/INSTALL.txt" "$OUT/" 2>/dev/null || true

cd "$ROOT/dist"
case "$OS" in
    macOS)   ditto -c -k --keepParent "poppsphere-bundle-$OS" "poppsphere-bundle-$OS.zip" ;;
    Windows) 7z a -tzip -r "poppsphere-bundle-$OS.zip" "poppsphere-bundle-$OS" > /dev/null ;;
    Linux)   tar -czf "poppsphere-bundle-$OS.tar.gz" "poppsphere-bundle-$OS" ;;
esac
ls -la "$ROOT/dist"
