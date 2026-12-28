# shellcheck shell=bash

# Use CMake's cache options so a dependency refresh preserves the generator,
# build settings and existing objects.
cmake_with_homebrew_refresh() {
  if [[ "$(uname -s)" != Darwin ]]; then
    cmake "$@"
    return
  fi

  local build_dir="" previous="" arg
  for arg in "$@"; do
    if [[ "${previous}" == -B ]]; then
      build_dir="${arg}"
      break
    fi
    previous="${arg}"
  done
  local cache="${build_dir}/CMakeCache.txt"
  if [[ -z "${build_dir}" || ! -f "${cache}" ]]; then
    cmake "$@"
    return
  fi

  local entry key type value path
  local refresh_pkg_config=false
  local cache_entry='^([[:alnum:]_.+-]+):(FILEPATH|PATH|INTERNAL)=(.*)$'
  local cellar_path='^(-[ILR])?(/.+/Cellar/[^/]+/[^/]+)(/|$)'
  local -a paths=() unset_args=()
  while IFS= read -r entry; do
    [[ "${entry}" == *"/Cellar/"* && "${entry}" =~ ${cache_entry} ]] || continue
    key="${BASH_REMATCH[1]}"
    type="${BASH_REMATCH[2]}"
    value="${BASH_REMATCH[3]}"
    # Leave toolchain and other CMake settings in the user's control.
    [[ "${key}" != CMAKE_* ]] || continue
    IFS=';' read -r -a paths <<< "${value}"
    for path in "${paths[@]}"; do
      if [[ "${path}" =~ ${cellar_path} && ! -d "${BASH_REMATCH[2]}" ]]; then
        unset_args+=(-U "${key}")
        if [[ "${type}" == INTERNAL || "${key}" == pkgcfg_lib_* ]]; then
          refresh_pkg_config=true
        fi
        break
      fi
    done
  done < "${cache}"

  if "${refresh_pkg_config}"; then
    # FindPkgConfig caches both the query and the libraries it resolves.
    unset_args+=(-U '__pkg_config_checked_*' -U 'pkgcfg_lib_*')
  fi
  if [[ ${#unset_args[@]} -gt 0 ]]; then
    echo "cmake: refreshing stale Homebrew dependencies (${build_dir})"
    cmake "${unset_args[@]}" "$@"
  else
    cmake "$@"
  fi
}
