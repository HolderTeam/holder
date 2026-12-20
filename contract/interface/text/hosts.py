"""Text services core calls through a host-supplied adapter."""

from typing import Protocol

from authoring import host_interface

from .models import Segmentation


@host_interface
class TextSegmenter(Protocol):
    """Token and sentence boundaries for any language, such as ICU's dictionary-based breaking."""

    def segment(self, text: str, language: str | None) -> Segmentation:
        """Every token and sentence of text, in order; language is null when the caller gave none.

        Tokens are every run that isn't whitespace, as the segmenter divides them; core decides
        each one's kind."""
