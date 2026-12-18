"""Durable text derived from project assets."""

from typing import Annotated, Literal

from authoring import Field, Int32, Record, Timestamp

from ..planning.trace import PlanningTrace
from ..projects.ids import ProjectId
from ..resources.models import ResourceId

type OcrLanguageCode = Annotated[str, Field(pattern="^[A-Za-z][A-Za-z0-9_]*$")]
"""One installed OCR language identifier."""


class OcrPack(Record):
    """A managed OCR language model supported by the daemon."""

    pack_id: str
    """The catalog identifier of the pack."""
    language: str
    """The OCR language code to request in a preview."""
    version: str
    """The catalog model version."""
    sha256: str
    """The SHA-256 of the pinned model file."""
    download_bytes: Int32
    """The size of this model download in bytes."""
    status: Literal["available", "installed"]
    """Whether the daemon can use this language from a managed pack or its Tesseract data path."""


class OcrPackCatalog(Record):
    """The OCR language packs the daemon can install."""

    packs: list[OcrPack]
    """The supported packs with their local status."""


class ExtractionSource(Record):
    """The exact asset bytes from which text was extracted."""

    resource_id: ResourceId
    """The resource that owns the source asset."""
    asset_id: Annotated[str, Field(min_length=1)]
    """The source asset's ID."""
    plaintext_sha256: Annotated[str, Field(min_length=64, max_length=64)]
    """The SHA-256 of the source bytes in lower-case hex."""


class ExtractionPage(Record):
    """Text on a PDF page or the single page of an image asset."""

    page_number: Annotated[Int32, Field(ge=1)]
    """The one-based position of the page in the source."""
    text: str
    """The UTF-8 text extracted from the page."""


class OcrPage(Record):
    """A source page whose text came from OCR."""

    page_number: Int32
    """The one-based position of the recognized page."""


class OcrProvenance(Record):
    """Tesseract settings and source pages with recognized text."""

    processor_version: Annotated[str, Field(min_length=1)]
    """The Tesseract version used to recognize the text."""
    language: Annotated[str, Field(min_length=1)]
    """The Tesseract language configuration used for recognition."""
    pages: list[OcrPage]
    """Source pages whose saved text came from OCR, in source order."""


class ExtractionProvenance(Record):
    """The operation, tool and settings that produced this revision."""

    operation: str
    """The operation performed, such as pdf_embedded_text or image_ocr."""
    processor: str
    """The name of the tool that produced the text."""
    processor_version: str
    """The tool's version when it processed the file."""
    text_layout: str
    """The text ordering used by the processor."""


class AutomaticExtraction(Record):
    """Text extracted locally from one attachment, before saving to the project."""

    source: ExtractionSource
    """The exact asset bytes that were processed."""
    provenance: ExtractionProvenance
    """The operation, processor and layout used."""
    pages: list[ExtractionPage]
    """All pages in order, including empty ones."""
    ocr: OcrProvenance | None
    """Recognition details when pages were read by OCR."""
    defer_blank_pdf_pages: bool | None = None
    """Mark blank PDF pages as pending because recognition was disabled."""
    base_revision: str | None = None
    """The revision to complete when filling deferred OCR pages."""
    page_layout_title: str | None = None
    """A title candidate inferred from first-page PDF text bounds, when available."""


class DeferredPdfOcr(Record):
    """Pages still awaiting recognition in a saved PDF extraction."""

    revision: str | None
    """The pinned extraction revision, absent if there is no pending work."""
    pages: list[OcrPage]
    """The pages to recognize, in source order."""


class ExtractionSaveResult(Record):
    """Whether an automatic extraction was added or completed."""

    saved: bool
    """True when a new extraction was saved or deferred pages were completed."""


class DocumentTitle(Record):
    """The accepted title of a document and where it came from."""

    text: Annotated[str, Field(min_length=1)]
    """The original-language title."""
    method: str
    """The source, such as pdf_metadata, filename, page_layout, model or user."""


class Extraction(Record):
    """A durable project resource containing extracted text and its source."""

    extraction_id: ResourceId
    """The ID of the saved Extraction resource."""
    project_id: ProjectId
    """The project that owns the extraction."""
    source: ExtractionSource
    """The asset and bytes from which this text was derived."""
    provenance: ExtractionProvenance
    """How this text was produced."""
    pages: list[ExtractionPage]
    """All pages in source order, including pages with empty text."""
    created_at: Timestamp
    """When the extraction was saved."""
    title: DocumentTitle | None = None
    """The title accepted for the source asset, when available."""


class ExtractionPreview(Record):
    """A temporary result of an explicit PDF rerun."""

    preview_id: str
    """The daemon's temporary ID for this preview."""
    result: Extraction
    """The proposed page text and provenance."""
    base_revision: str | None
    """The Git commit containing the saved extraction reviewed for replacement, if selected."""
    planning_trace: PlanningTrace | None = None
    """The Actions that ran when automatic OCR language selection was requested."""


class ExtractionDecision(Record):
    """How to save an extraction preview."""

    mode: Literal["create", "replace", "alternative"]
    """Create a missing extraction, revise the selected extraction, or keep a separate document."""


class ExtractionPreviewDiscard(Record):
    """Whether this request released a temporary extraction preview."""

    discarded: bool
    """False when the preview was absent, belonged to another project, or was being saved."""
