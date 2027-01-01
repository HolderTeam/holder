package team.holder.android

import android.net.Uri
import androidx.activity.ComponentActivity
import androidx.activity.compose.LocalActivityResultRegistryOwner
import androidx.activity.result.ActivityResultRegistry
import androidx.activity.result.ActivityResultRegistryOwner
import androidx.activity.result.contract.ActivityResultContract
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.core.app.ActivityOptionsCompat
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.resource.rememberPhotoTaker

/** Android doesn't open the camera app before the person allowed Holder the camera. */
@RunWith(AndroidJUnit4::class)
class PhotoTakerTest {
    @get:Rule
    val compose = createAndroidComposeRule<ComponentActivity>()

    private val photos = mutableListOf<Uri>()
    private var refused = 0
    private lateinit var take: () -> Unit

    /** Answers in place of Android, and notes what it was asked. */
    private inner class Phone(val allows: Boolean) : ActivityResultRegistry(), ActivityResultRegistryOwner {
        val asked = mutableListOf<String>()
        override val activityResultRegistry get() = this
        override fun <I, O> onLaunch(
            requestCode: Int,
            contract: ActivityResultContract<I, O>,
            input: I,
            options: ActivityOptionsCompat?,
        ) {
            asked += if (contract is ActivityResultContracts.RequestPermission) "permission" else "camera"
            dispatchResult(requestCode, if (asked.last() == "permission") allows else true)
        }
    }

    private fun tap(phone: Phone, allowed: Boolean): List<String> {
        compose.setContent {
            CompositionLocalProvider(LocalActivityResultRegistryOwner provides phone) {
                take = rememberPhotoTaker({ allowed }, onRefused = { refused++ }) { photos += it }
            }
        }
        compose.runOnIdle { take() }
        compose.waitForIdle()
        return phone.asked
    }

    @Test
    fun asksFirst_thenTakesThePhoto() {
        assertEquals(listOf("permission", "camera"), tap(Phone(allows = true), allowed = false))
        assertEquals(1, photos.size)
        assertEquals(0, refused)
    }

    @Test
    fun saysSo_whenRefused() {
        assertEquals(listOf("permission"), tap(Phone(allows = false), allowed = false))
        assertTrue(photos.isEmpty())
        assertEquals(1, refused)
    }

    @Test
    fun doesNotAskAgain() {
        assertEquals(listOf("camera"), tap(Phone(allows = true), allowed = true))
        assertEquals(1, photos.size)
    }
}
