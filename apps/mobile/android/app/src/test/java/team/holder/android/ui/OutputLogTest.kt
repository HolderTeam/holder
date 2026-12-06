package team.holder.android.ui

import java.time.ZoneOffset
import org.junit.Assert.assertEquals
import org.junit.Test
import team.holder.android.GitSyncNowResult
import team.holder.android.ui.screens.statusText
import team.holder.android.ui.screens.syncNowOutput

class OutputLogTest {
    private var clock = 0L
    private fun log(limit: Int = 200) = OutputLog(limit) { clock }

    @Test
    fun `an output's detail follows it as its own line`() {
        val log = log()
        log.add("Push", Output.needsYou("Failed.", "timed out"))
        log.add("Pull", Output.done("Succeeded.", detail = " "))
        assertEquals(
            listOf(
                OutputEntry(0, "Push", OutputKind.NeedsYou, "Failed."),
                OutputEntry(0, "Push", OutputKind.Detail, "timed out"),
                OutputEntry(0, "Pull", OutputKind.Done, "Succeeded."),
            ),
            log.entries.toList(),
        )
    }

    @Test
    fun `only the latest lines are kept`() {
        val log = log(limit = 3)
        (1..5).forEach { log.add("Sync", OutputKind.Done, "$it") }
        assertEquals(listOf("3", "4", "5"), log.entries.map { it.text })
        // Still counting once full, so the open pane keeps scrolling to the newest.
        assertEquals(5L, log.added)
        log.clear()
        assertEquals(0, log.entries.size)
    }

    @Test
    fun `the closed pane shows the message, not the detail after it`() {
        val log = log()
        assertEquals(null, latestToShow(log.entries))
        log.add("Invite", Output.needsYou("Invited zeth. Couldn't make the project's file, so nothing was sent.", "disk full"))
        assertEquals("Invited zeth. Couldn't make the project's file, so nothing was sent.", latestToShow(log.entries)?.text)
    }

    @Test
    fun `copied output has a time and a source on every line`() {
        clock = 13 * 3_600_000L + 2 * 60_000L + 11_000L
        val log = log()
        log.add("Invite", OutputKind.Progress, "Working…")
        log.add("Invite", Output.done("Invited zeth."))
        assertEquals(
            "13:02:11 Invite: Working…\n13:02:11 Invite: Invited zeth.",
            formatLog(log.entries, ZoneOffset.UTC),
        )
    }

    @Test
    fun `a status reads as a sentence`() {
        assertEquals("Nothing to push.", statusText("nothing_to_push"))
        assertEquals("Succeeded (1 conflict copy preserved).", statusText("succeeded", " (1 conflict copy preserved)"))
    }

    private fun sync(pullError: String? = null, pushError: String? = null) = GitSyncNowResult(
        pullAttempted = true, pullStatus = null, pullError = pullError, pullConflictsResolved = 0,
        pushAttempted = true, pushStatus = null, pushError = pushError,
        pushAheadCount = 0, pushBehindCount = 0, pushLocalHeadCommit = null,
    )

    @Test
    fun `a sync that failed anywhere needs the person, with the error as detail`() {
        assertEquals(Output.done("Synced."), syncNowOutput(sync()))
        assertEquals(Output.needsYou("Couldn't sync.", "no route"), syncNowOutput(sync(pullError = "no route")))
        assertEquals(
            Output.needsYou("Brought in changes, but couldn't send this phone's.", "rejected"),
            syncNowOutput(sync(pushError = "rejected")),
        )
    }
}
