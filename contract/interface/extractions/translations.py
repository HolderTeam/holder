"""Saved translations of PDF extractions.

An Extraction already identifies the exact PDF bytes with its asset ID and
plaintext SHA-256. A Translation points to the saved Extraction resource at a
full Git commit ID. The project scopes both resources. The commit identifies
the source snapshot even if the saved extraction has since been corrected,
restored or removed. Follow the historical Extraction.source to recover the
PDF reference. A device can do this with synced project history and the
project key, even without a local copy of the PDF.

Resolve the source before processing so the recorded revision matches the
text the translator read. Core verifies that the selected commit belongs
to the project history and contains a readable Extraction for the source ID
before saving a translation. If the source commit is unavailable on a
receiving device, the translation remains readable and its source link is
unresolved. Source resolution uses the exact commit and never substitutes
current text.

Core compares the submitted page numbers with the pinned extraction in
order, including pages with empty text. Each successful save creates a
project resource with a separate identity. Source edits leave existing
translations intact. Saved text and provenance follow the project's
encryption and sync rules.
"""

from typing import Annotated, Literal

from authoring import MISSING, Field, Int32, Int64, Record, Timestamp

from ..planning.trace import PlanningTrace
from ..projects.ids import ProjectId
from ..resources.models import ResourceId
from .models import ExtractionPage


class DocumentRevision(Record):
    """A saved text resource at a particular revision of its project."""

    resource_id: ResourceId
    """The ID of the saved source resource."""
    revision_oid: Annotated[str, Field(min_length=40, max_length=40)]
    """The full lowercase hexadecimal Git commit ID containing the source snapshot."""


class PinnedExtraction(Record):
    """The current pages of a saved extraction and the commit that contains them."""

    source: DocumentRevision
    """The snapshot to pass to create_translation as the source."""
    pages: list[ExtractionPage]
    """All pages in source order, including pages with empty text."""
    title: str | None = None
    """The current original-language title of the attachment, when known."""


class AutomaticTranslationSource(Record):
    """Whether an extraction needs an automatic translation, and the text to translate."""

    pinned: PinnedExtraction | None
    """The current text to translate, or none when no automatic translation is needed."""


class TranslationPage(Record):
    """Text translated from one page of the pinned extraction."""

    source_page_number: Annotated[Int32, Field(ge=1)]
    """The one-based page number in the pinned extraction."""
    text: str
    """The translated text for this page. It may be empty."""
    language_unclassified: bool | MISSING = MISSING
    """True when automatic translation kept this page verbatim because its language was inconclusive."""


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
    source_language: Annotated[str, Field(min_length=1)] | None = None
    """The source language tag used by the engine, when recorded."""


class NewTranslation(Record):
    """The text and provenance to save as a new translation."""

    source: DocumentRevision
    """The exact Extraction snapshot in this project."""
    target_language: Annotated[str, Field(min_length=1)]
    """The language tag for the translated text."""
    pages: Annotated[list[TranslationPage], Field(min_length=1)]
    """One entry per source page, in order, including pages with empty text."""
    provenance: TranslationProvenance
    """The recorded generation details for this translation."""
    title: str | None = None
    """The translation of the original title identified by source_title."""
    source_title: str | None = None
    """The original title translated by the caller, independently of the page revision."""


class Translation(NewTranslation):
    """A saved translation of one PDF extraction into the requested language."""

    resource_id: ResourceId
    """The ID of the saved translation resource."""
    project_id: ProjectId
    """The project that owns the translation and its source."""
    created_at: Timestamp
    """When the translation was first saved."""
    current_source_title: str | None = None
    """The attachment's current original title. The translated title is shown only when its source matches."""



class AutomaticTranslationSave(Record):
    """The result of saving an automatic translation."""

    saved: Translation | None
    """The saved translation, or none when the text changed or a translation already covers it."""

class TranslationReference(Record):
    """A saved translation linked to an extraction."""

    resource_id: ResourceId
    """The resource ID to pass to get_translation."""
    label: str
    """The current label of the saved translation."""
    created_at: Timestamp
    """When the translation was first saved."""
    automatic: bool
    """Whether Holder saved this translation automatically."""
    source_is_current: bool | None = None
    """Whether the pinned extraction matches the current snapshot, if both are available."""


class TranslationPreviewRequest(Record):
    """The saved extraction and language settings for a preview."""

    extraction_id: ResourceId
    """The ID of the saved extraction in the project."""
    target_language: Annotated[str, Field(min_length=1)]
    """The desired language tag for the translated text."""
    source_language: Annotated[str, Field(min_length=1)] | None = None
    """The source language tag. Omit it to detect the language locally on supported daemons."""


class TranslationPreviewJob(Record):
    """An on-demand translation job held in daemon memory."""

    job_id: str
    """The ID used to poll the job in its project."""
    status: Literal["queued", "running", "completed", "failed"]
    """The current job state."""
    result: NewTranslation | None
    """The completed preview, which can be reviewed and submitted to create_translation."""
    error: str | None
    """The failure message, when the job failed."""
    planning_trace: PlanningTrace | None = None
    """The Actions that ran to resolve an omitted source language."""


class TranslationPreviewDiscard(Record):
    """Whether a translation preview job was removed."""

    discarded: bool
    """False if the job is absent or belongs to another project."""


class TranslationPack(Record):
    """A downloadable translation model and its state on this daemon."""

    pack_id: str
    """The catalog ID, such as de-en."""
    source_language: str
    """The source language tag."""
    source_name: str
    """The source language display name for this model."""
    target_language: str
    """The target language tag."""
    version: str
    """The catalog model version."""
    sha256: str
    """The SHA-256 of the approved archive."""
    download_bytes: Int64
    """The size of the approved archive in bytes."""
    status: Literal["available", "installing", "installed", "failed"]
    """The local installation state."""
    received_bytes: Int64
    """Bytes downloaded in the current or most recent install."""
    error: str | None
    """A message describing the last failed install."""


class TranslationPackCatalog(Record):
    """The translation packages supported by this daemon."""

    packs: list[TranslationPack]
    """The supported packages and their local installation state."""


class TranslationGpuPreference(Record):
    """Whether the daemon should try experimental GPU translation for reviewed PDF previews."""

    enabled: bool
    """Use the GPU when it is available. Defaults to CPU on a new device."""


class TranslationGpuSettings(Record):
    """The device preference and whether the daemon has a supported GPU."""

    enabled: bool
    """Whether this device prefers GPU translation."""

    available: bool
    """Whether this daemon detects a supported GPU backend."""


class PrimaryTranslationLanguage(Record):
    """The daemon's device-local target for automatic translation."""

    language: Annotated[str, Field(min_length=1)]
    """The target language tag. The default is English (en)."""

    seed_if_unset: bool = False
    """Use this target only when the daemon has no saved Primary language."""


class ProjectTranslationTarget(Record):
    """A project that has its own Primary language on this device."""

    project_id: str
    """The project it applies to."""

    language: str
    """The project's target language tag."""


class PrimaryTranslationSettings(Record):
    """The current target and the daemon's available target language choices."""

    language: Annotated[str, Field(min_length=1)]
    """The target language tag. The default is English (en)."""

    supported_languages: list[str]
    """Target language tags supported by the daemon's model catalog."""

    project_languages: list[ProjectTranslationTarget]
    """Projects with a Primary language of their own. Every other project uses `language`."""


class ProjectTranslationLanguage(Record):
    """A project's own Primary language, kept on this device and never shared with the project."""

    language: Annotated[str, Field(min_length=1)] | None
    """The target language tag, or null to use the daemon's Primary language again."""


class AutomaticPdfTranslationNeeds(Record):
    """Model requirements for the current PDF text and Primary language."""

    target_language: str
    """The project's current Primary language."""
    missing_packs: list[str]
    """Catalog IDs for required models that are not installed."""
    unsupported_languages: list[str]
    """Identified source languages with no model for the target."""
