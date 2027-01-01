#!/usr/bin/env bash
# Show an open PR for reading, or only what is new in it. Your checkout stays as it is.
set -euo pipefail
# Also for the bash 3.2 of a Mac: no mapfile, and an empty list needs ${list[@]+...} there.

usage() {
  cat <<END
Usage: $0 PR               its description, commits and files, and what it clashes with
       $0 PR diff          everything it changes
       $0 PR new           what changed since you last ran one of these two
       $0 PR since COMMIT  the same, since a commit you choose
END
}

if [ "${1:-}" = "--help" ]; then usage; exit 0; fi
[[ "${1:-}" =~ ^[0-9]+$ ]] || { usage >&2; exit 2; }
pr="$1" what="${2:-about}"

cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
remote="${HOLDER_REVIEW_REMOTE:-origin}"
repository="${HOLDER_REVIEW_REPOSITORY:-HolderTeam/holder}"
main=refs/review/main head="refs/review/pr-$pr" read="refs/review/read-$pr"
git fetch --quiet "$remote" "+refs/heads/main:$main" "+refs/pull/$pr/head:$head"

# generated COMMIT FILE: written by the contract's compiler, so its source is what needs reading.
generated() {
  case "$2" in
    api/openapi.json | daemon/src/api/generated/* | python/src/holder/generated/*) return 0 ;;
  esac
  # Read whole: with pipefail, a file cut off by head would count as a failure.
  grep -aqi 'generated \(by\|from\)\|do not edit' <<<"$(git cat-file -p "$1:$2" 2>/dev/null | sed -n 1,12p | tr -d '\0')"
}

# skipped COMMIT FILES: sets `skip` to leave the generated ones out, and says which those are.
skipped() {
  local commit="$1" file names=()
  skip=()
  while IFS= read -r file; do
    if [ -n "$file" ] && generated "$commit" "$file"; then
      skip+=(":(exclude,top,literal)$file")
      names+=("$file")
    fi
  done <<<"$2"
  if [ "${#names[@]}" -gt 0 ]; then
    echo "Generated, and left out below:"
    printf '  %s\n' "${names[@]}"
    echo
  fi
}

about() {
  gh pr view "$pr" -R "$repository" --json title,state,author,headRefName,baseRefName,url,body --jq \
    '"#'"$pr"' \(.title)\n\(.url)\n\(.state), \(.headRefName) into \(.baseRefName), by \(.author.login)\n\n\(.body)\n"'
  echo "Commits:"
  git log --reverse --format='  %h %s' "$main..$head"
  echo
  git diff --stat=120 "$main...$head"
  echo
  clashes
}

clashes() {
  local other files found=0 others refs=()
  others="$(gh pr list -R "$repository" --state open --limit 200 --json number --jq '.[].number')"
  for other in $others; do refs+=("+refs/pull/$other/head:refs/review/pr-$other"); done
  [ "${#refs[@]}" -eq 0 ] || git fetch --quiet "$remote" "${refs[@]}"
  for other in main $others; do
    [ "$other" != "$pr" ] || continue
    local ref="refs/review/pr-$other" label="#$other"
    if [ "$other" = main ]; then ref="$main" label=main; fi
    if [ "$other" != main ] && git merge-base --is-ancestor "$ref" "$head" &&
      ! git merge-base --is-ancestor "$ref" "$main"; then
      echo "Contains $label, so read that one first."
    elif ! files="$(git merge-tree --write-tree --name-only --no-messages "$ref" "$head")"; then
      echo "Clashes with $label in: $(tail -n +2 <<<"$files" | sort -u | tr '\n' ' ')"
      found=1
    fi
  done
  [ "$found" = 1 ] || echo "Clashes with nothing. Two PRs that join cleanly can still not compile together."
}

since() {
  local old new commit
  old="$(git rev-parse --verify "$1^{commit}")"
  new="$(git rev-parse "$head")"
  echo "#$pr from $(git rev-parse --short=9 "$old") to $(git rev-parse --short=9 "$new")"
  [ "$old" != "$new" ] || { echo "Nothing new."; return; }
  if ! git merge-base --is-ancestor "$old" "$new"; then
    echo "It was rebased or rewritten, so this compares the old commits with the new ones."
    git range-diff --no-color "$main" "$old" "$new"
    return
  fi
  # Only files of the PR: merging main brings others along.
  skipped "$new" "$(comm -12 <(git diff --name-only "$old" "$new" | sort) <(git diff --name-only "$main...$new" | sort))"
  # A merge of main shows only what was changed by hand to make it fit.
  for commit in $(git rev-list --first-parent --reverse "$old..$new"); do
    git show --no-color --remerge-diff --format='commit %h %s%n%n%b' "$commit" -- . ${skip[@]+"${skip[@]}"}
    git show --no-patch --format='%h %s' "$commit" >>"$list"
  done
  echo "Shown above:"
  sed 's/^/  /' "$list"
}

list="$(mktemp)"
trap 'rm -f "$list"' EXIT
case "$what" in
  about) about ;;
  diff)
    skipped "$head" "$(git diff --name-only "$main...$head")"
    git diff --no-color "$main...$head" -- . ${skip[@]+"${skip[@]}"}
    git update-ref "$read" "$head"
    ;;
  new)
    git rev-parse --quiet --verify "$read" >/dev/null || { echo "First run: $0 $pr diff" >&2; exit 1; }
    since "$read"
    git update-ref "$read" "$head"
    ;;
  since) since "${3:?a commit}" ;;
  *) usage >&2; exit 2 ;;
esac
