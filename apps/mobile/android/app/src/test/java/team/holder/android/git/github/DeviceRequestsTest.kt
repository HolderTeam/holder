package team.holder.android.git.github

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import team.holder.android.git.DeviceKeyRequest

class DeviceRequestsTest {
    private val key = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf"
    private val request = DeviceKeyRequest(key, "Pixel 6", "alice/family")

    private fun issue(number: Int, login: String, id: Long, body: String, pullRequest: Boolean = false) =
        org.json.JSONObject()
            .put("number", number)
            .put("user", org.json.JSONObject().put("login", login).put("id", id))
            .put("body", body)
            .apply { if (pullRequest) put("pull_request", org.json.JSONObject()) }

    @Test
    fun aRequestsBodyReadsBackAsTheSameRequest() {
        val body = DeviceRequests.body(request, "id-1")
        val parsed = DeviceRequests.parseList(org.json.JSONArray().put(issue(3, "bob", 42, body)).toString()).single()
        assertEquals(3, parsed.number)
        assertEquals(42L, parsed.authorId)
        assertEquals("bob", parsed.authorLogin)
        assertEquals(request, parsed.request)
    }

    @Test
    fun pullRequestsAreLeftOutAndUnreadableBodiesKept() {
        val list = org.json.JSONArray()
            .put(issue(1, "bob", 42, "Please add my laptop"))
            .put(issue(2, "bob", 42, DeviceRequests.body(request, "id"), pullRequest = true))
        val parsed = DeviceRequests.parseList(list.toString())
        assertEquals(listOf(1), parsed.map { it.number })
        assertNull(parsed.single().request)
    }

    @Test
    fun anIssuesStateSaysWhetherTheDeviceWasAdded() {
        assertEquals(DeviceRequestState.Waiting, DeviceRequests.parseState("""{"state":"open","state_reason":null}"""))
        assertEquals(DeviceRequestState.Added, DeviceRequests.parseState("""{"state":"closed","state_reason":"completed"}"""))
        assertEquals(DeviceRequestState.Declined, DeviceRequests.parseState("""{"state":"closed","state_reason":"not_planned"}"""))
    }

    @Test
    fun onlyAdminAndWriteCanPush() {
        assertTrue(DeviceRequests.canPush("admin"))
        assertTrue(DeviceRequests.canPush("write"))
        assertFalse(DeviceRequests.canPush("read"))
        assertFalse(DeviceRequests.canPush("none"))
        assertFalse(DeviceRequests.canPush(null))
    }
}
