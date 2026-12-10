#!/usr/bin/env bash
set -euo pipefail

source_dir="${1:?Usage: prepare-ctranslate2-source.sh SOURCE_DIR}"
# CTranslate2 v4.9.1. The checked-out gitlinks pin the CPU submodules.
revision=88e735ac42a2a97c7c10daec4e7ce9db49edf562

git init -q "$source_dir"
git -C "$source_dir" fetch --depth 1 https://github.com/OpenNMT/CTranslate2.git "$revision"
git -C "$source_dir" checkout --detach FETCH_HEAD
git -C "$source_dir" submodule update --init --depth 1 -- \
  third_party/spdlog third_party/cpu_features third_party/ruy
git -C "$source_dir/third_party/ruy" submodule update --init --depth 1 -- third_party/cpuinfo
