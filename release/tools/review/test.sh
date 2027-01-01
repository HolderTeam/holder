#!/usr/bin/env bash
# Build and test what join.sh put together, as you: read a PR from somebody you don't know first.
# Core's and the daemon's tests get an empty home folder, and the desktop's get their own XDG folders.
set -uo pipefail

if [ "${1:-}" = "--help" ]; then
  echo "Usage: $0 [contract] [core] [daemon] [desktop]   without a name: all of them"
  exit 0
fi

base="${HOLDER_REVIEW_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/holder-review}"
tree="$base/tree"
logs="$base/logs"
jobs="${HOLDER_REVIEW_JOBS:-$(nproc)}"
[ -f "$base/joined.txt" ] || { echo "Run join.sh first." >&2; exit 1; }
cat "$base/joined.txt"
mkdir -p "$logs"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
failed=0
[ "$#" -gt 0 ] || set -- contract core daemon desktop

# step NAME COMMAND...: one line for each step, and everything else in its log.
step() {
  local name="$1" start=$SECONDS
  shift
  if "$@" >"$logs/$name.log" 2>&1; then
    echo "ok      $name  $((SECONDS - start))s"
  else
    echo "FAILED  $name  $((SECONDS - start))s  see $logs/$name.log"
    return 1
  fi
}

cmake_build() {
  local source="$1" build="$2" target="$3"
  shift 3
  local cache=()
  command -v ccache >/dev/null &&
    cache=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
  # ccache can't store a file that was scanned for modules.
  cmake -S "$tree/$source" -B "$tree/$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DHOLDER_CORE_CATCH_DISCOVER_TESTS=OFF \
    -DHOLDER_CATCH_DISCOVER_TESTS=OFF "${cache[@]}" "$@" &&
    ninja -C "$tree/$build" -j "$jobs" "$target"
}

# shards NAME PROGRAM COUNT: the parts run at the same time, each with its own home.
shards() {
  local name="$1" program="$2" count="$3" pids=() result=0
  for ((i = 0; i < count; i++)); do
    (
      home="$work/$name-$i"
      mkdir -p "$home/tmp"
      cd "$(dirname "$program")" &&
        step "$name-$i" env -u XDG_DATA_HOME -u XDG_CONFIG_HOME -u XDG_STATE_HOME \
          HOME="$home" TMPDIR="$home/tmp" XDG_CACHE_HOME="$home/.cache" \
          "$program" --shard-count "$count" --shard-index "$i"
    ) &
    pids+=("$!")
  done
  for pid in "${pids[@]}"; do wait "$pid" || result=1; done
  return "$result"
}

desktop_tests() {
  rm -f "$tree/build-desktop/data/gschemas.compiled"
  cd "$tree/apps/desktop/gtk" && meson compile -C "$tree/build-desktop" &&
    env -u GTK_IM_MODULE -u QT_IM_MODULE -u XMODIFIERS ADW_DISABLE_PORTAL=1 GIO_USE_VFS=local \
      GDK_BACKEND=x11 GTK_A11Y=atspi NO_AT_BRIDGE=0 GSK_RENDERER=cairo GSETTINGS_BACKEND=memory \
      xvfb-run -a dbus-run-session -- python3 integration/run.py --headless-child \
      meson test -C "$tree/build-desktop" --no-rebuild --num-processes 8 --timeout-multiplier 2 \
      --print-errorlogs
}

contract_check() { cd "$tree/contract" && PYTHONDONTWRITEBYTECODE=1 python3 -m compiler check; }

desktop_build() {
  [ -d "$tree/build-desktop" ] || (cd "$tree/apps/desktop/gtk" && meson setup "$tree/build-desktop") || return 1
  meson compile -C "$tree/build-desktop" -j "$jobs"
}

for part in "$@"; do
  case "$part" in
    contract) step contract contract_check || failed=1 ;;
    core)
      { step core-build cmake_build core build-core holder_core_tests -DBUILD_TESTING=ON &&
        shards core "$tree/build-core/tests/holder_core_tests" 4; } || failed=1
      ;;
    daemon)
      { step daemon-build cmake_build daemon build-daemon all -DBUILD_TESTING=ON \
        -DHOLDER_CORE_SOURCE_DIR="$tree/core" &&
        shards daemon "$tree/build-daemon/tests/holder_daemon_tests" 6; } || failed=1
      ;;
    desktop)
      { step shared-build cmake_build core build-shared libholder.so -DBUILD_TESTING=OFF \
        -DHOLDER_CORE_BUILD_SHARED=ON &&
        step desktop-build desktop_build && step desktop desktop_tests; } || failed=1
      ;;
    *) echo "Unknown part: $part" >&2; exit 2 ;;
  esac
done
exit "$failed"
