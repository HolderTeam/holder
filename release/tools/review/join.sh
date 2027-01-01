#!/usr/bin/env bash
# Put open PRs on top of main in a folder of their own. Your checkout stays as it is.
set -euo pipefail

if [ "${1:-}" = "--help" ]; then
  echo "Usage: $0 [PR_NUMBER...]   without a number: main by itself"
  exit 0
fi

repo="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
tree="${HOLDER_REVIEW_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/holder-review}/tree"
remote="${HOLDER_REVIEW_REMOTE:-origin}"
cd "$repo"

for submodule in caste jwt-cpp; do
  if [ -z "$(ls -A "daemon/submodules/$submodule" 2>/dev/null)" ]; then
    echo "First run: git submodule update --init daemon/submodules/caste daemon/submodules/jwt-cpp" >&2
    exit 1
  fi
done

refs=("+refs/heads/main:refs/review/main")
for pr in "$@"; do
  [[ "$pr" =~ ^[0-9]+$ ]] || { echo "Not a PR number: $pr" >&2; exit 2; }
  refs+=("+refs/pull/$pr/head:refs/review/pr-$pr")
done
git fetch --quiet "$remote" "${refs[@]}"

joined="$(git rev-parse refs/review/main)"
list="main   $(git log -1 --format='%h %s' "$joined")"
echo "$list"
for pr in "$@"; do
  head="$(git rev-parse "refs/review/pr-$pr")"
  if ! merged="$(git merge-tree --write-tree --messages "$joined" "$head")"; then
    echo "#$pr does not join with what comes before it:" >&2
    grep '^CONFLICT' <<<"$merged" >&2 || true
    exit 1
  fi
  # Only objects are written: no branch moves, and no file in your checkout changes.
  joined="$(git commit-tree "$(head -n 1 <<<"$merged")" -p "$joined" -p "$head" -m "Review #$pr")"
  line="#$pr  $(git log -1 --format='%h %s' "$head")"
  echo "$line"
  list+=$'\n'"$line"
done

# Files that are the same keep their time, so the next build only compiles what changed.
mkdir -p "$tree"
fresh="$(mktemp -d "$(dirname "$tree")/fresh.XXXXXX")"
trap 'rm -rf "$fresh"' EXIT
git archive "$joined" | tar -x -C "$fresh"
for submodule in caste jwt-cpp; do
  cp -r "daemon/submodules/$submodule" "$fresh/daemon/submodules/"
done
# For test.sh, which says what it tests. Gone while the files change, so that it is never wrong.
rm -f "$tree/../joined.txt"
rsync --recursive --links --perms --checksum --delete --exclude '/build-*' "$fresh/" "$tree/"
printf '%s\n' "$list" >"$tree/../joined.txt"
echo "Ready in $tree"
