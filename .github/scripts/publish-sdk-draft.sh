#!/usr/bin/env bash
# Publishes the draft release with this tag in HolderTeam/holder-sdk, once its files are uploaded.
# GitHub can take a few seconds to list a new draft, so this looks for it several times.
#
# Usage: publish-sdk-draft.sh <tag> [<latest: true or false>]   (needs GH_TOKEN)
set -euo pipefail

tag="$1"
latest="${2:-false}"
repo=HolderTeam/holder-sdk

# Drafts have no tag yet, so look the release up by listing them rather than by tag.
for attempt in 1 2 3 4 5 6 7 8; do
  id=$(gh api "repos/$repo/releases" --paginate \
    --jq ".[] | select(.draft and .tag_name == \"$tag\") | .id") || id=
  if [[ -n "$id" ]]; then
    gh api -X PATCH "repos/$repo/releases/$id" -F draft=false -f make_latest="$latest" > /dev/null
    echo "Published https://github.com/$repo/releases/tag/$tag"
    exit 0
  fi
  echo "GitHub doesn't list the draft of $tag yet (attempt $attempt)"
  sleep "${DRAFT_LOOKUP_DELAY:-5}"
done
echo "Could not find the draft of $tag to publish" >&2
exit 1
