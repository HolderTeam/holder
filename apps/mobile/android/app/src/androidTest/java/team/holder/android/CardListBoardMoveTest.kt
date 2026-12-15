package team.holder.android

import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.center
import androidx.compose.ui.test.down
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasScrollToIndexAction
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isDialog
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.moveTo
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performScrollToIndex
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.test.up
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.util.UUID
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.ui.screens.CardListScreen
import team.holder.android.ui.sortKeyOrderedSiblings
import androidx.compose.ui.test.onAllNodesWithContentDescription
import androidx.compose.ui.test.onFirst

/** Flowboard Phase 2: the Board-mode move
 * menu (Part A) and drag-to-reorder handle (Part B) on [CardListScreen], both funneling through
 * [HolderNative.moveCard]. Follows [MilestoneCalendarSmokeTest]'s shape -- seed real data
 * straight through HolderNative into an isolated project/dataDir, render just [CardListScreen]
 * (no navigation/Activity), then drive it with real Compose gestures and assert the resulting
 * order/hierarchy back through HolderNative, not just the rendered list -- the list is a view of
 * that same data, so asserting against the native layer is the stronger check and the one the
 * feature actually promises (menu item -> a real holder_card_move call -> a persisted order). */
@RunWith(AndroidJUnit4::class)
class CardListBoardMoveTest {
    @get:Rule
    val composeRule = holderComposeRule()

    private val backgroundWorkTimeoutMs = 15_000L

    private lateinit var context: android.content.Context
    private lateinit var dataDir: File

    @Before
    fun setUp() {
        context = InstrumentationRegistry.getInstrumentation().targetContext
        dataDir = context.cacheDir.resolve("card-list-board-move-${UUID.randomUUID()}")
        check(dataDir.mkdirs()) { "Could not create test data directory: $dataDir" }
        pinTestStore(dataDir)
        HolderNative.close()
        HolderNative.initialize(
            context = context,
            dataDir = dataDir,
            schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() },
        )
        // Board mode is a persisted global preference (HolderSettings), not per-project -- force
        // it on for this test and back off afterward so it doesn't leak into other instrumented
        // tests sharing this app process/device.
        runBlocking { HolderSettings.setBoardViewEnabled(context, true) }
    }

    @After
    fun tearDown() {
        runBlocking { HolderSettings.setBoardViewEnabled(context, false) }
        HolderNative.close()
        dataDir.deleteRecursively()
        unpinTestStore()
    }

    private fun setContent(projectId: String, projectName: String, onCreateChildCard: (HolderCard) -> Unit = {}) {
        composeRule.setContent {
            CardListScreen(
                projectId = projectId,
                projectName = projectName,
                refreshKey = Unit,
                onCardClick = { _, _ -> },
                onCreateCard = {},
                onCreateChildCard = onCreateChildCard,
                onTrashClick = {},
                onCalendarClick = {},
                onBack = {},
            )
        }
    }

    private fun siblingIds(projectId: String, parentId: String?): List<String> =
        sortKeyOrderedSiblings(parentId, HolderNative.listCards(projectId)).map { it.cardId }

    private fun waitForOrder(projectId: String, parentId: String?, expected: List<String>) {
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            siblingIds(projectId, parentId) == expected
        }
    }

    private fun openMenu(cardTitle: String) {
        composeRule.onNodeWithText(cardTitle).performTouchInput { longClick() }
    }

    private fun openMenuAndSelect(cardTitle: String, menuItemText: String) {
        openMenu(cardTitle)
        composeRule.onNodeWithText(menuItemText).performClick()
    }

    private fun inPicker(text: String) = hasAnyAncestor(isDialog()) and hasText(text)

    private fun awaitPicker(text: String, clickable: Boolean = false) {
        val matcher = if (clickable) inPicker(text) and hasClickAction() else inPicker(text)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodes(matcher).fetchSemanticsNodes().isNotEmpty()
        }
    }

    private fun dragHandleOnto(draggedTitle: String, targetCardId: String, fractionOfTargetHeight: Float) {
        // useUnmergedTree = true: the handle's own contentDescription otherwise merges up into
        // the row's clickable parent (same merge boundary as the folder row's "folder, N items"
        // description), which would resolve this to the *row's* node -- and then down()/moveTo()
        // would inject touches at the row's own center, nowhere near the small trailing-edge
        // handle that actually owns the drag pointerInput, so no drag would ever start.
        // Handles only show in Reorder mode, from the View menu.
        if (composeRule.onAllNodesWithContentDescription("Reorder $draggedTitle", useUnmergedTree = true)
                .fetchSemanticsNodes().isEmpty()
        ) {
            composeRule.onAllNodesWithContentDescription("View: Board").onFirst().performClick()
            composeRule.onAllNodesWithText("Reorder").onFirst().performClick()
            composeRule.waitUntil(backgroundWorkTimeoutMs) {
                composeRule.onAllNodesWithContentDescription("Reorder $draggedTitle", useUnmergedTree = true)
                    .fetchSemanticsNodes().isNotEmpty()
            }
        }
        val handle = composeRule.onNodeWithContentDescription("Reorder $draggedTitle", useUnmergedTree = true)
        val handleBounds = handle.fetchSemanticsNode().boundsInRoot
        val targetBounds = composeRule.onNodeWithTag("cardRow_$targetCardId").fetchSemanticsNode().boundsInRoot
        val targetY = targetBounds.top + targetBounds.height * fractionOfTargetHeight
        val handleCenter = handleBounds.center
        val localTargetY = handleBounds.height / 2f + (targetY - handleCenter.y)

        handle.performTouchInput {
            down(center)
            // detectDragGestures' touch-slop crossing consumes part of the *first* movement's
            // distance (in whatever direction that movement went) before onDrag starts reporting
            // deltas faithfully -- so a single diagonal move toward the target would silently
            // undershoot the vertical distance by ~touchSlop and land in the wrong drop zone.
            // Spend that one-time slop budget on a pure horizontal move first (row-hit-testing is
            // Y-only, so it doesn't matter), then every vertical step below is reported 1:1.
            moveTo(Offset(center.x + 80f, center.y))
            val steps = 10
            for (i in 1..steps) {
                moveTo(Offset(center.x + 80f, center.y + (localTargetY - center.y) * i / steps))
            }
            up()
        }
    }

    @Test
    fun createChildCard_viaBoardMenu_createsChildUnderParent() {
        val project = HolderNative.createProject("Board move project")
        val parentTitle = "Parent ${UUID.randomUUID()}"
        val parent = HolderNative.createCard(project.projectId, parentTitle, "")

        var createdChild: HolderCard? = null
        setContent(project.projectId, project.name, onCreateChildCard = { card ->
            createdChild = HolderNative.createCard(project.projectId, "Child of ${card.title}", "", card.cardId)
        })

        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(parentTitle).fetchSemanticsNodes().isNotEmpty()
        }

        openMenuAndSelect(parentTitle, "Create Child Card")

        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) { createdChild != null }
        val child = requireNotNull(createdChild)
        assertEquals(parent.cardId, child.parentCardId)
        assertTrue(HolderNative.listCards(project.projectId).any { it.cardId == child.cardId })
    }

    @Test
    fun moveOutOfTopLevelParent_movesCardToProjectRootWithoutADuplicateOption() {
        val project = HolderNative.createProject("Board move project")
        val parentTitle = "Parent ${UUID.randomUUID()}"
        val parent = HolderNative.createCard(project.projectId, parentTitle, "")
        val childTitle = "Child ${UUID.randomUUID()}"
        val child = HolderNative.createCard(project.projectId, childTitle, "", parent.cardId)

        setContent(project.projectId, project.name)

        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(parentTitle).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithText(parentTitle).performClick() // drill in
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(childTitle).fetchSemanticsNodes().isNotEmpty()
        }

        openMenu(childTitle)
        composeRule.onNodeWithText("Move to \"${project.name}\"").assertDoesNotExist()
        composeRule.onNodeWithText("Move Out of \"$parentTitle\"").performClick()

        waitForOrder(project.projectId, null, listOf(parent.cardId, child.cardId))
    }

    @Test
    fun moveToProject_movesDeeplyNestedCardAndItsChildrenDirectlyToTheProjectRoot() {
        val project = HolderNative.createProject("Board move project")
        val top = HolderNative.createCard(project.projectId, "Top folder", "")
        val parent = HolderNative.createCard(project.projectId, "Nested folder", "", top.cardId)
        val moving = HolderNative.createCard(project.projectId, "Moving folder", "", parent.cardId)
        val child = HolderNative.createCard(project.projectId, "Child", "", moving.cardId)
        val otherTop = HolderNative.createCard(project.projectId, "Other top-level card", "")

        setContent(project.projectId, project.name)
        for (folder in listOf(top, parent)) {
            composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
                composeRule.onAllNodesWithText(folder.title).fetchSemanticsNodes().isNotEmpty()
            }
            composeRule.onNodeWithText(folder.title).performClick()
        }
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(moving.title).fetchSemanticsNodes().isNotEmpty()
        }

        openMenu(moving.title)
        composeRule.onNodeWithText("Move Out of \"${parent.title}\"").assertExists()
        composeRule.onNodeWithText("Move to \"${project.name}\"").performClick()

        waitForOrder(project.projectId, null, listOf(top.cardId, otherTop.cardId, moving.cardId))
        assertEquals(listOf(child.cardId), siblingIds(project.projectId, moving.cardId))
    }

    @Test
    fun moveInto_viaBoardMenu_reparentsCardUnderThePickedCard() {
        val project = HolderNative.createProject("Board move project")
        val a = HolderNative.createCard(project.projectId, "A ${UUID.randomUUID()}", "")
        val b = HolderNative.createCard(project.projectId, "B ${UUID.randomUUID()}", "")
        val c = HolderNative.createCard(project.projectId, "C ${UUID.randomUUID()}", "", b.cardId)

        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(a.title).fetchSemanticsNodes().isNotEmpty()
        }

        openMenuAndSelect(a.title, "Move Into…")
        awaitPicker(b.title)
        composeRule.onNode(inPicker(a.title)).assertDoesNotExist()
        composeRule.onNode(inPicker(c.title)).assertDoesNotExist()
        composeRule.onNode(inPicker("Move here")).assertIsNotEnabled()
        composeRule.onNode(inPicker(b.title)).performClick()
        awaitPicker(c.title)
        composeRule.onNode(inPicker(project.name)).performScrollTo().performClick()
        awaitPicker(b.title, clickable = true)
        composeRule.onNode(inPicker(c.title)).assertDoesNotExist()
        composeRule.onNode(inPicker(b.title)).performClick()
        awaitPicker(c.title)
        composeRule.onNode(inPicker(c.title)).performClick()
        composeRule.onNode(inPicker("Move here")).performClick()

        waitForOrder(project.projectId, c.cardId, listOf(a.cardId))
    }

    @Test
    fun moveInto_searchesTitlesAcrossLevelsAndExcludesTheMovingSubtree() {
        val project = HolderNative.createProject("Board move project")
        val moving = HolderNative.createCard(project.projectId, "Archive target source", "")
        val descendant = HolderNative.createCard(project.projectId, "Archive target descendant", "", moving.cardId)
        val folder = HolderNative.createCard(project.projectId, "Folder", "")
        val target = HolderNative.createCard(project.projectId, "Archive target destination", "", folder.cardId)
        val bodyMatch = HolderNative.createCard(project.projectId, "Body match", "archive target", folder.cardId)
        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(moving.title).fetchSemanticsNodes().isNotEmpty()
        }

        openMenuAndSelect(moving.title, "Move Into…")
        composeRule.onNode(hasAnyAncestor(isDialog()) and hasSetTextAction()).performTextInput("archive \"tar")
        awaitPicker(target.title)
        composeRule.onNode(inPicker("in ${folder.title}")).assertExists()
        composeRule.onNode(inPicker(moving.title)).assertDoesNotExist()
        composeRule.onNode(inPicker(descendant.title)).assertDoesNotExist()
        composeRule.onNode(inPicker(bodyMatch.title)).assertDoesNotExist()
        composeRule.onNode(inPicker(target.title)).performClick()
        composeRule.onNode(inPicker("Move here")).performClick()

        waitForOrder(project.projectId, target.cardId, listOf(moving.cardId))
    }

    @Test
    fun moveInto_findsExactEmojiAndPunctuationTitles() {
        val project = HolderNative.createProject("Board move project")
        val moving = HolderNative.createCard(project.projectId, "Moving card", "")
        val folder = HolderNative.createCard(project.projectId, "Inbox folder", "")
        val target = HolderNative.createCard(project.projectId, "📥", "", folder.cardId)
        val other = HolderNative.createCard(project.projectId, "📥", "")
        val descendant = HolderNative.createCard(project.projectId, "📥", "", moving.cardId)
        HolderNative.createCard(project.projectId, "!?", "", folder.cardId)
        HolderNative.createCard(project.projectId, "📥📥", "", folder.cardId)

        val expectedIds = listOf(target.cardId, other.cardId, descendant.cardId).sorted()
        val pagedIds = expectedIds.indices.flatMap { offset ->
            HolderNative.searchCardTitles(project.projectId, "📥", limit = 1, offset = offset).map { it.cardId }
        }
        assertEquals(expectedIds, pagedIds)

        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(moving.title).fetchSemanticsNodes().isNotEmpty()
        }
        openMenuAndSelect(moving.title, "Move Into…")
        val searchField = composeRule.onNode(hasAnyAncestor(isDialog()) and hasSetTextAction())
        searchField.performTextInput("!?")
        awaitPicker("in ${folder.title}")
        composeRule.onNode(inPicker("!?") and hasText("in ${folder.title}")).assertExists()

        searchField.performTextReplacement("📥")
        val destination = inPicker("📥") and hasText("in ${folder.title}") and hasClickAction()
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodes(destination).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNode(inPicker("📥📥") and hasClickAction()).assertDoesNotExist()
        composeRule.onNode(inPicker("in ${moving.title}")).assertDoesNotExist()
        composeRule.onNode(destination).performClick()
        composeRule.onNode(inPicker("Move here")).performClick()

        waitForOrder(project.projectId, target.cardId, listOf(moving.cardId))
    }

    @Test
    fun moveInto_moveHereAtTheProjectLevelMovesTheCardToTheRoot() {
        val project = HolderNative.createProject("Board move project")
        val folder = HolderNative.createCard(project.projectId, "Folder", "")
        val moving = HolderNative.createCard(project.projectId, "Moving card", "", folder.cardId)
        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(folder.title).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNodeWithText(folder.title).performClick()
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(moving.title).fetchSemanticsNodes().isNotEmpty()
        }

        openMenuAndSelect(moving.title, "Move Into…")
        awaitPicker(folder.title)
        composeRule.onNode(inPicker("Move here")).performClick()

        waitForOrder(project.projectId, null, listOf(folder.cardId, moving.cardId))
    }

    @Test
    fun moveInto_scrollsToDestinationsBeyondTheFirstPage() {
        val project = HolderNative.createProject("Board move project")
        val moving = HolderNative.createCard(project.projectId, "Moving card", "")
        val folder = HolderNative.createCard(project.projectId, "Folder", "")
        val destinations = (0..102).map {
            HolderNative.createCard(project.projectId, "Destination $it", "", folder.cardId)
        }
        val last = destinations.last()
        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(moving.title).fetchSemanticsNodes().isNotEmpty()
        }

        openMenuAndSelect(moving.title, "Move Into…")
        awaitPicker(folder.title)
        composeRule.onNode(inPicker(folder.title)).performClick()
        awaitPicker(destinations.first().title)
        val destinationList = composeRule.onNode(hasAnyAncestor(isDialog()) and hasScrollToIndexAction())
        destinationList.performScrollToIndex(99)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            destinationList.performScrollToIndex(destinations.lastIndex)
            composeRule.onAllNodes(inPicker(last.title)).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onNode(inPicker(last.title)).performClick()
        composeRule.onNode(inPicker("Move here")).performClick()

        waitForOrder(project.projectId, last.cardId, listOf(moving.cardId))
    }

    @Test
    fun moveUp_swapsWithPreviousSibling() {
        val project = HolderNative.createProject("Board move project")
        val a = HolderNative.createCard(project.projectId, "A ${UUID.randomUUID()}", "")
        val b = HolderNative.createCard(project.projectId, "B ${UUID.randomUUID()}", "")
        val c = HolderNative.createCard(project.projectId, "C ${UUID.randomUUID()}", "")
        assertEquals(listOf(a.cardId, b.cardId, c.cardId), siblingIds(project.projectId, null))

        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(b.title).fetchSemanticsNodes().isNotEmpty()
        }

        openMenu(b.title)
        composeRule.onNodeWithText("Move Out of", substring = true).assertDoesNotExist()
        composeRule.onNodeWithText("Move to \"${project.name}\"").assertDoesNotExist()
        composeRule.onNodeWithText("Move Up").performClick()

        waitForOrder(project.projectId, null, listOf(b.cardId, a.cardId, c.cardId))
    }

    @Test
    fun moveDown_swapsWithNextSibling() {
        val project = HolderNative.createProject("Board move project")
        val a = HolderNative.createCard(project.projectId, "A ${UUID.randomUUID()}", "")
        val b = HolderNative.createCard(project.projectId, "B ${UUID.randomUUID()}", "")
        val c = HolderNative.createCard(project.projectId, "C ${UUID.randomUUID()}", "")
        assertEquals(listOf(a.cardId, b.cardId, c.cardId), siblingIds(project.projectId, null))

        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(b.title).fetchSemanticsNodes().isNotEmpty()
        }

        openMenuAndSelect(b.title, "Move Down")

        waitForOrder(project.projectId, null, listOf(a.cardId, c.cardId, b.cardId))
    }

    @Test
    fun moveToTop_movesCardToFrontOfSiblings() {
        val project = HolderNative.createProject("Board move project")
        val a = HolderNative.createCard(project.projectId, "A ${UUID.randomUUID()}", "")
        val b = HolderNative.createCard(project.projectId, "B ${UUID.randomUUID()}", "")
        val c = HolderNative.createCard(project.projectId, "C ${UUID.randomUUID()}", "")
        assertEquals(listOf(a.cardId, b.cardId, c.cardId), siblingIds(project.projectId, null))

        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(c.title).fetchSemanticsNodes().isNotEmpty()
        }

        openMenuAndSelect(c.title, "Move to Top")

        waitForOrder(project.projectId, null, listOf(c.cardId, a.cardId, b.cardId))
    }

    @Test
    fun moveToBottom_movesCardToEndOfSiblings() {
        val project = HolderNative.createProject("Board move project")
        val a = HolderNative.createCard(project.projectId, "A ${UUID.randomUUID()}", "")
        val b = HolderNative.createCard(project.projectId, "B ${UUID.randomUUID()}", "")
        val c = HolderNative.createCard(project.projectId, "C ${UUID.randomUUID()}", "")
        assertEquals(listOf(a.cardId, b.cardId, c.cardId), siblingIds(project.projectId, null))

        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(a.title).fetchSemanticsNodes().isNotEmpty()
        }

        openMenuAndSelect(a.title, "Move to Bottom")

        waitForOrder(project.projectId, null, listOf(b.cardId, c.cardId, a.cardId))
    }

    @Test
    fun dragBefore_dropsCardBeforeTarget() {
        val project = HolderNative.createProject("Board move project")
        val a = HolderNative.createCard(project.projectId, "A ${UUID.randomUUID()}", "")
        val b = HolderNative.createCard(project.projectId, "B ${UUID.randomUUID()}", "")
        val c = HolderNative.createCard(project.projectId, "C ${UUID.randomUUID()}", "")
        assertEquals(listOf(a.cardId, b.cardId, c.cardId), siblingIds(project.projectId, null))

        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(c.title).fetchSemanticsNodes().isNotEmpty()
        }

        // Drag C onto the top ~25% of A's row -> C lands immediately before A.
        dragHandleOnto(draggedTitle = c.title, targetCardId = a.cardId, fractionOfTargetHeight = 0.1f)

        waitForOrder(project.projectId, null, listOf(c.cardId, a.cardId, b.cardId))
    }

    @Test
    fun dragAfter_dropsCardAfterTarget() {
        val project = HolderNative.createProject("Board move project")
        val a = HolderNative.createCard(project.projectId, "A ${UUID.randomUUID()}", "")
        val b = HolderNative.createCard(project.projectId, "B ${UUID.randomUUID()}", "")
        val c = HolderNative.createCard(project.projectId, "C ${UUID.randomUUID()}", "")
        assertEquals(listOf(a.cardId, b.cardId, c.cardId), siblingIds(project.projectId, null))

        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(a.title).fetchSemanticsNodes().isNotEmpty()
        }

        // Drag A onto the bottom ~25% of B's row -> A lands immediately after B.
        dragHandleOnto(draggedTitle = a.title, targetCardId = b.cardId, fractionOfTargetHeight = 0.9f)

        waitForOrder(project.projectId, null, listOf(b.cardId, a.cardId, c.cardId))
    }

    @Test
    fun dragInto_reparentsCardUnderTarget() {
        val project = HolderNative.createProject("Board move project")
        val a = HolderNative.createCard(project.projectId, "A ${UUID.randomUUID()}", "")
        val b = HolderNative.createCard(project.projectId, "B ${UUID.randomUUID()}", "")
        assertEquals(listOf(a.cardId, b.cardId), siblingIds(project.projectId, null))

        setContent(project.projectId, project.name)
        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            composeRule.onAllNodesWithText(a.title).fetchSemanticsNodes().isNotEmpty()
        }

        // Drag A onto the middle ~50% of B's row -> A reparents as a child of B.
        dragHandleOnto(draggedTitle = a.title, targetCardId = b.cardId, fractionOfTargetHeight = 0.5f)

        composeRule.waitUntil(timeoutMillis = backgroundWorkTimeoutMs) {
            HolderNative.listCards(project.projectId).find { it.cardId == a.cardId }?.parentCardId == b.cardId
        }
        assertEquals(b.cardId, HolderNative.listCards(project.projectId).find { it.cardId == a.cardId }?.parentCardId)
    }
}
