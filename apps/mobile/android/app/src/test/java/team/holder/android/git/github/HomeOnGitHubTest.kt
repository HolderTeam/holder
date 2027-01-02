package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import team.holder.android.ui.whatIsOnGitHub
import java.time.Instant
import java.time.ZoneOffset

class HomeOnGitHubTest {
    private val own = "11111111-1111-4111-8111-111111111111"
    private val old = "22222222-2222-4222-8222-222222222222"
    private val latest = "33333333-3333-4333-8333-333333333333"

    private fun repository(name: String, pushed: String? = "2027-01-01T10:00:00Z", owner: String = "alice") =
        """{"name": "$name", "owner": {"login": "$owner"}, "pushed_at": ${pushed?.let { "\"$it\"" }}}"""

    private fun find(vararg repositories: String): HomeOnGitHub? =
        otherHomeIn(parseListedRepositories("""{"total_count": 9, "repositories": [${repositories.joinToString()}]}"""), "Alice", own)

    @Test
    fun `the Home that changed last is found`() {
        assertEquals(
            HomeOnGitHub("holder-home-$latest", Instant.parse("2027-01-01T10:00:00Z")),
            find(
                repository("holder-home-$old", "2026-03-01T10:00:00Z"),
                repository("holder-home-$latest"),
                repository("holder-garden-$old", "2027-01-02T10:00:00Z"),
            ),
        )
    }

    @Test
    fun `nothing else is taken for one`() {
        assertNull(
            find(
                repository("holder-home-$own"), // From an earlier try here.
                repository("holder-home-$old", owner = "bob"),
                repository("holder-home-garden-$old"),
                repository("holder-home-made-recipes"),
                repository("my-holder-home-$old"),
                """{"name": "no-owner"}""",
            ),
        )
        assertNull(find())
    }

    @Test
    fun `one without a date still counts, and the date is left out`() {
        val found = find(repository("holder-home-$old", pushed = null))!!
        assertNull(found.lastChanged)
        assertEquals(false, "last changed" in whatIsOnGitHub(found))
        assertEquals(true, "2027" in whatIsOnGitHub(find(repository("holder-home-$old"))!!, ZoneOffset.UTC))
    }
}
