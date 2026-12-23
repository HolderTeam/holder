#!/usr/bin/env bash
# Downloads Core's Ubuntu packages from the matching package release or an older SDK release
# in holder-sdk. Checks them against the release's libholder-<series>.sha256. A missing release
# is a cache miss. A missing package in a manifest or a checksum mismatch is an error.
# Usage: fetch-core-debs.sh <core tree> <series> <dir> <product version>
set -euo pipefail

tree="$1"
series="$2"
dir="$3"
version="$4"
sums="libholder-$series.sha256"

mkdir -p "$dir"
for tag in "ubuntu-core-debs-$tree-$version" "core-$tree-$version"; do
  url="https://github.com/HolderTeam/holder-sdk/releases/download/$tag"
  if curl -fsSL --retry 3 -o "$dir/$sums" "$url/$sums"; then
    while read -r _sum name; do
      curl -fsSL --retry 3 -o "$dir/$name" "$url/$name"
    done < "$dir/$sums"
    (cd "$dir" && sha256sum -c "$sums")
    echo "found=true" >> "${GITHUB_OUTPUT:-/dev/null}"
    echo "Took Core's $series packages from $tag"
    exit 0
  fi
done
rm -f "$dir/$sums"
echo "holder-sdk has no $series packages for Core tree $tree at $version; building them"
echo "found=false" >> "${GITHUB_OUTPUT:-/dev/null}"
