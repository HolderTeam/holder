#!/usr/bin/env python3
"""Print a line for each open PR that is new, has new commits, comments, reviews or failed checks,
or was closed or merged. Ctrl+C stops it."""

import argparse
import json
import re
import sys
import time
from datetime import datetime, timezone

from review import BASE, REPOSITORY, NoAnswer, gh, gh_json, latest_checks

# Cancelled isn't here: a new commit or label cancels the checks that were running.
FAILED = {"FAILURE", "TIMED_OUT", "ACTION_REQUIRED", "STARTUP_FAILURE", "ERROR"}


def first_words(body: str) -> str:
    """The first two lines with words, as the first is often only who wrote it."""
    lines = [line.strip("*#> \t") for line in (body or "").splitlines()]
    return " | ".join([line for line in lines if line][:2])[:220]


def is_own(body: str, name: str | None) -> bool:
    """Everybody here may use the same GitHub account, so reviews start with a name."""
    return bool(name) and re.match(
        rf"(AI Review {re.escape(name)}\b|{re.escape(name)} here\b)", first_words(body)
    ) is not None


def open_prs() -> dict:
    fields = "number,headRefOid,isDraft,title,reviews,statusCheckRollup"
    found = {}
    for pr in gh_json("pr", "list", "-R", REPOSITORY, "--state", "open", "--limit", "200", "--json", fields):
        failed = {
            check.get("name") or check.get("context") or "?"
            for check in latest_checks(pr["statusCheckRollup"])
            if (check.get("conclusion") or check.get("state")) in FAILED
        }
        found[str(pr["number"])] = {
            "head": pr["headRefOid"][:9],
            "title": ("[draft] " if pr["isDraft"] else "") + pr["title"],
            "failed": sorted(failed),
            "reviews": {review["id"]: review for review in pr["reviews"] or []},
        }
    return found


def comments_since(since: str) -> list[dict]:
    """Ordinary comments, and those on a line of code. Asked by time, so a long discussion is no problem."""
    found = []
    for kind in ("issues", "pulls"):
        pages = gh(
            "api", "--paginate", f"repos/{REPOSITORY}/{kind}/comments?since={since}&per_page=100",
            "--jq", ".[] | {id, created_at, html_url, body, login: .user.login}",
        )
        found += [json.loads(line) for line in pages.splitlines() if line.strip()]
    # "since" goes by the last edit, and an edit isn't news.
    return sorted(
        (c for c in found if "/pull/" in c["html_url"] and c["created_at"] >= since),
        key=lambda c: c["created_at"],
    )


def state_of(number: str) -> str | None:
    try:
        return gh_json("pr", "view", number, "-R", REPOSITORY, "--json", "state")["state"]
    except NoAnswer:
        return None


def news(seen: dict | None, now: str, name: str | None) -> tuple[list[str], dict]:
    """What happened since `seen`, and what to remember. `now` is the time before asking."""
    prs = open_prs()
    if seen is None:
        comments = []
    else:
        comments = [c for c in comments_since(seen["since"]) if c["id"] not in seen["comments"]]
    lines = []
    before = seen["prs"] if seen else prs
    for number, pr in prs.items():
        old = before.get(number)
        if old is None:
            lines.append(f"NEW PR #{number} at {pr['head']}: {pr['title']}")
            old = {"head": pr["head"], "failed": [], "reviews": []}
        elif old["head"] != pr["head"]:
            lines.append(f"NEW COMMITS on #{number}: {old['head']} -> {pr['head']}: {pr['title']}")
            old = {**old, "failed": []}
        for review in (r for i, r in pr["reviews"].items() if i not in old["reviews"]):
            # One without words only holds comments on lines, which are reported by themselves.
            if not is_own(review["body"], name) and (review["body"] or review["state"] != "COMMENTED"):
                lines.append(f"REVIEW of #{number}, {review['state']}: {first_words(review['body'])}")
        for check in pr["failed"]:
            if check not in old["failed"]:
                lines.append(f"FAILED on #{number} at {pr['head']}: {check}")
    for number, old in before.items():
        if number in prs:
            continue
        # GitHub's list can be incomplete, so ask about this one, and again next time without an answer.
        state = state_of(number)
        if state in ("MERGED", "CLOSED"):
            lines.append(f"{state} #{number}: {old['title']}")
        else:
            prs[number] = old
    for comment in comments:
        if not is_own(comment["body"], name):
            number = re.search(r"/pull/(\d+)", comment["html_url"])[1]
            lines.append(f"COMMENT on #{number}: {first_words(comment['body'])}  {comment['html_url']}")
    remember = {
        "since": now,
        # Those from the same moment would otherwise come twice, or not at all.
        "comments": [c["id"] for c in comments] + (seen["comments"][-500:] if seen else []),
        "prs": {number: {**pr, "reviews": list(pr["reviews"])} for number, pr in prs.items()},
    }
    return lines, remember


def main() -> None:
    options = argparse.ArgumentParser(description=__doc__)
    options.add_argument("--every", type=int, default=60, metavar="SECONDS", help="60 by default")
    options.add_argument("--name", help="leave out your own comments, which start with 'AI Review NAME'")
    options.add_argument(
        "--until-news", action="store_true",
        help="end after the first news: for an agent that is told when a program in the background ends",
    )
    chosen = options.parse_args()

    file = BASE / "watched-prs.json"
    BASE.mkdir(parents=True, exist_ok=True)
    # What was reported last. Starting again repeats nothing, and tells what happened in between.
    seen = json.loads(file.read_text()) if file.exists() else None
    failures, ending = 0, False
    while True:
        # A minute back, in case this computer's clock is a little ahead of GitHub's.
        now = datetime.fromtimestamp(time.time() - 60, timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
        try:
            lines, seen = news(seen, now, chosen.name)
            failures = 0
        except NoAnswer as error:
            lines = []
            failures += 1
            if failures == 5:
                print(f"GitHub hasn't answered five times in a row: {error}", flush=True)
        else:
            # Printed first: after a crash in between, news comes twice rather than never.
            for line in lines:
                print(line, flush=True)
            new = file.with_suffix(".new")
            new.write_text(json.dumps(seen))
            new.replace(file)
        if ending:
            return
        # News often comes in groups, such as a push and the comment about it, so look once more.
        ending = chosen.until_news and bool(lines)
        time.sleep(min(chosen.every, 45) if ending else chosen.every)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(130)
