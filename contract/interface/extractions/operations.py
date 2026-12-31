"""Read durable extraction results and review PDF reruns."""

from typing import Annotated

from fastapi import Body, Path, Query

from authoring import Contract, Field, ProjectAuthority
from authoring.routes import ErrorResponse

from ..cards.models import CardId
from ..errors import DataCorrupted, KeyMissing, KeyringUnavailable, NotFound, RepositoryLocked
from ..projects.ids import ProjectId
from ..resources.models import ResourceId
from .attachments import AttachmentSummary
from .models import (
    AutomaticExtraction,
    DeferredPdfOcr,
    Extraction,
    ExtractionDecision,
    ExtractionPreview,
    ExtractionPreviewDiscard,
    ExtractionSaveResult,
    ExtractionSource,
    OcrLanguageCode,
    OcrPack,
    OcrPackCatalog,
    OcrProvenance,
)
from .translations import (
    AutomaticPdfTranslationNeeds,
    AutomaticTranslationSave,
    AutomaticTranslationSource,
    NewTranslation,
    PinnedExtraction,
    PrimaryTranslationLanguage,
    PrimaryTranslationSettings,
    ProjectTranslationLanguage,
    Translation,
    TranslationGpuPreference,
    TranslationGpuSettings,
    TranslationPack,
    TranslationPackCatalog,
    TranslationPreviewDiscard,
    TranslationPreviewJob,
    TranslationPreviewRequest,
    TranslationReference,
)


def register(contract: Contract) -> None:
    @contract.route("GET", "/ocr-packs", core=False)
    def list_ocr_packs() -> OcrPackCatalog:
        """List downloadable OCR packs and their local installation state."""

    @contract.route("POST", "/ocr-packs/{pack_id}/install", core=False, responses={
        404: {"model": ErrorResponse, "description": "The OCR pack is not in the catalog."},
        409: {"model": ErrorResponse, "description": "Another OCR pack installation is running."},
        503: {"model": ErrorResponse, "description": "The OCR pack could not be downloaded or installed."},
    })
    def install_ocr_pack(pack_id: Annotated[str, Path(min_length=1)]) -> OcrPack:
        """Make an OCR language available, downloading its verified pack if needed."""

    @contract.route("GET", "/translation-packs", core=False)
    def list_translation_packs() -> TranslationPackCatalog:
        """List downloadable models and their local status. An unsupported build returns an empty list."""

    @contract.route("POST", "/translation-packs/{pack_id}/install", core=False, status=202, responses={
        404: {"model": ErrorResponse, "description": "The pack is not in the catalog."},
        503: {"model": ErrorResponse, "description": "Pack installation is unavailable."},
    })
    def install_translation_pack(pack_id: Annotated[str, Path(min_length=1)]) -> TranslationPack:
        """Start installing an approved model. Repeating a request returns the current install state."""

    contract.device_setting(
        "/translation/gpu",
        read_name="get_translation_gpu_settings", read_response=TranslationGpuSettings,
        read_doc="Get the GPU translation preference and device availability.",
        write_name="set_translation_gpu_enabled", write_request=TranslationGpuPreference,
        write_doc="Choose whether reviewed PDF previews can try GPU translation, with CPU fallback.",
    )

    contract.device_setting(
        "/translation/primary-language",
        read_name="get_primary_translation_language", read_response=PrimaryTranslationSettings,
        read_doc="Get the daemon's Primary language for automatic translation.",
        write_name="set_primary_translation_language", write_request=PrimaryTranslationLanguage,
        write_response=PrimaryTranslationSettings,
        write_doc="Set the daemon's Primary language to one of the supported_languages returned by GET.",
    )

    @contract.route("PUT", "/projects/{project_id}/translation-language", core=False,
                    responses={404: {"model": ErrorResponse, "description": "Project not found."}})
    def set_project_translation_language(
        project_id: Annotated[ProjectId, Path()],
        request: Annotated[ProjectTranslationLanguage, Body()],
    ) -> PrimaryTranslationSettings:
        """Give a project its own Primary language on this device, or null to use the daemon's again.

        It must be one of the supported_languages. Nobody else in the project gets it.
        """

    @contract.route("GET", "/projects/{project_id}/extractions/{extraction_id}/translation-needs", core=False,
                    responses={404: {"model": ErrorResponse, "description": "Saved extraction not found."}})
    def get_automatic_pdf_translation_needs(
        project_id: Annotated[ProjectId, Path()],
        extraction_id: Annotated[ResourceId, Path()],
    ) -> AutomaticPdfTranslationNeeds:
        """Report missing or unsupported models for automatic PDF translation."""

    @contract.route("POST", "/projects/{project_id}/translation-previews", core=False, status=202, responses={
        404: {"model": ErrorResponse, "description": "Project or saved extraction not found."},
        503: {"model": ErrorResponse, "description": "Engine, preview capacity or project key unavailable."},
    })
    def start_translation_preview(
        project_id: Annotated[ProjectId, Path()],
        request: Annotated[TranslationPreviewRequest, Body()],
    ) -> TranslationPreviewJob:
        """Pin a saved extraction and queue a translation preview.

        With no source language, the worker tries local language detection on the pinned text.
        The job fails if detection is unavailable, inconclusive, or finds the target language.

        The daemon reads the committed text before queuing work, including when the source PDF is offline.
        Supplied language tags must contain text, and the extraction must contain translatable text.
        Poll the job for its result. Creating a preview does not save a translation.
        """

    @contract.route("GET", "/projects/{project_id}/translation-previews/{job_id}", core=False, responses={
        404: {"model": ErrorResponse, "description": "The job is missing, expired or belongs to another project."},
    })
    def get_translation_preview_job(
        project_id: Annotated[ProjectId, Path()],
        job_id: Annotated[str, Path(min_length=1)],
    ) -> TranslationPreviewJob:
        """Poll a translation preview job in its project.

        Completed and failed jobs are held for ten minutes. Restarting the daemon discards its jobs.
        """

    @contract.route("DELETE", "/projects/{project_id}/translation-previews/{job_id}", core=False)
    def discard_translation_preview(
        project_id: Annotated[ProjectId, Path()],
        job_id: Annotated[str, Path(min_length=1)],
    ) -> TranslationPreviewDiscard:
        """Release a translation preview job and ask active inference to stop.

        Repeating a discard is safe. This never deletes a saved translation.
        """

    @contract.route("POST", "/projects/{project_id}/translations", status=201,
                    authority=ProjectAuthority("write"), errors=[NotFound, KeyMissing, KeyringUnavailable, DataCorrupted, RepositoryLocked])
    def create_translation(
        project_id: Annotated[ProjectId, Path()],
        translation: Annotated[NewTranslation, Body()],
    ) -> Translation:
        """Save supplied translated pages as a new project resource.

        The source must identify a saved PDF extraction at a commit reachable from this project's HEAD.
        A missing or foreign source is not found. Submitted page numbers must exactly match the source
        pages, in order, including pages with empty text. Each successful call creates a separate resource.
        """

    @contract.route("GET", "/projects/{project_id}/translations/{resource_id}",
                    authority=ProjectAuthority("read"), errors=[NotFound, DataCorrupted])
    def get_translation(
        project_id: Annotated[ProjectId, Path()],
        resource_id: Annotated[ResourceId, Path()],
    ) -> Translation:
        """Read saved translated pages, even if the PDF or the source commit is unavailable.

        The source reference can be passed to the resource history snapshot operation to read the
        original page text and PDF hash when project history is available.
        """

    @contract.route("GET", "/projects/{project_id}/translations",
                    authority=ProjectAuthority("read"), errors=[NotFound])
    def list_extraction_translations(
        project_id: Annotated[ProjectId, Path()],
        extraction_id: Annotated[ResourceId, Query()],
        target_language: Annotated[str, Query(min_length=1)],
    ) -> list[TranslationReference]:
        """List saved translations for an extraction and target language.

        List translations of the current extraction revision first when it is available.
        Within each group, reviewed translations precede automatic translations, and
        newer saves come first. Each result remains readable without the PDF or its source history.
        """

    @contract.core_operation(errors=[NotFound, KeyMissing, KeyringUnavailable, DataCorrupted, RepositoryLocked])
    def save_automatic_extraction(project_id: ProjectId, request: AutomaticExtraction) -> ExtractionSaveResult:
        """Save the first automatic extraction for these exact asset bytes.

        Pages must be contiguous from one. Images use image_ocr and a single page.
        PDFs use pdf_embedded_text, with OCR provenance for recognized pages.
        A base revision enables completion of deferred PDF pages only. The saved
        embedded text is preserved. Stale, deleted or suppressed sources are skipped.
        """

    @contract.core_operation()
    def get_deferred_pdf_ocr(project_id: ProjectId, source: ExtractionSource) -> DeferredPdfOcr:
        """Read the PDF pages skipped by automatic extraction and their pinned revision."""

    @contract.core_operation(errors=[NotFound, KeyMissing, KeyringUnavailable, DataCorrupted])
    def pin_extraction(project_id: ProjectId, extraction_id: ResourceId) -> PinnedExtraction:
        """Read the current pages of a saved extraction with the commit that contains them.

        Translate these pages and pass the source to create_translation, so the saved
        translation records exactly the text that was translated.
        """

    @contract.core_operation(errors=[NotFound, KeyMissing, KeyringUnavailable, DataCorrupted])
    def pending_automatic_translation(
        project_id: ProjectId,
        extraction_id: ResourceId,
        target_language: Annotated[str, Field(min_length=1)],
    ) -> AutomaticTranslationSource:
        """Pin an extraction's current text if it should be translated automatically.

        Returns no text when the extraction is not a PDF's, when its OCR is unfinished, when any
        translation into the target language already covers the current text, or when the user
        deleted an earlier automatic translation of it.
        """

    @contract.core_operation(errors=[NotFound, KeyMissing, KeyringUnavailable, DataCorrupted, RepositoryLocked])
    def save_automatic_translation(project_id: ProjectId, translation: NewTranslation) -> AutomaticTranslationSave:
        """Save the automatic translation of text pinned by pending_automatic_translation.

        Saves nothing if the text has changed since it was pinned or another translation now covers
        it. Every device derives the same ID for an extraction and language, so devices don't
        duplicate each other's work.
        """

    @contract.route("GET", "/projects/{project_id}/cards/{card_id}/attachments",
                    authority=ProjectAuthority("read"),
                    errors=[NotFound, KeyMissing, KeyringUnavailable, DataCorrupted])
    def list_card_attachments(project_id: Annotated[ProjectId, Path()],
                              card_id: Annotated[CardId, Path()]) -> list[AttachmentSummary]:
        """Summarise the files attached to a card, in the order list_card_resources gives.

        Resources without a file are left out. A translation that can't be read is left out rather
        than hiding the rest. A card in the trash or in another project is not found.
        """

    @contract.core_operation(errors=[NotFound])
    def list_asset_translations(
        project_id: ProjectId,
        source: ExtractionSource,
    ) -> list[TranslationReference]:
        """List saved translations of the selected asset bytes in all languages, newest first.

        The pinned extraction must identify the selected resource, asset and content hash.
        Its current resource need not exist, and the original asset bytes need not be available.
        """

    @contract.route("GET", "/projects/{project_id}/extractions",
                    authority=ProjectAuthority("read"), errors=[NotFound])
    def list_asset_extractions(
        project_id: Annotated[ProjectId, Path()],
        asset_id: Annotated[str, Query(min_length=1)],
    ) -> list[Extraction]:
        """Read saved extractions for an asset, most recently updated first.

        Uses the project's saved documents, so the asset bytes need not be available on this device.
        An asset with no saved results returns an empty list. A project that does not exist is not found.
        """

    @contract.route("GET", "/projects/{project_id}/extractions/{resource_id}/ocr",
                    authority=ProjectAuthority("read"), errors=[NotFound, DataCorrupted])
    def get_extraction_ocr(
        project_id: Annotated[ProjectId, Path()],
        resource_id: Annotated[ResourceId, Path()],
    ) -> OcrProvenance:
        """Read the saved recognition settings and OCR page numbers for an extraction.

        An extraction without recognized text, or one outside the requested project, is not found.
        The original PDF or image need not be available on this device.
        """

    @contract.route("POST", "/projects/{project_id}/extractions/preview", core=False, responses={
        404: {"model": ErrorResponse, "description": "Project, source asset or extraction not found."},
        409: {"model": ErrorResponse, "description": "The selected extraction no longer matches the source."},
        422: {"model": ErrorResponse, "description": "The source asset could not be processed on this device."},
        503: {"model": ErrorResponse, "description": "The extraction service or a project key is unavailable."},
    })
    def preview_pdf_extraction(
        project_id: Annotated[ProjectId, Path()],
        resource_id: Annotated[ResourceId, Query()],
        asset_id: Annotated[str, Query(min_length=1)],
        extraction_id: Annotated[ResourceId | None, Query()] = None,
        ocr_language: Annotated[OcrLanguageCode | None, Query(min_length=1, max_length=32)] = None,
    ) -> ExtractionPreview:
        """Rerun extraction for a PDF, PNG or JPEG and return the text for review.

        Supply an extraction ID to review a replacement. This daemon holds the preview for
        up to ten minutes. Restarting the daemon discards its previews.

        Select one installed OCR language code, such as deu, or use auto to infer a language
        from local samples. Omitting the language uses the device default. If OCR is needed
        and the requested language is unavailable or auto is inconclusive, the preview fails.
        """

    @contract.route("POST", "/projects/{project_id}/extractions/preview/{preview_id}",
                    core=False, status=201, responses={
        404: {"model": ErrorResponse, "description": "Preview not found or expired."},
        409: {"model": ErrorResponse, "description": "The reviewed state changed or the preview is being saved."},
        422: {"model": ErrorResponse, "description": "The decision does not match the reviewed preview."},
        503: {"model": ErrorResponse, "description": "The extraction service or a project key is unavailable."},
    })
    def save_pdf_extraction_preview(
        project_id: Annotated[ProjectId, Path()],
        preview_id: Annotated[str, Path(min_length=1)],
        decision: Annotated[ExtractionDecision, Body()],
    ) -> Extraction:
        """Save a reviewed extraction.

        A replacement preserves its extraction ID and requires the reviewed document to be current.
        An alternative gets a new ID. Creating a missing extraction clears suppression from deletion.
        """

    @contract.route("DELETE", "/projects/{project_id}/extractions/preview/{preview_id}", core=False)
    def discard_pdf_extraction_preview(
        project_id: Annotated[ProjectId, Path()],
        preview_id: Annotated[str, Path(min_length=1)],
    ) -> ExtractionPreviewDiscard:
        """Release an unsaved preview in this project. Repeating a discard is safe."""
