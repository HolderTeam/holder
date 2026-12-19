// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** Stable fact identity. */
enum class OcrConfigurationKind(val value: String) {
    OCR_CONFIGURATION("ocr.configuration"),
}

/** A saved text resource at a particular revision of its project. */
data class DocumentRevision(
    /** The ID of the saved source resource. */
    val resourceId: String,
    /** The full lowercase hexadecimal Git commit ID containing the source snapshot. */
    val revisionOid: String,
)

/** Text translated from one page of the pinned extraction. */
data class TranslationPage(
    /** The one-based page number in the pinned extraction. */
    val sourcePageNumber: Int,
    /** The translated text for this page. It may be empty. */
    val text: String,
    /** True when automatic translation kept this page verbatim because its language was inconclusive. */
    val languageUnclassified: Boolean? = null,
)

/** How the translation was generated, with commit history recording later edits. */
data class TranslationProvenance(
    /** The tool or provider that generated the translation. */
    val processor: String,
    /** The tool or provider version used for the translation. */
    val processorVersion: String,
    /** The model used by the processor, when recorded. */
    val model: String? = null,
    /** The instructions used to guide the translation, when recorded. */
    val instructions: String? = null,
    /** The source language tag used by the engine, when recorded. */
    val sourceLanguage: String? = null,
)

/** A saved translation of one PDF extraction into the requested language. */
data class Translation(
    /** The exact Extraction snapshot in this project. */
    val source: DocumentRevision,
    /** The language tag for the translated text. */
    val targetLanguage: String,
    /** One entry per source page, in order, including pages with empty text. */
    val pages: List<TranslationPage>,
    /** The recorded generation details for this translation. */
    val provenance: TranslationProvenance,
    /** The translation of the original title identified by source_title. */
    val title: String? = null,
    /** The original title translated by the caller, independently of the page revision. */
    val sourceTitle: String? = null,
    /** The ID of the saved translation resource. */
    val resourceId: String,
    /** The project that owns the translation and its source. */
    val projectId: String,
    /** When the translation was first saved. */
    val createdAt: Long,
    /** The attachment's current original title. The translated title is shown only when its source matches. */
    val currentSourceTitle: String? = null,
)

/** A saved translation linked to an extraction. */
data class TranslationReference(
    /** The resource ID to pass to get_translation. */
    val resourceId: String,
    /** The current label of the saved translation. */
    val label: String,
    /** When the translation was first saved. */
    val createdAt: Long,
    /** Whether Holder saved this translation automatically. */
    val automatic: Boolean,
    /** Whether the pinned extraction matches the current snapshot, if both are available. */
    val sourceIsCurrent: Boolean? = null,
)

/** Whether an automatic extraction was added or completed. */
data class ExtractionSaveResult(
    /** True when a new extraction was saved or deferred pages were completed. */
    val saved: Boolean,
)

/** A source page whose text came from OCR. */
data class OcrPage(
    /** The one-based position of the recognized page. */
    val pageNumber: Int,
)

/** Pages still awaiting recognition in a saved PDF extraction. */
data class DeferredPdfOcr(
    /** The pinned extraction revision, absent if there is no pending work. */
    val revision: String? = null,
    /** The pages to recognize, in source order. */
    val pages: List<OcrPage>,
)

/** Text on a PDF page or the single page of an image asset. */
data class ExtractionPage(
    /** The one-based position of the page in the source. */
    val pageNumber: Int,
    /** The UTF-8 text extracted from the page. */
    val text: String,
)

/** The current pages of a saved extraction and the commit that contains them. */
data class PinnedExtraction(
    /** The snapshot to pass to create_translation as the source. */
    val source: DocumentRevision,
    /** All pages in source order, including pages with empty text. */
    val pages: List<ExtractionPage>,
    /** The current original-language title of the attachment, when known. */
    val title: String? = null,
)

/** Whether an extraction needs an automatic translation, and the text to translate. */
data class AutomaticTranslationSource(
    /** The current text to translate, or none when no automatic translation is needed. */
    val pinned: PinnedExtraction? = null,
)

/** The result of saving an automatic translation. */
data class AutomaticTranslationSave(
    /** The saved translation, or none when the text changed or a translation already covers it. */
    val saved: Translation? = null,
)

/** A saved translation of an attachment's text. */
data class AttachmentTranslation(
    /** The ID to pass to get_translation. */
    val resourceId: String,
    /** The language the text was translated into. */
    val targetLanguage: String,
    /** The language the text was translated from, when recorded. */
    val sourceLanguage: String? = null,
    /** The saved translated title, or a legacy text title when available. */
    val title: String? = null,
    /** The tool or provider that made the translation. */
    val processor: String,
    /** Whether Holder saved this translation automatically. */
    val automatic: Boolean,
    /** Whether it was made from the text in the summary's extraction_id as that text is now, if known. A translation of another saved text of the same file is never current. */
    val sourceIsCurrent: Boolean? = null,
)

/**
 * One file attached to a card, and what Holder has made from it. A resource with several
 * files has a summary for each, in the resource's order.
 */
data class AttachmentSummary(
    /** The attached resource. */
    val resourceId: String,
    /** The resource's file. */
    val assetId: String,
    /** The file's name when it was imported. */
    val fileName: String,
    /** The file's media type, such as application/pdf. */
    val mediaType: String,
    /** The saved document title when available, with a fallback for older documents. */
    val title: String? = null,
    /** The number of pages in the saved text, or none when there is no text yet. */
    val pageCount: Int? = null,
    /** The saved text's resource, or none when there is no text yet. */
    val extractionId: String? = null,
    /** Saved translations of the text, newest first. */
    val translations: List<AttachmentTranslation>,
)

/** The exact asset bytes from which text was extracted. */
data class ExtractionSource(
    /** The resource that owns the source asset. */
    val resourceId: String,
    /** The source asset's ID. */
    val assetId: String,
    /** The SHA-256 of the source bytes in lower-case hex. */
    val plaintextSha256: String,
)

/** The operation, tool and settings that produced this revision. */
data class ExtractionProvenance(
    /** The operation performed, such as pdf_embedded_text or image_ocr. */
    val operation: String,
    /** The name of the tool that produced the text. */
    val processor: String,
    /** The tool's version when it processed the file. */
    val processorVersion: String,
    /** The text ordering used by the processor. */
    val textLayout: String,
)

/** The accepted title of a document and where it came from. */
data class DocumentTitle(
    /** The original-language title. */
    val text: String,
    /** The source, such as pdf_metadata, filename, page_layout, model or user. */
    val method: String,
)

/** A durable project resource containing extracted text and its source. */
data class Extraction(
    /** The ID of the saved Extraction resource. */
    val extractionId: String,
    /** The project that owns the extraction. */
    val projectId: String,
    /** The asset and bytes from which this text was derived. */
    val source: ExtractionSource,
    /** How this text was produced. */
    val provenance: ExtractionProvenance,
    /** All pages in source order, including pages with empty text. */
    val pages: List<ExtractionPage>,
    /** When the extraction was saved. */
    val createdAt: Long,
    /** The title accepted for the source asset, when available. */
    val title: DocumentTitle? = null,
)

/** Tesseract settings and source pages with recognized text. */
data class OcrProvenance(
    /** The Tesseract version used to recognize the text. */
    val processorVersion: String,
    /** The Tesseract language configuration used for recognition. */
    val language: String,
    /** Source pages whose saved text came from OCR, in source order. */
    val pages: List<OcrPage>,
)

/** A usable OCR configuration selected for the input. */
data class OcrConfiguration(
    /** Stable fact identity. */
    val kind: OcrConfigurationKind = OcrConfigurationKind.OCR_CONFIGURATION,
    /** Engine-qualified recognizer configuration, such as tesseract:fra. */
    val value: String,
) : Fact

/** The text and provenance to save as a new translation. */
data class NewTranslation(
    /** The exact Extraction snapshot in this project. */
    val source: DocumentRevision,
    /** The language tag for the translated text. */
    val targetLanguage: String,
    /** One entry per source page, in order, including pages with empty text. */
    val pages: List<TranslationPage>,
    /** The recorded generation details for this translation. */
    val provenance: TranslationProvenance,
    /** The translation of the original title identified by source_title. */
    val title: String? = null,
    /** The original title translated by the caller, independently of the page revision. */
    val sourceTitle: String? = null,
)

/** Text extracted locally from one attachment, before saving to the project. */
data class AutomaticExtraction(
    /** The exact asset bytes that were processed. */
    val source: ExtractionSource,
    /** The operation, processor and layout used. */
    val provenance: ExtractionProvenance,
    /** All pages in order, including empty ones. */
    val pages: List<ExtractionPage>,
    /** Recognition details when pages were read by OCR. */
    val ocr: OcrProvenance? = null,
    /** Mark blank PDF pages as pending because recognition was disabled. */
    val deferBlankPdfPages: Boolean? = null,
    /** The revision to complete when filling deferred OCR pages. */
    val baseRevision: String? = null,
    /** A title candidate inferred from first-page PDF text bounds, when available. */
    val pageLayoutTitle: String? = null,
)

/** The extractions operations of core's C API. Each fails with a [ContractException]. */
object Extractions {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Save supplied translated pages as a new project resource.
     * The source must identify a saved PDF extraction at a commit reachable from this project's HEAD.
     * A missing or foreign source is not found. Submitted page numbers must exactly match the source
     * pages, in order, including pages with empty text. Each successful call creates a separate resource.
     */
    external fun createTranslation(
        contextHandle: Long,
        projectId: String,
        translation: NewTranslation,
    ): Translation

    /**
     * Read saved translated pages, even if the PDF or the source commit is unavailable.
     * The source reference can be passed to the resource history snapshot operation to read the
     * original page text and PDF hash when project history is available.
     */
    external fun getTranslation(
        contextHandle: Long,
        projectId: String,
        resourceId: String,
    ): Translation

    /**
     * List saved translations for an extraction and target language.
     * List translations of the current extraction revision first when it is available.
     * Within each group, reviewed translations precede automatic translations, and
     * newer saves come first. Each result remains readable without the PDF or its source history.
     */
    external fun listExtractionTranslations(
        contextHandle: Long,
        projectId: String,
        extractionId: String,
        targetLanguage: String,
    ): List<TranslationReference>

    /**
     * Save the first automatic extraction for these exact asset bytes.
     * Pages must be contiguous from one. Images use image_ocr and a single page.
     * PDFs use pdf_embedded_text, with OCR provenance for recognized pages.
     * A base revision enables completion of deferred PDF pages only. The saved
     * embedded text is preserved. Stale, deleted or suppressed sources are skipped.
     */
    external fun saveAutomaticExtraction(
        contextHandle: Long,
        projectId: String,
        request: AutomaticExtraction,
    ): ExtractionSaveResult

    /** Read the PDF pages skipped by automatic extraction and their pinned revision. */
    external fun getDeferredPdfOcr(
        contextHandle: Long,
        projectId: String,
        source: ExtractionSource,
    ): DeferredPdfOcr

    /**
     * Read the current pages of a saved extraction with the commit that contains them.
     * Translate these pages and pass the source to create_translation, so the saved
     * translation records exactly the text that was translated.
     */
    external fun pinExtraction(
        contextHandle: Long,
        projectId: String,
        extractionId: String,
    ): PinnedExtraction

    /**
     * Pin an extraction's current text if it should be translated automatically.
     * Returns no text when the extraction is not a PDF's, when its OCR is unfinished, when any
     * translation into the target language already covers the current text, or when the user
     * deleted an earlier automatic translation of it.
     */
    external fun pendingAutomaticTranslation(
        contextHandle: Long,
        projectId: String,
        extractionId: String,
        targetLanguage: String,
    ): AutomaticTranslationSource

    /**
     * Save the automatic translation of text pinned by pending_automatic_translation.
     * Saves nothing if the text has changed since it was pinned or another translation now covers
     * it. Every device derives the same ID for an extraction and language, so devices don't
     * duplicate each other's work.
     */
    external fun saveAutomaticTranslation(
        contextHandle: Long,
        projectId: String,
        translation: NewTranslation,
    ): AutomaticTranslationSave

    /**
     * Summarise the files attached to a card, in the order list_card_resources gives.
     * Resources without a file are left out. A translation that can't be read is left out rather
     * than hiding the rest. A card in the trash or in another project is not found.
     */
    external fun listCardAttachments(
        contextHandle: Long,
        projectId: String,
        cardId: String,
    ): List<AttachmentSummary>

    /**
     * List saved translations of the selected asset bytes in all languages, newest first.
     * The pinned extraction must identify the selected resource, asset and content hash.
     * Its current resource need not exist, and the original asset bytes need not be available.
     */
    external fun listAssetTranslations(
        contextHandle: Long,
        projectId: String,
        source: ExtractionSource,
    ): List<TranslationReference>

    /**
     * Read saved extractions for an asset, most recently updated first.
     * Uses the project's saved documents, so the asset bytes need not be available on this device.
     * An asset with no saved results returns an empty list. A project that does not exist is not found.
     */
    external fun listAssetExtractions(
        contextHandle: Long,
        projectId: String,
        assetId: String,
    ): List<Extraction>

    /**
     * Read the saved recognition settings and OCR page numbers for an extraction.
     * An extraction without recognized text, or one outside the requested project, is not found.
     * The original PDF or image need not be available on this device.
     */
    external fun getExtractionOcr(
        contextHandle: Long,
        projectId: String,
        resourceId: String,
    ): OcrProvenance
}
