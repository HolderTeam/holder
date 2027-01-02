#!/usr/bin/env python3
"""List GitHub's runs that nobody needs any more, and cancel them if asked to."""

import argparse
import json
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from review import REPOSITORY, NoAnswer, gh, gh_json

# The only ones to cancel on main. Others there publish something, such as the website.
ON_MAIN = {"Shared / CI", "Android / CI"}
# Every part of Holder that GitHub tests on main is tested again after a change in one of these. Core
# is in everything, but a change there starts neither the desktop's tests on a Mac or Windows, nor the
# Android emulators.
AREAS = {"core": ("core/src",), "desktop": ("apps/desktop",), "android": ("apps/mobile/android",)}
# These start the tests of every area.
EVERYTHING = ("VERSION", ".github")
UNFINISHED = ("queued", "in_progress", "waiting", "pending")


def outdated_prs(runs: list[dict], prs: list[dict]) -> list[tuple[dict, str]]:
    """The runs for an old version of an open PR, or for a PR that was merged."""
    newest = {pr["headRefOid"] for pr in prs if pr["state"] == "OPEN"}
    is_open = {pr["headRefName"] for pr in prs if pr["state"] == "OPEN"}
    merged = {pr["headRefName"] for pr in prs if pr["state"] == "MERGED"}
    found = []
    for run in runs:
        if run["event"] != "pull_request" or run["head_sha"] in newest:
            continue
        if run["head_branch"] in is_open:
            found.append((run, "an old version"))
        elif run["head_branch"] in merged:
            found.append((run, "merged"))
    return found


def outdated_main(runs: list[dict], commits: list[tuple[str, set[str], bool]]) -> list[tuple[dict, str]]:
    """The runs on main whose tests newer ones do again. Takes main's commits, the newest first, the
    areas that each changed, and whether it changed something that starts the tests of every area.

    A run on main tests and publishes only what its own merge changed.
    """
    older, again = set(), set()
    for commit, changed, everything in commits:
        if (set(AREAS) if everything else changed | {"core"}) <= again:
            older.add(commit)
        again |= changed
    return [(run, "an old main") for run in runs
            if run["event"] == "push" and run["head_branch"] == "main" and run["name"] in ON_MAIN
            and run["head_sha"] in older]


def unfinished_runs() -> list[dict]:
    wanted = "{id, name, event, head_branch, head_sha}"
    runs = {}
    for status in UNFINISHED:
        for line in gh("api", "--paginate", f"repos/{REPOSITORY}/actions/runs?status={status}&per_page=100",
                       "--jq", f".workflow_runs[] | {wanted}").splitlines():
            run = json.loads(line)
            runs[run["id"]] = run
    return list(runs.values())


def commits_of_main(most: int = 100) -> list[tuple[str, set[str], bool]]:
    def git(*arguments: str) -> str:
        return subprocess.run(["git", *arguments], cwd=Path(__file__).parent, check=True,
                              capture_output=True, encoding="utf-8").stdout

    git("fetch", "--quiet", os.environ.get("HOLDER_REVIEW_REMOTE", "origin"), "main")
    main = git("rev-parse", "FETCH_HEAD").strip()
    chosen = ("rev-list", "--first-parent", f"--max-count={most}", main)

    def changing(paths: tuple[str, ...]) -> set[str]:
        return set(git(*chosen, "--", *(f":/{path}" for path in paths)).split())

    by_area = {area: changing(paths) for area, paths in AREAS.items()}
    everything = changing(EVERYTHING)
    return [(commit, {area for area in AREAS if commit in by_area[area]}, commit in everything)
            for commit in git(*chosen).split()]


def is_publishing(run: dict) -> bool:
    return "publish" in gh("api", "--paginate", f"repos/{REPOSITORY}/actions/runs/{run['id']}/jobs?per_page=100",
                           "--jq", '.jobs[] | select(.status != "completed") | .name').lower()


def cancel(run: dict) -> str:
    # The second also ends jobs that run "always", such as a summary that still waits for a runner.
    problem = None
    for way in "cancel", "force-cancel":
        try:
            gh("api", "-X", "POST", f"repos/{REPOSITORY}/actions/runs/{run['id']}/{way}")
            problem = None
        except NoAnswer as error:
            problem = problem or error
    # It may have ended by itself, or by the first.
    status = gh("api", f"repos/{REPOSITORY}/actions/runs/{run['id']}", "--jq", ".status").strip()
    return f"FAILED ({problem})" if problem and status != "completed" else "cancelled"


def main() -> int:
    options = argparse.ArgumentParser(description=__doc__)
    options.add_argument("--cancel", action="store_true", help="cancel them; without this they are only listed")
    chosen = options.parse_args()

    # The PRs after the runs: a commit pushed in between then only makes its own run stay.
    runs = unfinished_runs()
    prs = gh_json("pr", "list", "-R", REPOSITORY, "--state", "all", "--limit", "300",
                  "--json", "headRefName,headRefOid,state")
    found = outdated_prs(runs, prs) + outdated_main(runs, commits_of_main())

    def handle(item: tuple[dict, str]) -> str:
        run, why = item
        about = f"{run['head_branch']} {run['head_sha'][:9]}  {run['name']}  ({why})"
        try:
            if why == "an old main" and is_publishing(run):
                return f"kept, publishing  {about}"
            return f"{cancel(run) if chosen.cancel else 'outdated'}  {about}"
        except NoAnswer as error:
            return f"FAILED ({error})  {about}"

    with ThreadPoolExecutor(8) as several:
        lines = list(several.map(handle, found))
    print("\n".join(lines) if lines else f"None of the {len(runs)} unfinished runs is outdated.")
    return any(line.startswith("FAILED") for line in lines)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (NoAnswer, subprocess.CalledProcessError) as error:
        sys.exit(f"{error}\n{getattr(error, 'stderr', None) or ''}".strip())
