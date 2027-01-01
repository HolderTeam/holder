#!/usr/bin/env bash
# For each PR merged into main: is the result just main and the PR, or did something else change on the way?
set -euo pipefail

if [ "$#" -ne 1 ] || [ "$1" = "--help" ]; then
  echo "Usage: $0 SINCE   a commit of main, such as the last one you checked"
  [ "${1:-}" = "--help" ] && exit 0 || exit 2
fi

remote="${HOLDER_REVIEW_REMOTE:-origin}"
cd "$(dirname "$0")"
git fetch --quiet "$remote" main
main="$(git rev-parse FETCH_HEAD)"
since="$(git rev-parse --verify "$1^{commit}")"
git merge-base --is-ancestor "$since" "$main" || { echo "$1 isn't in main" >&2; exit 2; }
result=0

for commit in $(git rev-list --reverse --first-parent "$since..$main"); do
  title="$(git log -1 --format='%h %s' "$commit")"
  if ! pr="$(git rev-parse --quiet --verify "$commit^2")"; then
    echo "NOT A MERGE  $title"
    result=1
  # Join the two again, and compare.
  elif again="$(git merge-tree --write-tree "$commit^1" "$pr")" &&
    [ "$again" = "$(git rev-parse "$commit^{tree}")" ]; then
    echo "exact        $title  (PR at $(git rev-parse --short=9 "$pr"))"
  else
    echo "DIFFERS      $title  see: git show --remerge-diff ${commit:0:9}"
    result=1
  fi
done
exit "$result"
