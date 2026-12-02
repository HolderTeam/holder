// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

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
    /** The operation performed, such as pdf_embedded_text. */
    val operation: String,
    /** The name of the tool that produced the text. */
    val processor: String,
    /** The tool's version when it processed the file. */
    val processorVersion: String,
    /** The text ordering used by the processor. */
    val textLayout: String,
)

/** Embedded text on one page. Image-only pages have empty text. */
data class ExtractionPage(
    /** The one-based position of the page in the PDF. */
    val pageNumber: Int,
    /** The UTF-8 text extracted from the page. */
    val text: String,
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
)

/** The extractions operations of core's C API. Each fails with a [ContractException]. */
object Extractions {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Read saved extractions for an asset, latest first.
     * Uses the project's saved documents, so the asset bytes need not be available on this device.
     * An asset with no saved results returns an empty list. A project that does not exist is not found.
     */
    external fun listAssetExtractions(
        contextHandle: Long,
        projectId: String,
        assetId: String,
    ): List<Extraction>
}
