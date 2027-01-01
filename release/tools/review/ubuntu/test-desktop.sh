#!/usr/bin/env bash
# Runs inside the container: builds /review/tree's desktop app in /review/build, and runs its tests.
set -euo pipefail
export LANG=C.UTF-8 GTK_A11Y=atspi NO_AT_BRIDGE=0 GDK_BACKEND=x11 GSK_RENDERER=cairo
export ADW_DISABLE_PORTAL=1 GIO_USE_VFS=local GSETTINGS_BACKEND=memory
cd /review/tree/apps/desktop/gtk
# Set up again each time: an old list of files would leave new tests out.
if [ -d /review/build/meson-info ]; then again=--reconfigure; else again=; fi
meson setup $again /review/build --buildtype=debugoptimized -Dtests=true -Dterminal=true
meson compile -C /review/build -j "${JOBS:-4}"
xvfb-run -a dbus-run-session -- python3 integration/run.py --headless-child \
  meson test -C /review/build --no-rebuild --print-errorlogs --num-processes 8
