#!/usr/bin/env bash
# Publishes the vcpkg packages a Windows build on main used to HolderTeam/holder-sdk, as the
# prerelease windows-packages-<name>-<run id>-<attempt>, and keeps the newest two such sets. The
# release is created as a draft and published only once every file is uploaded.
# .github/actions/windows-packages fetches both sets. Does nothing when either already holds the
# same packages, as several runs on main can build them before the first is published.
#
# Usage: publish-windows-packages.sh <package dir> <name>   (needs GH_TOKEN and RUN_URL)
set -euo pipefail

dir="$1"
name="$2"
repo=HolderTeam/holder-sdk
prefix="windows-packages-$name-"
tag="$prefix$GITHUB_RUN_ID-$GITHUB_RUN_ATTEMPT"

(cd "$dir" && sha256sum -c windows-packages.tar.sha256)

# Leave only the sets that Windows jobs fetch, so that an older one doesn't count as a duplicate.
"$(dirname "$0")/prune-sdk-releases.sh" "$prefix" 2 by-run

# Packages are named after a hash of what they were built from, so their names identify the set.
# A release that lacks a file doesn't count, so that this one replaces it.
packages="Package set $(tar -tf "$dir/windows-packages.tar" | LC_ALL=C sort | sha256sum | cut -c1-32)"
published=$(gh api "repos/$repo/releases" --paginate \
  --jq ".[] | select(.draft == false and (.tag_name | startswith(\"$prefix\")) and ((.body // \"\") | contains(\"$packages\")) and
    [\"windows-packages.tar\", \"windows-packages.tar.sha256\"] - [.assets[] | select(.state == \"uploaded\") | .name] == []) | .tag_name")
if [[ -n "$published" ]]; then
  echo "$repo already has these packages: $published"
  exit 0
fi

# Drafts have no tag yet, so look releases up by listing them rather than by tag.
# Only one job publishes this set at a time, so any draft is from a run that failed.
unfinished=$(gh api "repos/$repo/releases" --paginate \
  --jq ".[] | select(.draft and (.tag_name | startswith(\"$prefix\"))) | .id")
while read -r id; do
  [[ -n "$id" ]] || continue
  echo "Deleting unfinished draft $id"
  gh api -X DELETE "repos/$repo/releases/$id"
done <<< "$unfinished"

notes="Third-party packages for building Holder's $name on Windows, built by vcpkg from HolderTeam/holder commit $(git rev-parse HEAD) by $RUN_URL. This is vcpkg's binary cache: each package holds its own licence, and is named after a hash of everything it was built from.

For Holder's own CI. $packages. Its SHA-256 checksum is in the .sha256 file beside it."

gh release create "$tag" --repo "$repo" --target main --draft --prerelease --latest=false \
  --title "$(date -u +%Y-%m-%d-%H-%M) Windows packages ($name)" --notes "$notes" \
  "$dir/windows-packages.tar" "$dir/windows-packages.tar.sha256"
"$(dirname "$0")/publish-sdk-draft.sh" "$tag"

"$(dirname "$0")/prune-sdk-releases.sh" "$prefix" 2 by-run
