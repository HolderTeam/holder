package team.holder.android.git.github

import org.json.JSONArray
import org.json.JSONObject
import team.holder.android.git.DeviceKeyRequest

/** Finds device requests among a repository's issues. It proves nothing: every check uses the
 * issue's author and their access as GitHub reports them. */
const val DEVICE_REQUEST_LABEL = "holder:device-request"

/** A device asking, through an issue on the repository, to be added as a deploy key. The
 * requester is the issue's author as GitHub reports it, never anything in the body. */
data class DeviceRequestIssue(
    val number: Int,
    val authorId: Long,
    val authorLogin: String,
    /** Null when the body isn't a single complete request. */
    val request: DeviceKeyRequest?,
)

/** Where a device's own request stands, as its issue shows. */
enum class DeviceRequestState { Waiting, Added, Declined }

object DeviceRequests {
    fun title(request: DeviceKeyRequest): String = "Device access request: ${request.deviceName ?: "a device"}"

    fun body(request: DeviceKeyRequest, requestId: String): String =
        "${request.toText()}\nRequest ID: $requestId\n\nSent by Holder. The repository's owner adds the device from their Holder."

    /** The open, labelled issues in a `GET /repos/{owner}/{repo}/issues` response, leaving out
     * pull requests, which that list includes. */
    internal fun parseList(json: String): List<DeviceRequestIssue> {
        val items = JSONArray(json)
        return (0 until items.length()).map { items.getJSONObject(it) }
            .filter { !it.has("pull_request") }
            .map { issue ->
                val user = issue.getJSONObject("user")
                DeviceRequestIssue(
                    number = issue.getInt("number"),
                    authorId = user.getLong("id"),
                    authorLogin = user.getString("login"),
                    request = (DeviceKeyRequest.parse(issue.optString("body")) as? DeviceKeyRequest.Parsed.Found)?.request,
                )
            }
    }

    /** A closed issue as completed means the device was added; closed as not planned, declined. */
    internal fun parseState(json: String): DeviceRequestState {
        val issue = JSONObject(json)
        return when {
            issue.getString("state") == "open" -> DeviceRequestState.Waiting
            issue.optString("state_reason") == "completed" -> DeviceRequestState.Added
            else -> DeviceRequestState.Declined
        }
    }

    /** Whether a collaborator `permission` (admin, write, read, none) lets them push. */
    internal fun canPush(permission: String?): Boolean = permission == "admin" || permission == "write"
}
