"""Facts shared by title resolution workflows."""

from typing import Annotated, Literal

from authoring import Field, PlanningFact


class UsableTitle(PlanningFact):
    """An accepted title for the input in focus."""

    kind: Literal["title.usable"] = "title.usable"
    """Stable fact identity."""
    value: Annotated[str, Field(min_length=1)]
    """The title accepted by the action that produced it."""
