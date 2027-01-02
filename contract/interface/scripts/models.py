"""The Python that Holder installs to run scripts."""

from typing import Literal

from authoring import Int64, Record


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
