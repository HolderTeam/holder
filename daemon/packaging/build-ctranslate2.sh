#!/usr/bin/env bash
set -euo pipefail

source_dir="${1:?Usage: build-ctranslate2.sh SOURCE_DIR BUILD_DIR PREFIX}"
build_dir="${2:?Pass the build directory}"
prefix="${3:?Pass the install prefix}"
shift 3
cmake_command="${HOLDER_CMAKE_COMMAND:-cmake}"
packaging_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Pinned upstream code: its warnings are upstream's to fix. As _INIT, -w joins the flags the
# environment gives, such as Debian's hardening, rather than replacing them.
platform_options=()
case "$(uname -s)" in
  Linux|FreeBSD)
    platform_options+=("-DCMAKE_SHARED_LINKER_FLAGS=-Wl,--version-script=${packaging_dir}/../cmake/ctranslate2-elf.map")
    ;;
  Darwin)
    platform_options+=("-DWITH_ACCELERATE=ON")
    ;;
esac

"$cmake_command" -S "$source_dir" -B "$build_dir" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DBUILD_SHARED_LIBS=ON -DBUILD_CLI=OFF -DBUILD_TESTS=OFF \
  -DWITH_MKL=OFF -DWITH_RUY=ON -DRUY_MINIMAL_BUILD=ON -DOPENMP_RUNTIME=NONE \
  -DCMAKE_C_FLAGS_INIT=-w -DCMAKE_CXX_FLAGS_INIT=-w \
  "${platform_options[@]}" "$@"
"$cmake_command" --build "$build_dir"
"$cmake_command" --install "$build_dir"

licenses="$prefix/share/ctranslate2/licenses"
install -d "$licenses"
install -m 0644 "$source_dir/LICENSE" "$licenses/CTranslate2.txt"
install -m 0644 "$source_dir/third_party/spdlog/LICENSE" "$licenses/spdlog.txt"
install -m 0644 "$source_dir/third_party/spdlog/include/spdlog/fmt/bundled/fmt.license.rst" "$licenses/fmt.txt"
install -m 0644 "$source_dir/third_party/cpu_features/LICENSE" "$licenses/cpu_features.txt"
install -m 0644 "$source_dir/third_party/ruy/LICENSE" "$licenses/ruy.txt"
install -m 0644 "$source_dir/third_party/ruy/third_party/cpuinfo/LICENSE" "$licenses/cpuinfo.txt"
