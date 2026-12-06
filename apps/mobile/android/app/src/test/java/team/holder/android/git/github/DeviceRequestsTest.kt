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
        val parsed = DeviceRequests.parseList(org.json.JSONArray().put(issue(3, "bob", 42, body)).toString(), "alice/family").single()
        assertEquals("alice/family", parsed.repository)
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
        val parsed = DeviceRequests.parseList(list.toString(), "alice/family")
        assertEquals(listOf(1), parsed.map { it.number })
        assertNull(parsed.single().request)
    }

    @Test
    fun anIssuesStateSaysWhetherTheDeviceWasAdded() {
        assertEquals(DeviceRequestState.Waiting, DeviceRequests.parseState("""{"state":"open","state_reason":null}"""))
        assertEquals(DeviceRequestState.Added, DeviceRequests.parseState("""{"state":"closed","state_reason":"completed"}"""))
        assertEquals(DeviceRequestState.Declined, DeviceRequests.parseState("""{"state":"closed","state_reason":"not_planned"}"""))
    }

    private fun snapshot(state: String = "open", label: String = DEVICE_REQUEST_LABEL, id: Long = 42, body: String = DeviceRequests.body(request, "id")) =
        DeviceRequests.parseSnapshot(
            issue(3, "bob", id, body)
                .put("state", state)
                .put("labels", org.json.JSONArray().put(org.json.JSONObject().put("name", label)))
                .toString(),
            "alice/family",
        )

    @Test
    fun aRequestIsAddedOnlyIfItIsStillTheOneShown() {
        val shown = snapshot().issue
        assertTrue(DeviceRequests.unchanged(shown, snapshot()))
        assertFalse(DeviceRequests.unchanged(shown, snapshot(state = "closed")))
        assertFalse(DeviceRequests.unchanged(shown, snapshot(label = "bug")))
        assertFalse(DeviceRequests.unchanged(shown, snapshot(id = 7)))
        val otherKey = DeviceKeyRequest("ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl", "Pixel 6", "alice/family")
        assertFalse(DeviceRequests.unchanged(shown, snapshot(body = DeviceRequests.body(otherKey, "id"))))
    }

    @Test
    fun graphQlSaysWhetherAnIssueWasEdited() {
        assertEquals(false, GitHubApi.issueEditedFrom("""{"data":{"repository":{"issue":{"lastEditedAt":null}}}}"""))
        assertEquals(true, GitHubApi.issueEditedFrom("""{"data":{"repository":{"issue":{"lastEditedAt":"2026-12-06T01:00:00Z"}}}}"""))
        assertNull(GitHubApi.issueEditedFrom("""{"data":{"repository":null},"errors":[{"message":"Not found"}]}"""))
        // Missing evidence never passes as unedited.
        assertNull(GitHubApi.issueEditedFrom("""{"data":{"repository":{"issue":{}}}}"""))
        assertNull(
            GitHubApi.issueEditedFrom("""{"data":{"repository":{"issue":{"lastEditedAt":null}}},"errors":[{"message":"partial"}]}"""),
        )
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
