#!/usr/bin/env bash
# Print a line for each PR that is new, has new commits, or was closed or merged. Ctrl+C stops it.
set -uo pipefail

if [ "${1:-}" = "--help" ]; then
  echo "Usage: $0 [SECONDS_BETWEEN_CHECKS]   60 by default"
  exit 0
fi

pause="${1:-60}"
repository="${HOLDER_REVIEW_REPOSITORY:-HolderTeam/holder}"
base="${HOLDER_REVIEW_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/holder-review}"
mkdir -p "$base"
# What was reported last. Starting again repeats nothing, and tells what happened in between.
seen="$base/watched-prs.txt"
failures=0

while true; do
  # "none" keeps the last PR's closing apart from an answer that didn't come.
  if now="$(gh pr list -R "$repository" --state open --limit 200 \
    --json number,headRefOid,isDraft,title \
    --jq 'if length == 0 then "none" else .[] | "\(.number) \(.headRefOid[0:9]) \(if .isDraft then "[draft] " else "" end)\(.title)" end' \
    2>/dev/null)" && [ -n "$now" ]; then
    failures=0
    [ "$now" = none ] && now=""
    if [ -f "$seen" ]; then
      while read -r number head title; do
        [ -n "$number" ] || continue
        before="$(awk -v number="$number" '$1 == number { print $2 }' "$seen")"
        if [ -z "$before" ]; then
          echo "NEW PR #$number at $head: $title"
        elif [ "$before" != "$head" ]; then
          echo "NEW COMMITS on #$number: $before -> $head: $title"
        fi
      done <<<"$now"
      while read -r number head title; do
        [ -n "$number" ] || continue
        grep -q "^$number " <<<"$now" && continue
        # GitHub's list can be incomplete, so ask about this one, and again next time without an answer.
        state="$(gh pr view "$number" -R "$repository" --json state --jq .state 2>/dev/null </dev/null)"
        case "$state" in
          MERGED | CLOSED) echo "$state #$number: $title" ;;
          *) now+=$'\n'"$number $head $title" ;;
        esac
      done <"$seen"
    fi
    printf '%s\n' "$now" >"$seen.new" && mv "$seen.new" "$seen"
  else
    failures=$((failures + 1))
    [ "$failures" = 5 ] && echo "GitHub hasn't answered five times in a row."
  fi
  sleep "$pause"
done
