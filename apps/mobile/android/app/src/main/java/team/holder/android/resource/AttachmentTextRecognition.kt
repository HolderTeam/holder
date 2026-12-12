package team.holder.android.resource

import android.content.Context
import android.graphics.Bitmap
import android.graphics.ImageDecoder
import com.google.mlkit.common.MlKit
import com.google.mlkit.vision.common.InputImage
import com.google.mlkit.vision.text.TextRecognition
import com.google.mlkit.vision.text.latin.TextRecognizerOptions
import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.tasks.await
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderSettings

private const val MAX_IMAGE_DIMENSION = 3072

internal fun supportsAttachmentTextRecognition(mediaType: String): Boolean =
    mediaType == "image/jpeg" || mediaType == "image/png"

private suspend fun checkRecognitionAllowed(context: Context) {
    check(!HolderSettings.strictPrivacyMode(context).first()) { "Strict Privacy Mode disables image text recognition." }
}

// The manifest disables ML Kit's startup provider. Manual initialization is process-wide.
private object ImageRecognitionRuntime {
    private var initialized = false

    @Synchronized
    fun initialize(context: Context) {
        if (initialized) return
        MlKit.initialize(context.applicationContext)
        initialized = true
    }
}

internal suspend fun recognizeImageAttachment(context: Context, projectId: String, resourceId: String): String {
    checkRecognitionAllowed(context)
    val bitmap = withContext(Dispatchers.IO) {
        val asset = HolderNative.getResource(projectId, resourceId).assets.firstOrNull()
            ?: error("This attachment has no image.")
        require(supportsAttachmentTextRecognition(asset.mediaType))
        val file = File.createTempFile("holder-ocr-", ".image", context.cacheDir)
        try {
            var lastFailure: Exception? = null
            for (placement in asset.placements) {
                ensureActive()
                try {
                    HolderNative.retrieveAsset(resourceId, asset.assetId, placement.placementId, file.absolutePath)
                    return@withContext ImageDecoder.decodeBitmap(ImageDecoder.createSource(file)) { decoder, info, _ ->
                        decoder.allocator = ImageDecoder.ALLOCATOR_SOFTWARE
                        val longestSide = maxOf(info.size.width, info.size.height)
                        if (longestSide > MAX_IMAGE_DIMENSION) {
                            val scale = MAX_IMAGE_DIMENSION.toDouble() / longestSide
                            decoder.setTargetSize(
                                (info.size.width * scale).toInt().coerceAtLeast(1),
                                (info.size.height * scale).toInt().coerceAtLeast(1),
                            )
                        }
                    }
                } catch (error: Exception) {
                    ensureActive()
                    lastFailure = error
                }
            }
            throw lastFailure ?: IllegalStateException("No stored copy of this image is available.")
        } finally {
            file.delete()
        }
    }
    return recognizeAttachmentText(context, bitmap)
}

private suspend fun recognizeAttachmentText(context: Context, bitmap: Bitmap): String = withContext(Dispatchers.Default) {
    // Retrieving the image may have taken time. Recheck before starting the SDK.
    checkRecognitionAllowed(context)
    ImageRecognitionRuntime.initialize(context)
    val recognizer = TextRecognition.getClient(TextRecognizerOptions.DEFAULT_OPTIONS)
    try {
        // ImageDecoder applies the attachment's encoded orientation when decoding.
        recognizer.process(InputImage.fromBitmap(bitmap, 0)).await().text
    } finally {
        recognizer.close()
    }
}
