"""Scripts, their runs, and the Python that Holder installs for them."""

from typing import Literal

from authoring import Int64, Record
from interface.cards.models import CardRevision


class ScriptPython(Record):
    """The Python for scripts and its state on this daemon."""

    version: str
    """The Python version, such as 3.14.11."""
    download_bytes: Int64
    """The size of the download in bytes, without Holder's own library and what it needs."""
    status: Literal["available", "installing", "installed", "failed", "unsupported"]
    """The local installation state. There is none to install on an unsupported computer."""
    received_bytes: Int64
    """Bytes downloaded in the current or most recent install."""
    error: str | None
    """A message describing the last failed install."""


class ScriptRun(Record):
    """One time a script ran on this computer."""

    run_id: str
    """The run's ID."""
    card_id: str
    """The script's card."""
    started_at: Int64
    """When it started, in seconds since 1970."""
    ended_at: Int64 | None
    """When it ended; null while it runs, or when Holder stopped before it could tell."""
    status: Literal["running", "finished", "failed", "stopped", "interrupted"]
    """How it went. An interrupted run was ended because Holder ended."""


class ScriptRunDetails(Record):
    """A run, with what it ran and printed."""

    run: ScriptRun
    """The run."""
    code: str
    """The code that ran. The card may have changed since."""
    output: str
    """What it printed; only the end when that is long."""


class ScriptSummary(Record):
    """A script in a project's list."""

    card_id: str
    """The script's card."""
    revision: CardRevision
    """Which saved state of the card this is about."""
    title: str
    """The card's title."""
    description: str
    """The first paragraph of the card, before its code. May be empty."""
    permission: Literal["none", "changed", "allowed"]
    """Whether it may run on this computer. changed means that other code was allowed, and it has to be again."""
    last_run: ScriptRun | None
    """Its latest run on this computer."""


class ScriptList(Record):
    """A project's scripts."""

    scripts: list[ScriptSummary]
    """The scripts, by title."""


class ScriptDetails(Record):
    """A script, whether it may run here, and what it did here."""

    script: ScriptSummary
    """The script."""
    code: str | None
    """The card's first block of Python, which is what runs. Null when it has none."""
    allowed_code: str | None
    """The code allowed last, to show what changed. Null when nothing is allowed."""
    allowed_at: Int64 | None
    """When that was, in seconds since 1970."""
    runs: list[ScriptRun]
    """Its runs on this computer, the latest first. Old ones are dropped."""


class ScriptPermission(Record):
    """The code somebody has seen and allows."""

    code: str
    """Exactly the code the script has now."""
