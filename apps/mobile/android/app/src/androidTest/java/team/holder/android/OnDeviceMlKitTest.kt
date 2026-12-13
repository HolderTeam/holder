package team.holder.android

import android.graphics.Bitmap
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.language.LanguageEstimate
import team.holder.android.language.identifyLanguage
import team.holder.android.resource.recognizeAttachmentText

@RunWith(AndroidJUnit4::class)
class OnDeviceMlKitTest {
    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private var previous: Boolean? = null
    private val blank = Bitmap.createBitmap(32, 32, Bitmap.Config.ARGB_8888)

    @Before
    fun remember() = runBlocking { previous = OnDeviceMlKit.allowed(context).first() }

    @After
    fun restore() = runBlocking { OnDeviceMlKit.setAllowed(context, previous) }

    private fun refused(block: suspend () -> Unit) = runBlocking {
        runCatching { block() }.exceptionOrNull() is OnDeviceMlKit.NotAllowedException
    }

    @Test
    fun oneChoiceCoversEveryFeatureAndIsAskedOnce() = runBlocking {
        OnDeviceMlKit.setAllowed(context, null)
        assertTrue(refused { identifyLanguage(context, "Le chat dort.") })
        assertTrue(refused { recognizeAttachmentText(context, blank) })

        OnDeviceMlKit.requestChoice(context)
        assertTrue(OnDeviceMlKit.choicePending(context).first())
        OnDeviceMlKit.setAllowed(context, true)
        assertFalse(OnDeviceMlKit.choicePending(context).first())
        assertTrue(identifyLanguage(context, "Le chat dort sur le canapé.") is LanguageEstimate.Confident)
        assertEquals("", recognizeAttachmentText(context, blank).trim())

        // A later feature asking again must not bring the prompt back.
        OnDeviceMlKit.requestChoice(context)
        assertFalse(OnDeviceMlKit.choicePending(context).first())

        OnDeviceMlKit.setAllowed(context, false)
        OnDeviceMlKit.requestChoice(context)
        assertFalse(OnDeviceMlKit.choicePending(context).first())
        assertTrue(refused { identifyLanguage(context, "Le chat dort.") })
        assertTrue(refused { recognizeAttachmentText(context, blank) })
    }
}
