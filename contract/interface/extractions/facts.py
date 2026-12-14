"""Extraction observations available to planning Actions."""

from typing import Annotated, Literal

from authoring import Field, Record, planning_fact


@planning_fact
class OcrConfiguration(Record):
    """A usable OCR configuration selected for the input."""

    kind: Literal["ocr.configuration"] = "ocr.configuration"
    """Stable fact identity."""
    value: Annotated[str, Field(min_length=1)]
    """Engine-qualified recognizer configuration, such as tesseract:fra."""
