#!/usr/bin/env bash
# Builds the fastest draconis-blood for this machine: static, with a config.toml compiled in, tuned by
# a profile of itself, and split in two (see core/src/Lib/split.blood). Install both files side by side.
#
#   ./build-fast.sh [--static NAME,...] [--plugins DIR]... CONFIG.toml OUTDIR
#
# With `none` for the config, the program reads config.toml when it runs. A static program can't load
# plugins when it runs, so it only has those that are compiled in: every one that isn't optional, or
# those of --static (default,container_info adds one). --plugins adds a folder with more.
#
# Needs blood, python3, clang, llvm-profdata of the same version, and BLOOD_MUSL_SYSROOT set to a musl sysroot.
# With ld.lld on PATH, Blood links with that, for a slightly faster program. Runs the program a few
# times, fetching the weather once.
set -euo pipefail

plugins=()
while [ $# -gt 2 ]; do plugins+=("$1" "$2"); shift 2; done
[ $# = 2 ] || { echo "usage: $0 [--static NAME,...] [--plugins DIR]... CONFIG.toml OUTDIR" >&2; exit 2; }
: "${BLOOD_MUSL_SYSROOT:?set it to a musl sysroot}"
config=$1
[ "$config" = none ] || config=$(realpath "$config")
mkdir -p "$2"
out=$(realpath "$2")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
here=$(dirname "$(realpath "$0")")
cp -r "$here"/{core,plugins,c-api,workspace.blood} "$work"
python3 "$here/tools/plugin_helper.py" configure "$work" ${plugins[@]+"${plugins[@]}"} ${BLOOD_SOURCE:+--libraries "$BLOOD_SOURCE"}
cd "$work"

build() { blood build draconis.main -o "$@"; }
set_lean() { sed -i "s/^pub const LEAN: bool = .*/pub const LEAN: bool = $1/" core/src/Lib/split.blood; }

if [ -z "${BLOOD_SOURCE:-}" ]; then
    cp "$here/package.lock" .
    blood pkg fetch
fi
build "$work/plain"
"$work/plain" --bake-config "$config" core/src/CLI/baked.blood

# The quick exit skips writing the profile, so it's left out of this one build. ld.lld would drop the
# records of functions that never run, and the compiler wouldn't know to move those out of the way.
cp core/src/CLI/main.blood main.saved
sed -i '/std.sys.Process.exit(status)/d' core/src/CLI/main.blood
cc=$(command -v "${BLOOD_CC:-clang}")
mkdir wrapper # Blood only passes the profiling options to a compiler called clang.
printf '#!%s\nfor arg; do case $arg in *--gc-sections*) exec %q "$@" -Wl,--no-gc-sections ;; esac; done\nexec %q "$@"\n' \
    "$BASH" "$cc" "$cc" >wrapper/clang
chmod +x wrapper/clang
BLOOD_CC=$work/wrapper/clang build "$work/profiled" --pgo generate="$work/profile"
mv main.saved core/src/CLI/main.blood

mkdir -p home/draconis++
[ "$config" = none ] || cp "$config" home/draconis++/config.toml
run() { env -u XDG_CACHE_HOME HOME="$work/home" XDG_CONFIG_HOME="$work/home" TMPDIR="$work" "$@" >/dev/null; }
rounds() { # DIR COUNT [first]: profiles COUNT rounds into DIR, each from an empty cache with `first`
    rm -rf profile
    for _ in $(seq "$2"); do
        for args in "" "--format json" "--compact {os}|{cpu}|{gpu}|{ram}|{disk}|{packages}"; do
            [ -z "${3:-}" ] || rm -f home/.cache/draconis++-blood/facts
            run ./profiled $args
        done
    done
    llvm-profdata merge -o "$1" profile/*
}
# Fetch the weather with the other build: in the profile it would outweigh everything else, and the
# compiler would take the rest for rarely used.
run ./plain
rounds first.data 2 first
rounds repeat.data 4
llvm-profdata merge -o profile.data --weighted-input=1,first.data --weighted-input=100,repeat.data

fast=(--target x86_64-linux-musl --pgo use="$work/profile.data")
set_lean false
build "$out/draconis-blood-full" "${fast[@]}"
set_lean true
build "$out/draconis-blood" "${fast[@]}"
