"""Measures Holder's suggestions on one of your own projects, on your own machine.

Copies the project from the running app into a private temporary folder, hides each card's tags and
then its title there, and scores how well suggestions recover them. The project itself is only
read. The copy holds readable text, even from an encrypted project; it is deleted at the end.
Only totals are printed.

    HOLDER_LIBRARY=.../libholder.so python scripts/evaluate_suggestions.py "Research" --language en

Run it from contract/, with requirements.txt and Holder for Python installed. Run it again with
another library, or the same seed after a change, to compare. It never runs in CI.
"""

from __future__ import annotations

import argparse
import json
import os
import signal
import sys
import tempfile
from collections.abc import Iterator
from contextlib import contextmanager
from pathlib import Path
from typing import Any, TextIO

CONTRACT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(CONTRACT), str(CONTRACT / "tests" / "conformance")]

from holder_capi import Core
from test_support.contract import extract
from test_support.suggestion_evaluation import CUTOFFS, evaluate

PREPARING_SECONDS = 600
"""Holder prepares the whole snapshot before it sends any of it."""


def clean_up_when_stopped() -> None:
    """Being terminated, or losing the terminal, ends the script as an error does, so the readable
    copy is deleted."""
    def stop(received: int, _frame: object) -> None:
        ignore_stops()
        sys.exit(128 + received)

    for name in ("SIGTERM", "SIGHUP"):
        if number := getattr(signal, name, None):
            signal.signal(number, stop)


def ignore_stops() -> None:
    for name in ("SIGTERM", "SIGHUP", "SIGINT"):
        if number := getattr(signal, name, None):
            signal.signal(number, signal.SIG_IGN)


@contextmanager
def readable_copy() -> Iterator[Path]:
    """A private folder. Once it is being deleted, being asked to stop doesn't interrupt that."""
    folder = tempfile.TemporaryDirectory(prefix="holder-evaluation-")
    try:
        yield Path(folder.name)
    finally:
        ignore_stops()
        folder.cleanup()


def download(name: str, path: Path, url: str | None) -> None:
    """The project's live cards as a recovery snapshot, from the running app."""
    from holder import Holder

    address = {"url": url, "token": os.environ["HOLDER_TOKEN"]} if url else {}
    with Holder(**address, timeout=PREPARING_SECONDS) as holder:
        project = holder.projects.get(name=name)
        with path.open("xb") as output:
            # The public download is capped at 2 MiB; this is the stream copy_project_to uses.
            holder._write_recovery_snapshot(project.id, output)


def silence_core() -> TextIO:
    """Core logs to standard output, titles included, so that goes nowhere from here on. Returns
    the real one, for the totals. It isn't put back: anything still buffered would follow."""
    out = os.fdopen(os.dup(1), "w", encoding="utf-8")
    nowhere = os.open(os.devnull, os.O_WRONLY)
    os.dup2(nowhere, 1)
    os.close(nowhere)
    return out


def table(report: dict[str, Any]) -> str:
    def percent(value: float) -> str:
        return f"{100 * value:5.1f}%"

    tags, titles = report["tags"], report["titles"]
    lines = [
        f"{report['live_cards']} live cards, language {report['language'] or 'none'}, seed {report['seed']}", "",
        (f"Tags: {tags['hidden']} hidden on {tags['cards']} cards. "
         f"{tags['on_no_other_card']} more are on no other card, so can't be suggested."),
        f"{'':19}answered" + "".join(f"{f'recall@{k}':>11}" for k in CUTOFFS)
        + "".join(f"{f'prec@{k}':>9}" for k in CUTOFFS) + "    MRR",
    ]
    for name, row in tags["approaches"].items():
        lines.append(f"{name:19}  {percent(row['answered'])}"
                     + "".join(f"     {percent(row['recall'][k])}" for k in CUTOFFS)
                     + "".join(f"   {percent(row['precision'][k])}" for k in CUTOFFS)
                     + f"  {row['mean_reciprocal_rank']:.3f}")
    lines += ["", f"Titles: {titles['cards']} hidden. Words shared with the title, by stem.",
              f"{'':19}answered  precision   recall       F1"]
    for name, row in titles["approaches"].items():
        lines.append(f"{name:19}  {percent(row['answered'])}     {percent(row['precision'])}"
                     f"   {percent(row['recall'])}   {percent(row['f1'])}")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("project", help="the project's name in the running app")
    parser.add_argument("--language", required=True, help="the cards' language, such as en, or none")
    parser.add_argument("--cards", type=int, help="the most cards to hide tags on, and titles; all by default")
    parser.add_argument("--seed", type=int, default=0, help="chooses which cards, with --cards")
    parser.add_argument("--url", help="Holder's address, with its token in HOLDER_TOKEN; the app here by default")
    parser.add_argument("--json", action="store_true", help="print the totals as JSON")
    arguments = parser.parse_args()
    if arguments.cards is not None and arguments.cards < 1:
        parser.error("--cards must be at least 1")
    if arguments.url and not os.environ.get("HOLDER_TOKEN"):
        parser.error("set HOLDER_TOKEN to use --url")
    library = os.environ.get("HOLDER_LIBRARY")
    if not library:
        parser.error("set HOLDER_LIBRARY to core's shared library")
    if os.environ.get("CI"):
        parser.error("this reads someone's own cards, so it doesn't run in CI")

    clean_up_when_stopped()
    with readable_copy() as folder:
        snapshot = folder / "snapshot.jsonl"
        download(arguments.project, snapshot, arguments.url)
        data = folder / "data"
        data.mkdir()
        out = silence_core()
        core = Core(extract(CONTRACT, "interface"), library, data)
        try:
            copy = core.call("restore_recovery_snapshot_file", snapshot_path=str(snapshot),
                             project_name="Evaluation")
            snapshot.unlink()
            language = None if arguments.language == "none" else arguments.language
            report = evaluate(core.call, copy["project_id"], language, arguments.cards, arguments.seed)
        finally:
            core.close()
    with out:
        print(json.dumps(report, indent=2) if arguments.json else table(report), file=out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
