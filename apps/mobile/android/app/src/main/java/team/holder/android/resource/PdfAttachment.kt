package team.holder.android.resource

import android.content.Context
import java.io.File
import team.holder.android.HolderAsset
import team.holder.android.HolderNative
import team.holder.android.contract.ContractException
import team.holder.android.contract.Extraction
import team.holder.android.contract.ExtractionSource
import team.holder.android.contract.Extractions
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

internal fun readSavedAttachmentExtraction(contextHandle: Long, projectId: String, asset: HolderAsset): Extraction? {
    val source = ExtractionSource(asset.resourceId, asset.assetId, asset.plaintextSha256)
    return Extractions.listAssetExtractions(contextHandle, projectId, asset.assetId)
        .firstOrNull { it.source == source }
}

internal fun readSavedPdfTranslations(contextHandle: Long, projectId: String, asset: HolderAsset): List<Translation> {
    val source = ExtractionSource(asset.resourceId, asset.assetId, asset.plaintextSha256)
    return Extractions.listAssetTranslations(contextHandle, projectId, source).mapNotNull { reference ->
        try {
            Extractions.getTranslation(contextHandle, projectId, reference.resourceId)
        } catch (_: ContractException) {
            // A concurrently deleted or unreadable translation must not hide the rest.
            null
        }
    }
}
