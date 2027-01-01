package team.holder.android.resource

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.core.content.ContextCompat

internal const val CAMERA_REFUSED = "Holder may not use the camera. You can allow it in Android's settings."

/**
 * Takes a photo with the phone's camera app. That app needs no permission of ours, but because
 * Holder's manifest asks for the camera (to scan the code that adds this phone), Android refuses
 * to open it until the person has allowed it.
 */
@Composable
internal fun rememberPhotoTaker(
    allowed: (Context) -> Boolean = {
        ContextCompat.checkSelfPermission(it, Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED
    },
    onRefused: () -> Unit,
    onPhoto: (Uri) -> Unit,
): () -> Unit {
    val context = LocalContext.current
    var pending by remember { mutableStateOf<Uri?>(null) }
    val camera = rememberLauncherForActivityResult(ActivityResultContracts.TakePicture()) { taken ->
        if (taken) pending?.let(onPhoto)
        pending = null
    }
    fun take() {
        val uri = createCameraCaptureUri(context)
        pending = uri
        camera.launch(uri)
    }
    val permission = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
        if (granted) take() else onRefused()
    }
    return { if (allowed(context)) take() else permission.launch(Manifest.permission.CAMERA) }
}
