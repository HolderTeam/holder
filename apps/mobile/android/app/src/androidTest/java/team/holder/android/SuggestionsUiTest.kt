package team.holder.android

import android.content.Context
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.hasScrollAction
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.performScrollToNode
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.test.swipeUp
import org.junit.Assert.assertTrue
import kotlinx.coroutines.MainScope
import kotlinx.coroutines.runBlocking
import team.holder.android.editor.CardAutosaver
import team.holder.android.editor.EditorRecoveryStore
import team.holder.android.editor.EditorSnapshot
import team.holder.android.editor.HolderCardWriter
import team.holder.android.ui.screens.loadMentions
import team.holder.android.ui.screens.readSameTitled
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.performImeAction
import androidx.compose.ui.test.performTextInput
import androidx.compose.runtime.saveable.SaverScope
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

    @Test
    fun addTag_suggestsTagsOfSimilarCardsAndSaysHowMany() {
        // Five tags on more cards fill the project's row, most used first; kitchen, which the card
        // never mentions, is beyond them.
        repeat(3) { HolderNative.createCard(project.projectId, "Tagged $it", "#apple #basil #carrot #daisy #endive") }
        listOf("Rye loaf", "White loaf").forEach {
            val loaf = HolderNative.createCard(project.projectId, it, "Knead the dough, then bake.")
            HolderNative.addCardTag(project.projectId, loaf.cardId, "kitchen")
        }
        val card = HolderNative.createCard(project.projectId, "Rolls", "Knead the dough and bake it.")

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
            composeRule.onAllNodes(hasText("kitchen · 2 similar cards")).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithText("kitchen · 2 similar cards").performClick()
        composeRule.waitUntil(suggestionTimeoutMs) {
            HolderNative.cardTags(project.projectId, card.cardId).tags == listOf("kitchen")
        }
    }

    @Test
    fun cardTags_showBothKindsAndRemoveOnlyThoseNotInTheText() {
        val text = "Turning the #heap.\n\n```\ncode"
        val card = HolderNative.createCard(project.projectId, "Heap", text)
        HolderNative.addCardTag(project.projectId, card.cardId, "worms")
        val messages = mutableListOf<String>()

        composeRule.setContent {
            CardTags(
                projectId = project.projectId,
                cardId = card.cardId,
                refreshKey = 0,
                onTagClick = {},
                onMessage = { messages += it },
                compact = true,
            )
        }

        composeRule.waitUntil(suggestionTimeoutMs) {
            composeRule.onAllNodes(hasText("worms")).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithText("heap").assertExists()
        composeRule.onNodeWithContentDescription("Remove heap", useUnmergedTree = true).assertDoesNotExist()
        composeRule.onNodeWithContentDescription("Remove worms", useUnmergedTree = true).performClick()
        composeRule.waitUntil(suggestionTimeoutMs) {
            composeRule.onAllNodes(hasText("worms")).fetchSemanticsNodes().isEmpty()
        }
        assertEquals(listOf("heap"), HolderNative.listCardTags(project.projectId, card.cardId))
        assertEquals(text, HolderNative.getCardContent(project.projectId, card.cardId))

        // Says why: a bad tag, or a card that can't be tagged.
        composeRule.onNodeWithContentDescription("Add tag").performClick()
        composeRule.onNode(hasSetTextAction()).performTextInput("two words")
        composeRule.onNode(hasSetTextAction()).performImeAction()
        composeRule.waitUntil(suggestionTimeoutMs) { messages.size == 1 }
        HolderNative.deleteCard(project.projectId, card.cardId)
        composeRule.onNodeWithContentDescription("Add tag").performClick()
        composeRule.onNode(hasSetTextAction()).performTextInput("soil")
        composeRule.onNode(hasSetTextAction()).performImeAction()
        composeRule.waitUntil(suggestionTimeoutMs) { messages.size == 2 }
        assertEquals(listOf("\"two words\" isn't a valid tag.", "Couldn't add \"soil\"."), messages)
    }

    @Test
    fun aCardWrittenFromATagsPage_isTaggedOutsideItsText() {
        var saved: Any? = null
        composeRule.setContent {
            saved = with(NewCardStart.Saver) { SaverScope { true }.save(NewCardStart(tag = "garden/roses")) }
        }
        val start = composeRule.runOnIdle { NewCardStart.Saver.restore(saved!!)!! }
        assertEquals("", start.content)

        // As the editor saves it.
        val dir = File(dataDir, "drafts")
        val saver = CardAutosaver(
            scope = MainScope(), writer = HolderCardWriter, store = EditorRecoveryStore(dir),
            projectId = project.projectId, parentCardId = null, initialCardId = null, initialSaved = null,
            newCardTag = start.tag,
        )
        saver.onEdited(EditorSnapshot("Pruning", "In winter.", blank = false, cursor = 0))
        assertTrue(runBlocking { saver.flush() })
        val cardId = saver.cardId!!

        assertEquals("In winter.", HolderNative.getCardContent(project.projectId, cardId))
        val tags = HolderNative.cardTags(project.projectId, cardId)
        assertEquals(listOf("garden/roses"), tags.tags)
        assertEquals(listOf("garden/roses"), tags.removable)
    }

    @Test
    fun mentionedHere_tellsSameTitledCardsApartAndClearsThePencil() {
        val places = HolderNative.createCard(project.projectId, "Places", "Where we go.")
        HolderNative.createCard(project.projectId, "Quartz Garden", "The rose garden.", places.cardId)
        HolderNative.createCard(project.projectId, "Quartz Garden", "The allotment, plot 14.", places.cardId)
        val others = listOf("Kings Park", "Swan River", "Bell Tower", "Perth Mint", "Cottesloe Beach", "Elizabeth Quay")
        others.forEach { HolderNative.createCard(project.projectId, it, "A place.") }
        val card = HolderNative.createCard(
            project.projectId, "Walk",
            "Elizabeth Quay, the Swan River, the Bell Tower, Kings Park, the Perth Mint, Cottesloe Beach, the Quartz Garden.",
        )

        composeRule.setContent {
            ConnectionsScreen(
                cardId = card.cardId,
                projectId = project.projectId,
                cardTitle = "Walk",
                refreshKey = 0,
                onAddConnection = {},
                onNavigateToCard = { _, _ -> },
                onBack = {},
            )
        }

        composeRule.waitUntil(suggestionTimeoutMs) {
            composeRule.onAllNodes(hasText("Mentioned here")).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNode(hasScrollAction()).performScrollToNode(hasText("Places · The allotment, plot 14."))
        composeRule.onNodeWithText("Places · The rose garden.").assertExists()

        // At the end of the list, the last Link sits clear of the pencil.
        repeat(4) { composeRule.onNode(hasScrollAction()).performTouchInput { swipeUp() } }
        composeRule.waitForIdle()
        val pencil = composeRule.onNodeWithContentDescription("Write a connected card").fetchSemanticsNode().boundsInRoot
        val lastLink = composeRule.onAllNodes(hasText("Link")).fetchSemanticsNodes().maxBy { it.boundsInRoot.bottom }
        assertTrue(
            "the last Link (${lastLink.boundsInRoot}) is under the pencil ($pencil)",
            lastLink.boundsInRoot.bottom <= pencil.top,
        )
    }

    @Test
    fun addTag_asksAgainAfterARefresh() {
        HolderNative.createCard(project.projectId, "Tagged", "#apple #basil #carrot #daisy #endive #worms #wasps")
        val card = HolderNative.createCard(project.projectId, "Heap", "Feeding the worms today.")
        var refreshKey by mutableStateOf(0)

        composeRule.setContent {
            CardTags(
                projectId = project.projectId,
                cardId = card.cardId,
                refreshKey = refreshKey,
                onTagClick = {},
                onMessage = {},
            )
        }

        composeRule.onNodeWithText("Add tag").performClick()
        composeRule.waitUntil(suggestionTimeoutMs) {
            composeRule.onAllNodes(hasText("worms")).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onAllNodes(hasText("wasps")).assertCountEquals(0)

        // As a sync would: the card changes, and the screen refreshes.
        HolderNative.updateCard(project.projectId, card.cardId, "Heap", "Feeding the worms and the wasps today.")
        composeRule.runOnIdle { refreshKey++ }
        composeRule.waitUntil(suggestionTimeoutMs) {
            composeRule.onAllNodes(hasText("wasps")).fetchSemanticsNodes().isNotEmpty()
        }
    }

    @Test
    fun mentionedHere_marksExactDuplicates() {
        val places = HolderNative.createCard(project.projectId, "Places", "Where we go.")
        repeat(2) { HolderNative.createCard(project.projectId, "Quartz Garden", "The rose garden.", places.cardId) }
        HolderNative.createCard(project.projectId, "Quartz Garden", "The allotment.", places.cardId)
        val card = HolderNative.createCard(project.projectId, "Walk", "We went to the Quartz Garden.")

        val mentions = runBlocking { loadMentions(project.projectId, card.cardId, "Walk", "en") }

        assertEquals(
            listOf("Places · The allotment.", "Places · The rose garden. (duplicate)", "Places · The rose garden. (duplicate)"),
            mentions.map { it.place }.sortedBy { it },
        )
    }

    @Test
    fun mentionedHere_leavesOutOnlyACardTrashedWhileReading() {
        val places = HolderNative.createCard(project.projectId, "Places", "Where we go.")
        val gone = HolderNative.createCard(project.projectId, "Quartz Garden", "The rose garden.", places.cardId)
        HolderNative.createCard(project.projectId, "Quartz Garden", "The allotment.", places.cardId)
        HolderNative.createCard(project.projectId, "Kings Park", "A park.")
        val card = HolderNative.createCard(project.projectId, "Walk", "The Quartz Garden, then Kings Park.")

        val mentions = runBlocking {
            loadMentions(project.projectId, card.cardId, "Walk", "en") { projectId, cardId ->
                if (cardId == gone.cardId) HolderNative.deleteCard(projectId, cardId)
                readSameTitled(projectId, cardId)
            }
        }

        assertEquals(setOf("Quartz Garden", "Kings Park"), mentions.map { it.title }.toSet())
        assertEquals(2, mentions.size)
        assertTrue(mentions.none { it.cardId == gone.cardId })
    }
}
