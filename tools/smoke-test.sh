#!/usr/bin/env bash
# Loads every built plugin in REverb's minihost: load, process some blocks of a
# test signal (notes for instruments), unload. Headless, the editors are not
# opened.
#
#   tools/smoke-test.sh mac     build/mac/out with ~/.idapro/plugins/reverb/reverb-minihost-macos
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
# (LV2: the DSP binary, and lv2@N for plugin N of a multi-plugin binary)
PLUGINS_MAC="vst2:vst2/Fuzz.vst vst2:vst2/Buzz.vst vst3:vst3/Crush.vst3 vst3:vst3/Brush.vst3 clap:clap/Tremble.clap clap:clap/Treble.clap lv2:lv2/Pump.lv2/Pump.dylib lv2:lv2/Thump.lv2/Thump.dylib lv2@1:lv2/Thump.lv2/Thump.dylib"
PLUGINS_LINUX="vst2:vst2/Fuzz.so vst2:vst2/Buzz.so vst3:vst3/Crush.vst3 vst3:vst3/Brush.vst3 clap:clap/Tremble.clap clap:clap/Treble.clap lv2:lv2/Pump.lv2/Pump.so lv2:lv2/Thump.lv2/Thump.so lv2@1:lv2/Thump.lv2/Thump.so"

# Runs each "format[@class]:path" of $2 with the minihost $1 under the out
# dir $3 (absolute: the minihost finds an LV2 bundle's Turtle from the path)
run_all() {
    local host="$1" list="$2" out="$3" failed=0 p f to=()
    # macOS has no timeout(1); MacPorts/Homebrew coreutils name it gtimeout
    if command -v timeout >/dev/null; then to=(timeout 120)
    elif command -v gtimeout >/dev/null; then to=(gtimeout 120); fi
    for p in $list; do
        f="${p%%:*}"
        printf '%-32s ' "${p#*:}${f#"${f%@*}"}"
        if log="$(${to[@]+"${to[@]}"} "$host" --format "${f%@*}" --class "$(c="${f#*@}"; [ "$c" = "$f" ] && echo 0 || echo "$c")" \
            --blocks 200 --fast --exit "$out/${p#*:}" 2>&1)" &&
            grep -q "unloading" <<<"$log"; then
            grep -oE "output peak (-inf|-?[0-9.]+) dBFS" <<<"$log" | tail -1
        else
            echo "FAILED"; echo "$log" | tail -20; failed=1
        fi
    done
    return $failed
}

case "${1:-}" in
mac)
    run_all "$HOME/.idapro/plugins/reverb/reverb-minihost-macos" "$PLUGINS_MAC" "$HERE/build/mac/out" ;;
linux)
    docker run --rm --platform linux/amd64 --user "$(id -u):$(id -g)" \
        -v "$HERE:/work" -v "$REVERB/src:/reverb:ro" "$IMAGE" bash -c "
        set -e
        mkdir -p /work/build/minihost-linux
        cd /reverb
        g++ -std=gnu++17 -O1 -I/reverb -o /work/build/minihost-linux/reverb-minihost-linux \
            minihost/{main,crash,engine,host,params,platform}.cpp \
            minihost/gui/{editor,loop,window_x11}.cpp minihost/audio/{clip,clock,stream,wav,device_alsa}.cpp \
            formats/host_registry.cpp formats/vst2/host.cpp formats/clap/host.cpp \
            formats/vst3/{host,host_message,host_objects,host_view}.cpp \
            formats/lv2/host/{events,features,host,state,worker}.cpp formats/lv2/bundle/manifest.cpp \
            formats/lv2/turtle/{files,graph,iri,parser}.cpp \
            -lpthread -ldl
        $(declare -f run_all)
        run_all /work/build/minihost-linux/reverb-minihost-linux '$PLUGINS_LINUX' /work/build/linux/out" ;;
*)
    sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
