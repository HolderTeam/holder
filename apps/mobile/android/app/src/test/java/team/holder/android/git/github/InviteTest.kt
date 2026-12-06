package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Test

class InviteTest {
    @Test
    fun `a GitHub username is taken as typed, without an at sign`() {
        assertEquals("zeth", DeviceRequests.loginName(" @zeth "))
        assertEquals("holder-team-testing", DeviceRequests.loginName("holder-team-testing"))
        for (bad in listOf("", "-zeth", "ze th", "zeth/holder", "../zeth", "a".repeat(40))) {
            assertEquals(bad, null, DeviceRequests.loginName(bad))
        }
    }
}
