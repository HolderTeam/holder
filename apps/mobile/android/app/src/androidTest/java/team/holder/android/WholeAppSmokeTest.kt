package team.holder.android

import android.os.Build
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isDisplayed
import androidx.compose.ui.test.onAllNodesWithContentDescription
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.performTextInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import java.util.UUID
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/** Critical user journey through the real Activity, Compose navigation, JNI, and libholder. */
@RunWith(AndroidJUnit4::class)
class WholeAppSmokeTest {
    // Before the activity launches: see NoRestoredBackupRule.
    @get:Rule(order = 0)
    val noRestoredBackup = NoRestoredBackupRule()

    @get:Rule(order = 1)
    val composeRule = holderAndroidComposeRule<MainActivity>()

    // Deliberately generous: this test's slow steps each wait on a real libholder round trip
    // (git-backed create/save) rendered by a software-GPU emulator under CI contention. The old
    // 20s budget was where this test's flakiness lived -- it would time out mid-flow on a loaded
    // runner and pass on a rerun; 60s covers that on pixel6Api34/pixel6Api36 (still the aosp
    // image). pixel2Api28 is a separate story: aosp no longer ships an x86_64 image for API 28 at
    // all, so it has to run on the "google" image instead, whose full GMS background stack
    // (Phenotype sync, Play services module scans, a real keyboard, even a live font download)
    // was enough to blow past even 120s, each run stalling at a different point in the flow
    // rather than hanging at the same spot twice -- general resource contention, not a hang. Try
    // brute-force patience there before reaching for anything more drastic (a different image
    // doesn't exist below API 30; see build.gradle.kts's pixel2Api28 comment).
    private val settleTimeoutMs = if (Build.VERSION.SDK_INT <= 28) 300_000L else 60_000L

    private var smokeTitle: String? = null

    @After
    fun tearDown() {
        runCatching {
            val title = smokeTitle ?: return@runCatching
            // Every project, not just Home: quick entry saves to whichever project its chip
            // last picked, which on a device with several projects needn't be Home.
            HolderNative.listProjects().forEach { project ->
                HolderNative.listCards(project.projectId)
                    .filter { it.title == title }
                    .forEach { HolderNative.deleteCard(project.projectId, it.cardId) }
            }
        }
        HolderNative.close()
    }

    @Test
    fun launchHome_createEditSaveAndReopenCard() {
        val title = "Smoke card ${UUID.randomUUID()}"
        smokeTitle = title
        val initialBody = "Created by whole-app smoke test."

        // The app opens on the start screen; the project list is behind its Projects icon.
        awaitContentDescription("Projects")
        composeRule.onNodeWithContentDescription("Projects").performClick()
        awaitText("Home")
        composeRule.onNodeWithText("Home").performClick()

        awaitContentDescription("Write a card")
        composeRule.onNodeWithContentDescription("Write a card").performClick()
        awaitTextFields()

        val fields = composeRule.onAllNodes(hasSetTextAction())
        fields[0].performTextInput(title)
        fields[1].performTextInput(initialBody)
        awaitContentDescription("Done")
        composeRule.onNodeWithContentDescription("Done").performClick()

        awaitCardListRow(title)
        composeRule.onNodeWithText(title).performClick()
        awaitText(initialBody)
        awaitContentDescription("Edit")
        // The pager also draws the cards either side, each with its own Edit, off screen.
        val edits = composeRule.onAllNodesWithContentDescription("Edit")
        (0 until edits.fetchSemanticsNodes().size).map { edits[it] }.first { it.isDisplayed() }.performClick()
        awaitTextFields()

        composeRule
            .onNode(hasSetTextAction() and hasText(initialBody))
            .performTextInput("\nEdited and persisted.")
        awaitContentDescription("Done")
        composeRule.onNodeWithContentDescription("Done").performClick()

        // The edited text is in the editor's own field too, so wait for the editor to close:
        // on a slow phone the save keeps it open, and its Back arrow would be tapped below.
        awaitEditorClosed()
        awaitText("Edited and persisted.", substring = true)

        // Click the Back arrow that is on screen, not "the" one or the first: the card sits in a
        // HorizontalPager of its siblings (see CardViewPagerScreen), and a neighbouring page --
        // its own CardViewScreen with its own TopAppBar Back arrow -- can be composed just off
        // screen. Tapping that one does nothing; on the moto g6 plus it was the first match.
        val backOnScreen = hasContentDescription("Back") and isOnScreen()
        composeRule.waitUntil(timeoutMillis = settleTimeoutMs) {
            composeRule.onAllNodes(backOnScreen).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onAllNodes(backOnScreen).onFirst().performClick()

        awaitCardListRow(title)
        composeRule.onNodeWithText(title).performClick()

        awaitText("Edited and persisted.", substring = true)
        assertTrue(
            composeRule.onAllNodesWithText("Edited and persisted.", substring = true)
                .fetchSemanticsNodes()
                .isNotEmpty(),
        )
    }

    @Test
    fun shareProjectSetupSavesTheRemoteAndReturnsToSharing() {
        awaitContentDescription("Projects")
        val project = HolderNative.createProject("Share smoke ${UUID.randomUUID()}", "plain")
        val remote = "ssh://git@example.invalid/team/project.git"
        try {
            composeRule.onNodeWithContentDescription("Projects").performClick()
            awaitContentDescription("More options for ${project.name}")
            composeRule.onNodeWithContentDescription("More options for ${project.name}").performClick()
            awaitText("Share project")
            composeRule.onNodeWithText("Share project").performClick()

            awaitText("Set up sync")
            composeRule.onNodeWithText("Set up sync").performClick()
            // Set up sync offers the guided GitHub setup first; this takes the manual one.
            awaitText("Guided Setup (Recommended)")
            composeRule.onNodeWithText("Configure a Git repo").performClick()
            awaitText("Remote repository")
            awaitTextField()
            composeRule.onNode(hasSetTextAction()).performTextReplacement(remote)
            composeRule.onNodeWithText("Save remote").performClick()
            // Saved shows as the page itself: success isn't announced.
            awaitText("This address is where Holder pulls and pushes this project.")
            composeRule.onNodeWithContentDescription("Back").performClick()
            awaitText("but hasn't synced yet", substring = true)
            composeRule.onNodeWithContentDescription("Back").performClick()

            awaitText("Send this project to someone who can already reach its repository.", substring = true)
            composeRule.onNode(hasText("Send project") and hasClickAction()).assertIsEnabled()
        } finally {
            HolderNative.deleteProject(project.projectId)
        }
    }

    @Test
    fun projectSettingsRenamesAndOffersRecoveryForALocalProject() {
        awaitContentDescription("Projects")
        val project = HolderNative.createProject("Settings smoke ${UUID.randomUUID()}", "encrypted_git")
        val renamed = "${project.name} renamed"
        try {
            composeRule.onNodeWithContentDescription("Projects").performClick()
            awaitContentDescription("More options for ${project.name}")
            composeRule.onNodeWithContentDescription("More options for ${project.name}").performClick()
            awaitText("Project settings")
            composeRule.onNodeWithText("Project settings").performClick()

            awaitText("Name")
            composeRule.onNodeWithText(project.name).performClick()
            awaitTextField()
            composeRule.onNode(hasSetTextAction()).performTextReplacement(renamed)
            composeRule.onNodeWithText("Rename").performClick()
            awaitText(renamed)

            // Off to begin with, as every setting is.
            awaitText("Include card titles in Git history")
            composeRule.onNodeWithText("Include card titles in Git history").assertIsOff().performClick()
            composeRule.waitUntil(5_000) { HolderNative.cardTitlesInGitHistory(project.projectId) }
            composeRule.waitForIdle()
            composeRule.onNodeWithText("Include card titles in Git history").assertIsOn()

            composeRule.onNodeWithText("Export recovery key").performClick()
            awaitText("This key unlocks $renamed on another device.", substring = true)
            awaitTextField()
            composeRule.onNode(hasSetTextAction()).performTextInput("recovery test password")
            composeRule.onNode(hasText("Export recovery key") and hasClickAction()).performClick()
            awaitContentDescription("Copy recovery key")
        } finally {
            HolderNative.deleteProject(project.projectId)
        }
    }

    @Test
    fun aCardWrittenFromATagsPageIsTaggedAndListedThere() {
        val title = "Tagged ${UUID.randomUUID()}"
        awaitContentDescription("Projects")
        val project = HolderNative.createProject("Tag smoke ${UUID.randomUUID()}", "plain")
        try {
            val first = HolderNative.createCard(project.projectId, "Compost", "Turning the heap.")
            HolderNative.addCardTag(project.projectId, first.cardId, "garden/roses")
            composeRule.onNodeWithContentDescription("Projects").performClick()
            awaitText(project.name)
            composeRule.onNodeWithText(project.name).performClick()
            awaitCardListRow("Compost")
            composeRule.onNodeWithText("Compost").performClick()
            awaitText("garden/roses")
            composeRule.onNodeWithText("garden/roses").performClick()

            awaitContentDescription("Write a card tagged #garden/roses")
            composeRule.onNodeWithContentDescription("Write a card tagged #garden/roses").performClick()
            awaitTextFields()
            composeRule.onNodeWithText("#garden/roses").assertExists() // The new card's tag, above it.
            val fields = composeRule.onAllNodes(hasSetTextAction())
            fields[0].performTextInput(title)
            fields[1].performTextInput("Pruning in winter.")
            awaitContentDescription("Done")
            composeRule.onNodeWithContentDescription("Done").performClick()

            awaitText(title)
            awaitContentDescription("Write a card tagged #garden/roses")
            val card = HolderNative.listCards(project.projectId).single { it.title == title }
            assertFalse("#garden" in HolderNative.getCardContent(project.projectId, card.cardId))
            assertEquals(listOf("garden/roses"), HolderNative.cardTags(project.projectId, card.cardId).removable)
        } finally {
            HolderNative.deleteProject(project.projectId)
        }
    }

    @Test
    fun editedTextReachesTheCardWithoutDone() {
        val title = "Autosave ${UUID.randomUUID()}"
        smokeTitle = title

        awaitContentDescription("Projects")
        composeRule.onNodeWithContentDescription("Projects").performClick()
        awaitText("Home")
        composeRule.onNodeWithText("Home").performClick()
        awaitContentDescription("Write a card")
        composeRule.onNodeWithContentDescription("Write a card").performClick()
        awaitTextFields()

        val fields = composeRule.onAllNodes(hasSetTextAction())
        fields[0].performTextInput(title)
        fields[1].performTextInput("Typed and never explicitly saved.")

        // No Done, no Back: the card must exist with the text once autosave has run.
        val home = HolderNative.listProjects().first { it.name == "Home" }
        composeRule.waitUntil(timeoutMillis = settleTimeoutMs) {
            HolderNative.listCards(home.projectId).any { card ->
                card.title == title &&
                    HolderNative.getCardContent(home.projectId, card.cardId).contains("Typed and never explicitly saved.")
            }
        }
    }

    @Test
    fun startScreen_quickEntrySavesCardIntoRecent() {
        val title = "Quick entry ${UUID.randomUUID()}"
        smokeTitle = title

        awaitText("Recent")
        composeRule.waitUntil(timeoutMillis = settleTimeoutMs) {
            composeRule.onAllNodes(hasSetTextAction()).fetchSemanticsNodes().isNotEmpty()
        }
        composeRule.onAllNodes(hasSetTextAction())[0].performTextInput("$title\nCaptured from the start screen.")
        // The box saves as it goes, like the editor; Done finishes the card.
        composeRule.onNodeWithContentDescription("Done").performClick()

        // The new card lands at the top of Recent, and opens in the ordinary card view.
        awaitText(title)
        composeRule.onNodeWithText(title).performClick()
        awaitText("Captured from the start screen.", substring = true)
    }

    private fun awaitText(text: String, substring: Boolean = false) =
        composeRule.waitUntil(timeoutMillis = settleTimeoutMs) {
            composeRule.onAllNodesWithText(text, substring = substring).fetchSemanticsNodes().isNotEmpty()
        }

    /** Waits for [title]'s row in the card list, not just the title: after Done (or Back) the
     * editor (or card view) stays on screen until the save and the navigation finish, showing
     * the same title. On a slow phone (Android 9, moto g6 plus) the save outlasts Compose's idle
     * wait, and a tap on "the title" landed on the editor's title field instead of the row.
     * The pencil is on the list, not the editor; one match for the title means the other screen is gone. */
    private fun awaitCardListRow(title: String) = composeRule.waitUntil(timeoutMillis = settleTimeoutMs) {
        composeRule.onAllNodesWithContentDescription("Write a card").fetchSemanticsNodes().isNotEmpty() &&
            composeRule.onAllNodesWithText(title).fetchSemanticsNodes().size == 1
    }

    private fun awaitEditorClosed() = composeRule.waitUntil(timeoutMillis = settleTimeoutMs) {
        composeRule.onAllNodes(hasSetTextAction()).fetchSemanticsNodes().isEmpty()
    }

    /** Has a visible area inside the window. A pager's neighbouring page is laid out off
     * screen, and its nodes can also report empty (0, 0, 0, 0) bounds once clipped. */
    private fun isOnScreen() = SemanticsMatcher("is on screen") { node ->
        val bounds = node.boundsInWindow
        val width = composeRule.activity.window.decorView.width
        bounds.width > 0f && bounds.height > 0f && bounds.left >= 0f && bounds.right <= width
    }

    private fun awaitContentDescription(description: String) =
        composeRule.waitUntil(timeoutMillis = settleTimeoutMs) {
            composeRule.onAllNodesWithContentDescription(description).fetchSemanticsNodes().isNotEmpty()
        }

    private fun awaitTextField() = composeRule.waitUntil(timeoutMillis = settleTimeoutMs) {
        composeRule.onAllNodes(hasSetTextAction()).fetchSemanticsNodes().isNotEmpty()
    }

    private fun awaitTextFields() = composeRule.waitUntil(timeoutMillis = settleTimeoutMs) {
        composeRule.onAllNodes(hasSetTextAction()).fetchSemanticsNodes().size >= 2
    }
}
