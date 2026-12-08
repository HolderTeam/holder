package team.holder.android.git.github

import android.util.Log
import java.io.IOException
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONArray
import org.json.JSONObject

private val API_BASE = GitHubEnvironment.API_BASE_URL
private val JSON_MEDIA_TYPE = "application/json; charset=UTF-8".toMediaType()
private val GRAPHQL_URL = GitHubEnvironment.API_BASE_URL + "/graphql"

internal data class GitHubInstallation(
    val id: Long,
    val accountId: Long,
    val accountLogin: String,
    val accountType: String,
) {
    /** Hand-constructed rather than read from a `html_url` field on the installation
     * object -- unverified whether that field is even present on `GET /user/installations`'
     * response shape, whereas this exact URL shape (`https://github.com/settings/
     * installations/{id}`) is confirmed directly from this design phase's own screenshots.
     * Only ever used for a "User"-type installation (personal-account-only, see the plan's
     * "Personal accounts only" section) -- an org installation's settings URL takes a
     * different shape this app never needs, by design. */
    val settingsUrl: String get() = "https://github.com/settings/installations/$id"
}

/** The authenticated account's numeric ID is the stable binding. Its login is deliberately
 * retained only for display and GitHub URL construction after that binding has succeeded. */
internal data class GitHubAuthenticatedUser(val id: Long, val login: String)

/** Part of the public protocol surface (returned from [GitHubConnection.createRepository]),
 * unlike [GitHubInstallation] which stays purely internal. */
/** A repository on GitHub; [private] is false for a public one. */
data class GitHubRepo(val ownerLogin: String, val name: String, val sshUrl: String, val private: Boolean)

/** What the signed-in GitHub account may do with a repository, as GitHub reports it. */
enum class RepositoryAccess {
    /** Owner, or an organisation admin: can add deploy keys. */
    Admin,

    /** A collaborator who can push but not add deploy keys. */
    Write,
    Read,

    /** GitHub doesn't show the repository to this account through Holder's app: no access, or
     * the app hasn't been given the repository. */
    NotVisible,

    /** GitHub showed the repository without this account's permissions (it can, for a public
     * one). */
    Unknown,
}

/** Whether [login] can add devices to [owner]'s repository. [access] decides when GitHub
 * answered; the owner's name only when it didn't ([access] null, the check failed) or didn't
 * show the repository, where the owner still gets the route to grant Holder's app access. */
fun canAddDevices(access: RepositoryAccess?, login: String, owner: String): Boolean = when (access) {
    RepositoryAccess.Admin -> true
    RepositoryAccess.Write, RepositoryAccess.Read -> false
    RepositoryAccess.NotVisible, RepositoryAccess.Unknown, null -> login.equals(owner, ignoreCase = true)
}

/** Whether a key is a deploy key on a repository, and its ID there when known. */
internal data class KeyOnRepo(val found: Boolean, val keyId: Long?) {
    companion object {
        val NotFound = KeyOnRepo(found = false, keyId = null)
    }
}

internal sealed interface CreateRepositoryResponse {
    data class Created(val repository: GitHubRepo) : CreateRepositoryResponse
    data class NameAlreadyExists(val responseBody: String) : CreateRepositoryResponse
}

/** [GrantedPush]: they had other access, as an organization's read role, and GitHub gave them
 * push access at once instead of inviting them. */
enum class InviteResult { Invited, AlreadyCollaborator, GrantedPush, NoSuchAccount }

/** GitHub's answer to an invitation; [Refused] for a refusal that may only mean no such account. */
sealed interface InviteResponse {
    data object Invited : InviteResponse
    data object AlreadyCollaborator : InviteResponse
    data class Refused(val error: GitHubError) : InviteResponse
}

/** A deploy key as GitHub has it: [key] is `<algorithm> <base64>`. */
data class GitHubDeployKey(val title: String, val key: String)

internal sealed interface AddDeployKeyResponse {
    /** [keyId] is the new key's ID, or null if GitHub's answer didn't give one. */
    data class Added(val keyId: Long?) : AddDeployKeyResponse
    data class KeyAlreadyInUse(val responseBody: String) : AddDeployKeyResponse
}

/**
 * Raw GitHub REST calls plus the mapping from GitHub's actual wire-level responses to
 * [GitHubError] -- internal plumbing behind [GitHubConnection]'s protocol surface, not part
 * of the protocol itself (see the plan's "Holder GitHub protocol" section: a future Swift/
 * GTK/WinUI implementation reproduces the *behavior* this encodes, not this file). Every
 * function here takes an already-minted access token; none of them refresh one themselves.
 * [GitHubConnection] obtains authority and a token separately for every HTTP request.
 */
internal object GitHubApi {
    /** `GET /user` -- authenticates the bearer to a stable numeric account identity before
     * any installation-derived personal-account decision is made. */
    fun authenticatedUser(client: OkHttpClient, accessToken: String): GitHubResult<GitHubAuthenticatedUser> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/user").build()
            client.newCall(request).execute().use { response ->
                val body = response.body.string()
                if (!response.isSuccessful) {
                    mapGenericError<GitHubAuthenticatedUser>(response.code, body)
                } else {
                    val user = JSONObject(body)
                    GitHubResult.Success(GitHubAuthenticatedUser(user.getLong("id"), user.getString("login")))
                }
            }
        }.getOrElse { networkFailure(it) }

    /** `GET /user/installations` -- every installation this token can see, personal or
     * organizational. [GitHubConnection] is the one that filters for a "User"-type entry
     * (personal-account-only, per the plan); this function returns the raw list. */
    fun listInstallations(client: OkHttpClient, accessToken: String): GitHubResult<List<GitHubInstallation>> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/user/installations").build()
            client.newCall(request).execute().use { response ->
                val body = response.body.string()
                if (!response.isSuccessful) {
                    mapGenericError<List<GitHubInstallation>>(response.code, body)
                } else {
                    val installations = JSONObject(body).getJSONArray("installations")
                    GitHubResult.Success(
                        List(installations.length()) { index ->
                            val installation = installations.getJSONObject(index)
                            val account = installation.getJSONObject("account")
                            GitHubInstallation(
                                id = installation.getLong("id"),
                                accountId = account.getLong("id"),
                                accountLogin = account.getString("login"),
                                accountType = account.getString("type"),
                            )
                        },
                    )
                }
            }
        }.getOrElse { networkFailure(it) }

    /** Installation handles are mutable, so the sole personal-installation selection rule
     * compares the installation's account ID with `GET /user`'s authenticated numeric ID. */
    internal fun personalInstallationFor(
        user: GitHubAuthenticatedUser,
        installations: List<GitHubInstallation>,
    ): GitHubInstallation? = installations.firstOrNull {
        it.accountType == "User" && it.accountId == user.id
    }

    /** `POST /user/repos`, with [description] set to the project's own human-readable name
     * (the repo's own `name` is a `holder-<slug>-<project id>` name instead -- see
     * [GitHubConnection.ensureProjectRepo]'s doc comment for why a Holder project's freeform
     * display name, e.g. containing spaces or apostrophes, is never used directly as a GitHub
     * repo name). Note [description] -- and the repo name's own slug -- are visible on GitHub
     * regardless of [private]: an encrypted project's card *contents* stay protected, but its
     * name does not, which is exactly what the New Project dialog's Encrypted+Public warning
     * calls out. A `422` name collision is returned as [CreateRepositoryResponse.NameAlreadyExists]
     * so [GitHubConnection] can release the control-plane gate before independently gating the
     * verification `GET /repos/{login}/{name}`. */
    fun createRepository(
        client: OkHttpClient,
        accessToken: String,
        name: String,
        description: String,
        private: Boolean = true,
    ): GitHubResult<CreateRepositoryResponse> = runCatching {
        val payload = JSONObject().put("name", name).put("private", private).put("description", description)
        val request = authedRequest(accessToken, "$API_BASE/user/repos")
            .post(payload.toString().toRequestBody(JSON_MEDIA_TYPE))
            .build()
        client.newCall(request).execute().use { response ->
            val body = response.body.string()
            when {
                response.isSuccessful -> {
                    Log.d("GitHubApi", "createRepository: POST /user/repos succeeded for $name")
                    GitHubResult.Success(CreateRepositoryResponse.Created(JSONObject(body).toGitHubRepo()))
                }
                // GitHub's actual message for this case (worth reconfirming against a live
                // response before relying on it further): a top-level "message" of
                // "Repository creation failed." with an errors[].message of
                // "name already exists on this account".
                response.code == 422 && body.contains("name already exists") -> {
                    Log.d("GitHubApi", "createRepository: $name already exists; caller must verify it")
                    GitHubResult.Success(CreateRepositoryResponse.NameAlreadyExists(body))
                }
                else -> {
                    Log.w("GitHubApi", "createRepository: POST /user/repos returned HTTP ${response.code}: $body")
                    mapGenericError(response.code, body)
                }
            }
        }
    }.getOrElse { networkFailure(it) }

    /** `POST /repos/{owner}/{repo}/keys`. On a `403`/`404` -- the installation doesn't cover
     * this specific repo, see the plan's "Selective-repository installations" section --
     * maps to [GitHubError.RepositoryNotAccessible] rather than a bare failure. On a `422`
     * "key already in use", GitHub's message doesn't distinguish "already a deploy key on
     * *this* repo" (a genuine retried call -- success) from "already a deploy key on some
     * *other* repo" (this key can never work here at all -- a real failure, not an idempotency
     * case) -- these are two very different outcomes with the identical response shape, so
     * [AddDeployKeyResponse.KeyAlreadyInUse] returns that conditional outcome to
     * [GitHubConnection], which releases the POST's gate before independently gating the
     * verification `GET .../keys`. */
    fun addDeployKey(
        client: OkHttpClient,
        accessToken: String,
        owner: String,
        repo: String,
        title: String,
        publicKeyLine: String,
        installationSettingsUrl: String,
    ): GitHubResult<AddDeployKeyResponse> = runCatching {
        val payload = JSONObject().put("title", title).put("key", publicKeyLine).put("read_only", false)
        val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/keys")
            .post(payload.toString().toRequestBody(JSON_MEDIA_TYPE))
            .build()
        client.newCall(request).execute().use { response ->
            val body = response.body.string()
            when {
                response.isSuccessful -> {
                    Log.d("GitHubApi", "addDeployKey: POST /repos/$owner/$repo/keys succeeded")
                    GitHubResult.Success(AddDeployKeyResponse.Added(keyIdIn(runCatching { JSONObject(body) }.getOrNull())))
                }
                // GitHub's actual message for this case (same reconfirm-against-a-live-
                // response caveat as createRepository's collision check above): an
                // errors[].message of "key is already in use".
                response.code == 422 && body.contains("key is already in use") -> {
                    GitHubResult.Success(AddDeployKeyResponse.KeyAlreadyInUse(body))
                }
                response.code == 403 || response.code == 404 -> {
                    Log.w("GitHubApi", "addDeployKey: $owner/$repo not accessible (HTTP ${response.code})")
                    GitHubResult.Failure(GitHubError.RepositoryNotAccessible("$owner/$repo", installationSettingsUrl))
                }
                else -> {
                    Log.w("GitHubApi", "addDeployKey: POST /repos/$owner/$repo/keys returned HTTP ${response.code}: $body")
                    mapGenericError(response.code, body)
                }
            }
        }
    }.getOrElse { networkFailure(it) }

    /** `GET /repos/{owner}/{repo}/keys` -- the actual check behind addDeployKey's `422`
     * verification. GitHub's list response gives each key's `key` field as just
     * `"<algorithm> <base64>"`, no comment, so compare against [publicKeyLine]'s own first two
     * space-separated fields, never the raw strings (our own line always carries a trailing
     * comment the list response never does). Fails closed: any error listing the repo's keys
     * (network, auth, whatever) means "not verified," never "assume it's fine." Found, it
     * also gives that key's ID, or null if the list didn't say. */
    fun findKeyOnThisRepo(
        client: OkHttpClient,
        accessToken: String,
        owner: String,
        repo: String,
        publicKeyLine: String,
    ): KeyOnRepo {
        val ourKeyValue = publicKeyLine.trim().split(Regex("\\s+")).take(2).joinToString(" ")
        val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/keys").build()
        return runCatching {
            client.newCall(request).execute().use { response ->
                if (!response.isSuccessful) return@runCatching KeyOnRepo.NotFound
                val keys = JSONArray(response.body.string())
                (0 until keys.length()).map { keys.getJSONObject(it) }
                    .firstOrNull { it.getString("key").trim().split(Regex("\\s+")).take(2).joinToString(" ") == ourKeyValue }
                    ?.let { KeyOnRepo(found = true, keyId = keyIdIn(it)) }
                    ?: KeyOnRepo.NotFound
            }
        }.getOrElse {
            Log.w("GitHubApi", "findKeyOnThisRepo: couldn't list $owner/$repo's keys to verify", it)
            KeyOnRepo.NotFound
        }
    }

    private fun keyIdIn(key: JSONObject?): Long? = key?.optLong("id", 0L)?.takeIf { it > 0 }

    /** `GET /repos/{owner}/{repo}/keys/{id}`: the key's title, which only the repository's
     * admins can set, and the key itself; null when GitHub answers 404, which may also mean no
     * access. */
    fun deployKey(client: OkHttpClient, accessToken: String, owner: String, repo: String, keyId: Long): GitHubResult<GitHubDeployKey?> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/keys/$keyId").build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                when {
                    response.isSuccessful -> JSONObject(text).let { GitHubResult.Success(GitHubDeployKey(it.getString("title"), it.getString("key"))) }
                    response.code == 404 -> GitHubResult.Success(null)
                    else -> mapGenericError(response.code, text)
                }
            }
        }.getOrElse { networkFailure(it) }

    /** Whether [owner]/[repo]'s key list, read in full, has the key [keyId]: a successful list
     * is what proves a key absent, where a 404 for the key alone may only mean no access. */
    fun deployKeyListed(client: OkHttpClient, accessToken: String, owner: String, repo: String, keyId: Long): GitHubResult<Boolean> {
        var page = 1
        while (true) {
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/keys?per_page=100&page=$page").build()
            val keys = runCatching {
                client.newCall(request).execute().use { response ->
                    val text = response.body.string()
                    if (!response.isSuccessful) return mapGenericError(response.code, text)
                    JSONArray(text)
                }
            }.getOrElse { return networkFailure(it) }
            if ((0 until keys.length()).any { keyIdIn(keys.getJSONObject(it)) == keyId }) return GitHubResult.Success(true)
            if (keys.length() < 100) return GitHubResult.Success(false)
            page++
        }
    }

    fun getRepository(client: OkHttpClient, accessToken: String, owner: String, repo: String): GitHubResult<GitHubRepo> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo").build()
            client.newCall(request).execute().use { response ->
                val body = response.body.string()
                if (!response.isSuccessful) {
                    mapGenericError(response.code, body)
                } else {
                    GitHubResult.Success(JSONObject(body).toGitHubRepo())
                }
            }
        }.getOrElse { networkFailure(it) }

    /** `GET /repos/{owner}/{repo}`, for its `permissions`: whether the signed-in account can add
     * deploy keys there, whatever the owner's name in the remote URL says (an organisation, or
     * an account renamed since). */
    fun repositoryAccess(client: OkHttpClient, accessToken: String, owner: String, repo: String): GitHubResult<RepositoryAccess> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo").build()
            client.newCall(request).execute().use { response ->
                repositoryAccessFrom(response.code, response.body.string())
            }
        }.getOrElse { networkFailure(it) }

    internal fun repositoryAccessFrom(httpStatus: Int, body: String): GitHubResult<RepositoryAccess> = when {
        httpStatus == 404 -> GitHubResult.Success(RepositoryAccess.NotVisible)
        httpStatus !in 200..299 -> mapGenericError(httpStatus, body)
        else -> {
            val permissions = JSONObject(body).optJSONObject("permissions")
            GitHubResult.Success(
                when {
                    permissions == null -> RepositoryAccess.Unknown
                    permissions.optBoolean("admin") -> RepositoryAccess.Admin
                    permissions.optBoolean("push") -> RepositoryAccess.Write
                    else -> RepositoryAccess.Read
                },
            )
        }
    }

    /** `POST /repos/{owner}/{repo}/issues` with [label]; the new issue's number. */
    fun createIssue(
        client: OkHttpClient,
        accessToken: String,
        owner: String,
        repo: String,
        title: String,
        body: String,
        label: String,
    ): GitHubResult<Int> = runCatching {
        val payload = JSONObject().put("title", title).put("body", body).put("labels", JSONArray().put(label))
        val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/issues")
            .post(payload.toString().toRequestBody(JSON_MEDIA_TYPE))
            .build()
        client.newCall(request).execute().use { response ->
            val text = response.body.string()
            if (response.isSuccessful) GitHubResult.Success(JSONObject(text).getInt("number")) else mapGenericError(response.code, text)
        }
    }.getOrElse { networkFailure(it) }

    /** The repository's open issues labelled [DEVICE_REQUEST_LABEL]. */
    /** `PUT /repos/{owner}/{repo}/collaborators/{login}` with push access. GitHub also changes
     * an existing collaborator's role with this, so it's only for someone who can't push yet. */
    fun inviteCollaborator(client: OkHttpClient, accessToken: String, owner: String, repo: String, login: String): GitHubResult<InviteResponse> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/collaborators/$login")
                .put(JSONObject().put("permission", "push").toString().toRequestBody(JSON_MEDIA_TYPE))
                .build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                when (response.code) {
                    201 -> GitHubResult.Success(InviteResponse.Invited)
                    204 -> GitHubResult.Success(InviteResponse.AlreadyCollaborator)
                    // Refusals that may only mean there's no such account.
                    403, 404, 422 -> {
                        Log.w("GitHubApi", "inviteCollaborator: $owner/$repo returned HTTP ${response.code}: $text")
                        GitHubResult.Success(InviteResponse.Refused((mapGenericError<Unit>(response.code, text) as GitHubResult.Failure).error))
                    }
                    else -> mapGenericError(response.code, text)
                }
            }
        }.getOrElse { networkFailure(it) }

    /** The repository's own collaborators, every page; not those who reach it through an
     * organization, which only [collaboratorPermission] tells. The owner first, then by name. */
    fun collaborators(client: OkHttpClient, accessToken: String, owner: String, repo: String): GitHubResult<List<Contributor.Member>> =
        when (
            val all = allPages { page ->
                getPage(client, accessToken, "$API_BASE/repos/$owner/$repo/collaborators?affiliation=direct&per_page=100&page=$page") {
                    Contributors.parseCollaborators(it, owner)
                }
            }
        ) {
            is GitHubResult.Failure -> all
            is GitHubResult.Success -> GitHubResult.Success(all.value.sortedWith(compareBy({ !it.owner }, { it.login.lowercase() })))
        }

    /** Invitations to the repository not yet accepted, every page, by name. */
    fun invitations(client: OkHttpClient, accessToken: String, owner: String, repo: String): GitHubResult<List<Contributor.Invited>> =
        when (
            val all = allPages { page ->
                getPage(client, accessToken, "$API_BASE/repos/$owner/$repo/invitations?per_page=100&page=$page", Contributors::parseInvitations)
            }
        ) {
            is GitHubResult.Failure -> all
            is GitHubResult.Success -> GitHubResult.Success(all.value.sortedBy { it.login.lowercase() })
        }

    /** `GET /repos/{owner}/{repo}/keys`, read in full: every deploy key on the repository. */
    fun deployKeys(client: OkHttpClient, accessToken: String, owner: String, repo: String): GitHubResult<List<RepositoryKey>> =
        allPages { page -> getPage(client, accessToken, "$API_BASE/repos/$owner/$repo/keys?per_page=100&page=$page", Contributors::parseKeys) }

    /** One page of a list: what [parse] made of it, and how many entries GitHub sent. */
    private fun <T> getPage(client: OkHttpClient, accessToken: String, url: String, parse: (String) -> List<T>): GitHubResult<Pair<List<T>, Int>> =
        runCatching {
            client.newCall(authedRequest(accessToken, url).build()).execute().use { response ->
                val text = response.body.string()
                if (response.isSuccessful) GitHubResult.Success(parse(text) to JSONArray(text).length()) else mapGenericError(response.code, text)
            }
        }.getOrElse { networkFailure(it) }

    /** Every page of a list read 100 at a time, from page 1 until one comes back short. */
    internal fun <T> allPages(fetch: (page: Int) -> GitHubResult<Pair<List<T>, Int>>): GitHubResult<List<T>> {
        val all = mutableListOf<T>()
        var page = 1
        while (true) {
            when (val got = fetch(page)) {
                is GitHubResult.Failure -> return got
                is GitHubResult.Success -> {
                    all += got.value.first
                    if (got.value.second < 100) return GitHubResult.Success(all)
                }
            }
            page++
        }
    }

    /** `DELETE /repos/{owner}/{repo}/collaborators/{login}`. A 404 isn't an error, but nor is it
     * proof: GitHub gives it without access too, so the caller reads the list again. */
    fun removeCollaborator(client: OkHttpClient, accessToken: String, owner: String, repo: String, login: String): GitHubResult<Unit> =
        delete(client, accessToken, "$API_BASE/repos/$owner/$repo/collaborators/$login")

    /** `DELETE /repos/{owner}/{repo}/invitations/{id}`. A 404 may mean it was accepted
     * meanwhile, so the caller reads the list again rather than take it as cancelled. */
    fun cancelInvitation(client: OkHttpClient, accessToken: String, owner: String, repo: String, invitationId: Long): GitHubResult<Unit> =
        delete(client, accessToken, "$API_BASE/repos/$owner/$repo/invitations/$invitationId")

    private fun delete(client: OkHttpClient, accessToken: String, url: String): GitHubResult<Unit> =
        runCatching {
            val request = authedRequest(accessToken, url).delete().build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                if (response.isSuccessful || response.code == 404) GitHubResult.Success(Unit) else mapGenericError(response.code, text)
            }
        }.getOrElse { networkFailure(it) }

    /** Whether GitHub has an account called [login]: false only for a 404. */
    fun accountExists(client: OkHttpClient, accessToken: String, login: String): GitHubResult<Boolean> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/users/$login").build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                when {
                    response.isSuccessful -> GitHubResult.Success(true)
                    response.code == 404 -> GitHubResult.Success(false)
                    else -> mapGenericError(response.code, text)
                }
            }
        }.getOrElse { networkFailure(it) }

    fun openDeviceRequests(client: OkHttpClient, accessToken: String, owner: String, repo: String): GitHubResult<List<DeviceRequestIssue>> =
        runCatching {
            val label = java.net.URLEncoder.encode(DEVICE_REQUEST_LABEL, "UTF-8")
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/issues?state=open&labels=$label&per_page=50").build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                if (response.isSuccessful) GitHubResult.Success(DeviceRequests.parseList(text, "$owner/$repo")) else mapGenericError(response.code, text)
            }
        }.getOrElse { networkFailure(it) }

    /** `GET /repos/{owner}/{repo}/issues/{number}`, as it stands now. */
    fun deviceRequestSnapshot(client: OkHttpClient, accessToken: String, owner: String, repo: String, number: Int): GitHubResult<DeviceRequestSnapshot> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/issues/$number").build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                if (response.isSuccessful) GitHubResult.Success(DeviceRequests.parseSnapshot(text, "$owner/$repo")) else mapGenericError(response.code, text)
            }
        }.getOrElse { networkFailure(it) }

    /** `GET /repos/{owner}/{repo}/issues/{number}`, read as a device request's state. */
    fun deviceRequestState(client: OkHttpClient, accessToken: String, owner: String, repo: String, number: Int): GitHubResult<DeviceRequestState> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/issues/$number").build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                if (response.isSuccessful) GitHubResult.Success(DeviceRequests.parseState(text)) else mapGenericError(response.code, text)
            }
        }.getOrElse { networkFailure(it) }

    /** The account [login]'s permission on the repository right now: admin, write, read or
     * none. A real account that isn't a collaborator comes back as none; a 404 is a failure,
     * since GitHub gives it both for no such account and when the caller can't see the
     * repository, so it says nothing about the account's access. */
    fun collaboratorPermission(client: OkHttpClient, accessToken: String, owner: String, repo: String, login: String): GitHubResult<String> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/collaborators/$login/permission").build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                when {
                    response.isSuccessful -> GitHubResult.Success(JSONObject(text).optString("permission", "none"))
                    else -> mapGenericError(response.code, text)
                }
            }
        }.getOrElse { networkFailure(it) }

    /** Whether issue [number]'s title or body was edited after it was filed, from GraphQL's
     * `lastEditedAt`: anyone with write access can edit an issue, so an unattended approval
     * takes the key only from one its author filed unchanged. */
    fun issueEdited(client: OkHttpClient, accessToken: String, owner: String, repo: String, number: Int): GitHubResult<Boolean> =
        runCatching {
            val query = "query(\$owner:String!,\$repo:String!,\$number:Int!){repository(owner:\$owner,name:\$repo){issue(number:\$number){lastEditedAt}}}"
            val payload = JSONObject()
                .put("query", query)
                .put("variables", JSONObject().put("owner", owner).put("repo", repo).put("number", number))
            val request = authedRequest(accessToken, GRAPHQL_URL).post(payload.toString().toRequestBody(JSON_MEDIA_TYPE)).build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                if (!response.isSuccessful) return@use mapGenericError(response.code, text)
                issueEditedFrom(text)?.let { GitHubResult.Success(it) } ?: GitHubResult.Failure(GitHubError.Unexpected(response.code, text))
            }
        }.getOrElse { networkFailure(it) }

    /** Whether a GraphQL `lastEditedAt` answer says the issue was edited. Unedited only for an
     * explicit null in an answer without errors; null (can't tell) for any error, or a missing
     * issue or field, so missing evidence never passes as unedited. */
    internal fun issueEditedFrom(json: String): Boolean? {
        val answer = JSONObject(json)
        if ((answer.optJSONArray("errors")?.length() ?: 0) > 0) return null
        val issue = answer.optJSONObject("data")?.optJSONObject("repository")?.optJSONObject("issue") ?: return null
        if (!issue.has("lastEditedAt")) return null
        return issue.get("lastEditedAt") != JSONObject.NULL
    }

    /** The current login of the account with the immutable [id], from `GET /user/{id}`. */
    fun loginForId(client: OkHttpClient, accessToken: String, id: Long): GitHubResult<String> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/user/$id").build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                if (response.isSuccessful) GitHubResult.Success(JSONObject(text).getString("login")) else mapGenericError(response.code, text)
            }
        }.getOrElse { networkFailure(it) }

    /** The login of the account with [id] now; null when GitHub has no such account, as once
     * it's deleted. */
    fun accountLogin(client: OkHttpClient, accessToken: String, id: Long): GitHubResult<String?> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/user/$id").build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                when {
                    response.isSuccessful -> GitHubResult.Success(JSONObject(text).getString("login"))
                    response.code == 404 -> GitHubResult.Success(null)
                    else -> mapGenericError(response.code, text)
                }
            }
        }.getOrElse { networkFailure(it) }

    /** `DELETE /repos/{owner}/{repo}/keys/{id}`: true once deleted, false when the repository
     * has no such key (already deleted, or never there). */
    fun deleteDeployKey(client: OkHttpClient, accessToken: String, owner: String, repo: String, keyId: Long): GitHubResult<Boolean> =
        runCatching {
            val request = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/keys/$keyId").delete().build()
            client.newCall(request).execute().use { response ->
                val text = response.body.string()
                when {
                    response.isSuccessful -> GitHubResult.Success(true)
                    response.code == 404 -> GitHubResult.Success(false)
                    else -> mapGenericError(response.code, text)
                }
            }
        }.getOrElse { networkFailure(it) }

    /** Comments [comment] on issue [number], then closes it as completed or not planned. */
    fun commentAndClose(
        client: OkHttpClient,
        accessToken: String,
        owner: String,
        repo: String,
        number: Int,
        comment: String,
        completed: Boolean,
    ): GitHubResult<Unit> = runCatching {
        val commentRequest = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/issues/$number/comments")
            .post(JSONObject().put("body", comment).toString().toRequestBody(JSON_MEDIA_TYPE))
            .build()
        val commented = client.newCall(commentRequest).execute().use { response ->
            if (response.isSuccessful) null else mapGenericError<Unit>(response.code, response.body.string())
        }
        commented ?: run {
            val close = JSONObject().put("state", "closed").put("state_reason", if (completed) "completed" else "not_planned")
            val closeRequest = authedRequest(accessToken, "$API_BASE/repos/$owner/$repo/issues/$number")
                .patch(close.toString().toRequestBody(JSON_MEDIA_TYPE))
                .build()
            client.newCall(closeRequest).execute().use { response ->
                if (response.isSuccessful) GitHubResult.Success(Unit) else mapGenericError(response.code, response.body.string())
            }
        }
    }.getOrElse { networkFailure(it) }

    private fun JSONObject.toGitHubRepo() = GitHubRepo(
        ownerLogin = getJSONObject("owner").getString("login"),
        name = getString("name"),
        sshUrl = getString("ssh_url"),
        // Absent only from a reply that isn't GitHub's; treat it as public, which is refused.
        private = optBoolean("private", false),
    )

    private fun authedRequest(accessToken: String, url: String) = Request.Builder()
        .url(url)
        .header("Authorization", "Bearer $accessToken")
        .header("Accept", "application/vnd.github+json")
        .header("X-GitHub-Api-Version", "2022-11-28")

    private fun <T> mapGenericError(httpStatus: Int, body: String): GitHubResult<T> = GitHubResult.Failure(
        when (httpStatus) {
            429 -> GitHubError.RateLimited(retryAfterSecondsFrom(body))
            else -> GitHubError.Unexpected(httpStatus, body)
        },
    )

    private fun retryAfterSecondsFrom(body: String): Int? =
        runCatching { JSONObject(body).optInt("retry_after", -1).takeIf { it >= 0 } }.getOrNull()

    private fun <T> networkFailure(cause: Throwable): GitHubResult<T> =
        if (cause is IOException) GitHubResult.Failure(GitHubError.NetworkError(cause)) else throw cause
}
