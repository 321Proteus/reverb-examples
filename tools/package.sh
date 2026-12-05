#!/usr/bin/env bash
# Builds every platform and packs the plugins into release archives:
#
#   dist/<version>/reverb-examples-<version>-macos-universal.zip
#   dist/<version>/reverb-examples-<version>-windows-x64.zip
#   dist/<version>/reverb-examples-<version>-linux-x86_64.zip
#   dist/<version>/SHA256SUMS
#
# macOS and Linux archives hold with-symbols/ (build/<platform>/out) and
# stripped/ (build/<platform>/stripped, where REverb's own labels show); a
# release PE has no symbols, so the Windows archive holds one set. Each
# archive also carries LICENSE and README.md.
#
#   tools/package.sh [--no-build] [<version>]
#
#   --no-build   pack the existing build/ instead of rebuilding first
#   <version>    archive version (default: git describe --tags --always --dirty)
set -euo pipefail
cd "$(dirname "$0")/.."

build=1
version=""
for a in "$@"; do
    case "$a" in
    --no-build) build=0 ;;
    -h|--help) sed -n '2,18p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    -*) echo "unknown option $a" >&2; exit 2 ;;
    *) version="$a" ;;
    esac
done
[ -n "$version" ] || version="$(git describe --tags --always --dirty)"

if [ "$build" = 1 ]; then
    for p in mac win linux; do
        echo "== building $p"
        "tools/build-$p.sh" >/dev/null
    done
fi

dist="dist/$version"
stage="$dist/stage"
rm -rf "$dist"
mkdir -p "$stage"

# Copies build/<platform>/<what> (out or stripped) to <stage>/<name>/<into>
copy_set() {
    local platform="$1" what="$2" dest="$3"
    local src="build/$platform/$what"
    [ -d "$src" ] || { echo "missing $src (build first, with RVX_STRIPPED_COPIES=ON)" >&2; exit 1; }
    mkdir -p "$dest"
    local fmt
    for fmt in vst2 vst3 clap lv2; do
        cp -R "$src/$fmt" "$dest/"
    done
}

# Packs <stage>/<name> into <dist>/<name>.zip
pack() {
    local name="$1" dir="$stage/$1"
    cp LICENSE README.md "$dir/"
    # ditto keeps the bundle layout; the code signatures (arm64 needs the
    # ad-hoc one) live in the binaries, so extended attributes (AppleDouble
    # ._ files) are left out
    ditto -c -k --norsrc --noextattr --noqtn --noacl --keepParent "$dir" "$dist/$name.zip"
    echo "   $dist/$name.zip"
}

echo "== packing $version"
name="reverb-examples-$version-macos-universal"
copy_set mac out "$stage/$name/with-symbols"
copy_set mac stripped "$stage/$name/stripped"
pack "$name"

name="reverb-examples-$version-windows-x64"
copy_set win out "$stage/$name"
pack "$name"

name="reverb-examples-$version-linux-x86_64"
copy_set linux out "$stage/$name/with-symbols"
copy_set linux stripped "$stage/$name/stripped"
pack "$name"

rm -rf "$stage"
(cd "$dist" && shasum -a 256 ./*.zip | sed 's# \./# #' > SHA256SUMS)
echo "   $dist/SHA256SUMS"
