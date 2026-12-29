#!/usr/bin/env bash
set -euo pipefail

# ============================
# Config
# ============================

readonly REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
readonly BASE_DIR="${TMPDIR:-/tmp}/wallpaper-run-$(id -u)"
readonly RUNS_DIR="$BASE_DIR/runs"
readonly CACHE_DIR="$BASE_DIR/cache"
readonly REAL_RUNTIME="${XDG_RUNTIME_DIR:?XDG_RUNTIME_DIR is not set}"
readonly DEFAULT_NAME="default"
readonly DEFAULT_SIZE="480x270"
readonly DEFAULT_LIMIT=120
readonly CONTROL_LIMIT=10
readonly READY_LIMIT_MS=60000
readonly STOP_LIMIT_MS=10000
readonly READY_LINE="Linux Wallpaper Engine Initialized"
readonly NO_LAYER_LINE="Desktop layer unavailable"
readonly CLOCK_HZ="$(getconf CLK_TCK)"

readonly PROCS_PY='
import os, sys, time

def read_stat(pid):
    try:
        with open("/proc/%s/stat" % pid) as f:
            text = f.read()
    except OSError:
        return None
    name = text[text.index("(") + 1:text.rindex(")")]
    fields = text[text.rindex(")") + 2:].split()
    return name, fields

def live_members(pgid):
    found = []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        stat = read_stat(entry)
        if stat is None:
            continue
        name, fields = stat
        if fields[0] == "Z" or int(fields[2]) != pgid:
            continue
        found.append((int(entry), name, int(fields[11]) + int(fields[12])))
    return sorted(found)

mode = sys.argv[1]
if mode == "members":
    for pid, name, ticks in live_members(int(sys.argv[2])):
        print(pid, ticks, name)
elif mode == "alive":
    for pid in sys.argv[2:]:
        stat = read_stat(pid)
        if stat is not None and stat[1][0] != "Z":
            print(pid)
elif mode == "cpu":
    pgid, seconds, hz = int(sys.argv[2]), float(sys.argv[3]), int(sys.argv[4])
    before = {pid: ticks for pid, _, ticks in live_members(pgid)}
    start = time.monotonic()
    time.sleep(seconds)
    elapsed = time.monotonic() - start
    for pid, name, ticks in live_members(pgid):
        used = ticks - before.get(pid, 0)
        print("%d %s %.1f%%" % (pid, name, 100.0 * used / hz / elapsed))
'

readonly SAME_PY='
import sys
import numpy as np
from PIL import Image

a = np.asarray(Image.open(sys.argv[1]).convert("RGBA"))
b = np.asarray(Image.open(sys.argv[2]).convert("RGBA"))
if a.shape != b.shape:
    print("sizes differ: %s vs %s" % (a.shape, b.shape))
    sys.exit(1)
diff = int(np.any(a != b, axis=-1).sum())
print("%d pixels differ" % diff)
sys.exit(0 if diff == 0 else 1)
'

WALL_START_MS=0
ENV_ARGS=()
ARGS=()
START_FLAGS=()

# ============================
# Helpers
# ============================

die() {
    echo "wallpaper-run: $*" >&2
    exit 1
}

now_ms() {
    echo $(($(date +%s%N) / 1000000))
}

report_wall_time() {
    printf 'wall time: %d ms\n' "$(($(now_ms) - WALL_START_MS))" >&2
}

current_name() {
    [[ -f "$BASE_DIR/current" ]] || die "no run yet; start one first"
    cat "$BASE_DIR/current"
}

run_dir() {
    echo "$RUNS_DIR/$(current_name)"
}

active_dir() {
    if [[ -f "$BASE_DIR/current" ]]; then
        echo "$RUNS_DIR/$(cat "$BASE_DIR/current")"
    else
        echo "$RUNS_DIR/$DEFAULT_NAME"
    fi
}

prepare_run_dir() {
    local dir="$1"
    mkdir -p "$dir/runtime/linux-wallpaperengine" "$CACHE_DIR"
    chmod 700 "$dir/runtime"
    printf '{}\n' > "$dir/empty-config.json"
}

newest_binary() {
    local best="" file
    for file in "$@"; do
        [[ -x "$file" ]] || continue
        if [[ -z "$best" || "$file" -nt "$best" ]]; then best="$file"; fi
    done
    [[ -n "$best" ]] || die "no binary; build bin/release or bin/debug first"
    echo "$best"
}

resolve_binary() {
    if [[ -n "$1" ]]; then
        [[ -x "$1" ]] || die "not executable: $1"
        readlink -f "$1"
        return
    fi
    newest_binary "$REPO_ROOT/bin/release/linux-wallpaperengine" "$REPO_ROOT/bin/debug/linux-wallpaperengine"
}

focused_monitor() {
    local line
    line=$(hyprctl monitors -j | jq -r '.[] | select(.focused) | "\(.name) \(.x) \(.y)"')
    [[ -n "$line" ]] || die "no focused monitor from hyprctl"
    echo "$line"
}

group_pids() {
    python3 -I -c "$PROCS_PY" members "$1" | cut -d' ' -f1
}

group_alive() {
    [[ -n "$(group_pids "$1")" ]]
}

wait_group_gone() {
    local pgid="$1" deadline
    deadline=$(($(now_ms) + STOP_LIMIT_MS))
    while group_alive "$pgid"; do
        (($(now_ms) < deadline)) || return 1
        sleep 0.1
    done
}

is_ready() {
    local dir="$1"
    compgen -G "$dir/runtime/linux-wallpaperengine/*.sock" >/dev/null && grep -qF "$READY_LINE" "$dir/engine.log"
}

build_env() {
    local dir="$1" display="${WAYLAND_DISPLAY:?WAYLAND_DISPLAY is not set}"
    [[ "$display" == /* ]] || display="$REAL_RUNTIME/$display"
    ENV_ARGS=(
        "XDG_RUNTIME_DIR=$dir/runtime"
        "XDG_CACHE_HOME=$CACHE_DIR"
        "WAYLAND_DISPLAY=$display"
        "PULSE_SERVER=unix:$REAL_RUNTIME/pulse/native"
        "PIPEWIRE_RUNTIME_DIR=$REAL_RUNTIME"
    )
}

# ============================
# Main logic
# ============================

parse_start() {
    START_BINARY=""
    START_SIZE="$DEFAULT_SIZE"
    START_NAME="$DEFAULT_NAME"
    START_SOUND=0
    START_LIMIT="$DEFAULT_LIMIT"
    START_ASSETS=""
    START_WALLPAPER=""
    START_EXTRA=()
    while (($#)); do
        case "$1" in
            --binary) START_BINARY="${2:?--binary needs a path}"; shift 2 ;;
            --size) START_SIZE="${2:?--size needs WxH}"; shift 2 ;;
            --name) START_NAME="${2:?--name needs a name}"; shift 2 ;;
            --limit) START_LIMIT="${2:?--limit needs seconds}"; shift 2 ;;
            --assets-dir) START_ASSETS="${2:?--assets-dir needs a path}"; shift 2 ;;
            --sound) START_SOUND=1; shift ;;
            --) START_EXTRA=("${@:2}"); break ;;
            -*) die "unknown start option: $1" ;;
            *)
                [[ -z "$START_WALLPAPER" ]] || die "only one wallpaper path"
                START_WALLPAPER="$1"
                shift
                ;;
        esac
    done
    [[ -n "$START_WALLPAPER" ]] || die "start needs a wallpaper path"
    [[ "$START_SIZE" =~ ^[0-9]+x[0-9]+$ ]] || die "--size must be WxH"
    [[ "$START_NAME" =~ ^[A-Za-z0-9._-]+$ ]] || die "--name may use letters, digits, . _ -"
    [[ "$START_LIMIT" =~ ^[0-9]+$ ]] || die "--limit must be seconds"
}

default_assets_dir() {
    local wallpaper="$1" marker="/steamapps/workshop/content/431960/" library candidate
    [[ "$wallpaper" == *"$marker"* ]] || return 0
    library="${wallpaper%%"$marker"*}"
    candidate="$library/steamapps/common/wallpaper_engine"
    if [[ -d "$candidate" ]]; then echo "$candidate"; fi
    return 0
}

check_rectangle_flags() {
    local binary="$1" help
    help=$("$binary" --help 2>&1 || true)
    START_FLAGS=()
    if grep -qE '^ *--debug[, ]' <<< "$help"; then START_FLAGS+=(--debug); fi
    grep -qE '^ *--(debug|debug-layer-size)[, ]' <<< "$help" \
        || die "this build cannot draw a small rectangle: --help lists neither --debug nor --debug-layer-size"
}

guard_not_running() {
    local pgid_file="$RUNS_DIR/$1/pgid"
    if [[ -f "$pgid_file" ]] && group_alive "$(cat "$pgid_file")"; then
        die "run $1 is still running; stop it first"
    fi
}

new_run_dir() {
    local name="$1" dir="$RUNS_DIR/$1"
    rm -rf "$dir"
    prepare_run_dir "$dir"
    printf '%s\n' "$name" > "$BASE_DIR/current"
    echo "$dir"
}

write_rect() {
    local dir="$1" output="$2" x="$3" y="$4" w h
    w="${START_SIZE%x*}"
    h="${START_SIZE#*x}"
    printf '%s %s %s %s %s\n' "$output" "$x" "$y" "$w" "$h" > "$dir/rect"
}

start_args() {
    local dir="$1" output="$2"
    ARGS=(
        -r "$output"
        --layer overlay
        --debug-layer-size "$START_SIZE"
        --debug-layer-anchor top-left
        --config "$dir/empty-config.json"
    )
    if [[ -n "$START_ASSETS" ]]; then ARGS+=(--assets-dir "$START_ASSETS"); fi
    ARGS+=("${START_FLAGS[@]}")
    if ((!START_SOUND)); then ARGS+=(--volume 0); fi
    ARGS+=("${START_EXTRA[@]}" "$START_WALLPAPER")
}

launch_engine() {
    local dir="$1" binary="$2" output="$3"
    build_env "$dir"
    start_args "$dir" "$output"
    setsid timeout -s KILL "$START_LIMIT" env "${ENV_ARGS[@]}" "$binary" "${ARGS[@]}" \
        >"$dir/engine.log" 2>&1 </dev/null &
    echo $! > "$dir/pgid"
}

stop_dir() {
    local dir="$1" pgid
    local -a pids=()
    pgid=$(cat "$dir/pgid")
    mapfile -t pids < <(group_pids "$pgid")
    printf '%s\n' "${pids[@]}" > "$dir/stopped-pids"
    kill -TERM -- "-$pgid" 2>/dev/null || true
    if ! wait_group_gone "$pgid"; then
        kill -KILL -- "-$pgid" 2>/dev/null || true
        wait_group_gone "$pgid" || die "process group $pgid did not exit"
    fi
    local left
    left=$(python3 -I -c "$PROCS_PY" alive "${pids[@]}")
    [[ -z "$left" ]] || die "still alive after stop: $left"
    echo "stopped; no process left (checked stored ids: ${pids[*]:-none})"
}

fail_start() {
    local dir="$1" reason="$2"
    cat "$dir/engine.log" >&2
    stop_dir "$dir" || true
    die "$reason"
}

has_no_layer() {
    grep -qF "$NO_LAYER_LINE" "$1/engine.log"
}

wait_ready() {
    local dir="$1" deadline
    deadline=$(($(now_ms) + READY_LIMIT_MS))
    until is_ready "$dir"; do
        if has_no_layer "$dir"; then fail_start "$dir" "no layer surface: the engine ran in a window"; fi
        if ! group_alive "$(cat "$dir/pgid")"; then fail_start "$dir" "engine exited before it was ready"; fi
        if (($(now_ms) >= deadline)); then fail_start "$dir" "not ready after 60 s"; fi
        sleep 0.1
    done
    if has_no_layer "$dir"; then fail_start "$dir" "no layer surface: the engine ran in a window"; fi
}

start_run() {
    parse_start "$@"
    guard_not_running "$START_NAME"
    local binary dir output mon_x mon_y
    binary=$(resolve_binary "$START_BINARY")
    check_rectangle_flags "$binary"
    [[ -n "$START_ASSETS" ]] || START_ASSETS=$(default_assets_dir "$START_WALLPAPER")
    read -r output mon_x mon_y <<< "$(focused_monitor)"
    dir=$(new_run_dir "$START_NAME")
    echo "$binary" > "$dir/binary"
    write_rect "$dir" "$output" "$mon_x" "$mon_y"
    launch_engine "$dir" "$binary" "$output"
    wait_ready "$dir"
    echo "started $START_NAME on $output at $mon_x,$mon_y, size $START_SIZE (process group $(cat "$dir/pgid"))"
}

binary_for() {
    if [[ -f "$1/binary" ]]; then
        cat "$1/binary"
    else
        resolve_binary ""
    fi
}

control_engine() {
    local dir binary code=0
    dir=$(active_dir)
    prepare_run_dir "$dir"
    binary=$(binary_for "$dir")
    build_env "$dir"
    ARGS=(--config "$dir/empty-config.json" "$@")
    env "${ENV_ARGS[@]}" timeout -s KILL "$CONTROL_LIMIT" "$binary" "${ARGS[@]}" || code=$?
    echo "exit code: $code"
    return "$code"
}

shot_png() {
    local out="${1:?shot needs an output file}" dir _output x y w h
    dir=$(run_dir)
    read -r _output x y w h < "$dir/rect"
    grim -g "$x,$y ${w}x$h" "$out"
    echo "saved $out"
}

same_png() {
    python3 -I -c "$SAME_PY" "${1:?same needs two files}" "${2:?same needs two files}"
}

cpu_usage() {
    local seconds="${1:-3}" dir pgid
    [[ "$seconds" =~ ^[0-9]+(\.[0-9]+)?$ ]] || die "cpu needs seconds"
    dir=$(run_dir)
    pgid=$(cat "$dir/pgid")
    python3 -I -c "$PROCS_PY" cpu "$pgid" "$seconds" "$CLOCK_HZ"
}

show_logs() {
    cat "$(run_dir)/engine.log"
}

stop_run() {
    stop_dir "$(run_dir)"
}

show_status() {
    local dir pgid
    dir=$(run_dir)
    pgid=$(cat "$dir/pgid")
    echo "run: $(current_name)"
    echo "rect (output x y w h): $(cat "$dir/rect")"
    echo "process group: $pgid"
    echo "live processes (pid ticks name):"
    python3 -I -c "$PROCS_PY" members "$pgid"
    echo "sockets:"
    compgen -G "$dir/runtime/linux-wallpaperengine/*.sock" || echo "none"
}

usage() {
    cat >&2 <<'EOF'
usage: wallpaper-run.sh <command> [args]
  start [--binary PATH] [--size WxH] [--name NAME] [--sound] [--limit SECONDS] [--assets-dir PATH] <wallpaper> [-- engine args]
  control <engine args>
  shot FILE.png
  same A.png B.png
  cpu [SECONDS]
  logs
  stop
  status
EOF
    return 2
}

# ============================
# Entry point
# ============================

dispatch() {
    local command="${1:-}"
    (($#)) && shift
    case "$command" in
        start) start_run "$@" ;;
        control) control_engine "$@" ;;
        shot) shot_png "$@" ;;
        same) same_png "$@" ;;
        cpu) cpu_usage "$@" ;;
        logs) show_logs ;;
        stop) stop_run ;;
        status) show_status ;;
        *) usage ;;
    esac
}

main() {
    WALL_START_MS=$(now_ms)
    trap report_wall_time EXIT
    dispatch "$@"
}

main "$@"
