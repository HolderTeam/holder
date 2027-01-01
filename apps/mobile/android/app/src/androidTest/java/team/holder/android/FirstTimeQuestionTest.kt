package team.holder.android

import androidx.activity.ComponentActivity
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.ui.Modifier
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.ui.OutputLog
import team.holder.android.ui.screens.SetUpSyncContent

/** Before Home first syncs, the person says whether it's already on another device. */
@RunWith(AndroidJUnit4::class)
class FirstTimeQuestionTest {
    @get:Rule
    val compose = holderAndroidComposeRule<ComponentActivity>()

    private val calls = mutableListOf<String>()

    private fun show(isHome: Boolean) = compose.setContent {
        MaterialTheme {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                SetUpSyncContent(
                    project = HolderProject("p1", "A project", null, "encrypted_git", isHome),
                    output = OutputLog(),
                    browserLauncher = noOpGitHubBrowserLauncher,
                    onAdvanced = { calls += "advanced" },
                    onUseMyHome = { calls += "my home" },
                    onRecoveryFile = { calls += "file" },
                    onDone = { calls += "done" },
                )
            }
        }
    }

    private fun tap(text: String) = compose.onNodeWithText(text).performScrollTo().performClick()

    @Test
    fun somebodyNewIsAskedOnce() {
        show(isHome = true)
        tap("Configure a Git repo")
        compose.onNodeWithText("Is this the first time you have used Holder?").assertIsDisplayed()
        assertEquals(emptyList<String>(), calls)
        tap("Yes")
        tap("Configure a Git repo")
        assertEquals(listOf("advanced", "advanced"), calls)
    }

    @Test
    fun theirHomeCanComeFromAnotherDevice() {
        show(isHome = true)
        tap("Start")
        tap("No")
        compose.onNodeWithText("Do you use Holder on another device", substring = true).assertIsDisplayed()
        tap("Yes")
        assertEquals(listOf("my home"), calls)
    }

    @Test
    fun aLostDeviceLeavesAFileOrANewStart() {
        show(isHome = true)
        tap("Configure a Git repo")
        tap("No")
        tap("No, but I Have a Recovery File")
        tap("Configure a Git repo")
        tap("No")
        tap("No, Start as New")
        assertEquals(listOf("file", "advanced"), calls)
    }

    @Test
    fun anotherProjectAsksNothing() {
        show(isHome = false)
        tap("Configure a Git repo")
        assertEquals(listOf("advanced"), calls)
    }
}
