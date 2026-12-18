"""What a card's attachments hold, for listing them.

One summary per attached file: its name and title, its saved text and the translations of that
text. Clients list a card's attachments from this instead of reading each part themselves.
"""

from typing import Annotated

from authoring import Field, Int32, Record

from ..resources.models import ResourceId


class AttachmentTranslation(Record):
    """A saved translation of an attachment's text."""

    resource_id: ResourceId
    """The ID to pass to get_translation."""
    target_language: str
    """The language the text was translated into."""
    source_language: str | None
    """The language the text was translated from, when recorded."""
    title: str | None
    """The saved translated title, or a legacy text title when available."""
    processor: str
    """The tool or provider that made the translation."""
    automatic: bool
    """Whether Holder saved this translation automatically."""
    source_is_current: bool | None
    """Whether it was made from the text in the summary's extraction_id as that text is now, if
    known. A translation of another saved text of the same file is never current."""


class AttachmentSummary(Record):
    """One file attached to a card, and what Holder has made from it. A resource with several
    files has a summary for each, in the resource's order."""

    resource_id: ResourceId
    """The attached resource."""
    asset_id: str
    """The resource's file."""
    file_name: str
    """The file's name when it was imported."""
    media_type: str
    """The file's media type, such as application/pdf."""
    title: str | None
    """The saved document title when available, with a fallback for older documents."""
    page_count: Annotated[Int32, Field(ge=0)] | None
    """The number of pages in the saved text, or none when there is no text yet."""
    extraction_id: ResourceId | None
    """The saved text's resource, or none when there is no text yet."""
    translations: list[AttachmentTranslation]
    """Saved translations of the text, newest first."""
