"""Draft contract for saved translations of PDF extractions (issue #360).

An Extraction already identifies the exact PDF bytes with its asset ID and
plaintext SHA-256. A Translation points to the saved Extraction resource at a
full Git commit ID. The project scopes both resources. The commit identifies
the source snapshot even if the saved extraction has since been corrected,
restored or removed. Follow the historical Extraction.source to recover the
PDF reference. A device can do this with synced project history and the
project key, even without a local copy of the PDF.

Resolve the source before processing so the recorded revision matches the
text the translator read. Core would verify that the selected commit belongs
to the project history and contains a readable Extraction for the source ID
before saving a translation. If the source commit is unavailable on a
receiving device, the translation remains readable and its source link is
unresolved. Source resolution uses the exact commit and never substitutes
current text.

When saving generated output or human edits, Core would compare the ordered
list of submitted page numbers with the pinned extraction's page numbers.
Require an exact match, including pages with empty text. Reject missing,
duplicate, extra or reordered pages. Human edits may change each page's text,
including clearing it. Editing remains possible after the source is removed
from the current checkout if the pinned snapshot is still readable. When the
snapshot is unavailable, the saved translation remains readable and edits
that require validation wait until the snapshot is available.

Save translations as ordinary Git-backed resources under the project's
existing encryption and sync rules. Corrections update the same translation
resource, with authorship in Git history. An explicit alternative gets its
own ID. A new translation of revised source text records the newly selected
source revision. Source edits alone leave existing translations intact.
Displayed translations and any search index can be rebuilt from saved
resources. Saved provenance follows the project's privacy policy.

The first conformance scenario would save an extraction and its translation,
correct the extraction, then sync to a second checkout with no PDF bytes.
The second checkout should resolve the original extracted text and asset
hash after correction and again after deletion. Check that a write rejects
a source from another project and invalid page correspondence. Check that a
receiving checkout with the translation but without the source commit still
returns the saved pages and cannot resolve the source link. A later summary
could reuse DocumentRevision and define its own content shape.
"""

from typing import Annotated

from authoring import Field, Int32, Record, Timestamp
from interface.projects.ids import ProjectId
from interface.resources.models import ResourceId


class DocumentRevision(Record):
    """A saved text resource at a particular revision of its project."""

    resource_id: ResourceId
    """The ID of the saved source resource."""
    revision_oid: Annotated[str, Field(pattern="^[0-9a-f]{40}$")]
    """The full Git commit ID containing the source snapshot."""


class TranslationPage(Record):
    """Text translated from one page of the pinned extraction."""

    source_page_number: Annotated[Int32, Field(ge=1)]
    """The one-based page number in the pinned extraction."""
    text: str
    """The translated text for this page. It may be empty."""


class TranslationProvenance(Record):
    """How the translation was generated, with commit history recording later edits."""

    processor: str
    """The tool or provider that generated the translation."""
    processor_version: str
    """The tool or provider version used for the translation."""
    model: str | None = None
    """The model used by the processor, when recorded."""
    instructions: str | None = None
    """The instructions used to guide the translation, when recorded."""


class Translation(Record):
    """A saved translation of one PDF extraction into the requested language."""

    resource_id: ResourceId
    """The ID of the saved translation resource."""
    project_id: ProjectId
    """The project that owns the translation and its source."""
    source: DocumentRevision
    """The exact Extraction snapshot in this project."""
    target_language: Annotated[str, Field(min_length=1)]
    """The language tag for the translated text."""
    pages: Annotated[list[TranslationPage], Field(min_length=1)]
    """One entry per source page, in order, including pages with empty text."""
    provenance: TranslationProvenance
    """The recorded generation details for this translation."""
    created_at: Timestamp
    """When the translation was first saved."""
