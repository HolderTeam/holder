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
import android.os.Bundle
import android.os.Handler
import android.os.HandlerThread
import android.os.IBinder
import android.os.Looper
import android.os.Message
import android.os.Messenger
import android.os.ParcelFileDescriptor
import androidx.core.os.BundleCompat
import java.io.File
import kotlin.math.roundToInt
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.withTimeout

private const val PDF_FILE = "file"
private const val PAGE_NUMBER = "page"
private const val PAGE_COUNT = "count"
private const val PAGE_IMAGE = "image"
private const val RENDER_PAGE = 1
private const val MAX_PAGE_DIMENSION = 1600

internal data class RenderedPdfPage(val pageCount: Int, val bitmap: Bitmap?)

internal suspend fun renderPdfPage(context: Context, file: File, pageNumber: Int): RenderedPdfPage {
    val result = CompletableDeferred<RenderedPdfPage>()
    val reply = Messenger(Handler(Looper.getMainLooper()) { message ->
        val data = message.data
        val count = data.getInt(PAGE_COUNT)
        if (count > 0) {
            result.complete(RenderedPdfPage(count, BundleCompat.getParcelable(data, PAGE_IMAGE, Bitmap::class.java)))
        } else {
            result.completeExceptionally(IllegalStateException("Couldn't render PDF"))
        }
        true
    })
    val connection = object : ServiceConnection {
        override fun onServiceConnected(name: ComponentName, service: IBinder) {
            runCatching {
                ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY).use { descriptor ->
                    Messenger(service).send(Message.obtain(null, RENDER_PAGE).apply {
                        replyTo = reply
                        data = Bundle().apply {
                            putParcelable(PDF_FILE, descriptor)
                            putInt(PAGE_NUMBER, pageNumber)
                        }
                    })
                }
            }.onFailure { result.completeExceptionally(it) }
        }

        override fun onServiceDisconnected(name: ComponentName) {
            result.completeExceptionally(IllegalStateException("PDF renderer disconnected"))
        }

        override fun onBindingDied(name: ComponentName) = onServiceDisconnected(name)
        override fun onNullBinding(name: ComponentName) = onServiceDisconnected(name)
    }

    val bound = context.bindService(Intent(context, PdfPageRendererService::class.java), connection, Context.BIND_AUTO_CREATE)
    check(bound) { "Couldn't start PDF renderer" }
    return try {
        withTimeout(30_000) { result.await() }
    } finally {
        context.unbindService(connection)
    }
}

/** Runs the platform PDF parser in an isolated process and receives only a read-only descriptor. */
class PdfPageRendererService : Service() {
    private val worker = HandlerThread("PdfPageRenderer")

    override fun onCreate() {
        super.onCreate()
        worker.start()
    }

    override fun onBind(intent: Intent): IBinder = Messenger(Handler(worker.looper) { request ->
        if (request.what != RENDER_PAGE) return@Handler false
        val data = request.data
        val response = runCatching {
            val descriptor = BundleCompat.getParcelable(data, PDF_FILE, ParcelFileDescriptor::class.java)
                ?: error("No PDF descriptor")
            renderPage(descriptor, data.getInt(PAGE_NUMBER))
        }.getOrNull()
        val reply = Message.obtain(null, RENDER_PAGE).apply {
            this.data = Bundle().apply {
                response?.let {
                    putInt(PAGE_COUNT, it.pageCount)
                    putParcelable(PAGE_IMAGE, it.bitmap)
                }
            }
        }
        runCatching { request.replyTo.send(reply) }
        true
    }).binder

    override fun onDestroy() {
        worker.quitSafely()
        super.onDestroy()
    }

    private fun renderPage(descriptor: ParcelFileDescriptor, pageNumber: Int): RenderedPdfPage {
        val renderer = try {
            PdfRenderer(descriptor)
        } catch (error: Exception) {
            descriptor.close()
            throw error
        }
        renderer.use {
            val count = it.pageCount
            if (pageNumber !in 1..count) return RenderedPdfPage(count, null)
            it.openPage(pageNumber - 1).use { page ->
                val scale = MAX_PAGE_DIMENSION.toFloat() / maxOf(page.width, page.height)
                val width = (page.width * scale).roundToInt().coerceAtLeast(1)
                val height = (page.height * scale).roundToInt().coerceAtLeast(1)
                val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
                bitmap.eraseColor(Color.WHITE)
                val matrix = Matrix().apply { setScale(scale, scale) }
                page.render(bitmap, null, matrix, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY)
                return RenderedPdfPage(count, bitmap)
            }
        }
    }
}
