package team.holder.android

import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.ui.screens.LanguagesSettingsScreen
import team.holder.android.ui.screens.TranslationLanguagesScreen

@RunWith(AndroidJUnit4::class)
class TranslationLanguagesUiTest {
    @get:Rule
    val composeRule = holderComposeRule()

    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private var previous: Boolean? = null

    @Before
    fun setUp() {
        previous = runBlocking { OnDeviceMlKit.allowed(context).first() }
    }

    @After
    fun tearDown() {
        runBlocking { OnDeviceMlKit.setAllowed(context, previous) }
    }

    private fun awaitText(text: String) = composeRule.waitUntil(15_000) {
        composeRule.onAllNodesWithText(text).fetchSemanticsNodes().isNotEmpty()
    }

    @Test
    fun languagesScreen_opensTranslationUnderRecommended() {
        runBlocking { OnDeviceMlKit.setAllowed(context, true) }
        var opened = 0
        composeRule.setContent { LanguagesSettingsScreen(onBack = {}, onTranslationClick = { opened++ }) }
        awaitText("Download languages to translate on this device")
        composeRule.onNodeWithText("Translation").performClick()
        composeRule.runOnIdle { assertEquals(1, opened) }
    }

    @Test
    fun languagesScreen_underStrictPrivacy_saysTranslationIsOff() {
        runBlocking { OnDeviceMlKit.setAllowed(context, false) }
        var opened = 0
        composeRule.setContent { LanguagesSettingsScreen(onBack = {}, onTranslationClick = { opened++ }) }
        awaitText("Off under Strict Privacy")
        composeRule.onNodeWithText("Translation").performClick()
        composeRule.runOnIdle { assertEquals(0, opened) }
    }

    @Test
    fun languagesScreen_beforeTheChoice_asksOnceThenOpensTranslation() {
        runBlocking { OnDeviceMlKit.setAllowed(context, null) }
        var opened = 0
        composeRule.setContent { LanguagesSettingsScreen(onBack = {}, onTranslationClick = { opened++ }) }
        awaitText("Translation")
        composeRule.onNodeWithText("Translation").performClick()
        composeRule.waitUntil(15_000) { runBlocking { OnDeviceMlKit.choicePending(context).first() } }
        composeRule.runOnIdle { assertEquals(0, opened) }
        runBlocking { OnDeviceMlKit.setAllowed(context, true) }
        composeRule.waitUntil(15_000) { opened == 1 }
    }

    @Test
    fun languagesScreen_showsEnglishBuiltInAndOthersToDownload() {
        runBlocking { OnDeviceMlKit.setAllowed(context, true) }
        composeRule.setContent { TranslationLanguagesScreen(onBack = {}) }
        awaitText("Built in")
        composeRule.onNodeWithText("English").assertExists()
        // English can't be deleted; another language offers its download or its deletion.
        assertTrue(composeRule.onAllNodesWithText("Download").fetchSemanticsNodes().isNotEmpty())
    }

    @Test
    fun languagesScreen_underStrictPrivacy_listsNothingToDownload() {
        runBlocking { OnDeviceMlKit.setAllowed(context, false) }
        composeRule.setContent { TranslationLanguagesScreen(onBack = {}) }
        awaitText("Strict Privacy turns off ML Kit, including translation.")
        composeRule.onAllNodesWithText("Download").assertCountEquals(0)
        composeRule.onAllNodesWithText("English").assertCountEquals(0)
    }
}
