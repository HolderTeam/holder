#!/usr/bin/env bash
# Build and test what join.sh put together, as you: read a PR from somebody you don't know first.
# Core's and the daemon's tests get an empty home folder, and the desktop's get their own XDG folders.
set -uo pipefail

usage() {
  cat <<END
Usage: $0 [PART...]   without a part: contract core daemon desktop api

  contract        the generated files fit the contract
  core            Core's tests
  daemon          the daemon's and holderctl's tests
  desktop         the desktop app's tests, with this computer's GTK
  api             what the contract promises, through C and through a real daemon

Slower, or with more to install (the README says what):
  contract-tests  the contract tooling's own tests
  python          the Python client is up to date, and its tests
  sanitizers      Core's tests with AddressSanitizer and UndefinedBehaviorSanitizer
  clicks          the desktop app's click-through scenarios, in a screen you don't see
  ubuntu          the desktop app's tests on Ubuntu 24.04, as GitHub runs them, in a container
  android         the Android app's unit tests, and whether its phone tests compile
  all             all of the above, for Linux
END
}

if [ "${1:-}" = "--help" ]; then usage; exit 0; fi

base="${HOLDER_REVIEW_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/holder-review}"
tree="$base/tree"
logs="$base/logs"
here="$(cd "$(dirname "$0")" && pwd)"
mac="" # Not empty on a Mac.
[ "$(uname)" = Darwin ] && mac=1
jobs="${HOLDER_REVIEW_JOBS:-$(getconf _NPROCESSORS_ONLN)}"
[ -f "$base/joined.txt" ] || { echo "Run join.sh first." >&2; exit 1; }
cat "$base/joined.txt"
mkdir -p "$logs"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
failed=0
[ "$#" -gt 0 ] || set -- contract core daemon desktop api
[ "$*" != all ] ||
  set -- contract core daemon desktop api contract-tests python sanitizers clicks ubuntu android

# outcome LOG: how many tests ran and were skipped, and how often the compiler warned, as far as a log says.
outcome() {
  {
    grep -aoE '^(All tests passed \(.*|test cases: .*)' "$1" | tail -n 1
    grep -aE '^(Ok|Skipped|Fail|Timeout): +[1-9]' "$1" | tr -s ' \n' ' '
    grep -aoE '^[0-9]+ tests, [0-9]+ failures' "$1" | tail -n 1
    grep -aoE '[0-9]+ (passed|failed|scenarios? passed).* in [0-9.]+s|^[0-9]+ scenarios? passed.*' "$1" | tail -n 1
    grep -acE '[0-9]: warning: ' "$1" | sed '/^0$/d; s/$/ compiler warnings/'
  } | paste -sd ';' - | sed 's/;/; /g'
}

# step NAME COMMAND...: one line for each step, and everything else in its log.
step() {
  local name="$1" start=$SECONDS
  shift
  if "$@" >"$logs/$name.log" 2>&1; then
    echo "ok      $name  $((SECONDS - start))s  $(outcome "$logs/$name.log")"
  else
    # In one go, as others may be running.
    printf '%s\n' "FAILED  $name  $((SECONDS - start))s  $(outcome "$logs/$name.log")" \
      "$(python3 "$here/review.py" "$logs/$name.log")" "  Whole log: $logs/$name.log"
    return 1
  fi
}

cmake_build() {
  local source="$1" build="$2" target="$3"
  shift 3
  local cache=() # And what only a Mac needs.
  command -v ccache >/dev/null &&
    cache=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
  if [ -n "$mac" ]; then
    # Homebrew keeps these apart from the system's own.
    cache+=("-DCMAKE_PREFIX_PATH=$(brew --prefix);$(brew --prefix openssl@3);$(brew --prefix curl);$(brew --prefix icu4c);$(brew --prefix libarchive)"
      "-DOPENSSL_ROOT_DIR=$(brew --prefix openssl@3)")
  fi
  # ccache can't store a file that was scanned for modules.
  cmake -S "$tree/$source" -B "$tree/$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DHOLDER_CORE_CATCH_DISCOVER_TESTS=OFF \
    -DHOLDER_CATCH_DISCOVER_TESTS=OFF ${cache[@]+"${cache[@]}"} "$@" &&
    ninja -C "$tree/$build" -j "$jobs" "$target"
}

core_build() { step core-build cmake_build core build-core holder_core_tests -DBUILD_TESTING=ON; }

shared_build() {
  step shared-build cmake_build core build-shared holder_shared -DBUILD_TESTING=OFF \
    -DHOLDER_CORE_BUILD_SHARED=ON
}

daemon_build() {
  local translate=()
  if [ -n "$mac" ]; then
    # Homebrew has no CTranslate2, so this fetches the one that Holder's own builds use.
    [ -d "$base/ctranslate2/install" ] ||
      step ctranslate2 python3 "$tree/daemon/packaging/macos-ctranslate2.py" restore "$base/ctranslate2" || return 1
    translate=("-Dctranslate2_DIR=$base/ctranslate2/install/lib/cmake/ctranslate2")
  fi
  step daemon-build cmake_build daemon build-daemon all -DBUILD_TESTING=ON \
    -DHOLDER_CORE_SOURCE_DIR="$tree/core" ${translate[@]+"${translate[@]}"}
}

# shards NAME PROGRAM COUNT: the parts run at the same time, each with its own home.
shards() {
  local name="$1" program="$2" count="$3" pids=() result=0
  # Catch2 shuffles the tests and then splits them, so the parts only have all of them with the same seed.
  local seed=$((RANDOM * 32768 + RANDOM + 1))
  for ((i = 0; i < count; i++)); do
    (
      home="$work/$name-$i"
      mkdir -p "$home/tmp"
      cd "$(dirname "$program")" &&
        ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
          step "$name-$i" env -u XDG_DATA_HOME -u XDG_CONFIG_HOME -u XDG_STATE_HOME \
          HOME="$home" TMPDIR="$home/tmp" XDG_CACHE_HOME="$home/.cache" \
          "$program" --rng-seed "$seed" --shard-count "$count" --shard-index "$i"
    ) &
    pids+=("$!")
  done
  for pid in "${pids[@]}"; do wait "$pid" || result=1; done
  return "$result"
}

desktop_tests() {
  rm -f "$tree/build-desktop/data/gschemas.compiled"
  cd "$tree/apps/desktop/gtk" && meson compile -C "$tree/build-desktop" || return 1
  if [ -n "$mac" ]; then
    # Its windows show up on your screen for a moment.
    local accessible
    accessible="$(python3 scripts/accessible_runtime.py prepare)" || return 1
    HOLDER_DESKTOP_TEST_ACCESSIBLE_RUNTIME="$accessible" GSK_RENDERER=cairo \
      meson test -C "$tree/build-desktop" --no-rebuild --timeout-multiplier 2 --print-errorlogs
  else
    # Fedora's xvfb-run has a screen of 640x480, which is too small for some tests.
    env -u GTK_IM_MODULE -u QT_IM_MODULE -u XMODIFIERS ADW_DISABLE_PORTAL=1 GIO_USE_VFS=local \
      GDK_BACKEND=x11 GTK_A11Y=atspi NO_AT_BRIDGE=0 GSK_RENDERER=cairo GSETTINGS_BACKEND=memory \
      xvfb-run -a -s "-screen 0 1920x1080x24" dbus-run-session -- python3 integration/run.py --headless-child \
      meson test -C "$tree/build-desktop" --no-rebuild --num-processes 8 --timeout-multiplier 2 \
      --print-errorlogs
  fi
}

# conformance NAME VARIABLE FILE: what the contract promises, through C or a real daemon over HTTP.
conformance() {
  local home="$work/$1"
  mkdir -p "$home/tmp" "$home/keys"
  # The daemon finds its schema from where it starts. Port 9 answers nothing, so that a model runner
  # on your computer isn't used.
  cd "$tree/contract" &&
    env -u XDG_DATA_HOME -u XDG_CONFIG_HOME -u XDG_CACHE_HOME -u XDG_STATE_HOME HOME="$home" \
      TMPDIR="$home/tmp" HOLDER_TEST_KEYSTORE_DIR="$home/keys" HYPOTHESIS_STORAGE_DIRECTORY="$home/hypothesis" \
      HOLDER_MODEL_RUNNER_PORT=9 HOLDER_CONFORMANCE_EXAMPLES=100 "$2=$3" \
      HOLDER_DAEMON_CWD="$tree/daemon" PYTHONUSERBASE="$(python3 -m site --user-base)" \
      python3 -m pytest tests/conformance -q -p no:cacheprovider
}

api_tests() {
  local library result=0 through_c
  library="$(find "$tree/build-shared" \( -name 'libholder*.dylib' -o -name 'libholder.so*' \) -type f | head -n 1)"
  [ -n "$library" ] || { echo "No libholder in $tree/build-shared" >&2; return 1; }
  step api-c conformance api-c HOLDER_LIBRARY "$library" &
  through_c=$!
  step api-http conformance api-http HOLDER_DAEMON "$tree/build-daemon/holderd" || result=1
  wait "$through_c" || result=1
  return "$result"
}

sanitizers_build() {
  step sanitizers-build cmake_build core build-sanitizers holder_core_tests -DBUILD_TESTING=ON \
    -DCMAKE_CXX_FLAGS='-O1 -g' -DHOLDER_CORE_SANITIZE=address,undefined
}

contract_check() { cd "$tree/contract" && PYTHONDONTWRITEBYTECODE=1 python3 -m compiler check; }

# The contract tooling's own tests, in four runs at the same time.
contract_tests() {
  local count=4 pids=() result=0 i
  for ((i = 0; i < count; i++)); do
    local mine=() n=0 file
    for file in "$tree"/contract/tests/test_*.py; do
      [ $((n++ % count)) -ne "$i" ] || mine+=("$file")
    done
    [ "${#mine[@]}" -eq 0 ] ||
      (cd "$tree/contract" && step "contract-tests-$i" python3 -m pytest -q -p no:cacheprovider "${mine[@]}") &
    pids+=("$!")
  done
  for pid in "${pids[@]}"; do wait "$pid" || result=1; done
  return "$result"
}

python_tests() {
  cd "$tree/python" && python3 scripts/generate.py --check && PYTHONPATH=src python3 -m pytest -q -p no:cacheprovider
}

desktop_build() {
  [ -d "$tree/build-desktop" ] || (cd "$tree/apps/desktop/gtk" && meson setup "$tree/build-desktop") || return 1
  meson compile -C "$tree/build-desktop" -j "$jobs"
}

clicks() {
  cd "$tree/apps/desktop/gtk" && GSK_RENDERER=cairo GSETTINGS_SCHEMA_DIR="$tree/build-desktop/data" \
    HOLDER_BACKEND_BIN="$tree/build-daemon/holderd" HOLDER_DIR="$tree/daemon" \
    HOLDER_FRONTEND_APP_PATH="$tree/build-desktop/holder-desktop" python3 integration/run.py
}

ubuntu_tests() {
  podman build --quiet --tag holder-review-ubuntu "$here/ubuntu" &&
    mkdir -p "$base/ubuntu/tree" &&
    rsync --archive --checksum --delete --exclude '/build-*' "$tree/" "$base/ubuntu/tree/" &&
    podman run --rm --security-opt label=disable --volume "$base/ubuntu:/review" \
      --env "JOBS=$jobs" holder-review-ubuntu
}

android_tests() {
  cd "$tree/apps/mobile/android" &&
    ./gradlew --no-daemon :app:testDebugUnitTest :app:compileDebugAndroidTestKotlin -Pholder.android.abis=arm64-v8a &&
    python3 "$here/read-report.py" app/build/test-results/testDebugUnitTest
}

for part in "$@"; do
  case "$part" in
    contract) step contract contract_check || failed=1 ;;
    core)
      { core_build &&
        shards core "$tree/build-core/tests/holder_core_tests" 4; } || failed=1
      ;;
    daemon)
      { daemon_build &&
        shards daemon "$tree/build-daemon/tests/holder_daemon_tests" 6; } || failed=1
      ;;
    desktop)
      { shared_build && step desktop-build desktop_build && step desktop desktop_tests; } || failed=1
      ;;
    api) { shared_build && daemon_build && api_tests; } || failed=1 ;;
    contract-tests) contract_tests || failed=1 ;;
    python) step python python_tests || failed=1 ;;
    sanitizers)
      { sanitizers_build && shards sanitizers "$tree/build-sanitizers/tests/holder_core_tests" 6; } || failed=1
      ;;
    clicks)
      { shared_build && daemon_build && step desktop-build desktop_build && step clicks clicks; } || failed=1
      ;;
    ubuntu) step ubuntu ubuntu_tests || failed=1 ;;
    android) step android android_tests || failed=1 ;;
    *) echo "Unknown part: $part" >&2; exit 2 ;;
  esac
done
exit "$failed"
