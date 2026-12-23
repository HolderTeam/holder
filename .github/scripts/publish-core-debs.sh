#!/usr/bin/env bash
# Publish Core's tested Ubuntu packages for the checked-out tree and product version.
# Usage: publish-core-debs.sh <package dir> (GH_TOKEN, RUN_URL required)
set -euo pipefail

dir="$1"
repo=HolderTeam/holder-sdk
tree=$(git rev-parse HEAD:core)
version=$(cat VERSION)
tag="ubuntu-core-debs-$tree-$version"

(cd "$dir" && sha256sum -c libholder-noble.sha256 libholder-resolute.sha256)

# Drafts have no tag yet, so look them up by listing releases.
release() {
  gh api "repos/$repo/releases" --paginate \
    --jq ".[] | select(.tag_name == \"$tag\") | \"\(.id) \(.draft)\""
}

existing=$(release)
while read -r id draft; do
  [[ -n "$id" ]] || continue
  if [[ "$draft" == false ]]; then
    echo "$repo already has $tag"
    exit 0
  fi
  echo "Deleting an unfinished draft of $tag"
  gh api -X DELETE "repos/$repo/releases/$id"
done <<< "$existing"

commit=$(git rev-parse HEAD)
notes="Core Ubuntu 24.04 and 26.04 packages built from HolderTeam/holder commit $commit (Core tree $tree) by $RUN_URL. Verify libholder-<series>.sha256 before installing."
gh release create "$tag" --repo "$repo" --target main --draft --prerelease --latest=false \
  --title "$(date -u +%Y-%m-%d-%H-%M) Core Ubuntu packages ${tree:0:12}" --notes "$notes" \
  "$dir"/*.deb "$dir"/libholder-{noble,resolute}.sha256
existing=$(release)
read -r id draft <<< "$existing"
[[ -n "$id" && "$draft" == true ]]
gh api -X PATCH "repos/$repo/releases/$id" -F draft=false -f make_latest=false > /dev/null
echo "Published https://github.com/$repo/releases/tag/$tag"
