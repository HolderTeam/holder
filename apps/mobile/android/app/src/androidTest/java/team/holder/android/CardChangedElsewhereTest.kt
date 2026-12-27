package team.holder.android

import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.util.UUID
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.async
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.editor.CardText
import team.holder.android.editor.CardTextSaver
import team.holder.android.editor.HolderCardWriter
import team.holder.android.editor.StoredCard
import team.holder.android.ui.screens.CardViewScreen

/** Saving over a change made elsewhere, with the real core (issue #944). */
@RunWith(AndroidJUnit4::class)
class CardChangedElsewhereTest {
    @get:Rule
    val composeRule = createComposeRule()

    private lateinit var dataDir: File
    private lateinit var projectId: String

    @Before
    fun setUp() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        dataDir = context.cacheDir.resolve("changed-elsewhere-${UUID.randomUUID()}").apply { mkdirs() }
        pinTestStore(dataDir)
        HolderNative.close()
        HolderNative.initialize(
            context = context,
            dataDir = dataDir,
            schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() },
        )
        projectId = HolderNative.createProject("Changed elsewhere", "plain").projectId
    }

    @After
    fun tearDown() {
        HolderNative.close()
        dataDir.deleteRecursively()
        unpinTestStore()
    }

    private fun card(content: String) = HolderNative.createStoredCard(projectId, "Card", content, null)

    private fun contentOf(cardId: String) = HolderNative.getCardContent(projectId, cardId)

    private fun save(card: StoredCard, content: String) = runBlocking {
        CardTextSaver(HolderCardWriter, projectId, card.cardId, card.revision).save(CardText("Card", content), card.text.content)
    }

    @Test
    fun changesToDifferentLinesAreMerged() {
        val card = card("one\n\ntwo\n\nthree")
        updateCardText(projectId, card.cardId, "", "ONE\n\ntwo\n\nthree")
        assertEquals("ONE\n\ntwo\n\nTHREE", save(card, "one\n\ntwo\n\nTHREE").text.content)
        assertEquals("ONE\n\ntwo\n\nTHREE", contentOf(card.cardId))
    }

    @Test
    fun changesToTheSameLineKeepBothVersions() = runBlocking {
        val card = card("one")
        updateCardText(projectId, card.cardId, "", "theirs")
        val kept = async(start = CoroutineStart.UNDISPATCHED) { HolderNative.cardVersionsKept.first() }
        save(card, "mine")
        assertEquals("mine", contentOf(card.cardId))
        assertEquals("theirs", contentOf(kept.await().copyCardId))
        assertEquals(card.cardId, HolderNative.listConflictCopies(projectId).single().originalCardId)
    }

    @Test
    fun aTitleChangedElsewhereIsNotUndone() = runBlocking {
        val card = card("Heading\n\nBody")
        updateCardText(projectId, card.cardId, "Renamed", card.text.content)
        val saver = CardTextSaver(HolderCardWriter, projectId, card.cardId, card.revision)
        saver.save(CardText("Heading", "Heading\n\nBody, more"), card.text.content)
        val second = saver.save(CardText("Heading", "Heading\n\nBody, more still"), "Heading\n\nBody, more")
        assertEquals("Renamed", second.text.title)
        val third = saver.save(CardText("New", "New\n\nBody, more still"), second.text.content)
        assertEquals("New", third.text.title)
    }

    @Test
    fun aTickKeepsChangesMadeElsewhereAndTheEditorStartsFromBoth() {
        val card = card("- [ ] First\n\nMiddle\n\nLast")
        var handedOver: StoredCard? = null
        showCard(card) { handedOver = it }
        composeRule.waitUntil(15_000) { shown("Last") }
        updateCardText(projectId, card.cardId, "", "- [ ] First\n\nMiddle\n\nLast, from elsewhere")

        composeRule.onNode(androidx.compose.ui.test.isToggleable()).performClick()
        composeRule.onNodeWithContentDescription("Edit").performClick()

        composeRule.waitUntil(15_000) { handedOver != null }
        val expected = "- [x] First\n\nMiddle\n\nLast, from elsewhere"
        assertEquals(expected, handedOver?.text?.content)
        assertEquals(HolderNative.getStoredCard(projectId, card.cardId), handedOver)
        composeRule.waitUntil(15_000) { shown("Last, from elsewhere") }
        assertTrue(HolderNative.listConflictCopies(projectId).isEmpty())
    }

    @Test
    fun aTickThatClashesKeepsATitleChangedElsewhere() = tickThatClashes("# Old\n\n")

    @Test
    fun aTickOnTheFirstLineThatClashesKeepsATitleChangedElsewhere() = tickThatClashes("")

    private fun tickThatClashes(above: String) {
        val card = card("$above- [ ] milk")
        showCard(card)
        composeRule.waitUntil(15_000) { shown("milk") }
        updateCardText(projectId, card.cardId, "Renamed", "$above- [ ] milk and eggs")

        composeRule.onNode(androidx.compose.ui.test.isToggleable()).performClick()

        composeRule.waitUntil(15_000) { HolderNative.listConflictCopies(projectId).isNotEmpty() }
        val saved = HolderNative.getStoredCard(projectId, card.cardId).text
        assertEquals("$above- [x] milk", saved.content)
        assertEquals("Renamed", saved.title)
    }

    private fun showCard(card: StoredCard, onEdit: (StoredCard) -> Unit = {}) {
        composeRule.setContent {
            CardViewScreen(
                cardId = card.cardId,
                projectId = projectId,
                cardTitle = "Card",
                refreshKey = Unit,
                focusMode = false,
                onExitFocusMode = {},
                onEditRequested = { text, _ -> onEdit(text) },
                onNavigateToCard = { _, _ -> },
                onNavigateToTag = {},
                onCardCreated = { _, _, _ -> },
                onDeleted = {},
                onBack = {},
            )
        }
    }

    private fun shown(text: String) =
        composeRule.onAllNodesWithText(text).fetchSemanticsNodes().isNotEmpty()
}
