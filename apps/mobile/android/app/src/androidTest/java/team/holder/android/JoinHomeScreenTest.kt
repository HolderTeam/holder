package team.holder.android

import androidx.activity.ComponentActivity
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.HomeToJoin
import team.holder.android.sync.JoinState
import team.holder.android.ui.screens.JoinHomeContent
import team.holder.android.ui.screens.JoinHomeStep

/** What the screen for joining Home by a code says at each step. */
@RunWith(AndroidJUnit4::class)
class JoinHomeScreenTest {
    @get:Rule
    val compose = holderAndroidComposeRule<ComponentActivity>()

    private var step by mutableStateOf<JoinHomeStep>(JoinHomeStep.Start)
    private var refused by mutableStateOf(false)
    private val calls = mutableListOf<String>()

    private fun show(hasCamera: Boolean = true) = compose.setContent {
        MaterialTheme {
            JoinHomeContent(
                step = step, hasCamera = hasCamera, cameraRefused = refused,
                onBack = { calls += "back" }, onScan = { calls += "scan" }, onUseFile = { calls += "file" },
                onAppSettings = { calls += "settings" }, onItsMine = { calls += "mine" }, onMyOwnCode = { calls += "own code" }, onSignIn = { calls += "sign in" },
                onShareKey = { calls += it }, onKeyIsThere = { calls += "key is there" },
                onTryAgain = { calls += "again" }, onStartOver = { calls += "over" }, onGiveUp = { calls += "give up" }, onItWasAdded = { calls += "added" }, onOpenUrl = { calls += it },
                camera = { Text("a picture") },
            )
        }
    }

    private fun tap(text: String) = compose.onNodeWithText(text).performScrollTo().performClick()
    private fun sees(text: String) = compose.onNodeWithText(text, substring = true).performScrollTo().assertIsDisplayed()

    @Test
    fun theWayFromTheCodeToHome() {
        show()
        tap("Scan the Code")
        step = JoinHomeStep.Scanning("That isn't a code from Holder.")
        sees("a picture")
        sees("That isn't a code")
        step = JoinHomeStep.IsItYours(
            HomeToJoin("https://github.com/alice/home.git", "github.com", "alice", "Alice's laptop", "73de d337 47e5"), 12,
        )
        sees("The 12 cards in Home on this phone")
        sees("Alice's laptop")
        sees("GitHub account")
        sees("73de d337 47e5")
        compose.onNodeWithText("Server").assertDoesNotExist()
        tap("Yes, It's the Same")
        step = JoinHomeStep.SignIn("alice")
        sees("so sign in as alice")
        compose.onNodeWithText("Cancel").assertIsDisplayed()
        step = JoinHomeStep.Joining(JoinState.ShowNumber("012345", "no network"))
        sees("012 345")
        compose.onNodeWithContentDescription("0 1 2 3 4 5").assertIsDisplayed()
        sees("Still trying: no network")
        step = JoinHomeStep.Joining(JoinState.Fetching())
        sees("You can leave this screen")
        tap("Cancel")
        step = JoinHomeStep.Joining(JoinState.WasItAdded)
        sees("Does your computer say")
        tap("Yes, It Does")
        step = JoinHomeStep.Joining(JoinState.Switching())
        sees("Finishing")
        compose.onNodeWithText("Cancel").assertDoesNotExist()
        step = JoinHomeStep.Joining(JoinState.Stopping)
        sees("Stopping")
        step = JoinHomeStep.Joining(JoinState.TooLateToCancel)
        sees("too late to cancel")
        step = JoinHomeStep.Joining(JoinState.Joined)
        tap("Done")
        assertEquals(listOf("scan", "mine", "give up", "added", "back"), calls)
    }

    @Test
    fun othersWhoCanUseItAreNamed() {
        step = JoinHomeStep.NotOnlyYou("alices-club/home", listOf("bob", "carol"))
        show()
        sees("bob and carol can use alices-club/home")
        tap("Yes, It's From My Computer")
        assertEquals(listOf("own code"), calls)
    }

    @Test
    fun aServerOfYourOwnNeedsThePhonesKey() {
        step = JoinHomeStep.IsItYours(HomeToJoin("git@git.example.com:alice/home.git", "git.example.com"), 1)
        show()
        sees("git.example.com")
        sees("somebody else's computer")
        compose.onNodeWithText("Computer").assertDoesNotExist()
        tap("Yes, It's the Same")
        step = JoinHomeStep.AddKey("git.example.com", "ecdsa-sha2-nistp256 AAAA holder-android", "The Git server doesn't know this device yet.", tried = false)
        sees("Add this phone's key to your account on git.example.com")
        sees("doesn't know this device yet")
        compose.onNodeWithContentDescription("Copy public key").assertIsDisplayed()
        tap("Share Key")
        tap("I've Added It")
        step = (step as JoinHomeStep.AddKey).copy(tried = true)
        sees("That didn't work yet")
        assertEquals(listOf("mine", "ecdsa-sha2-nistp256 AAAA holder-android", "key is there"), calls)
    }

    @Test
    fun aRefusedCameraLeavesTheFile() {
        refused = true
        show()
        tap("Open Settings")
        tap("Use a recovery file instead")
        assertEquals(listOf("settings", "file"), calls)
    }

    @Test
    fun aPhoneWithoutACameraUsesTheFile() {
        show(hasCamera = false)
        compose.onNodeWithText("Scan the Code").assertDoesNotExist()
        tap("Use a recovery file instead")
    }

    @Test
    fun gitHubIsOpenedWhereItSaysNo() {
        step = JoinHomeStep.NotAllowed("Holder isn't allowed to use alice/home yet.", "https://github.com/settings/installations/1")
        show()
        tap("Open GitHub")
        tap("Try Again")
        assertEquals(listOf("https://github.com/settings/installations/1", "again"), calls)
    }
}
