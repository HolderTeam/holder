package team.holder.android

import androidx.activity.ComponentActivity
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.util.UUID
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import team.holder.android.git.backup.SnapshotWriter
import team.holder.android.git.backup.snapshotFile
import team.holder.android.ui.screens.RestoreBackupScreen

/** What was backed up comes back as it was, and the screen says what happened. */
class RestoreBackupScreenTest {
    @get:Rule
    val compose = createAndroidComposeRule<ComponentActivity>()
    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private val name = "Garden ${UUID.randomUUID().toString().take(8)}"
    private var project = ""

    @Before
    fun setUp() {
        HolderNative.initialize(
            context = context,
            dataDir = File(context.filesDir, "holder"),
            schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() },
        )
    }

    @After
    fun tearDown() {
        snapshotFile(context).delete()
        runCatching { HolderNative.deleteProject(project) }
    }

    @Test
    fun aDeletedProjectComesBackWithItsIds_andAgainAddsNothing() {
        project = HolderNative.createProject(name).projectId
        val shed = HolderNative.createCard(project, "Shed", "Tools").cardId
        val spade = HolderNative.createCard(project, "Spade", "Rusty", shed).cardId
        SnapshotWriter.writeDeviceSnapshot(snapshotFile(context))
        HolderNative.deleteProject(project)

        var shown = 0
        var joining = 0
        val key = androidx.compose.runtime.mutableIntStateOf(0)
        compose.setContent {
            androidx.compose.runtime.key(key.intValue) { RestoreBackupScreen(onBack = { shown++ }, onUseMyHome = { joining++ }) }
        }
        restore()
        compose.onNodeWithText("$name: 2 cards are back.").performScrollTo().assertIsDisplayed()
        val cards = HolderNative.listCards(project).associateBy { it.cardId }
        assertEquals(setOf(shed, spade), cards.keys)
        assertEquals(shed, cards.getValue(spade).parentCardId)
        compose.onNodeWithText("Done").performScrollTo().performClick()
        assertEquals(1, shown)

        compose.runOnUiThread { key.intValue++ }
        restore()
        compose.onNodeWithText("$name: everything was already here.").performScrollTo().assertIsDisplayed()
        assertEquals(2, HolderNative.listCards(project).size)

        HolderNative.deleteCard(project, spade)
        compose.runOnUiThread { key.intValue++ }
        restore()
        compose.onNodeWithText("$name: everything was already here. 1 card is in the Trash.")
            .performScrollTo().assertIsDisplayed()
        compose.onNodeWithText("Set Up Syncing").performScrollTo().performClick()
        assertEquals(1, joining)
    }

    private fun restore() {
        waitFor("Restore")
        compose.onNodeWithText("Restore").performScrollTo().performClick()
        waitFor("Done")
    }

    private fun waitFor(text: String) =
        compose.waitUntil(30_000) { compose.onAllNodesWithText(text).fetchSemanticsNodes().isNotEmpty() }
}
