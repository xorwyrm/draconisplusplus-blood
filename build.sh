#!/usr/bin/env bash
# Builds everything into OUTDIR: the program (bin), the C library (lib, include) and, as libraries the
# program loads when it runs, the plugins that aren't compiled in (lib/draconis++/plugins).
#
#   ./build.sh [--static default|all|none|NAME,...] [--plugins DIR]... [--config CONFIG.toml] [--target TARGET] OUTDIR
#
# --static default, the same as leaving it out, compiles in every plugin but the optional ones. It mixes
# with names: default,container_info. --plugins adds a folder with more plugins, and --config compiles a
# config.toml in. --target windows-x64 or macos-x64 (Intel Macs, from a Mac) builds for another system.
# For the fastest program, see build-fast.sh.
#
# Needs blood, python3 and clang. Downloads the libraries that come with Blood, unless BLOOD_SOURCE is
# a checkout of its source. For Windows, see tools/windows-clang.
set -euo pipefail

usage() { echo "usage: $0 [--static default|all|none|NAME,...] [--plugins DIR]... [--config CONFIG.toml] [--target TARGET] OUTDIR" >&2; exit 2; }
plugins=() config= target=()
while [ $# -gt 1 ]; do
    case $1 in
        --static | --plugins) plugins+=("$1" "$2") ;;
        --config) config=$(realpath "$2") ;;
        --target) target=(--target "$2") ;;
        *) usage ;;
    esac
    shift 2
done
[ $# = 1 ] || usage
case $1 in -*) usage ;; esac
case ${target[1]:-$(uname)} in
    windows* | MINGW* | MSYS*) system=windows exe=.exe suffix=dll ;;
    macos* | Darwin) system=darwin exe='' suffix=dylib ;;
    *) system=linux exe='' suffix=so ;;
esac
# Blood's Intel Mac objects only fit together as a whole.
if [ "${target[1]:-}" = macos-x64 ]; then target+=(--lto=full); fi
mkdir -p "$1"/{bin,include,lib/draconis++/plugins}
out=$(realpath "$1")
here=$(dirname "$(realpath "$0")")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp -r "$here"/{core,plugins,c-api,workspace.blood} "$work"
python3 "$here/tools/plugin_helper.py" configure "$work" --platform $system ${plugins[@]+"${plugins[@]}"} ${BLOOD_SOURCE:+--libraries "$BLOOD_SOURCE"}
cd "$work"

if [ -z "${BLOOD_SOURCE:-}" ]; then
    cp "$here/package.lock" .
    blood pkg fetch
fi

if [ -n "$config" ]; then
    blood build draconis.main -o plain
    ./plain --bake-config "$config" core/src/CLI/baked.blood
fi
build() { blood build "$@" --release ${target[@]+"${target[@]}"}; }
build draconis.main -o "$out/bin/draconis-blood$exe"
# macOS 15.4 and newer only tell programs signed as Apple's what is playing.
[ $system != darwin ] || codesign --force -s - --identifier com.apple.draconisplusplus "$out/bin/draconis-blood"
for module in modules/*/; do
    [ -d "$module" ] || continue
    name=$(basename "$module")
    build "${name}_module" --emit cdylib -o "$out/lib/draconis++/plugins/$name.$suffix"
done
rm -f "$out"/lib/draconis++/plugins/*.lib # For linking to a plugin, which nothing does.
if [ $system = windows ]; then library=draconis_c.dll; else library=libdraconis_c.$suffix; fi
build draconis_c --emit cdylib -o "$out/lib/$library"
# Only on Linux: elsewhere, a static library can't name the frameworks it needs, or Blood can't make one.
[ $system != linux ] || build draconis_c --emit staticlib -o "$out/lib/libdraconis_c.a"
cp "$here"/include/draconis_plugin.h "$here"/c-api/include/draconis_c.h "$out/include"
