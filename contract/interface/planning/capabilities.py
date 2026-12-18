"""Facts about inputs and capabilities shared across planning domains."""

from typing import Annotated, Literal

from authoring import Field, PlanningFact


class SourceTextAvailable(PlanningFact):
    """Whether nonblank source text is available for the input in focus."""

    kind: Literal["source.text_available"] = "source.text_available"
    """Stable fact identity."""
    value: bool
    """True when the source has nonblank text."""


class ReadyModel(PlanningFact):
    """A model selected and available for this planning request."""

    kind: Literal["model.ready"] = "model.ready"
    """Stable fact identity."""
    value: Annotated[str, Field(min_length=1)]
    """An opaque binding identifier that Actions resolve within this request."""
