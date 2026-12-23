package team.holder.android

import android.content.Context
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.ui.CardTags
import team.holder.android.ui.screens.ConnectionsScreen

/** Suggestions from a card's project's own tags and titles (#851), shown and accepted. */
@RunWith(AndroidJUnit4::class)
class SuggestionsUiTest {
    @get:Rule
    val composeRule = holderComposeRule()

    private lateinit var context: Context
    private lateinit var dataDir: File
    private lateinit var project: HolderProject

    // Suggestions come from the derived lane, which may count the project first.
    private val suggestionTimeoutMs = 20_000L

    @Before
    fun setUp() {
        context = InstrumentationRegistry.getInstrumentation().targetContext
        dataDir = Files.createTempDirectory(context.cacheDir.toPath(), "suggestions-").toFile()
        pinTestStore(dataDir)
        HolderNative.close()
        HolderNative.initialize(
            context = context,
            dataDir = dataDir,
            schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() },
        )
        project = HolderNative.createProject("Suggestions")
    }

    @After
    fun tearDown() {
        HolderNative.close()
        dataDir.deleteRecursively()
        unpinTestStore()
    }

    @Test
    fun mentionedHere_showsWhereTheCardIsMentionedAndLinksIt() {
        val garden = HolderNative.createCard(project.projectId, "Quartz Garden", "A place.")
        val card = HolderNative.createCard(project.projectId, "Walking", "We walked through the quartz garden at dawn.")

        composeRule.setContent {
            ConnectionsScreen(
                cardId = card.cardId,
                projectId = project.projectId,
                cardTitle = "Walking",
                refreshKey = 0,
                onAddConnection = {},
                onNavigateToCard = { _, _ -> },
                onBack = {},
            )
        }

        composeRule.waitUntil(suggestionTimeoutMs) {
            composeRule.onAllNodes(hasText("Mentioned here")).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithText("Quartz Garden").assertExists()
        composeRule.onNodeWithText("quartz garden", substring = true).assertExists()
        composeRule.onNodeWithText("Link").performClick()

        composeRule.waitUntil(suggestionTimeoutMs) {
            composeRule.onAllNodes(hasText("Mentioned here")).fetchSemanticsNodes().isEmpty()
        }
        val links = HolderNative.listCardLinks(project.projectId, card.cardId).outgoing
        assertEquals(listOf(garden.cardId), links.map { it.toCardId })
    }

    @Test
    fun addTag_suggestsTagsTheCardMentions() {
        // Five tags fill the project's row; worms, which the card mentions, is beyond them.
        HolderNative.createCard(project.projectId, "Tagged", "#apple #basil #carrot #daisy #endive #worms")
        val card = HolderNative.createCard(project.projectId, "Heap", "Feeding the worms today.")

        composeRule.setContent {
            CardTags(
                projectId = project.projectId,
                cardId = card.cardId,
                refreshKey = 0,
                onTagClick = {},
                onMessage = {},
            )
        }

        composeRule.onNodeWithText("Add tag").performClick()
        composeRule.waitUntil(suggestionTimeoutMs) {
            composeRule.onAllNodes(hasText("Suggested")).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithText("apple").assertExists()
        composeRule.onNodeWithText("worms").performClick()

        composeRule.waitUntil(suggestionTimeoutMs) {
            HolderNative.cardTags(project.projectId, card.cardId).tags == listOf("worms")
        }
    }
}
