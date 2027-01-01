#!/usr/bin/env bash
# Run one desktop window test many times, to see how often it fails. Build it with test.sh desktop first.
set -euo pipefail

if [ "$#" -lt 1 ] || [ "$1" = "--help" ]; then
  echo "Usage: $0 TEST [TIMES] [AT_ONCE]"
  echo "For example: $0 /app_views/window/add_device_preferences 60 20"
  [ "${1:-}" = "--help" ] && exit 0 || exit 2
fi

base="${HOLDER_REVIEW_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/holder-review}"
export test_path="$1" build="$base/tree/build-desktop"
# A folder for each test, so that two of them can run at the same time.
logs="$base/logs/repeat${test_path//\//-}"
export logs
work="$(mktemp -d)"
export work
trap 'rm -rf "$work"' EXIT
rm -rf "$logs"
mkdir -p "$logs"
cd "$build"

once() {
  local home="$work/$1" log="$logs/$1.log"
  mkdir -p "$home/tmp"
  # A screen number for each run: starting together, two would sometimes pick the same one.
  env -u GTK_IM_MODULE -u QT_IM_MODULE -u XMODIFIERS -u XDG_DATA_HOME -u XDG_CONFIG_HOME \
    -u XDG_CACHE_HOME -u XDG_STATE_HOME HOME="$home" TMPDIR="$home/tmp" \
    GSETTINGS_SCHEMA_DIR="$build/data" GSETTINGS_BACKEND=memory ADW_DISABLE_PORTAL=1 GIO_USE_VFS=local \
    GDK_BACKEND=x11 GTK_A11Y=none GSK_RENDERER=cairo \
    xvfb-run -a -n "$((200 + $1))" -s "-screen 0 1600x1000x24" dbus-run-session -- \
    ./holder-gtk-app-views-tests -p "$test_path" >"$log" 2>&1
  local code=$?
  # A wrong name runs no test, and the program is still content.
  if grep -aq '^not ok' "$log"; then echo failed
  elif [ "$code" = 0 ] && grep -aq '^ok ' "$log"; then echo passed
  else echo "no result"; fi
}
export -f once

seq 1 "${2:-40}" | xargs -P "${3:-8}" -I{} bash -c 'once {}' | sort | uniq -c
echo "What each run said is in $logs"
