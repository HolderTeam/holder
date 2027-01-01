#!/usr/bin/env python3
"""Show the checks of a PR's newest commit, and why the failed ones failed."""

import argparse
import re
import sys

from review import BASE, REPOSITORY, NoAnswer, gh, gh_json, latest_checks, reasons

GOOD = {"SUCCESS", "SKIPPED", "NEUTRAL"}
WAITING = {"GOOD", "QUEUED", "PENDING", "WAITING"}  # Nothing to tell about one by one.


def name_of(check: dict) -> str:
    return " / ".join(filter(None, (check.get("workflowName"), check.get("name") or check.get("context"))))


def main() -> int:
    options = argparse.ArgumentParser(description=__doc__)
    options.add_argument("pr", type=int)
    options.add_argument("--lines", type=int, default=12, help="how much to show of each failure; 12 by default")
    chosen = options.parse_args()

    pr = gh_json("pr", "view", str(chosen.pr), "-R", REPOSITORY, "--json",
                 "headRefOid,mergeable,state,statusCheckRollup")
    print(f"#{chosen.pr} at {pr['headRefOid'][:9]}, {pr['state'].lower()}")
    if pr["mergeable"] == "CONFLICTING":
        print("It clashes with its base, so GitHub starts no checks for new commits.")
    groups: dict[str, list[dict]] = {}
    for check in latest_checks(pr["statusCheckRollup"]):
        result = check.get("conclusion") or check.get("state") or ""
        unfinished = check.get("status", "COMPLETED") != "COMPLETED" or result in ("PENDING", "EXPECTED")
        group = check.get("status", "PENDING") if unfinished else "GOOD" if result in GOOD else result
        groups.setdefault(group, []).append(check)
    print(", ".join(f"{len(checks)} {group.lower().replace('_', ' ')}" for group, checks in sorted(groups.items()))
          or "No checks yet.")

    logs = BASE / "logs" / "checks"
    for group, checks in sorted(groups.items()):
        if group in WAITING:
            continue
        if group == "CANCELLED":
            # By a newer commit or label, by a person, or because another job failed: no log says why.
            print("\nCANCELLED  " + ", ".join(sorted(name_of(check) for check in checks)))
            continue
        for check in checks:
            url = check.get("detailsUrl") or check.get("targetUrl") or ""
            print(f"\n{group.replace('_', ' ')}  {name_of(check)}\n  {url}")
            job = re.search(r"/runs/(\d+)/job/(\d+)", url)
            if group == "IN_PROGRESS" or not job:
                continue
            try:
                # The colours in a log are only taken out below.
                log = gh("api", "--allow-escape-sequences", f"repos/{REPOSITORY}/actions/jobs/{job[2]}/logs")
            except NoAnswer as error:
                print(f"  No log: {error}. A job that never got a runner has none.")
                continue
            logs.mkdir(parents=True, exist_ok=True)
            file = logs / f"{job[2]}.log"
            file.write_text(log)
            for line in reasons(log, chosen.lines):
                print(f"  | {line[:300]}")
            print(f"  Whole log: {file}")
            print(f"  Again, once the run has finished: gh run rerun -R {REPOSITORY} --job {job[2]}")
    return 1 if groups.keys() - WAITING - {"IN_PROGRESS"} else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except NoAnswer as error:
        sys.exit(f"GitHub didn't answer: {error}")
