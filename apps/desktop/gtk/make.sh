#!/usr/bin/env bash
set -euo pipefail

BUILD_DIR="${BUILD_DIR:-build}"
COVERAGE_BUILD_DIR="${COVERAGE_BUILD_DIR:-build-coverage}"
WARNINGS_BUILD_DIR="${WARNINGS_BUILD_DIR:-build-warnings}"
SAN_BUILD_DIR="${SAN_BUILD_DIR:-build-san}"
MODE="${1:-run}"

is_windows_shell() {
  case "${OS:-}:$(uname -s 2>/dev/null || true)" in
    Windows_NT:*|*:MINGW*|*:MSYS*|*:CYGWIN*) return 0 ;;
    *) return 1 ;;
  esac
}

# Windows uses the MSYS2 UCRT64 GTK toolchain.  Keep make.sh as the public
# contract on every platform while retaining its dedicated provisioning logic.
if is_windows_shell; then
  exec "$(cd "$(dirname "$0")" && pwd)/make-win.sh" "$@"
fi

SYSTEM="$(uname -s)"
ACCESSIBLE_RUNTIME=""

setup_build() {
  local dir="$1"
  shift
  if [[ -f "${dir}/build.ninja" ]]; then
    meson setup "${dir}" --reconfigure "$@"
  else
    meson setup "${dir}" "$@"
  fi
}

refresh_compiled_schemas() {
  local dir="$1"
  # glib-compile-schemas scans the schema directory, so Meson may miss schema renames.
  rm -f "${dir}/data/gschemas.compiled"
}

install_dev_desktop_assets() {
  local app_id="$1"
  local data_home="${XDG_DATA_HOME:-${HOME}/.local/share}"
  local desktop_dir="${data_home}/applications"
  local icon_theme_dir="${data_home}/icons/hicolor"
  local -a icon_sizes=(16 24 32 48 64 128 256 512)

  mkdir -p "${desktop_dir}"
  {
    while IFS= read -r line; do
      case "${line}" in
        Name=*)
          printf 'Name=Holder (Development)\n'
          ;;
        Exec=*)
          printf 'Exec=%s/%s/holder-desktop\n' "${PWD}" "${BUILD_DIR}"
          ;;
        Icon=*)
          printf 'Icon=%s\n' "${app_id}"
          ;;
        *)
          printf '%s\n' "${line}"
          ;;
      esac
    done < data/team.holder.Holder.desktop
  } > "${desktop_dir}/${app_id}.desktop"

  for size in "${icon_sizes[@]}"; do
    mkdir -p "${icon_theme_dir}/${size}x${size}/apps"
    cp \
      "data/icons/hicolor/${size}x${size}/apps/team.holder.Holder.png" \
      "${icon_theme_dir}/${size}x${size}/apps/team.holder.Holder.png"
    cp \
      "data/icons/hicolor/${size}x${size}/apps/team.holder.Holder.png" \
      "${icon_theme_dir}/${size}x${size}/apps/${app_id}.png"
  done

  if [[ ! -f "${icon_theme_dir}/index.theme" ]]; then
    {
      printf '[Icon Theme]\n'
      printf 'Name=Hicolor\n'
      printf 'Comment=Fallback icon theme\n'
      printf 'Directories='
      local sep=''
      for size in "${icon_sizes[@]}"; do
        printf '%s%sx%s/apps' "${sep}" "${size}" "${size}"
        sep=','
      done
      printf '\n\n'

      for size in "${icon_sizes[@]}"; do
        printf '[%sx%s/apps]\n' "${size}" "${size}"
        printf 'Size=%s\n' "${size}"
        printf 'Context=Applications\n'
        printf 'Type=Fixed\n\n'
      done
    } > "${icon_theme_dir}/index.theme"
  fi

  if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -f "${icon_theme_dir}" || true
  fi

  if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q "${desktop_dir}" || true
  fi
}

build() {
  setup_build "${BUILD_DIR}"
  refresh_compiled_schemas "${BUILD_DIR}"
  meson compile -C "${BUILD_DIR}"
}

run_gui_tests() {
  local dir="$1"
  shift
  if [[ "${SYSTEM}" == Linux ]]; then
    # Tests abort on any warning, including those from a broken desktop theme. Only the tests set
    # this: GTK_THEME also turns off libadwaita's styling, so the app would look flat and cramped.
    local -x GTK_THEME="${GTK_THEME:-Adwaita}"
  fi
  if [[ "${SYSTEM}" == Darwin ]]; then
    ACCESSIBLE_RUNTIME="$(python3 scripts/accessible_runtime.py prepare)" || {
      local status=$?
      echo 'To build and launch with Homebrew GTK, run ./make.sh noaccess.' >&2
      return "${status}"
    }
    HOLDER_DESKTOP_TEST_ACCESSIBLE_RUNTIME="${ACCESSIBLE_RUNTIME}" \
      meson test -C "${dir}" --print-errorlogs "$@"
  elif command -v xvfb-run >/dev/null 2>&1; then
    # GTK popovers need a display with a stable monitor layout. Use an isolated
    # display so tests do not depend on the developer's desktop arrangement.
    # Force X11: GTK can otherwise discover the desktop's Wayland socket even
    # when xvfb-run sets DISPLAY. A private D-Bus session lets AT-SPI activate
    # without depending on the developer's desktop accessibility bus. Keep libadwaita off the
    # settings portal and GIO off gvfs: either would start xdg-desktop-portal or gvfsd on the
    # private bus, and they complain on stderr when that bus closes after the tests.
    ADW_DISABLE_PORTAL=1 GIO_USE_VFS=local \
    GDK_BACKEND=x11 GTK_A11Y=atspi NO_AT_BRIDGE=0 GSK_RENDERER=cairo GSETTINGS_BACKEND=memory \
      xvfb-run -a dbus-run-session -- python3 integration/run.py --headless-child \
        meson test -C "${dir}" --print-errorlogs "$@"
  else
    GSETTINGS_BACKEND=memory meson test -C "${dir}" --print-errorlogs "$@"
  fi
}

test_only() {
  build
  run_gui_tests "${BUILD_DIR}"
}

run_app() {
  if [[ "${SYSTEM}" == Darwin && "${MODE}" == noaccess ]]; then
    build
  else
    test_only
  fi
  local app_id="${HOLDER_DESKTOP_APPLICATION_ID:-team.holder.Holder.Devel}"
  local runtime_data_dirs="${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
  if [[ "${SYSTEM}" == Darwin ]] && command -v brew >/dev/null 2>&1; then
    runtime_data_dirs="$(brew --prefix)/share:${runtime_data_dirs}"
  fi
  install_dev_desktop_assets "${app_id}"
  # Running from a source tree: use the holderctl built in this repository's daemon/, unless
  # one is named already, so the app can start the backend itself.
  local sibling_ctl=""
  local sibling_dir
  if sibling_dir="$(cd "${PWD}/../../../daemon/build" 2>/dev/null && pwd -P)"; then
    sibling_ctl="${sibling_dir}/holderctl"
  fi
  if [[ -z "${HOLDER_CTL:-}" && -n "${sibling_ctl}" && -x "${sibling_ctl}" ]]; then
    export HOLDER_CTL="${sibling_ctl}"
    echo "Using ${HOLDER_CTL} to start the backend (set HOLDER_CTL to use another)."
  fi
  local -a launch=("./${BUILD_DIR}/holder-desktop")
  if [[ "${SYSTEM}" == Linux ]]; then
    launch=(python3 scripts/accessible_runtime.py run "${launch[@]}")
  fi
  if [[ -n "${ACCESSIBLE_RUNTIME}" ]]; then
    launch=(python3 scripts/accessible_runtime.py --prepared-runtime "${ACCESSIBLE_RUNTIME}" run "${launch[@]}")
  elif [[ "${MODE}" == access ]]; then
    launch=(python3 scripts/accessible_runtime.py run "${launch[@]}")
  fi
  local launch_status=0
  HOLDER_DESKTOP_APPLICATION_ID="${app_id}" \
    GSETTINGS_SCHEMA_DIR="${PWD}/${BUILD_DIR}/data" \
    XDG_DATA_DIRS="${PWD}/data:${runtime_data_dirs}" \
    "${launch[@]}" || launch_status=$?
  if [[ "${launch_status}" != 0 && -n "${ACCESSIBLE_RUNTIME}" ]]; then
    echo 'To launch with Homebrew GTK, run ./make.sh noaccess.' >&2
  fi
  return "${launch_status}"
}

# The Vala compiler's warnings and those of the hand-written C, as errors. Vala's generated C is
# compiled with -w (see meson.build), since its warnings are valac's to avoid, not ours.
warnings() {
  setup_build "${WARNINGS_BUILD_DIR}" --werror
  refresh_compiled_schemas "${WARNINGS_BUILD_DIR}"
  meson compile -C "${WARNINGS_BUILD_DIR}"
}

# The tests under AddressSanitizer and UndefinedBehaviorSanitizer, with leak detection. The GTK
# stack's libraries keep caches until exit; tools/lsan/gtk-stack.supp names those libraries and
# only those, so an object our code creates and loses is still reported.
san() {
  setup_build "${SAN_BUILD_DIR}" -Db_sanitize=address,undefined -Db_lundef=false
  refresh_compiled_schemas "${SAN_BUILD_DIR}"
  meson compile -C "${SAN_BUILD_DIR}"
  ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:halt_on_error=1}" \
  LSAN_OPTIONS="${LSAN_OPTIONS:-suppressions=${PWD}/tools/lsan/gtk-stack.supp:print_suppressions=0}" \
  UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}" \
    run_gui_tests "${SAN_BUILD_DIR}" --timeout-multiplier 4
}

coverage() {
  setup_build "${COVERAGE_BUILD_DIR}" -Db_coverage=true
  refresh_compiled_schemas "${COVERAGE_BUILD_DIR}"
  meson compile -C "${COVERAGE_BUILD_DIR}"
  run_gui_tests "${COVERAGE_BUILD_DIR}"

  local out_dir="${COVERAGE_BUILD_DIR}/coverage"
  mkdir -p "${out_dir}"
  # gcc ran in the build directory, one level above each target's .p directory where the .gcda
  # files live. Name it relative to the .gcda file: gcovr tries the object directory relative to
  # the .gcda first, and targets that compile the generated config.vala have a
  # <target>.p/build-coverage directory, so naming the build directory itself sent gcov there.
  # It found no sources, and with errors ignored those targets' coverage was silently dropped.
  local -a gcovr_common_flags=(
    --root .
    --object-directory ..
    --filter 'src/'
    --exclude 'tests/'
    --gcov-executable gcov
    --gcov-ignore-errors all
    --exclude-unreachable-branches
    --exclude-throw-branches
    --exclude-function-lines
    # Search only the build directory: gcovr would otherwise also search the object directory.
    "${COVERAGE_BUILD_DIR}"
  )

  gcovr \
    "${gcovr_common_flags[@]}" \
    --txt \
    --txt-metric line \
    --output "${out_dir}/summary-lines.txt"

  gcovr \
    "${gcovr_common_flags[@]}" \
    --txt \
    --txt-metric branch \
    --output "${out_dir}/summary-branches.txt"

  gcovr \
    "${gcovr_common_flags[@]}" \
    --html-details "${out_dir}/index.html" \
    --html-title "holder-desktop coverage"

  gcovr \
    "${gcovr_common_flags[@]}" \
    --json-pretty \
    --output "${out_dir}/coverage.json"

  echo "Coverage line summary:   ${out_dir}/summary-lines.txt"
  echo "Coverage branch summary: ${out_dir}/summary-branches.txt"
  echo "Coverage JSON:           ${out_dir}/coverage.json"
  echo "Coverage HTML:           ${out_dir}/index.html"
  cat "${out_dir}/summary-lines.txt"
  cat "${out_dir}/summary-branches.txt"
}

case "${MODE}" in
  build)
    build
    ;;
  test)
    test_only
    ;;
  run|access|noaccess)
    run_app
    ;;
  coverage)
    coverage
    ;;
  warnings)
    warnings
    ;;
  san)
    san
    ;;
  *)
    echo "Usage: $0 [build|test|run|access|noaccess|coverage|warnings|san]"
    exit 2
    ;;
esac
