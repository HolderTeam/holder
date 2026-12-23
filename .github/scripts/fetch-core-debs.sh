#!/usr/bin/env bash
# Downloads Core's Ubuntu packages from the matching package release or an older SDK release
# in holder-sdk. Checks them against the release's libholder-<series>.sha256. An unavailable
# manifest or package is a cache miss. A checksum mismatch is an error.
# Usage: fetch-core-debs.sh <core tree> <series> <dir> <product version>
set -euo pipefail

tree="$1"
series="$2"
dir="$3"
version="$4"
sums="libholder-$series.sha256"

mkdir -p "$dir"
scratch=$(mktemp -d "$dir/.core-debs.XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT

for tag in "ubuntu-core-debs-$tree-$version" "core-$tree-$version"; do
  url="https://github.com/HolderTeam/holder-sdk/releases/download/$tag"
  candidate="$scratch/$tag"
  mkdir "$candidate"
  if ! curl -fsSL --retry 3 -o "$candidate/$sums" "$url/$sums"; then
    continue
  fi
  while read -r _sum name; do
    if ! curl -fsSL --retry 3 -o "$candidate/$name" "$url/$name"; then
      echo "Could not download $name from $tag" >&2
      continue 2
    fi
  done < "$candidate/$sums"
  (cd "$candidate" && sha256sum -c "$sums")
  mv -- "$candidate"/* "$dir/"
  echo "found=true" >> "${GITHUB_OUTPUT:-/dev/null}"
  echo "Took Core's $series packages from $tag"
  exit 0
done

echo "holder-sdk has no downloadable $series packages for Core tree $tree at $version; building them"
echo "found=false" >> "${GITHUB_OUTPUT:-/dev/null}"
