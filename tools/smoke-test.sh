#!/usr/bin/env bash
# Loads every built plugin in REverb's minihost: load, process some blocks of a
# test signal (notes for instruments), unload. Headless, the editors are not
# opened.
#
#   tools/smoke-test.sh mac     build/mac/out with ~/.idapro/plugins/reverb-minihost-macos
#   tools/smoke-test.sh linux   build/linux/out in the Docker image of build-linux.sh,
#                               with a reverb-minihost-linux compiled there from
#                               $REVERB_DIR/src (into build/minihost-linux)
#
# Environment:
#   REVERB_DIR   REverb checkout (~/Desktop/reverb)
#   RVX_IMAGE    image name (reverb-examples-linux)
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
REVERB="${REVERB_DIR:-$HOME/Desktop/reverb}"
IMAGE="${RVX_IMAGE:-reverb-examples-linux}"

# format:path, relative to build/<platform>/out
PLUGINS_MAC="vst2:vst2/Fuzz.vst vst2:vst2/Buzz.vst vst3:vst3/Crush.vst3 vst3:vst3/Brush.vst3 clap:clap/Tremble.clap clap:clap/Treble.clap"
PLUGINS_LINUX="vst2:vst2/Fuzz.so vst2:vst2/Buzz.so vst3:vst3/Crush.vst3 vst3:vst3/Brush.vst3 clap:clap/Tremble.clap clap:clap/Treble.clap"

# Runs each "format:path" of $2 with the minihost $1 under the out dir $3
run_all() {
    local host="$1" list="$2" out="$3" failed=0 p to=()
    # macOS has no timeout(1); MacPorts/Homebrew coreutils name it gtimeout
    if command -v timeout >/dev/null; then to=(timeout 120)
    elif command -v gtimeout >/dev/null; then to=(gtimeout 120); fi
    for p in $list; do
        printf '%-24s ' "${p#*:}"
        if log="$(${to[@]+"${to[@]}"} "$host" --format "${p%%:*}" --blocks 200 --fast --exit "$out/${p#*:}" 2>&1)" &&
            grep -q "unloading" <<<"$log"; then
            grep -o "output peak [-0-9.]* dBFS" <<<"$log" | tail -1
        else
            echo "FAILED"; echo "$log" | tail -20; failed=1
        fi
    done
    return $failed
}

case "${1:-}" in
mac)
    run_all "$HOME/.idapro/plugins/reverb-minihost-macos" "$PLUGINS_MAC" "$HERE/build/mac/out" ;;
linux)
    docker run --rm --platform linux/amd64 --user "$(id -u):$(id -g)" \
        -v "$HERE:/work" -v "$REVERB/src:/reverb:ro" "$IMAGE" bash -c "
        set -e
        mkdir -p /work/build/minihost-linux
        cd /reverb
        g++ -std=gnu++17 -O1 -I/reverb -o /work/build/minihost-linux/reverb-minihost-linux \
            minihost/{main,engine,host,params,platform}.cpp formats/host_registry.cpp \
            formats/vst2/host.cpp formats/vst3/{host,host_objects}.cpp formats/clap/host.cpp \
            -lpthread -ldl
        $(declare -f run_all)
        run_all /work/build/minihost-linux/reverb-minihost-linux '$PLUGINS_LINUX' /work/build/linux/out" ;;
*)
    sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
