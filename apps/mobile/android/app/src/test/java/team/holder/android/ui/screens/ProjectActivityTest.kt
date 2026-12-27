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
    fun `a project kept on this device says how many cards, and when one was edited`() {
        assertEquals(ProjectActivity("12 cards · Edited 5 min ago", null, false), projectActivity(12, now - 300, null, now, utc))
        assertEquals(ProjectActivity("1 card · Edited 2 hr ago", null, false), projectActivity(1, now - 7_200, null, now, utc))
        assertEquals(ProjectActivity("3 cards · Edited yesterday", null, false), projectActivity(3, now - 86_400, null, now, utc))
        assertEquals(ProjectActivity("No cards yet", null, false), projectActivity(0, null, null, now, utc))
        // Opened from its file, but its cards never came.
        val neverFetched = GitSyncStatus(now, null, 0, 0, "up_to_date", "failed", "the SSL certificate is invalid")
        assertEquals("Cards not here yet · Sync needs you", projectActivity(0, null, neverFetched, now, utc).text)
        assertEquals("No cards yet · Synced just now", projectActivity(0, null, neverFetched.copy(lastPullAt = now, lastPullStatus = "succeeded", lastSyncError = null), now, utc).text)
        // Every card in the trash: none live, but it was edited.
        assertEquals(ProjectActivity("No cards · Edited just now", null, false), projectActivity(0, now, null, now, utc))
    }

    @Test
    fun `a project no server has a copy of says so, and it isn't a problem`() {
        assertEquals(
            ProjectActivity("2 cards · Edited just now", "Only on this device", false),
            projectActivity(2, now, null, now, utc, onlyHere = true),
        )
        // One with a server whose status isn't read yet doesn't claim to be only here.
        assertEquals("2 cards · Edited just now", projectActivity(2, now, null, now, utc).text)
        // Known before its cards are counted.
        assertEquals("Only on this device", projectActivity(null, null, null, now, utc, onlyHere = true).text)
    }

    @Test
    fun `a synced project says how its sync stands, in short`() {
        val edited = now - 3_600
        assertEquals(
            ProjectActivity("4 cards · Edited 1 hr ago", "Synced 2 min ago", false),
            projectActivity(4, edited, status(pushAt = now - 600, pullAt = now - 120), now, utc),
        )
        assertEquals(ProjectActivity("4 cards · Edited 1 hr ago", "Not synced yet", false), projectActivity(4, edited, status(), now, utc))
        assertEquals(
            ProjectActivity("4 cards · Edited 1 hr ago", "Waiting to sync", false),
            projectActivity(4, edited, status(pullAt = now - 60, uncommitted = 1), now, utc),
        )
    }

    @Test
    fun `only a problem for the person is marked, and being offline isn't one`() {
        assertEquals(
            ProjectActivity("1 card · Edited just now", "Sync needs you", true),
            projectActivity(1, now, status(pullAt = now - 60, error = "authentication required"), now, utc),
        )
        assertEquals(
            ProjectActivity("1 card · Edited just now", "Offline", false),
            projectActivity(1, now, status(pullAt = now - 60, error = "failed to resolve address for github.com"), now, utc),
        )
    }

    @Test
    fun `the short form only shortens minutes and hours`() {
        assertEquals("5 min ago", timeAgo(now - 300, now, utc, short = true))
        assertEquals("5 minutes ago", timeAgo(now - 300, now, utc))
        assertEquals("just now", timeAgo(now - 10, now, utc, short = true))
        assertEquals("on 1 Dec", timeAgo(now - 6 * 86_400, now, utc, short = true))
    }

    @Test
    fun `cards not yet counted are left unsaid, never "No cards yet"`() {
        assertEquals(ProjectActivity(null, null, false), projectActivity(null, null, null, now, utc))
        assertEquals("", projectActivity(null, null, null, now, utc).text)
        assertEquals(
            ProjectActivity(null, "Synced 2 min ago", false),
            projectActivity(null, null, status(pullAt = now - 120), now, utc),
        )
        assertEquals("Synced 2 min ago", projectActivity(null, null, status(pullAt = now - 120), now, utc).text)
        // Only a confirmed zero is empty.
        assertEquals("No cards yet · Synced 2 min ago", projectActivity(0, null, status(pullAt = now - 120), now, utc).text)
    }
}
