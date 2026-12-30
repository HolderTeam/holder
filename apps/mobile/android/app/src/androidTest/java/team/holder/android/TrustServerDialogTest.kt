package team.holder.android

import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.GitServerKey
import team.holder.android.contract.Runtime
import team.holder.android.ui.screens.TrustServerDialog
import team.holder.android.ui.screens.UntrustedServer

@RunWith(AndroidJUnit4::class)
class TrustServerDialogTest {
    @get:Rule
    val composeRule = holderComposeRule()

    private val key = GitServerKey(
        "git.example.com",
        2222,
        "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl",
        "SHA256:+DiY3wvvV6TuJJhbpZisF/zLDA0zPMSvHdkr4UvCOqU",
        trustedElsewhere = false,
    )
    private val said = mutableListOf<String>()

    private fun show(changed: Boolean, elsewhere: Boolean = false) = composeRule.setContent {
        val shown = key.copy(trustedElsewhere = elsewhere)
        TrustServerDialog(UntrustedServer(shown, changed), onTrust = { said += "trust" }, onDismiss = { said += "dismiss" })
    }

    @Test
    fun aNewServer_showsItsFingerprint_andIsTrustedOnlyByTheButton() {
        show(changed = false)
        composeRule.onNodeWithText(key.fingerprint).assertIsDisplayed()
        composeRule.onNodeWithText("hasn't connected to git.example.com:2222 before", substring = true).assertIsDisplayed()
        composeRule.onNodeWithText("Cancel").performClick()
        assertEquals(listOf("dismiss"), said)
        composeRule.onNodeWithText("Trust").performClick()
        assertEquals(listOf("dismiss", "trust"), said)
    }

    @Test
    fun aChangedServer_warnsFirst() {
        show(changed = true)
        composeRule.onNodeWithText("Someone may be pretending to be it.", substring = true).assertIsDisplayed()
        composeRule.onNodeWithText("Trust the new key").performClick()
        assertEquals(listOf("trust"), said)
    }

    @Test
    fun aKeyTrustedOnAnotherDevice_saysSo_andStillAsks() {
        show(changed = true, elsewhere = true)
        composeRule.onNodeWithText("already trusted this same key on another of your devices", substring = true)
            .assertIsDisplayed()
        composeRule.onNodeWithText("Trust the new key").assertIsDisplayed()
        assertEquals(emptyList<String>(), said)
    }

    @Test
    fun trustingAServer_isRemembered_wherePhonesSshLooks() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val home = Files.createTempDirectory(context.cacheDir.toPath(), "git-home-").toFile()
        Runtime.configureGitHome(home.absolutePath)
        Runtime.trustGitServer(key.host, key.port, key.key)
        assertEquals("[git.example.com]:2222 ${key.key}\n", home.resolve(".ssh/known_hosts").readText())
    }
}
