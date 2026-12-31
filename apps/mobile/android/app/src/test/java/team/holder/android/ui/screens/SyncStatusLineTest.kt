package team.holder.android.ui.screens

import java.time.LocalDateTime
import java.time.ZoneOffset
import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.GitSyncStatus
import team.holder.android.ui.OutputEntry
import team.holder.android.ui.OutputKind
import team.holder.android.ui.paneShown

class SyncStatusLineTest {
    private val utc = ZoneOffset.UTC
    private val now = LocalDateTime.of(2026, 12, 7, 12, 0).toEpochSecond(utc)

    private fun status(pushAt: Long? = null, pullAt: Long? = null, uncommitted: Int = 0, unpushed: Int = 0, error: String? = null) =
        GitSyncStatus(pushAt, pullAt, uncommitted, unpushed, null, null, error)

    @Test
    fun `the line says how current the project is`() {
        assertEquals(SyncStatusLine("Not synced yet", false), syncStatusLine(status(), now, zone = utc))
        assertEquals(
            SyncStatusLine("Up to date · synced 2 minutes ago", false),
            syncStatusLine(status(pushAt = now - 600, pullAt = now - 120), now, zone = utc),
        )
        assertEquals(
            SyncStatusLine("Changes waiting to sync · last synced just now", false),
            syncStatusLine(status(pullAt = now - 5, uncommitted = 1), now, zone = utc),
        )
    }

    @Test
    fun `a failure reads as what it means, not as git said it`() {
        assertEquals(
            SyncStatusLine("No connection. Holder will sync when this phone is back online.", true),
            syncStatusLine(status(pullAt = now - 60, error = "failed to resolve address for github.com"), now, zone = utc),
        )
        // With background sync off, nothing retries on its own.
        assertEquals(
            SyncStatusLine("No connection. Tap Sync now when this phone is back online.", true),
            syncStatusLine(status(error = "failed to resolve address for github.com"), now, backgroundSync = false, zone = utc),
        )
    }

    @Test
    fun `times read as people say them`() {
        assertEquals("1 minute ago", timeAgo(now - 60, now, utc))
        assertEquals("3 hours ago", timeAgo(now - 3 * 3_600, now, utc))
        assertEquals("yesterday", timeAgo(now - 20 * 3_600, now, utc))
        assertEquals("on 1 Dec", timeAgo(now - 6 * 86_400, now, utc))
        // A clock that moved backwards isn't "in the future".
        assertEquals("just now", timeAgo(now + 30, now, utc))
    }

    @Test
    fun `a settings row says where the project syncs`() {
        assertEquals("None. This project is stored on this device only.", remoteSummary(null))
        assertEquals("zeth/notes on GitHub", remoteSummary("git@github.com:zeth/notes.git"))
        assertEquals("ssh://git@host/repo.git", remoteSummary("ssh://git@host/repo.git"))
    }

    @Test
    fun `the device key shows unasked only when it may be needed`() {
        assertEquals(true, defaultShowDeviceKey("ssh://git@host/repo.git", null))
        assertEquals(false, defaultShowDeviceKey("git@github.com:zeth/notes.git", null))
        assertEquals(true, defaultShowDeviceKey("ssh://git@host/repo.git", status()))
        assertEquals(false, defaultShowDeviceKey("ssh://git@host/repo.git", status(pullAt = now)))
    }

    @Test
    fun `without sync details the pane shows only what needs the person`() {
        fun entry(kind: OutputKind) = OutputEntry(0, "Sync", kind, "x")
        assertEquals(false, paneShown(emptyList(), showDetails = false))
        assertEquals(true, paneShown(emptyList(), showDetails = true))
        assertEquals(true, paneShown(listOf(entry(OutputKind.NeedsYou), entry(OutputKind.Detail)), showDetails = false))
        assertEquals(false, paneShown(listOf(entry(OutputKind.NeedsYou), entry(OutputKind.Progress)), showDetails = false))
        assertEquals(false, paneShown(listOf(entry(OutputKind.Done)), showDetails = false))
        // Already said on the page, as a failed sync is in the status line.
        val explained = OutputEntry(0, "Sync", OutputKind.NeedsYou, "Couldn't sync.", onPage = true)
        assertEquals(false, paneShown(listOf(explained), showDetails = false))
        assertEquals(true, paneShown(listOf(explained), showDetails = true))
    }
}
