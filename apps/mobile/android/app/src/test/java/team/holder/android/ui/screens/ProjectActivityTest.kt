package team.holder.android.ui.screens

import java.time.LocalDateTime
import java.time.ZoneOffset
import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.GitSyncStatus

class ProjectActivityTest {
    private val utc = ZoneOffset.UTC
    private val now = LocalDateTime.of(2026, 12, 7, 12, 0).toEpochSecond(utc)

    private fun status(pushAt: Long? = null, pullAt: Long? = null, uncommitted: Int = 0, error: String? = null) =
        GitSyncStatus(pushAt, pullAt, uncommitted, 0, null, null, error)

    @Test
    fun `a project kept on this device says only when it was edited`() {
        assertEquals(ProjectActivity("Edited 5 minutes ago", null, false), projectActivity(now - 300, null, now, utc))
        assertEquals(ProjectActivity("No cards yet", null, false), projectActivity(null, null, now, utc))
        assertEquals(ProjectActivity("Edited yesterday", null, false), projectActivity(now - 86_400, null, now, utc))
    }

    @Test
    fun `a synced project says how its sync stands, in the Sync page's words`() {
        val edited = now - 3_600
        assertEquals(
            ProjectActivity("Edited 1 hour ago", "Synced 2 minutes ago", false),
            projectActivity(edited, status(pushAt = now - 600, pullAt = now - 120), now, utc),
        )
        assertEquals(ProjectActivity("Edited 1 hour ago", "Not synced yet", false), projectActivity(edited, status(), now, utc))
        assertEquals(
            ProjectActivity("Edited 1 hour ago", "Changes waiting to sync", false),
            projectActivity(edited, status(pullAt = now - 60, uncommitted = 1), now, utc),
        )
    }

    @Test
    fun `only a problem for the person is marked, and being offline isn't one`() {
        assertEquals(
            ProjectActivity("Edited just now", "Sync needs you", true),
            projectActivity(now, status(pullAt = now - 60, error = "authentication required"), now, utc),
        )
        assertEquals(
            ProjectActivity("Edited just now", "Offline · synced 1 minute ago", false),
            projectActivity(now, status(pullAt = now - 60, error = "failed to resolve address for github.com"), now, utc),
        )
        assertEquals(
            ProjectActivity("Edited just now", "Offline", false),
            projectActivity(now, status(error = "could not resolve host"), now, utc),
        )
    }
}
