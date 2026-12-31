package team.holder.android.ui

import androidx.camera.compose.CameraXViewfinder
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
import androidx.camera.core.Preview
import androidx.camera.core.SurfaceRequest
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.lifecycle.awaitInstance
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.lifecycle.compose.LocalLifecycleOwner
import com.google.zxing.BinaryBitmap
import com.google.zxing.DecodeHintType
import com.google.zxing.PlanarYUVLuminanceSource
import com.google.zxing.ReaderException
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.qrcode.QRCodeReader
import java.util.concurrent.Executors
import kotlin.coroutines.cancellation.CancellationException
import kotlinx.coroutines.awaitCancellation

/** The text of the QR code in a picture, or null without one that can be read. [luma] is how light
 * each pixel is, in rows of [rowStride]. Uses no network. */
internal fun readQrCode(luma: ByteArray, rowStride: Int, width: Int, height: Int): String? {
    val picture = PlanarYUVLuminanceSource(luma, rowStride, height, 0, 0, width, height, false)
    return try {
        QRCodeReader().decode(BinaryBitmap(HybridBinarizer(picture)), mapOf(DecodeHintType.TRY_HARDER to true)).text
    } catch (_: ReaderException) {
        null
    }
}

private fun ImageProxy.readQrCode(): String? {
    val plane = planes[0]
    val luma = ByteArray(plane.buffer.remaining()).also { plane.buffer.get(it) }
    // The last row can come without its padding.
    val full = if (luma.size < plane.rowStride * height) luma.copyOf(plane.rowStride * height) else luma
    return readQrCode(full, plane.rowStride, width, height)
}

/** What the camera sees, and the text of each QR code in it, on the main thread. Needs the camera
 * permission. No picture is kept or sent anywhere. */
@Composable
fun QrScanner(onCode: (String) -> Unit, onFailed: (String) -> Unit, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val owner = LocalLifecycleOwner.current
    val code by rememberUpdatedState(onCode)
    val failed by rememberUpdatedState(onFailed)
    var request by remember { mutableStateOf<SurfaceRequest?>(null) }
    LaunchedEffect(owner) {
        val worker = Executors.newSingleThreadExecutor()
        var camera: ProcessCameraProvider? = null
        try {
            camera = ProcessCameraProvider.awaitInstance(context)
            val preview = Preview.Builder().build().apply { setSurfaceProvider { request = it } }
            // A code with a server's key in it has many small squares.
            val size = ResolutionSelector.Builder().setResolutionStrategy(
                ResolutionStrategy(android.util.Size(1920, 1080), ResolutionStrategy.FALLBACK_RULE_CLOSEST_LOWER_THEN_HIGHER),
            ).build()
            val reading = ImageAnalysis.Builder().setResolutionSelector(size).build()
            reading.setAnalyzer(worker) { picture ->
                val text = picture.use { it.readQrCode() }
                if (text != null) context.mainExecutor.execute { code(text) }
            }
            val which = if (camera.hasCamera(CameraSelector.DEFAULT_BACK_CAMERA)) {
                CameraSelector.DEFAULT_BACK_CAMERA
            } else {
                CameraSelector.DEFAULT_FRONT_CAMERA
            }
            camera.bindToLifecycle(owner, which, preview, reading)
            awaitCancellation()
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            failed(error.message ?: error::class.java.simpleName)
        } finally {
            camera?.unbindAll()
            worker.shutdown()
        }
    }
    request?.let { CameraXViewfinder(surfaceRequest = it, modifier = modifier) }
}
