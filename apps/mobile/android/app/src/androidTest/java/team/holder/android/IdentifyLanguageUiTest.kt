package team.holder.android

import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.junit4.StateRestorationTester
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.nio.file.Files
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.ui.screens.CardViewScreen

@RunWith(AndroidJUnit4::class)
class IdentifyLanguageUiTest {
    @get:Rule
    val composeRule = holderComposeRule()

    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private var previous: Boolean? = null
    private lateinit var dataDir: File

    @Before
    fun setUp() {
        previous = runBlocking { OnDeviceMlKit.allowed(context).first() }
        dataDir = Files.createTempDirectory(context.cacheDir.toPath(), "identify-language-").toFile()
        pinTestStore(dataDir)
        HolderNative.close()
        HolderNative.initialize(
            context = context,
            dataDir = dataDir,
            schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() },
        )
    }

    @After
    fun tearDown() {
        runBlocking { OnDeviceMlKit.setAllowed(context, previous) }
        HolderNative.close()
        dataDir.deleteRecursively()
        unpinTestStore()
    }

    private val restoration by lazy { StateRestorationTester(composeRule) }

    private fun showCard(markdown: String) {
        val project = HolderNative.createProject("Language project")
        val card = HolderNative.createCard(project.projectId, "Le marché", markdown)
        restoration.setContent {
            CardViewScreen(
                cardId = card.cardId,
                projectId = project.projectId,
                cardTitle = "Le marché",
                refreshKey = Unit,
                focusMode = false,
                onExitFocusMode = {},
                onEditRequested = {},
                onNavigateToCard = { _, _ -> },
                onNavigateToTag = {},
                onCardCreated = { _, _, _ -> },
                onDeleted = {},
                onBack = {},
            )
        }
        composeRule.waitUntil(15_000) {
            composeRule.onAllNodesWithText("pommes", substring = true).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithContentDescription("More options").performClick()
    }

    @Test
    fun cardMenuNamesTheLanguage() {
        runBlocking { OnDeviceMlKit.setAllowed(context, true) }
        showCard(FRENCH)
        composeRule.onNodeWithText("Identify language").performClick()
        composeRule.waitUntil(15_000) { composeRule.onAllNodesWithText("French").fetchSemanticsNodes().isNotEmpty() }
        composeRule.onNodeWithText("French").assertIsDisplayed()
    }

    @Test
    fun strictPrivacyHidesTheAction() {
        runBlocking { OnDeviceMlKit.setAllowed(context, false) }
        showCard("# Le marché\n\nNous avons acheté des pommes.")
        composeRule.onNodeWithText("Delete").assertIsDisplayed()
        composeRule.onAllNodesWithText("Identify language").assertCountEquals(0)
    }

    @Test
    fun resultSurvivesRotation() {
        runBlocking { OnDeviceMlKit.setAllowed(context, true) }
        showCard(FRENCH)
        composeRule.onNodeWithText("Identify language").performClick()
        composeRule.waitUntil(15_000) { composeRule.onAllNodesWithText("French").fetchSemanticsNodes().isNotEmpty() }
        restoration.emulateSavedInstanceStateRestore()
        composeRule.waitUntil(15_000) { composeRule.onAllNodesWithText("French").fetchSemanticsNodes().isNotEmpty() }
        composeRule.onNodeWithText("OK").performClick()
        composeRule.onAllNodesWithText("French").assertCountEquals(0)
    }

    @Test
    fun requestBeforeTheChoiceSurvivesRotation() {
        runBlocking { OnDeviceMlKit.setAllowed(context, null) }
        showCard(FRENCH)
        composeRule.onNodeWithText("Identify language").performClick()
        composeRule.waitUntil(5_000) { runBlocking { OnDeviceMlKit.choicePending(context).first() } }
        restoration.emulateSavedInstanceStateRestore()
        runBlocking { OnDeviceMlKit.setAllowed(context, true) }
        composeRule.waitUntil(15_000) { composeRule.onAllNodesWithText("French").fetchSemanticsNodes().isNotEmpty() }
    }

    @Test
    fun unsetAsksOnceThenAnswersAfterTheChoice() {
        runBlocking { OnDeviceMlKit.setAllowed(context, null) }
        showCard(FRENCH)
        composeRule.onNodeWithText("Identify language").performClick()
        composeRule.waitUntil(5_000) { runBlocking { OnDeviceMlKit.choicePending(context).first() } }
        composeRule.onAllNodesWithText("French").assertCountEquals(0)
        // The app's prompt would record this; the action the user asked for then carries on.
        runBlocking { OnDeviceMlKit.setAllowed(context, true) }
        composeRule.waitUntil(15_000) { composeRule.onAllNodesWithText("French").fetchSemanticsNodes().isNotEmpty() }
        assertTrue(!runBlocking { OnDeviceMlKit.choicePending(context).first() })
    }
}

private const val FRENCH =
    "# Le marché\n\nNous avons acheté des pommes et du pain ce matin, puis nous sommes rentrés à la maison."
