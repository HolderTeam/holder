package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.GitSyncStatus
import team.holder.android.contract.GitServerKey
import team.holder.android.git.github.JoinOutcome
import team.holder.android.git.github.RepositoryAccess

class SyncErrorTextTest {
    private val refused = "git_remote_fetch failed (rc=-16): authentication required but no callback set"

    private fun status(pullAt: Long?, error: String?) = GitSyncStatus(null, pullAt, 0, 0, null, null, error)

    @Test
    fun aDeviceThatSyncedAndCanNoLongerSeeTheRepository_lostAccess() {
        // As the Pixel 6 showed it after its account was removed from Share Test.
        assertTrue(lostAccessToRepository(RepositoryAccess.NotVisible, status(pullAt = 100, error = refused)))
    }

    @Test
    fun aDeviceStillJoining_orOneThatCanSeeTheRepository_hasNotLostAccess() {
        // Never synced: an invitation not yet accepted, which has its own guidance.
        assertFalse(lostAccessToRepository(RepositoryAccess.NotVisible, status(pullAt = null, error = refused)))
        // Can still push: GitHub is refusing Holder, not the person.
        assertFalse(lostAccessToRepository(RepositoryAccess.Write, status(pullAt = 100, error = refused)))
        // Offline: nothing has changed about access.
        assertFalse(lostAccessToRepository(RepositoryAccess.NotVisible, status(pullAt = 100, error = "Could not resolve host: github.com")))
        assertFalse(lostAccessToRepository(RepositoryAccess.NotVisible, status(pullAt = 100, error = null)))
        assertFalse(lostAccessToRepository(null, status(pullAt = 100, error = refused)))
    }

    @Test
    fun noNetworkIsOffline_notARefusal() {
        // As the Moto showed it with Wi-Fi and data off (#535).
        val raw = "git_remote_fetch failed (rc=-1): failed to resolve address for github.com: " +
            "No address associated with hostname"
        assertEquals(SyncErrorKind.OFFLINE, syncErrorKind(raw))
        assertFalse(syncErrorKind(raw).isRefusal)
        for (other in listOf("connect: Network is unreachable", "failed to connect to github.com: Connection timed out",
                "Software caused connection abort", "Could not resolve host: github.com")) {
            assertEquals(other, SyncErrorKind.OFFLINE, syncErrorKind(other))
        }
    }

    @Test
    fun aRefusedSignInOrMissingRepository_isARefusal() {
        val refused = "git_remote_fetch failed (rc=-16): ERROR: Permission denied (publickey)"
        assertEquals(SyncErrorKind.AUTH, syncErrorKind(refused))
        assertTrue(syncErrorKind(refused).isRefusal)
        val missing = "ERROR: Repository not found."
        assertEquals(SyncErrorKind.NOT_FOUND, syncErrorKind(missing))
        assertTrue(syncErrorKind(missing).isRefusal)
        assertEquals(SyncErrorKind.OTHER, syncErrorKind("Pull blocked by staged or unresolved Git changes"))
        assertFalse(SyncErrorKind.OTHER.isRefusal)
    }

    @Test
    fun aServerThePhoneCantVouchFor_isAskedAbout_notARefusal() {
        // As core says them (RemoteGit.cpp); the host's name mustn't decide the kind.
        val unknown = "git_remote_fetch failed (rc=-17): This device hasn't connected to timeout.example before, and " +
            "nobody has said to trust its key yet."
        val changed = "git.example.com has a different key from the one this device knows it by, so Holder didn't " +
            "connect. Someone may be pretending to be it."
        assertEquals(SyncErrorKind.SERVER_UNKNOWN, syncErrorKind(unknown))
        assertEquals(SyncErrorKind.SERVER_CHANGED, syncErrorKind(changed))
        for (kind in listOf(syncErrorKind(unknown), syncErrorKind(changed))) {
            assertTrue(kind.isAboutServer)
            assertFalse(kind.isRefusal)
        }
        assertFalse(SyncErrorKind.AUTH.isAboutServer)
    }

    @Test
    fun aServersName_hasItsPortOnlyWhenUnusual() {
        fun name(host: String, port: Int) = serverName(GitServerKey(host, port, "ssh-ed25519 AAAA", "SHA256:x", trustedElsewhere = false))
        assertEquals("git.example.com", name("git.example.com", 22))
        assertEquals("git.example.com:2222", name("git.example.com", 2222))
        assertEquals("[fd00::1]:2222", name("fd00::1", 2222))
    }

    @Test
    fun syncNowOutcome_saysWhatHappened() {
        assertEquals("Couldn't sync.", syncNowOutcome(true, "failed to resolve address for github.com", false, null, ""))
        assertEquals("Brought in changes (1 conflict copy preserved), but couldn't send this phone's.",
            syncNowOutcome(true, null, true, "Permission denied (publickey)", " (1 conflict copy preserved)"))
        assertEquals("Synced.", syncNowOutcome(true, null, true, null, ""))
        assertEquals("Nothing to sync.", syncNowOutcome(false, null, false, null, ""))
    }

    @Test
    fun aRefusalIsPutDownToGitHubOnlyForAProjectOnGitHub() {
        assertEquals("GitHub refused to sync this project.", syncErrorSummary(SyncErrorKind.AUTH))
        assertEquals("The Git server didn't accept this device's key.", syncErrorSummary(SyncErrorKind.AUTH, onGitHub = false))
    }

    @Test
    fun whatToDoAboutARefusalDependsOnWhatTheAccountMayDo() {
        assertTrue(refusedText("alice", RepositoryAccess.NotVisible).contains("Ask alice to invite you"))
        assertTrue(refusedText("alice", RepositoryAccess.Read).contains("only read this project"))
        assertTrue(refusedText("alice", RepositoryAccess.Write).contains("Check that Holder is allowed"))
        assertTrue(refusedText("alice", null).contains("Try again"))
    }

    @Test
    fun someoneWhoCouldntJoinIsToldWhoToAsk() {
        assertEquals(null, notJoinedText("bob", JoinOutcome.Joined))
        assertEquals("The invitation has run out. Ask whoever sent you the file to invite bob again.", notJoinedText("bob", JoinOutcome.InvitationExpired))
        assertTrue(notJoinedText("bob", JoinOutcome.NotInvited)!!.startsWith("bob hasn't been invited to this project."))
        assertTrue(notJoinedText(null, JoinOutcome.NotInvited)!!.startsWith("This account hasn't been invited"))
    }

    @Test
    fun `cards that couldn't be fetched say why, and don't promise that waiting helps`() {
        assertEquals(
            "The project is open to you, but its cards couldn't be fetched. Holder was told: the SSL certificate is invalid.",
            cardsNotFetchedText("git_remote_fetch failed (rc=-1): the SSL certificate is invalid"),
        )
        assertEquals("The project is open to you, but its cards couldn't be fetched.", cardsNotFetchedText(null))
        assertTrue(cardsNotFetchedText("failed to resolve address for github.com").contains("back online"))
        assertTrue(cardsNotFetchedText("remote: Repository not found.").contains("GitHub didn't let Holder"))
    }

    @Test
    fun onlyAServerOfTheirOwnThatRefusedTheKeyNeedsIt() {
        val own = "ssh://git@git.example.org/alice/garden.git"
        assertTrue(needsKeyOnServer(own, SyncErrorKind.AUTH))
        assertTrue(needsKeyOnServer("git@git.example.org:alice/garden.git", SyncErrorKind.AUTH))
        assertFalse(needsKeyOnServer(own, SyncErrorKind.OFFLINE))
        assertFalse(needsKeyOnServer(own, null))
        // GitHub syncs with the sign-in, and no key helps over https.
        assertFalse(needsKeyOnServer("git@github.com:alice/garden.git", SyncErrorKind.AUTH))
        assertFalse(needsKeyOnServer("https://git.example.org/alice/garden.git", SyncErrorKind.AUTH))
        assertFalse(needsKeyOnServer(null, SyncErrorKind.AUTH))
    }
}
