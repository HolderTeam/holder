package team.holder.android.ui.screens

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.OpenedFile
import team.holder.android.git.github.InviteResult

class InviteTextTest {
    @Test
    fun `someone whose file couldn't name their invitation accepts it on GitHub first`() {
        assertEquals(
            "I've shared my Holder project \"Family\" with you.\n" +
                "1. Accept the invitation: https://github.com/alice/family/invitations\n" +
                "2. Open the attached file in Holder. I'll send you its password separately.",
            shareProjectMessage("Family", "https://github.com/alice/family/invitations", encrypted = true),
        )
    }

    @Test
    fun `the file is otherwise all there is to open, with no password for a plain project`() {
        assertEquals(
            "I've shared my Holder project \"Family\" with you.\nOpen the attached file in Holder.",
            shareProjectMessage("Family", invitationUrl = null, encrypted = false),
        )
    }

    @Test
    fun `the page says what was done`() {
        assertEquals("Invited bob.", sentSummary("bob", InviteResult.Invited))
        assertEquals("bob can already push.", sentSummary("bob", InviteResult.AlreadyCollaborator))
        assertEquals(null, sentSummary(null, null))
    }

    @Test
    fun `a file still owed after an invite is retried alone, for the same person only`() {
        val owed = Sent("bob", InviteResult.Invited, file = null)
        assertEquals(owed, owedFile(owed, "Bob"))
        assertEquals(null, owedFile(owed, "carol"))
        assertEquals(null, owedFile(Sent("bob", InviteResult.Invited, file = "{}"), "bob"))
        assertEquals(null, owedFile(Sent(null, null, file = null), null))
    }

    @Test
    fun `an owed file stays retryable when the page can no longer invite`() {
        val owed = Sent("bob", InviteResult.Invited, file = null)
        assertEquals(owed, owedRetry(owed, canInvite = false, typed = null))
        assertEquals(owed, owedRetry(owed, canInvite = true, typed = "bob"))
        assertEquals(null, owedRetry(owed, canInvite = true, typed = "carol"))
        assertEquals(null, owedRetry(Sent(null, null, file = null), canInvite = false, typed = null))
    }

    @Test
    fun `a plain project's file is recognised, and needs no password`() {
        val plain = """{"format":"holder-message","version":1,"id":"m","type":"recovery.key","created_at":1,""" +
            """"payload":{"version":1,"plain_project":{"project_id":"p","git_remote_url":"git@github.com:a/b.git"}}}"""
        assertTrue(OpenedFile.of(plain) is OpenedFile.RecoveryKey)
        assertTrue(OpenedFile.isPlainProjectFile(plain))
        assertFalse(OpenedFile.isPlainProjectFile("""{"format":"holder-message","payload":{"kdf":{},"cipher":{}}}"""))
        assertFalse(OpenedFile.isPlainProjectFile("not json"))
    }
}
