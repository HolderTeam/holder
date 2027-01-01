"""What the Python scripts here share: the settings, and asking GitHub."""

import json
import os
import re
import subprocess
import sys
from pathlib import Path

REPOSITORY = os.environ.get("HOLDER_REVIEW_REPOSITORY", "HolderTeam/holder")
BASE = Path(
    os.environ.get("HOLDER_REVIEW_DIR")
    or Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "holder-review"
)


if os.name == "nt":  # Otherwise a name such as Zoë stops the script when its output goes to a file.
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")


class NoAnswer(Exception):
    """GitHub didn't answer, or not with what was asked for."""


def gh(*arguments: str) -> str:
    try:
        run = subprocess.run(
            ["gh", *arguments], capture_output=True, encoding="utf-8", errors="replace", timeout=120,
            check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise NoAnswer("GitHub took longer than two minutes") from error
    if run.returncode:
        raise NoAnswer(run.stderr.strip() or "gh failed")
    return run.stdout


def gh_json(*arguments: str):
    try:
        return json.loads(gh(*arguments))
    except json.JSONDecodeError as error:
        raise NoAnswer(f"gh gave no JSON: {error}") from error


def latest_checks(rollup: list[dict] | None) -> list[dict]:
    """A PR's checks without those of a run that a later one of the same workflow replaced."""

    def run(check: dict) -> int:
        return int((re.search(r"/runs/(\d+)", check.get("detailsUrl") or "") or [0, 0])[1])

    newest: dict[str | None, int] = {}
    for check in rollup or []:
        workflow = check.get("workflowName")
        newest[workflow] = max(newest.get(workflow, 0), run(check))
    jobs = {}
    # One that was started again is there twice as well, in the same run.
    for check in sorted(rollup or [], key=lambda c: c.get("startedAt") or ""):
        workflow = check.get("workflowName")
        if not workflow or run(check) == newest[workflow]:
            jobs[workflow, check.get("name") or check.get("context")] = check
    return list(jobs.values())


CAUSE = re.compile(
    r"##\[error\](?!Process completed)|: (fatal )?error( [A-Z]+\d+)?\s*:|FAILED:|^FAILED |\*\*\*(Failed|Timeout)|^not ok|Bail out!"
    r"|^E   |Sanitizer|runtime error:|No space left|lost communication|^error:|^\s*Failing scenarios"
)
# What Holder itself logs: tests cause errors on purpose.
OWN_LOG = re.compile(r"^\[\d{4}-\d\d-\d\d [\d:.]+\] \[")
RESULT = re.compile(r"\berror\b|\bfail(ed|ure)?\b|timed? ?out|##\[error\]", re.IGNORECASE)


def reasons(log: str, most: int = 12) -> list[str]:
    """The lines that say what went wrong, without times and colours; the first usually is the cause."""
    lines = [re.sub(r"\x1b\[[0-9;]*m|^\ufeff?\d{4}-\S+Z ", "", line).rstrip() for line in log.splitlines()]
    lines = [line for line in lines if not OWN_LOG.match(line)]
    for telling in CAUSE, RESULT:
        found = []
        for number, line in enumerate(lines):
            if telling.search(line):
                # Catch2 puts the failed check itself on the lines below.
                more = lines[number + 1 : number + 5] if line.endswith("FAILED:") else []
                found += [part for part in (line, *more) if part.strip() and part not in found]
        if found:
            return found if len(found) <= most else [*found[:most], f"... and {len(found) - most} more lines"]
    return lines[-most:]


if __name__ == "__main__":
    for reason in reasons(Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace")):
        print(f"  | {reason[:300]}")
