package team.holder.android.resource

import android.app.Service
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.ServiceConnection
import android.graphics.Bitmap
import android.graphics.Color
import android.graphics.Matrix
import android.graphics.pdf.PdfRenderer
import android.graphics.pdf.PdfRendererPreV
import android.graphics.pdf.content.PdfPageTextContent
import android.os.Build
import android.os.ext.SdkExtensions
import android.os.Bundle
import android.os.DeadObjectException
import android.os.Handler
import android.os.HandlerThread
import android.os.IBinder
import android.os.Looper
import android.os.Message
import android.os.Messenger
import android.os.ParcelFileDescriptor
import androidx.core.os.BundleCompat
import java.io.File
import java.util.concurrent.atomic.AtomicLong
import kotlin.math.roundToInt
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.selects.select
import kotlinx.coroutines.withTimeoutOrNull

private const val PDF_FILE = "file"
private const val DOCUMENT_ID = "document"
private const val PAGE_NUMBER = "page"
private const val PAGE_COUNT = "count"
private const val PAGE_IMAGE = "image"
private const val OPEN_DOCUMENT = 1
private const val RENDER_PAGE = 2
private const val CLOSE_DOCUMENT = 3
private const val READ_PAGE_TEXT = 4
private const val PAGE_TEXT = "text"
private const val LAYOUT_TITLE = "layout_title"

private fun hasPdfExtension() = Build.VERSION.SDK_INT >= 31 && Build.VERSION.SDK_INT < 35 &&
    SdkExtensions.getExtensionVersion(Build.VERSION_CODES.S) >= 13

internal fun supportsEmbeddedPdfText() = Build.VERSION.SDK_INT >= 35 || hasPdfExtension()

private const val MAX_PAGE_DIMENSION = 1600

private val documentIds = AtomicLong()

internal class PdfRendererDisconnectedException(cause: Throwable? = null) :
    IllegalStateException("PDF renderer disconnected", cause)

internal class PdfDocumentSession internal constructor(
    private val renderer: Messenger,
    private val disconnected: CompletableDeferred<PdfRendererDisconnectedException>,
) {
    private val documentId = documentIds.incrementAndGet()
    var pageCount: Int = 0
        private set
    var firstPageTitle: String? = null
        private set

    internal suspend fun open(file: File, extractText: Boolean) {
        val response = request(OPEN_DOCUMENT) { message ->
            message.data.putBoolean(PAGE_TEXT, extractText)
            ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY).use { descriptor ->
                message.data.putParcelable(PDF_FILE, descriptor)
                renderer.send(message)
            }
        }
        pageCount = response.getInt(PAGE_COUNT)
        check(pageCount > 0) { "Couldn't open PDF" }
    }

    suspend fun embeddedText(pageNumber: Int): String {
        if (!supportsEmbeddedPdfText()) return ""
        val response = request(READ_PAGE_TEXT) { message ->
            message.data.putInt(PAGE_NUMBER, pageNumber)
            renderer.send(message)
        }
        if (pageNumber == 1) firstPageTitle = response.getString(LAYOUT_TITLE)
        return checkNotNull(response.getString(PAGE_TEXT)) { "Couldn't read PDF page text" }
    }

    suspend fun render(pageNumber: Int): Bitmap {
        val response = request(RENDER_PAGE) { message ->
            message.data.putInt(PAGE_NUMBER, pageNumber)
            renderer.send(message)
        }
        return checkNotNull(BundleCompat.getParcelable(response, PAGE_IMAGE, Bitmap::class.java)) {
            "Couldn't render PDF page"
        }
    }

    suspend fun awaitDisconnect(): Nothing = throw disconnected.await()

    internal fun markDisconnected(error: PdfRendererDisconnectedException) {
        disconnected.complete(error)
    }

    internal fun close() {
        runCatching { renderer.send(message(CLOSE_DOCUMENT)) }
    }

    private fun message(operation: Int) = Message.obtain(null, operation).apply {
        data = Bundle().apply { putLong(DOCUMENT_ID, documentId) }
    }

    private suspend fun request(operation: Int, send: (Message) -> Unit): Bundle {
        if (disconnected.isCompleted) awaitDisconnect()
        val result = CompletableDeferred<Bundle>()
        val reply = Messenger(Handler(Looper.getMainLooper()) { response ->
            if (result.isActive) result.complete(response.data)
            true
        })
        return try {
            send(message(operation).apply { replyTo = reply })
            checkNotNull(withTimeoutOrNull(30_000) {
                select {
                    result.onAwait { it }
                    disconnected.onAwait { throw it }
                }
            }) { "PDF renderer timed out" }
        } catch (dead: DeadObjectException) {
            markDisconnected(PdfRendererDisconnectedException(dead))
            awaitDisconnect()
        } finally {
            result.cancel()
        }
    }
}

internal suspend fun <T> withPdfDocument(
    context: Context,
    file: File,
    extractText: Boolean = false,
    read: suspend (PdfDocumentSession) -> T,
): T {
    val ready = CompletableDeferred<Messenger>()
    val disconnected = CompletableDeferred<PdfRendererDisconnectedException>()
    val connection = object : ServiceConnection {
        override fun onServiceConnected(name: ComponentName, service: IBinder) {
            ready.complete(Messenger(service))
        }

        override fun onServiceDisconnected(name: ComponentName) {
            val error = PdfRendererDisconnectedException()
            ready.completeExceptionally(error)
            disconnected.complete(error)
        }

        override fun onBindingDied(name: ComponentName) = onServiceDisconnected(name)
        override fun onNullBinding(name: ComponentName) = onServiceDisconnected(name)
    }
    val bound = context.bindService(Intent(context, PdfPageRendererService::class.java), connection, Context.BIND_AUTO_CREATE)
    try {
        check(bound) { "Couldn't start PDF renderer" }
        val renderer = checkNotNull(withTimeoutOrNull(30_000) { ready.await() }) { "PDF renderer didn't start" }
        val session = PdfDocumentSession(renderer, disconnected)
        try {
            session.open(file, extractText)
            return read(session)
        } finally {
            session.close()
        }
    } finally {
        context.unbindService(connection)
    }
}

/** Runs the platform PDF parser in an isolated process and receives only read-only descriptors. */
class PdfPageRendererService : Service() {
    private val worker = HandlerThread("PdfPageRenderer")
    private val documents = mutableMapOf<Long, PdfRenderer>()
    // Android 12–14 expose text via a separate renderer on updated devices.
    // Keep it out of the normal viewer path and out of the app process.
    private val extensionReaders = mutableMapOf<Long, ExtensionReader>()
    private lateinit var requests: Handler

    override fun onCreate() {
        super.onCreate()
        worker.start()
        requests = Handler(worker.looper, ::handleRequest)
    }

    override fun onBind(intent: Intent): IBinder = Messenger(requests).binder

    private fun handleRequest(request: Message): Boolean {
        val data = request.data
        val id = data.getLong(DOCUMENT_ID)
        val result = Bundle()
        runCatching {
            when (request.what) {
                OPEN_DOCUMENT -> {
                    val descriptor = checkNotNull(BundleCompat.getParcelable(data, PDF_FILE, ParcelFileDescriptor::class.java))
                    val renderer = try {
                        if (data.getBoolean(PAGE_TEXT) && hasPdfExtension()) {
                            extensionReaders[id] = ExtensionReader(descriptor.dup())
                        }
                        PdfRenderer(descriptor)
                    } catch (error: Exception) {
                        descriptor.close()
                        throw error
                    }
                    documents.put(id, renderer)?.close()
                    result.putInt(PAGE_COUNT, renderer.pageCount)
                }
                RENDER_PAGE -> {
                    val renderer = checkNotNull(documents[id])
                    result.putParcelable(PAGE_IMAGE, renderPage(renderer, data.getInt(PAGE_NUMBER)))
                }
                READ_PAGE_TEXT -> {
                    val index = data.getInt(PAGE_NUMBER) - 1
                    val text = if (Build.VERSION.SDK_INT >= 35) {
                        checkNotNull(documents[id]).openPage(index).use { page ->
                            collectPageText(page.textContents, page.height, index, result)
                        }
                    } else {
                        checkNotNull(extensionReaders[id]).read(index, result)
                    }
                    // Leave headroom in Binder's shared transaction buffer.
                    require(text.length <= 128 * 1024)
                    result.putString(PAGE_TEXT, text)
                }
                CLOSE_DOCUMENT -> {
                    extensionReaders.remove(id)?.close()
                    documents.remove(id)?.close()
                }
            }
        }
        request.replyTo?.let { reply ->
            runCatching { reply.send(Message.obtain(null, request.what).apply { this.data = result }) }
        }
        return true
    }

    override fun onDestroy() {
        requests.post {
            documents.values.forEach { runCatching { it.close() } }
            documents.clear()
            extensionReaders.values.forEach { runCatching { it.close() } }
            extensionReaders.clear()
        }
        worker.quitSafely()
        super.onDestroy()
    }

    @androidx.annotation.RequiresExtension(extension = Build.VERSION_CODES.S, version = 13)
    private class ExtensionReader(descriptor: ParcelFileDescriptor) : AutoCloseable {
        private val renderer = try {
            PdfRendererPreV(descriptor)
        } catch (error: Exception) {
            descriptor.close()
            throw error
        }

        fun read(index: Int, result: Bundle) = renderer.openPage(index).use { page ->
            collectPageText(page.textContents, page.height, index, result)
        }

        override fun close() = renderer.close()
    }

    private fun renderPage(renderer: PdfRenderer, pageNumber: Int): Bitmap =
        renderer.openPage(pageNumber - 1).use { page ->
            val scale = MAX_PAGE_DIMENSION.toFloat() / maxOf(page.width, page.height)
            val width = (page.width * scale).roundToInt().coerceAtLeast(1)
            val height = (page.height * scale).roundToInt().coerceAtLeast(1)
            val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
            bitmap.eraseColor(Color.WHITE)
            val matrix = Matrix().apply { setScale(scale, scale) }
            page.render(bitmap, null, matrix, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY)
            bitmap
        }
}

private fun collectPageText(contents: List<PdfPageTextContent>, pageHeight: Int, index: Int, result: Bundle): String {
    if (index == 0) {
        val lines = contents.mapNotNull { block ->
            val first = block.bounds.firstOrNull() ?: return@mapNotNull null
            val text = block.text.trim()
            if (text.isBlank() || '\n' in text || text.length > 400) return@mapNotNull null
            Triple(text, first.top, first.height())
        }.filter { it.third > 0 }
        val heights = lines.map { it.third }.sorted()
        val median = heights.getOrNull(heights.size / 2) ?: 0f
        val minHeight = maxOf(12f, median * if (heights.size > 8) 1.2f else 0.9f)
        val title = lines.filter { it.second < pageHeight * 0.55f && it.third >= minHeight }
            .maxWithOrNull(compareBy<Triple<String, Float, Float>> { it.third }.thenBy { -it.second })
        result.putString(LAYOUT_TITLE, title?.first)
    }
    return contents.joinToString("\n") { it.text }
}
