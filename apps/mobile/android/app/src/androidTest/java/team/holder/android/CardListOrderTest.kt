package team.holder.android

import android.os.Build
import androidx.compose.ui.test.hasScrollAction
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.test.swipeUp
import androidx.compose.ui.test.onAllNodesWithContentDescription
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.test.ext.junit.runners.AndroidJUnit4
import java.io.File
import java.util.UUID
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.Projects
import team.holder.android.ui.CardListOrder

/** The plain card list's order menu: picking an order reorders the list and is remembered. */
@RunWith(AndroidJUnit4::class)
class CardListOrderTest {
    // Before the activity launches: see NoRestoredBackupRule.
    @get:Rule(order = 0)
    val noRestoredBackup = NoRestoredBackupRule()

    @get:Rule(order = 1)
    val composeRule = holderAndroidComposeRule<MainActivity>()

    private val timeoutMs = if (Build.VERSION.SDK_INT <= 28) 300_000L else 60_000L
    private val run = UUID.randomUUID().toString().take(8)
    private lateinit var project: HolderProject

    @Before
    fun setUp() {
        awaitContentDescription("Projects")
        runBlocking {
            HolderSettings.setBoardViewEnabled(composeRule.activity, false)
            HolderSettings.setCardListOrder(composeRule.activity, CardListOrder.LAST_MODIFIED)
        }
        project = HolderNative.createProject("Order $run", "plain")
        // Made in this order. Cards saved in the same second fall back to card ID, which is the
        // order they were made, so last modified first depends on how the saves fall across
        // seconds: all apart Cherry, Apple, Banana; all together Banana, Apple, Cherry; the first
        // two together Cherry, Banana, Apple; the last two together Apple, Cherry, Banana. None
        // is A to Z, which the test needs before it picks Title.
        for (title in listOf("Banana $run", "Apple $run", "Cherry $run")) {
            HolderNative.createCard(project.projectId, title, "# $title")
        }
    }

    @After
    fun tearDown() {
        runCatching { runBlocking { HolderSettings.setCardListOrder(composeRule.activity, CardListOrder.LAST_MODIFIED) } }
        // Removing a project keeps its folder, and this test runs in the app's real store.
        runCatching {
            val root = HolderNative.onContract { Projects.getProject(it, project.projectId) }.rootPath
            HolderNative.deleteProject(project.projectId)
            File(root).deleteRecursively()
        }
    }

    @Test
    fun choosingTitleOrdersTheListAToZAndIsRemembered() {
        awaitContentDescription("Projects")
        composeRule.onAllNodesWithContentDescription("Projects").onFirst().performClick()
        awaitText("Order $run")
        composeRule.onAllNodesWithText("Order $run").onFirst().performClick()
        awaitText("Cherry $run")
        assertNotEquals(listOf("Apple", "Banana", "Cherry"), shownOrder())

        composeRule.onAllNodesWithContentDescription("View: List, Last modified").onFirst().performClick()
        awaitText("Title")
        composeRule.onNodeWithText("Title").performClick()

        awaitContentDescription("View: List, Title")
        composeRule.waitUntil(timeoutMs) { shownOrder() == listOf("Apple", "Banana", "Cherry") }
        assertEquals(CardListOrder.TITLE, runBlocking { HolderSettings.cardListOrder(composeRule.activity).first() })
    }

    /** The test's cards, top to bottom as shown. */
    private fun shownOrder(): List<String> =
        listOf("Apple", "Banana", "Cherry")
            .map { it to composeRule.onAllNodesWithText("$it $run").fetchSemanticsNodes().first().boundsInRoot.top }
            .sortedBy { it.second }
            .map { it.first }

    private fun awaitText(text: String) = composeRule.waitUntil(timeoutMs) {
        composeRule.onAllNodesWithText(text).fetchSemanticsNodes().isNotEmpty()
    }

    @Test
    fun thePlainListLoadsTheNextPageAsItsEndComesIntoView() {
        // More than one page (100): in title order, "Cherry" comes after every "Card" title.
        runBlocking { HolderSettings.setCardListOrder(composeRule.activity, CardListOrder.TITLE) }
        for (i in 0 until 120) {
            HolderNative.createCard(project.projectId, "Card $run ${"%03d".format(i)}", "# Card")
        }
        awaitContentDescription("Projects")
        composeRule.onAllNodesWithContentDescription("Projects").onFirst().performClick()
        awaitText("Order $run")
        composeRule.onAllNodesWithText("Order $run").onFirst().performClick()
        awaitText("Apple $run")
        // Not on the first page.
        assertTrue(composeRule.onAllNodesWithText("Cherry $run").fetchSemanticsNodes().isEmpty())
        composeRule.waitUntil(timeoutMs) {
            composeRule.onAllNodes(hasScrollAction()).onFirst().performTouchInput { swipeUp() }
            composeRule.onAllNodesWithText("Cherry $run").fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onAllNodesWithText("Card $run 119").onFirst().assertExists()
    }

    @Test
    fun aBoardLevelLoadsTheNextPageAsItsEndComesIntoView() {
        // More than one page (100) at the top level, in sibling order: the last made comes last.
        runBlocking { HolderSettings.setBoardViewEnabled(composeRule.activity, true) }
        try {
            for (i in 0 until 120) {
                HolderNative.createCard(project.projectId, "Board $run ${"%03d".format(i)}", "# Board")
            }
            awaitContentDescription("Projects")
            composeRule.onAllNodesWithContentDescription("Projects").onFirst().performClick()
            awaitText("Order $run")
            composeRule.onAllNodesWithText("Order $run").onFirst().performClick()
            awaitText("Banana $run")
            assertTrue(composeRule.onAllNodesWithText("Board $run 119").fetchSemanticsNodes().isEmpty())
            composeRule.waitUntil(timeoutMs) {
                composeRule.onAllNodes(hasScrollAction()).onFirst().performTouchInput { swipeUp() }
                composeRule.onAllNodesWithText("Board $run 119").fetchSemanticsNodes().isNotEmpty()
            }
        } finally {
            runBlocking { HolderSettings.setBoardViewEnabled(composeRule.activity, false) }
        }
    }

    private fun awaitContentDescription(description: String) = composeRule.waitUntil(timeoutMs) {
        composeRule.onAllNodesWithContentDescription(description).fetchSemanticsNodes().isNotEmpty()
    }
}
