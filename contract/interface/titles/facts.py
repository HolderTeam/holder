"""Facts shared by title resolution workflows."""

from typing import Annotated, Literal

from authoring import Field, PlanningFact


class UsableTitle(PlanningFact):
    """An accepted title for the input in focus."""

    kind: Literal["title.usable"] = "title.usable"
    """Stable fact identity."""
    value: Annotated[str, Field(min_length=1)]
    """The title accepted by the action that produced it."""


class TitleSourceTextAvailable(PlanningFact):
    """Whether this title request has source text that can be passed to a model."""

    kind: Literal["title.source_text_available"] = "title.source_text_available"
    """Stable fact identity."""
    value: bool
    """True when the source has nonblank text."""


class TitleModelReady(PlanningFact):
    """A model selected and available for this title request."""

    kind: Literal["title.model_ready"] = "title.model_ready"
    """Stable fact identity."""
    value: Annotated[str, Field(min_length=1)]
    """The selected runner and model reference."""
