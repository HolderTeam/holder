package team.holder.android

import android.content.Context
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextClearance
import androidx.compose.ui.test.performTouchInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.nio.file.Files
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.editor.EditorRecoveryStore
import team.holder.android.ui.screens.CardEditScreen
import team.holder.android.ui.screens.CardListScreen
import team.holder.android.ui.screens.CardViewScreen

@RunWith(AndroidJUnit4::class)
class TrashCardDialogTest {
    @get:Rule
    val composeRule = holderComposeRule()

    private lateinit var context: Context
    private lateinit var dataDir: File
    private lateinit var project: HolderProject
    private var boardViewEnabled = false
    private var separateTitleEnabled = true

    @Before
    fun setUp() {
        context = InstrumentationRegistry.getInstrumentation().targetContext
        dataDir = Files.createTempDirectory(context.cacheDir.toPath(), "trash-dialog-").toFile()
        pinTestStore(dataDir)
        HolderNative.close()
        HolderNative.initialize(
            context = context,
            dataDir = dataDir,
            schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() },
        )
        runBlocking {
            boardViewEnabled = HolderSettings.boardViewEnabled(context).first()
            separateTitleEnabled = HolderSettings.separateTitleEnabled(context).first()
            HolderSettings.setBoardViewEnabled(context, false)
            HolderSettings.setSeparateTitleEnabled(context, true)
        }
        project = HolderNative.createProject("Trash dialog project")
    }

    @After
    fun tearDown() {
        runBlocking {
            HolderSettings.setBoardViewEnabled(context, boardViewEnabled)
            HolderSettings.setSeparateTitleEnabled(context, separateTitleEnabled)
        }
        HolderNative.close()
        dataDir.deleteRecursively()
        unpinTestStore()
    }

    @Test
    fun list_canCancelThenTrashParentAndKeepChildren() {
        val parent = createCard("Parent")
        val child = createCard("Child", parent)
        val grandchild = createCard("Grandchild", child)
        showList()

        selectDeleteFromList(parent)
        awaitText("Move to Trash and Keep Children")
        composeRule.onNodeWithText("The card or chat inside it can move up a level", substring = true).assertIsDisplayed()
        composeRule.onNodeWithText("Cancel").performClick()
        assertEquals(emptySet<String>(), trashedIds())

        selectDeleteFromList(parent)
        awaitText("Move to Trash and Keep Children")
        composeRule.onNodeWithText("Move to Trash and Keep Children").assertIsDisplayed().performClick()
        composeRule.waitUntil(15_000) { trashedIds() == setOf(parent.cardId) }
        assertEquals(null, HolderNative.getCard(project.projectId, child.cardId).parentCardId)
        assertEquals(child.cardId, HolderNative.getCard(project.projectId, grandchild.cardId).parentCardId)
    }

    @Test
    fun list_canMoveACardWithItsChildToAnotherProject() {
        val shopping = HolderNative.createProject("Shopping")
        val parent = createCard("Parent")
        createCard("Child", parent)
        showList()

        awaitText(parent.title)
        composeRule.onNodeWithText(parent.title).performTouchInput { longClick() }
        awaitText("Move to another project…")
        composeRule.onNodeWithText("Move to another project…").performClick()
        awaitText("Shopping")
        composeRule.onNodeWithText("Shopping").performClick()

        composeRule.waitUntil(15_000) { trashedIds().size == 2 }
        val moved = HolderNative.listCards(shopping.projectId).associateBy { it.title }
        assertEquals(setOf("Parent", "Child"), moved.keys)
        assertEquals(moved.getValue("Parent").cardId, moved.getValue("Child").parentCardId)
    }

    @Test
    fun viewer_canTrashTheEntireSubtree() {
        val parent = createCard("Parent")
        val child = createCard("Child", parent)
        val sibling = createCard("Sibling", parent)
        val grandchild = createCard("Grandchild", child)
        composeRule.setContent {
            CardViewScreen(
                cardId = parent.cardId,
                projectId = project.projectId,
                cardTitle = parent.title,
                refreshKey = Unit,
                focusMode = false,
                onExitFocusMode = {},
                onEditRequested = { _, _ -> },
                onNavigateToCard = { _, _ -> },
                onNavigateToTag = {},
                onCardCreated = { _, _, _ -> },
                onDeleted = {},
                onBack = {},
            )
        }
        awaitText("Body of Parent")
        composeRule.onNodeWithContentDescription("More options").performClick()
        composeRule.onNodeWithText("Delete").performClick()
        awaitText("Move Entire Subtree to Trash")
        composeRule.onNodeWithText("The 2 cards and chats inside it can move up a level", substring = true).assertIsDisplayed()
        composeRule.onNodeWithText("Move Entire Subtree to Trash").assertIsDisplayed().performClick()
        composeRule.waitUntil(15_000) {
            trashedIds() == setOf(parent.cardId, child.cardId, sibling.cardId, grandchild.cardId)
        }
    }

    @Test
    fun editor_offersTheSubtreeChoiceWhenAnExistingCardIsEmptied() {
        val parent = createCard("Parent")
        val child = createCard("Child", parent)
        composeRule.setContent {
            CardEditScreen(
                screenTitle = "Edit card",
                initialTitle = parent.title,
                initialContent = "Body of Parent",
                projectId = project.projectId,
                cardId = parent.cardId,
                initialRevision = HolderNative.getStoredCard(project.projectId, parent.cardId).revision,
                onDone = {},
                recoveryStore = EditorRecoveryStore(dataDir.resolve("editor-recovery")),
            )
        }
        composeRule.onNode(hasSetTextAction() and hasText("Body of Parent")).performTextClearance()
        composeRule.onNode(hasSetTextAction() and hasText("Parent")).performTextClearance()
        composeRule.onNodeWithContentDescription("Done").performClick()

        awaitText("Move \"Parent\" to Trash?")
        composeRule.onNodeWithText("Move Entire Subtree to Trash").performClick()
        composeRule.waitUntil(15_000) { trashedIds() == setOf(parent.cardId, child.cardId) }
    }

    @Test
    fun list_usesTheExistingConfirmationWhenAllChildrenAreAlreadyTrashed() {
        val parent = createCard("Parent")
        val child = createCard("Child", parent)
        HolderNative.deleteCard(project.projectId, child.cardId)
        showList()

        selectDeleteFromList(parent)
        awaitText("Delete \"Parent\"?")
        composeRule.onNodeWithText("Move Entire Subtree to Trash").assertDoesNotExist()
        composeRule.onNodeWithText("Delete").performClick()
        composeRule.waitUntil(15_000) { trashedIds() == setOf(parent.cardId, child.cardId) }
    }

    @Test
    fun list_offersBothChoicesWhenSyncAddsAChildWhileTheConfirmationIsOpen() {
        val parent = createCard("Parent")
        showList()
        selectDeleteFromList(parent)
        awaitText("Delete \"Parent\"?")

        val child = createCard("Child", parent)
        HolderNative.notifyProjectDataChanged(project.projectId)

        awaitText("Move \"Parent\" to Trash?")
        composeRule.onNodeWithText("Delete").assertDoesNotExist()
        composeRule.onNodeWithText("Move to Trash and Keep Children").assertIsDisplayed()
        assertEquals(emptySet<String>(), trashedIds())
        composeRule.onNodeWithText("Move Entire Subtree to Trash").assertIsDisplayed().performClick()
        composeRule.waitUntil(15_000) { trashedIds() == setOf(parent.cardId, child.cardId) }
    }

    private fun createCard(title: String, parent: HolderCard? = null): HolderCard =
        HolderNative.createCard(project.projectId, title, "Body of $title", parent?.cardId)

    private fun trashedIds(): Set<String> = HolderNative.listTrashedCards(project.projectId).map { it.cardId }.toSet()

    private fun awaitText(text: String) = composeRule.waitUntil(15_000) {
        composeRule.onAllNodesWithText(text).fetchSemanticsNodes().isNotEmpty()
    }

    private fun showList() {
        composeRule.setContent {
            CardListScreen(
                projectId = project.projectId,
                projectName = project.name,
                refreshKey = Unit,
                onCardClick = { _, _ -> },
                onCreateCard = {},
                onCreateChildCard = {},
                onTrashClick = {},
                onCalendarClick = {},
                onBack = {},
            )
        }
    }

    private fun selectDeleteFromList(card: HolderCard) {
        awaitText(card.title)
        composeRule.onNodeWithText(card.title).performTouchInput { longClick() }
        composeRule.onNodeWithText("Delete").performClick()
    }
}
