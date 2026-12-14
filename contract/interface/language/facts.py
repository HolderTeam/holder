"""Language observations shared by document processing Goals."""

from typing import Annotated, Literal

from authoring import Field, PlanningFact


class LanguageSample(PlanningFact):
    """Reference to text evidence available for a language detection attempt."""

    kind: Literal["document.language_sample"] = "document.language_sample"
    """Stable fact identity."""
    value: Annotated[str, Field(min_length=1)]
    """The run-local evidence reference."""


class SourceLanguage(PlanningFact):
    """The accepted source language of the input."""

    kind: Literal["document.source_language"] = "document.source_language"
    """Stable fact identity."""
    value: Annotated[str, Field(min_length=1)]
    """Canonical language tag, such as fr."""
