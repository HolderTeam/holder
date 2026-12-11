package team.holder.android.resource

import android.content.Context
import java.io.File
import team.holder.android.HolderAsset
import team.holder.android.HolderNative
import team.holder.android.contract.ContractException
import team.holder.android.contract.DocumentRevision
import team.holder.android.contract.Extraction
import team.holder.android.contract.ExtractionSource
import team.holder.android.contract.Extractions
import team.holder.android.contract.History
import team.holder.android.contract.Resources
import team.holder.android.contract.Translation

internal fun loadPdfFile(context: Context, asset: HolderAsset): File {
    require(asset.plaintextSha256.length == 64 && asset.plaintextSha256.all { it in '0'..'9' || it in 'a'..'f' })
    val cache = context.cacheDir.resolve("resource-pdfs").apply { mkdirs() }
    val file = cache.resolve(asset.plaintextSha256 + ".pdf")
    if (file.isFile && file.length() == asset.byteSize) return file
    var failure: Exception? = null
    for (placement in asset.placements) {
        try {
            HolderNative.retrieveAsset(asset.resourceId, asset.assetId, placement.placementId, file.absolutePath)
            return file
        } catch (error: Exception) {
            failure = error
        }
    }
    throw failure ?: IllegalStateException("No stored copy of this PDF is available")
}

internal data class PdfSavedContent(val extraction: Extraction?, val translations: List<Translation>)

internal fun readSavedPdfDocuments(contextHandle: Long, projectId: String, asset: HolderAsset): PdfSavedContent {
    val source = ExtractionSource(asset.resourceId, asset.assetId, asset.plaintextSha256)
    val extractions = Extractions.listAssetExtractions(contextHandle, projectId, asset.assetId)
        .filter { it.source == source }
    val matchingRevisions = mutableMapOf<DocumentRevision, Boolean>()
    val translations = Resources.listResources(contextHandle, projectId)
        .filter { it.type == "holder.translation" }
        .mapNotNull { resource ->
            try {
                val translation = Extractions.getTranslation(contextHandle, projectId, resource.resourceId)
                val revision = translation.source
                // The pinned revision identifies the source even if the extraction was
                // updated or deleted after the translation was saved.
                val matches = matchingRevisions.getOrPut(revision) {
                    val snapshot = History.getResourceHistorySnapshot(
                        contextHandle, projectId, revision.resourceId, revision.revisionOid,
                    ).snapshot
                    val metadata = snapshot?.metadata.orEmpty()
                    snapshot?.type == "extraction" &&
                        metadata["extraction.source.resource_id"]?.singleOrNull() == source.resourceId &&
                        metadata["extraction.source.asset_id"]?.singleOrNull() == source.assetId &&
                        metadata["extraction.source.plaintext_sha256"]?.singleOrNull() == source.plaintextSha256
                }
                translation.takeIf { matches }
            } catch (_: ContractException) {
                // A missing revision or unreadable translation must not hide other saved text.
                null
            }
        }
    return PdfSavedContent(extractions.firstOrNull(), translations)
}
