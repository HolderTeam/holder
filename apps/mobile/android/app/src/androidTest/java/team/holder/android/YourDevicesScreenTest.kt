package team.holder.android

import androidx.activity.ComponentActivity
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.SnackbarHostState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.util.UUID
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.HomeDevice
import team.holder.android.ui.screens.YourDevicesContent
import team.holder.android.ui.screens.YourDevicesScreen

/** The list of devices, and what it asks before taking one off. */
@RunWith(AndroidJUnit4::class)
class YourDevicesScreenTest {
    @get:Rule
    val compose = createAndroidComposeRule<ComponentActivity>()

    private var devices by mutableStateOf<List<HomeDevice>?>(emptyList())
    private val calls = mutableListOf<String>()

    @Test
    fun takingADeviceOffTheList() {
        compose.setContent {
            MaterialTheme {
                YourDevicesContent(
                    devices = devices, servers = listOf("GitHub", "git.example.com"), busy = false, problem = null,
                    snackbar = SnackbarHostState(), onBack = {}, onOpenUrl = { calls += it }, onRemove = { calls += it.deviceId },
                )
            }
        }
        compose.onNodeWithText("Your devices are listed here once Home has synced.").assertIsDisplayed()

        devices = listOf(
            HomeDevice("d1", "Alice's Pixel", 1, 1, null, true),
            HomeDevice("d2", "Old tablet", 1, null, "SHA256:abc", false),
        )
        compose.onNodeWithText("This device").assertIsDisplayed()
        // Only the other one can go.
        compose.onAllNodesWithText("Remove…").assertCountEquals(1)
        compose.onNodeWithContentDescription("Remove Old tablet").assertIsDisplayed()
        compose.onNodeWithText("Remove…").performClick()
        compose.onNodeWithText("Remove “Old tablet”?").assertIsDisplayed()
        compose.onNodeWithText("Cancel").performClick()
        assertEquals(emptyList<String>(), calls)

        compose.onNodeWithText("Remove…").performClick()
        compose.onNodeWithText("SHA256:abc").performScrollTo().assertIsDisplayed()
        compose.onNodeWithText("Holder's Access on GitHub").performScrollTo().performClick()
        compose.onNodeWithText("Remove from List").performClick()
        assertEquals(listOf("https://github.com/settings/apps/authorizations", "d2"), calls)
    }

    @Test
    fun theListComesWithHomesSync() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val dataDir = context.cacheDir.resolve("your-devices-${UUID.randomUUID()}").apply { check(mkdirs()) }
        pinTestStore(dataDir)
        HolderNative.close()
        try {
            HolderNative.initialize(context, dataDir, context.assets.open("schema.sql").bufferedReader().use { it.readText() })
            compose.setContent { MaterialTheme { YourDevicesScreen(onBack = {}) } }
            compose.waitUntil(10_000) { compose.onAllNodesWithText("Your devices are listed here once Home has synced.").fetchSemanticsNodes().isNotEmpty() }

            val home = HolderNative.listProjects().single { it.isHome }
            val folder = dataDir.resolve("projects").listFiles().orEmpty().single { it.resolve(".git").exists() }
            HolderNative.updateProjectGitRemote(home.projectId, folder.absolutePath)
            // Which lists the phone. A sync that brings something says so like this.
            HolderNative.notifyProjectDataChanged(home.projectId)
            compose.waitUntil(10_000) { compose.onAllNodesWithText("This device").fetchSemanticsNodes().isNotEmpty() }
            compose.onNodeWithText(deviceName(context)).assertIsDisplayed()
        } finally {
            HolderNative.close()
            dataDir.deleteRecursively()
            unpinTestStore()
        }
    }
}
