package team.holder.android.resource

import android.content.Context
import android.os.Build
import androidx.work.CoroutineWorker
import androidx.work.ExistingWorkPolicy
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.WorkInfo
import androidx.work.WorkManager
import androidx.work.WorkerParameters
import androidx.work.workDataOf
import java.io.File
import java.util.UUID
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import team.holder.android.HolderAsset
import team.holder.android.HolderNative
import team.holder.android.OnDeviceMlKit
import team.holder.android.contract.AutomaticExtraction
import team.holder.android.contract.DeferredPdfOcr
import team.holder.android.contract.ExtractionPage
import team.holder.android.contract.ExtractionProvenance
import team.holder.android.contract.ExtractionSource
import team.holder.android.contract.OcrPage
import team.holder.android.contract.OcrProvenance

private const val PDF = "application/pdf"
private const val RECOGNIZER = "ML Kit Latin 16.0.1"
private const val TRANSLATING = "translating"
private val indexing = Mutex()

private fun indexKey(project: String, resource: String, id: String, hash: String) =
    "index:$project:$resource:$id:$hash"

internal enum class AttachmentIndexStage { Reading, Translating }

internal fun attachmentIndexStage(context: Context, projectId: String, asset: HolderAsset) =
    WorkManager.getInstance(context)
        .getWorkInfosForUniqueWorkFlow(indexKey(projectId, asset.resourceId, asset.assetId, asset.plaintextSha256))
        .map { work ->
            work.firstOrNull {
                it.state == WorkInfo.State.RUNNING && AttachmentIndexWorker::class.java.name in it.tags
            }?.let {
                if (it.progress.getBoolean(TRANSLATING, false)) AttachmentIndexStage.Translating
                else AttachmentIndexStage.Reading
            }
        }

private fun stagingFile(context: Context, key: String) =
    File(context.cacheDir, "attachment-index-${UUID.nameUUIDFromBytes(key.toByteArray())}")

/** Called only after the import succeeded. Keep the local bytes for the worker so indexing
 * normally needs neither a second transfer nor a connection to the storage provider. */
internal suspend fun queueAttachmentIndex(
    context: Context,
    projectId: String,
    asset: HolderAsset,
    staged: File? = null,
) {
    if (asset.mediaType != PDF && !supportsAttachmentTextRecognition(asset.mediaType)) return
    val allowed = OnDeviceMlKit.allowed(context).first()
    if (allowed == false && (asset.mediaType != PDF || !supportsEmbeddedPdfText())) return
    val saved = HolderNative.readAttachmentExtraction(projectId, asset)
    if (saved != null &&
        !(asset.mediaType == PDF && allowed != false && HolderNative.deferredPdfOcr(projectId, asset.source()).revision != null) &&
        !attachmentTranslationPending(context, projectId, saved.extractionId)
    ) return
    OnDeviceMlKit.requestChoice(context)
    val key = indexKey(projectId, asset.resourceId, asset.assetId, asset.plaintextSha256)
    val work = OneTimeWorkRequestBuilder<AttachmentIndexWorker>()
        .setInputData(workDataOf(
            "project" to projectId,
            "resource" to asset.resourceId,
            "asset" to asset.assetId,
            "hash" to asset.plaintextSha256,
        ))
        .build()
    enqueueWithStagedAttachment(staged, stagingFile(context, key)) {
        WorkManager.getInstance(context)
            .beginUniqueWork(key, ExistingWorkPolicy.KEEP, OneTimeWorkRequestBuilder<AttachmentPrivacyWorker>().build())
            .then(work)
            .enqueue()
            .result.get()
    }
}

// Serialize the handoff so a second request for the same asset cannot adopt a
// file while the first enqueue can still fail and remove it.
@Synchronized
internal fun enqueueWithStagedAttachment(staged: File?, destination: File, enqueue: () -> Unit) {
    val moved = staged != null && !destination.exists() && staged.renameTo(destination)
    try {
        enqueue()
    } catch (failure: Throwable) {
        // The importer cleans up the original path. Only a successful move
        // gives this request ownership of the worker's cache file.
        if (moved) destination.delete()
        throw failure
    }
}

/** Consent may take arbitrarily long. Give it a separate WorkManager retry budget. */
class AttachmentPrivacyWorker(context: Context, params: WorkerParameters) : CoroutineWorker(context, params) {
    override suspend fun doWork(): Result {
        val choice = withTimeoutOrNull(90_000) {
            OnDeviceMlKit.awaitChoice(applicationContext)
        }
        return if (choice == null) Result.retry() else Result.success()
    }
}

class AttachmentIndexWorker(context: Context, params: WorkerParameters) : CoroutineWorker(context, params) {
    override suspend fun doWork(): Result = HolderNative.asWorker {
        withContext(Dispatchers.IO) {
            val project = requireNotNull(inputData.getString("project"))
            val resource = requireNotNull(inputData.getString("resource"))
            val id = requireNotNull(inputData.getString("asset"))
            val hash = requireNotNull(inputData.getString("hash"))
            val context = applicationContext
            val file = stagingFile(context, indexKey(project, resource, id, hash))
            val result = try {
                // Bound memory use to a single decoded image or rendered page at a time.
                indexing.withLock {
                    HolderNative.initialize(
                        context, File(context.filesDir, "holder"),
                        context.assets.open("schema.sql").bufferedReader().use { it.readText() },
                    )
                    val asset = HolderNative.getResource(project, resource).assets.firstOrNull {
                        it.assetId == id && it.plaintextSha256 == hash
                    }
                    if (asset != null) indexAttachment(context, project, asset, file)
                    asset
                }?.let { asset ->
                    // Translating needs no page images, so it runs outside the lock.
                    if (asset.mediaType == PDF) setProgress(workDataOf(TRANSLATING to true))
                    translateAttachment(context, project, asset)
                }
                Result.success()
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                // The next attempt can still index offline using the staged bytes.
                if (runAttemptCount < 2) return@withContext Result.retry()
                Result.failure()
            }
            file.delete()
            result
        }
    }
}

internal suspend fun retrieveForRecognition(asset: HolderAsset, file: File) {
    var failure: Exception? = null
    for (placement in asset.placements) {
        currentCoroutineContext().ensureActive()
        try {
            HolderNative.retrieveAsset(asset.resourceId, asset.assetId, placement.placementId, file.absolutePath)
            return
        } catch (error: Exception) {
            failure = error
        }
    }
    throw failure ?: IllegalStateException("No stored copy of this attachment is available.")
}

internal suspend fun indexAttachment(context: Context, project: String, asset: HolderAsset, file: File) {
    val pdf = asset.mediaType == PDF
    val recognize = OnDeviceMlKit.allowed(context).first() == true
    val source = asset.source()
    val saved = HolderNative.readAttachmentExtraction(project, asset)
    val pending = if (pdf && recognize && saved != null) HolderNative.deferredPdfOcr(project, source) else null
    if (saved != null && pending?.revision == null) return
    if (!recognize && !(pdf && supportsEmbeddedPdfText())) return
    if (!file.isFile || file.length() != asset.byteSize) retrieveForRecognition(asset, file)
    val result = if (pdf) {
        withPdfDocument(context, file, extractText = pending == null) { document ->
            extractPages(source, document.pageCount, recognize, document::embeddedText, pending) { page ->
                recognizeAttachmentText(context, document.render(page))
            }?.copy(pageLayoutTitle = document.firstPageTitle)
        }
    } else {
        require(supportsAttachmentTextRecognition(asset.mediaType))
        extractPages(source, 1, recognize, embeddedText = null) {
            recognizeAttachmentText(context, decodeAttachmentImage(file))
        }
    }
    if (result != null) HolderNative.saveAutomaticExtraction(project, result)
}

private fun HolderAsset.source() = ExtractionSource(resourceId, assetId, plaintextSha256)

internal suspend fun extractPages(
    source: ExtractionSource,
    pageCount: Int,
    allowRecognition: Boolean,
    embeddedText: (suspend (Int) -> String)?,
    pending: DeferredPdfOcr? = null,
    recognize: suspend (Int) -> String,
): AutomaticExtraction? {
    val pages = mutableListOf<ExtractionPage>()
    val recognized = mutableListOf<OcrPage>()
    val pendingPages = pending?.pages?.map { it.pageNumber }?.toSet()
    var characters = 0
    for (page in 1..pageCount) {
        currentCoroutineContext().ensureActive()
        var text = if (pendingPages == null) embeddedText?.invoke(page).orEmpty() else ""
        if (allowRecognition && (pendingPages?.contains(page) ?: text.isBlank())) {
            text = recognize(page)
            if (text.isNotBlank()) recognized.add(OcrPage(page))
        }
        characters += text.length
        require(characters <= 4 * 1024 * 1024) { "Attachment text is too large" }
        pages.add(ExtractionPage(page, text))
    }
    if (pending == null && pages.none { it.text.isNotBlank() }) return null
    val provenance = if (embeddedText == null) {
        ExtractionProvenance("image_ocr", "ML Kit", RECOGNIZER, "reading_order")
    } else {
        ExtractionProvenance("pdf_embedded_text", "PdfRenderer", "Android API ${Build.VERSION.SDK_INT}", "reading_order")
    }
    return AutomaticExtraction(
        source, provenance, pages,
        if (recognized.isEmpty()) null else OcrProvenance(RECOGNIZER, "Latin", recognized),
        deferBlankPdfPages = embeddedText != null && !allowRecognition,
        baseRevision = pending?.revision,
    )
}
