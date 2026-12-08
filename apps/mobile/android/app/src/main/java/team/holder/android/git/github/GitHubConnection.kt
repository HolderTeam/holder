package team.holder.android.git.github

import android.content.Context
import android.net.Uri
import android.util.Log
import androidx.browser.auth.AuthTabIntent
import java.util.UUID
import kotlinx.coroutines.flow.StateFlow
import okhttp3.OkHttpClient
import team.holder.android.sync.GitSyncScheduler
import team.holder.android.contract.NotFoundException
import team.holder.android.contract.ProjectDevice
import team.holder.android.HolderNative
import kotlinx.coroutines.withContext
import kotlinx.coroutines.Dispatchers
import team.holder.android.HolderProject
import team.holder.android.git.DeviceKeyRequest
import team.holder.android.git.GitIdentity

/** A single shared client for direct calls to api.github.com -- separate from the
 * relay-calling client in [GitHubOAuth], a different concern hitting a different host. */
private val githubApiHttpClient = OkHttpClient()

/**
 * The Android reference implementation of the Holder GitHub protocol -- see
 * GITHUB_SETUP_SERVICE_PLAN.md's "Holder GitHub protocol" section for the full behavioral
 * contract (states, errors, idempotency guarantees) this implements. UI-agnostic, same as
 * [team.holder.android.resource.drive.GoogleDriveConnection]/
 * [team.holder.android.resource.s3.S3Connection] -- Compose only observes/drives this, never
 * talks to [GitHubOAuth]/[GitHubApi]/[GitHubConnectionCoordinator] directly.
 *
 * A thin facade only -- every piece of actual concurrency/state-machine logic (single-flight
 * connect, credential epoch, refresh gating, callback delivery) lives in
 * [GitHubConnectionCoordinator]; see that file for the real behavior this delegates to.
 */
object GitHubConnection {
    /** Observable connection state -- see [GitHubConnectionCoordinator.statusFlow]'s own doc
     * comment for why this is the coordinator's own published state, not a fresh network check
     * per collection. */
    val statusFlow: StateFlow<GitHubStatus> get() = GitHubConnectionCoordinator.statusFlow

    /** Runs the OAuth ceremony end-to-end via [browserLauncher] (Auth Tab, falling back to
     * Custom Tabs/an ordinary browser) and, on success, checks installation reachability --
     * see [GitHubConnectionCoordinator.connect] for the full state machine this drives. A
     * second concurrent call while one is already in flight joins it rather than starting an
     * independent ceremony. */
    suspend fun connect(context: Context, browserLauncher: GitHubConnectionCoordinator.GitHubBrowserLauncher): GitHubResult<GitHubStatus> =
        GitHubConnectionCoordinator.connect(context, browserLauncher)

    /** Abandons the currently pending Custom Tab/external-browser sign-in, if any. The
     * browser cannot be closed by Holder, but its later App Link callback is rejected because
     * this clears the exact pending transaction before returning. */
    suspend fun cancelPendingBrowserAuthorization(): Boolean =
        GitHubConnectionCoordinator.cancelPendingBrowserAuthorization()

    /** Stops a Connect initiated by a sign-in screen, including its pre-browser checks. */
    suspend fun cancelConnect(): Boolean = GitHubConnectionCoordinator.cancelConnect()

    /** Clears the stored credential and connected-login display state. Always succeeds
     * locally; does not attempt to revoke anything on GitHub's side -- revocation is the
     * user's own action from GitHub's "Authorized GitHub Apps" settings, the same boundary
     * [team.holder.android.resource.drive.GoogleDriveAuth] already draws around Google's side
     * of Drive access. Waits for any in-flight direct GitHub REST call to finish first (see
     * [GitHubConnectionCoordinator]'s control-plane barrier). */
    suspend fun disconnect(context: Context) = GitHubConnectionCoordinator.disconnect(context)

    /** A cheap-ish probe for whenever a screen needs to know "is GitHub actually usable right
     * now" without performing a repo/key operation. */
    suspend fun status(context: Context): GitHubStatus = GitHubConnectionCoordinator.status(context)

    /** Why the last [status] check failed, or null if it succeeded. A failed check that kept an
     * earlier result (for example [GitHubStatus.Connected]) reports its error only here. */
    val lastStatusCheckError: GitHubError? get() = GitHubConnectionCoordinator.lastStatusCheckError

    /** Forward a matching App Link `VIEW` intent here -- see `MainActivity.onNewIntent`. Safe
     * to call for any URI; silently ignored if it isn't this app's OAuth callback endpoint or
     * doesn't match a currently-pending attempt. */
    suspend fun handleOAuthCallbackUri(uri: Uri) = GitHubConnectionCoordinator.handleOAuthCallbackUri(uri)

    /** Process-scoped handoff used by the exported callback Activity, which must finish as
     * soon as it has delivered the raw URI rather than waiting on callback processing. */
    fun dispatchOAuthCallbackUri(uri: Uri) = GitHubConnectionCoordinator.dispatchOAuthCallbackUri(uri)

    /** Forward an Auth Tab result here from the `ActivityResultLauncher` callback. The
     * Activity clears its SavedState mirror, while the coordinator alone consumes the
     * authoritative outstanding-attempt marker. */
    fun handleAuthTabResult(result: AuthTabIntent.AuthResult, clearPersistedOutstandingAttemptId: () -> Unit) =
        GitHubConnectionCoordinator.handleAuthTabResult(result, clearPersistedOutstandingAttemptId)

    /** Synchronously restore only the Activity's non-secret Auth Tab marker after recreation/
     * process death. The coordinator treats it as an unresolved OS result, never as OAuth
     * authority. This returns only after the marker can govern a fresh connect. */
    fun restoreAuthTabOutstandingAttemptId(attemptId: UUID?) =
        GitHubConnectionCoordinator.restoreAuthTabOutstandingAttemptId(attemptId)

    /** Generates a fresh `install_state` and sends the user to the installation flow -- call
     * before opening `.../installations/new?state=<returned value>`. */
    suspend fun beginInstallationReturn(): String = GitHubConnectionCoordinator.beginInstallationReturn()

    /** Forward a Setup URL return (`/github/install-complete`) here from `MainActivity
     * .onNewIntent` -- pass the `state` query parameter, exactly as received (never
     * `installation_id`, which GitHub's own docs call spoofable). Returns null if the state is
     * missing, doesn't match, or has expired -- no automatic API call is made in that case. */
    suspend fun handleInstallationReturn(context: Context, returnedState: String?): GitHubStatus? =
        GitHubConnectionCoordinator.handleInstallationReturn(context, returnedState)

    /** Process-scoped counterpart to [handleInstallationReturn] for the narrow exported
     * callback Activity. */
    fun dispatchInstallationReturn(context: Context, returnedState: String?) =
        GitHubConnectionCoordinator.dispatchInstallationReturn(context, returnedState)

    /** `POST /user/repos`, private, named from [project]. Idempotent in the sense that
     * matters here: a name collision against a repo Holder itself already created is treated
     * as success (returns the existing repo) rather than an error -- safe to retry after a
     * partial failure without producing a duplicate. See [ensureProjectRepo]'s doc comment for
     * the naming scheme. */
    suspend fun createRepository(context: Context, project: HolderProject, private: Boolean = true): GitHubResult<GitHubRepo> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return withPersonalInstallation(context, authority) { installation ->
            createRepositoryWithAuthority(
                context = context,
                authority = authority,
                client = githubApiHttpClient,
                login = installation.accountLogin,
                name = repoNameFor(project),
                description = project.name,
                private = private,
            )
        }
    }

    /** `POST /repos/{owner}/{repo}/keys` with [projectId]'s own [GitIdentity] public key --
     * each project gets its own device keypair (see [GitIdentity.aliasForProject]), since
     * GitHub rejects the same public key being a deploy key on more than one repository.
     * Idempotent: GitHub's "key already in use" response is only ever treated as success once
     * actually verified as *this* key already being on *this* repo (see
     * [addDeployKeyWithAuthority]) --
     * never assumed just because the response shape matches. */
    suspend fun registerDeployKey(context: Context, projectId: String, owner: String, repo: String): GitHubResult<Unit> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return withPersonalInstallation(context, authority) { installation ->
            addDeployKeyWithAuthority(
                context = context,
                authority = authority,
                client = githubApiHttpClient,
                installation = installation,
                owner = owner,
                repo = repo,
                publicKeyLine = GitIdentity.sshPublicKeyLine(alias = GitIdentity.aliasForProject(projectId)),
            ).map { }
        }
    }

    /** What the signed-in account may do with [owner]/[repo]; see [canAddDevices]. */
    suspend fun repositoryAccess(context: Context, owner: String, repo: String): GitHubResult<RepositoryAccess> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.repositoryAccess(githubApiHttpClient, accessToken, owner, repo)
        }
    }

    /** Invites [login] to [owner]/[repo] with push access, for the repository's admin. They
     * accept on GitHub; then their Holder can see the repository and ask to add its device.
     * Someone who can already push is left as they are: inviting them would change their role. */
    suspend fun inviteCollaborator(context: Context, owner: String, repo: String, login: String): GitHubResult<InviteResult> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        when (
            val permission = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.collaboratorPermission(githubApiHttpClient, accessToken, owner, repo, login)
            }
        ) {
            // A 404 may be no such account: the invitation below finds out, and inviting takes nothing away.
            is GitHubResult.Failure -> if ((permission.error as? GitHubError.Unexpected)?.httpStatus != 404) return permission
            is GitHubResult.Success -> if (DeviceRequests.canPush(permission.value)) return GitHubResult.Success(InviteResult.AlreadyCollaborator)
        }
        val invited = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.inviteCollaborator(githubApiHttpClient, accessToken, owner, repo, login)
        }
        val refused = when (invited) {
            is GitHubResult.Failure -> return invited
            is GitHubResult.Success -> when (val response = invited.value) {
                InviteResponse.Invited -> return GitHubResult.Success(InviteResult.Invited)
                // They couldn't push a moment ago, so GitHub has just let them.
                InviteResponse.AlreadyCollaborator -> return GitHubResult.Success(InviteResult.GrantedPush)
                is InviteResponse.Refused -> response.error
            }
        }
        // GitHub's refusal doesn't say whether the account exists. Only a clear "no such account"
        // replaces it; anything else, a failed lookup included, reports the refusal.
        val exists = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.accountExists(githubApiHttpClient, accessToken, login)
        }
        return if (exists is GitHubResult.Success && !exists.value) {
            GitHubResult.Success(InviteResult.NoSuchAccount)
        } else {
            GitHubResult.Failure(refused)
        }
    }

    /** Who can work on [owner]/[repo]: its collaborators, the owner first, then those invited. */
    suspend fun contributors(context: Context, owner: String, repo: String): GitHubResult<List<Contributor>> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        val members = when (
            val found = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.collaborators(githubApiHttpClient, accessToken, owner, repo)
            }
        ) {
            is GitHubResult.Failure -> return found
            is GitHubResult.Success -> found.value
        }
        return when (
            val invited = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.invitations(githubApiHttpClient, accessToken, owner, repo)
            }
        ) {
            is GitHubResult.Failure -> invited
            is GitHubResult.Success -> GitHubResult.Success(members + invited.value)
        }
    }

    /** Every deploy key on [owner]/[repo], read in full. */
    suspend fun repositoryKeys(context: Context, owner: String, repo: String): GitHubResult<List<RepositoryKey>> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.deployKeys(githubApiHttpClient, accessToken, owner, repo)
        }
    }

    /** The account [userId]'s login now, which its owner may have changed; null when GitHub has
     * no such account. */
    suspend fun currentLogin(context: Context, userId: Long): GitHubResult<String?> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.accountLogin(githubApiHttpClient, accessToken, userId)
        }
    }

    /** Asks GitHub to remove [contributor] from [owner]/[repo], or cancel their invitation; see
     * [ContributorRemoval] for the whole of it, with the check and their devices. */
    suspend fun removeContributor(context: Context, owner: String, repo: String, contributor: Contributor): GitHubResult<Unit> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            when (contributor) {
                is Contributor.Member -> GitHubApi.removeCollaborator(githubApiHttpClient, accessToken, owner, repo, contributor.login)
                is Contributor.Invited -> GitHubApi.cancelInvitation(githubApiHttpClient, accessToken, owner, repo, contributor.invitationId)
            }
        }
    }

    /** Files this device's [request] as a labelled issue on [owner]/[repo], for the owner's
     * Holder to find; the issue's number. Needs the invitation accepted first: until then
     * GitHub doesn't show the repository to Holder's app. */
    suspend fun fileDeviceRequest(context: Context, owner: String, repo: String, request: DeviceKeyRequest): GitHubResult<Int> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.createIssue(
                githubApiHttpClient,
                accessToken,
                owner,
                repo,
                DeviceRequests.title(request),
                DeviceRequests.body(request, UUID.randomUUID().toString()),
                DEVICE_REQUEST_LABEL,
            )
        }
    }

    /** Where this device's request, issue [number], stands. */
    suspend fun deviceRequestState(context: Context, owner: String, repo: String, number: Int): GitHubResult<DeviceRequestState> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.deviceRequestState(githubApiHttpClient, accessToken, owner, repo, number)
        }
    }

    /** Other devices' open requests on [owner]/[repo], for its owner to add or decline. */
    suspend fun openDeviceRequests(context: Context, owner: String, repo: String): GitHubResult<List<DeviceRequestIssue>> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.openDeviceRequests(githubApiHttpClient, accessToken, owner, repo)
        }
    }

    sealed interface ApproveOutcome {
        /** Added as a deploy key, and the issue closed. [record] says whether it was recorded
         * in the project. */
        data class Added(val login: String, val record: RecordOutcome) : ApproveOutcome

        /** Added, but the issue couldn't be commented on or closed. Adding again is harmless and
         * retries that. */
        data class AddedNotClosed(val login: String, val error: GitHubError, val record: RecordOutcome) : ApproveOutcome

        /** Added, but neither recorded in the project nor queued to be ([message] says why), so
         * the request stays open: adding again is harmless and retries the record. */
        data class AddedNotRecorded(val login: String, val message: String) : ApproveOutcome

        /** The issue was closed, relabelled or edited since it was shown, so nothing was added. */
        data object Changed : ApproveOutcome

        /** Not added unattended: the issue was edited after it was filed, so its key may not be
         * the author's. The owner decides. */
        data object Edited : ApproveOutcome

        /** The requester can't push to the repository (any more), so nothing was added. */
        data class NotAllowed(val login: String) : ApproveOutcome

        /** The issue isn't a complete request for this repository. */
        data object Unreadable : ApproveOutcome
        data class Failed(val error: GitHubError) : ApproveOutcome
    }

    /** Adds [issue]'s device to its repository, after checking with GitHub that the issue is
     * still the request shown and that its author, found by their immutable ID, can push there
     * now; then comments and closes it. */
    suspend fun approveDeviceRequest(
        context: Context,
        projectId: String,
        issue: DeviceRequestIssue,
        requireUnedited: Boolean = false,
    ): ApproveOutcome {
        val (owner, repo) = issue.repository.split('/', limit = 2).takeIf { it.size == 2 } ?: return ApproveOutcome.Unreadable
        val request = issue.request
        if (request == null || (request.repository != null && !request.repository.equals(issue.repository, ignoreCase = true))) {
            return ApproveOutcome.Unreadable
        }
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        when (
            val now = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.deviceRequestSnapshot(githubApiHttpClient, accessToken, owner, repo, issue.number)
            }
        ) {
            is GitHubResult.Failure -> return ApproveOutcome.Failed(now.error)
            is GitHubResult.Success -> if (!DeviceRequests.unchanged(issue, now.value)) return ApproveOutcome.Changed
        }
        if (requireUnedited) {
            when (
                val edited = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                    GitHubApi.issueEdited(githubApiHttpClient, accessToken, owner, repo, issue.number)
                }
            ) {
                is GitHubResult.Failure -> return ApproveOutcome.Failed(edited.error)
                is GitHubResult.Success -> if (edited.value) return ApproveOutcome.Edited
            }
        }
        val login = when (
            val found = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.loginForId(githubApiHttpClient, accessToken, issue.authorId)
            }
        ) {
            is GitHubResult.Failure -> return ApproveOutcome.Failed(found.error)
            is GitHubResult.Success -> found.value
        }
        when (
            val permission = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.collaboratorPermission(githubApiHttpClient, accessToken, owner, repo, login)
            }
        ) {
            is GitHubResult.Failure -> return ApproveOutcome.Failed(permission.error)
            is GitHubResult.Success -> if (!DeviceRequests.canPush(permission.value)) return ApproveOutcome.NotAllowed(login)
        }
        var addedBy: String? = null
        val added = withPersonalInstallation(context, authority) { installation ->
            addedBy = installation.accountLogin
            addDeployKeyWithAuthority(
                context = context,
                authority = authority,
                client = githubApiHttpClient,
                installation = installation,
                owner = owner,
                repo = repo,
                publicKeyLine = request.publicKeyLine,
                title = DeviceRequests.keyTitle(request.titleFor(repo), login, issue.authorId),
            )
        }
        val keyId = when (added) {
            is GitHubResult.Failure -> return ApproveOutcome.Failed(added.error)
            is GitHubResult.Success -> added.value
        }
        val record = recordDevice(context, projectId, owner, repo, keyId, request, issue.authorId, login, issue.number, addedBy)
        // Closed only once the record, or what's needed to write it later, is kept.
        if (record is RecordOutcome.NotSaved) return ApproveOutcome.AddedNotRecorded(login, record.message)
        val device = request.deviceName ?: "the device"
        val closed = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.commentAndClose(
                githubApiHttpClient,
                accessToken,
                owner,
                repo,
                issue.number,
                "Added $device for $login. It can sync now.",
                completed = true,
            )
        }
        return when (closed) {
            is GitHubResult.Failure -> ApproveOutcome.AddedNotClosed(login, closed.error, record)
            is GitHubResult.Success -> ApproveOutcome.Added(login, record)
        }
    }

    /** Declines [issue]: comments and closes it as not planned, adding nothing. */
    suspend fun declineDeviceRequest(context: Context, issue: DeviceRequestIssue): GitHubResult<Unit> {
        val (owner, repo) = issue.repository.split('/', limit = 2)
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.commentAndClose(githubApiHttpClient, accessToken, owner, repo, issue.number, "Not added.", completed = false)
        }
    }

    /** Whether the account a device's key was added for can still push to [owner]/[repo]. The
     * account comes from the key's title on GitHub, which only the repository's admins can set,
     * never from the record, which anyone who can push could have written: the record only says
     * which key to look at. The account is found by its immutable ID, so renaming keeps it. */
    sealed interface DeviceAccess {
        data class Kept(val login: String) : DeviceAccess

        /** It can't push there now; [login] is null when the account no longer exists. */
        data class Lost(val login: String?) : DeviceAccess

        /** The key's title names no account, as for a key added by hand: only removed by hand. */
        data object NoRequester : DeviceAccess

        /** The repository's key list, read in full, doesn't have the key. */
        data object KeyGone : DeviceAccess
        data class Unknown(val error: GitHubError) : DeviceAccess
    }

    suspend fun deviceAccess(context: Context, owner: String, repo: String, device: ProjectDevice): DeviceAccess {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        val key = when (val found = keyOnGitHub(context, authority, owner, repo, device.deployKeyId)) {
            is KeyLookup.Failed -> return DeviceAccess.Unknown(found.error)
            is KeyLookup.Gone -> return DeviceAccess.KeyGone
            is KeyLookup.Found -> found.key
        }
        val userId = DeviceRequests.keyTitleUserId(key.title) ?: return DeviceAccess.NoRequester
        return accountAccess(context, owner, repo, userId)
    }

    /** Whether the account [userId] can push to [owner]/[repo] now, by any route GitHub counts,
     * directly or through an organization's team: [DeviceAccess.Kept], [DeviceAccess.Lost] or
     * [DeviceAccess.Unknown]. */
    suspend fun accountAccess(context: Context, owner: String, repo: String, userId: Long): DeviceAccess {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        val login = when (
            val found = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.accountLogin(githubApiHttpClient, accessToken, userId)
            }
        ) {
            is GitHubResult.Failure -> return DeviceAccess.Unknown(found.error)
            is GitHubResult.Success -> found.value ?: return DeviceAccess.Lost(null)
        }
        return when (
            val permission = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.collaboratorPermission(githubApiHttpClient, accessToken, owner, repo, login)
            }
        ) {
            is GitHubResult.Failure -> DeviceAccess.Unknown(permission.error)
            is GitHubResult.Success -> if (DeviceRequests.canPush(permission.value)) DeviceAccess.Kept(login) else DeviceAccess.Lost(login)
        }
    }

    /** A device's key as GitHub has it, for the owner to confirm before removing it: unlike the
     * record, which anyone who can push could have changed, this is the key [removeDevice]
     * deletes, since a key's ID and contents never change. */
    sealed interface KeyLookup {
        data class Found(val target: DeviceKeyTarget, val key: GitHubDeployKey) : KeyLookup {
            val fingerprint: String get() = DeviceKeyRequest.fingerprint(key.key)
        }

        /** The repository's key list, read in full, doesn't have it. */
        data class Gone(val target: DeviceKeyTarget) : KeyLookup
        data class Failed(val error: GitHubError) : KeyLookup
    }

    /** A deploy key on a repository whose name was checked: what [removeDevice] deletes. */
    data class DeviceKeyTarget(val owner: String, val repo: String, val keyId: Long) {
        val repository: String get() = "$owner/$repo"
    }

    /** Looks up [device]'s key on its repository (recorded, or [current], the project's). */
    suspend fun lookUpDeviceKey(context: Context, current: String, device: ProjectDevice): KeyLookup {
        val (owner, repo) = deviceRepository(device, current)?.let(DeviceRequests::repositoryName)
            ?: return KeyLookup.Failed(GitHubError.Unexpected(0, "the record's repository isn't a GitHub repository name"))
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return keyOnGitHub(context, authority, owner, repo, device.deployKeyId)
    }

    private suspend fun keyOnGitHub(
        context: Context,
        authority: GitHubConnectionCoordinator.ControlPlaneRequestAuthority,
        owner: String,
        repo: String,
        keyId: Long,
    ): KeyLookup {
        val found = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.deployKey(githubApiHttpClient, accessToken, owner, repo, keyId)
        }
        return when (found) {
            is GitHubResult.Failure -> KeyLookup.Failed(found.error)
            is GitHubResult.Success -> found.value?.let { KeyLookup.Found(DeviceKeyTarget(owner, repo, keyId), it) }
                // A 404 may only mean no access: gone only if the full list agrees.
                ?: when (val listed = keyListed(context, authority, owner, repo, keyId)) {
                    is GitHubResult.Failure -> KeyLookup.Failed(listed.error)
                    is GitHubResult.Success ->
                        if (listed.value) KeyLookup.Failed(GitHubError.Unexpected(404, "")) else KeyLookup.Gone(DeviceKeyTarget(owner, repo, keyId))
                }
        }
    }

    private suspend fun keyListed(
        context: Context,
        authority: GitHubConnectionCoordinator.ControlPlaneRequestAuthority,
        owner: String,
        repo: String,
        keyId: Long,
    ): GitHubResult<Boolean> = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
        GitHubApi.deployKeyListed(githubApiHttpClient, accessToken, owner, repo, keyId)
    }

    sealed interface RemoveOutcome {
        /** Its key deleted from the repository, and its record from the project. */
        data object Removed : RemoveOutcome

        /** GitHub wouldn't delete the key, and couldn't show it's gone, so the record stays. */
        data object KeyNotFound : RemoveOutcome

        /** Its key deleted, but not its record ([message] says why); removing again retries. */
        data class KeyRemovedNotRecorded(val message: String) : RemoveOutcome
        data class Failed(val error: GitHubError) : RemoveOutcome
    }

    /** The repository a recorded device's key is on, as `owner/repo`: the one recorded, or for an
     * older record, [current], the project's remote; null when the recorded one isn't a GitHub
     * repository name. */
    fun deviceRepository(device: ProjectDevice, current: String): String? {
        val recorded = device.repository ?: return current
        return DeviceRequests.repositoryName(recorded)?.let { (owner, repo) -> "$owner/$repo" }
    }

    /** Deletes [target], a key the owner confirmed or the background check looked up, then the
     * record of it from [projectId], and syncs to share that. GitHub answers "not found" without
     * access too, so a key it won't delete only loses its record once the repository's full key
     * list shows it's gone. */
    suspend fun removeDevice(context: Context, projectId: String, target: DeviceKeyTarget): RemoveOutcome {
        val (owner, repo, keyId) = target
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        when (
            val deleted = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.deleteDeployKey(githubApiHttpClient, accessToken, owner, repo, keyId)
            }
        ) {
            is GitHubResult.Failure -> return RemoveOutcome.Failed(deleted.error)
            is GitHubResult.Success -> if (!deleted.value) {
                when (val listed = keyListed(context, authority, owner, repo, keyId)) {
                    is GitHubResult.Failure -> return RemoveOutcome.Failed(listed.error)
                    is GitHubResult.Success -> if (listed.value) return RemoveOutcome.KeyNotFound
                }
            }
        }
        return runCatching { withContext(Dispatchers.IO) { HolderNative.removeProjectDevice(projectId, keyId) } }
            .fold(
                onSuccess = {
                    GitSyncScheduler.syncAfterChange(context)
                    RemoveOutcome.Removed
                },
                onFailure = {
                    // Already gone, as when another of the owner's devices removed it first.
                    if (it is NotFoundException) {
                        RemoveOutcome.Removed
                    } else {
                        RemoveOutcome.KeyRemovedNotRecorded(it.message ?: it::class.java.simpleName)
                    }
                },
            )
    }

    /** Adds another device's key, from a [DeviceKeyRequest], to [owner]/[repo] as a deploy key
     * with write access. For the repository's owner: a collaborator's device can't add its own
     * key, because GitHub lets only the owner add deploy keys to a personal repository. */
    suspend fun addOtherDeviceKey(
        context: Context,
        projectId: String,
        owner: String,
        repo: String,
        request: DeviceKeyRequest,
    ): GitHubResult<RecordOutcome> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        var addedBy: String? = null
        val added = withPersonalInstallation(context, authority) { installation ->
            addedBy = installation.accountLogin
            addDeployKeyWithAuthority(
                context = context,
                authority = authority,
                client = githubApiHttpClient,
                installation = installation,
                owner = owner,
                repo = repo,
                publicKeyLine = request.publicKeyLine,
                title = request.titleFor(repo),
            )
        }
        return added.map { keyId ->
            // No account asked: a pasted request isn't tied to anyone, so it's only removed by hand.
            recordDevice(context, projectId, owner, repo, keyId, request, null, null, null, addedBy)
        }
    }

    /** Whether an added device was recorded in its project. */
    sealed interface RecordOutcome {
        data object Recorded : RecordOutcome

        /** Not yet ([message] says why); background sync retries until it is. */
        data class Queued(val message: String) : RecordOutcome

        /** Neither recorded nor queued ([message] says why), so Holder can't remove it later. */
        data class NotSaved(val message: String) : RecordOutcome

        /** What to add to a message about the device being added: nothing once recorded. */
        val note: String
            get() = when (this) {
                Recorded -> ""
                is Queued -> " It isn't recorded in the project yet ($message); Holder retries when it syncs."
                is NotSaved -> " Couldn't record it in the project ($message), so Holder can't remove it later."
            }
    }

    /** Records an added device in [projectId], and syncs to share it. The record goes through
     * the queue, so one that fails is retried by [recordPendingDevices]: the key is on the
     * repository either way. */
    private suspend fun recordDevice(
        context: Context,
        projectId: String,
        owner: String,
        repo: String,
        keyId: Long?,
        request: DeviceKeyRequest,
        hostUserId: Long?,
        hostLogin: String?,
        requestNumber: Int?,
        addedBy: String?,
    ): RecordOutcome {
        if (keyId == null) return RecordOutcome.NotSaved("GitHub didn't give the key's ID")
        val pending = PendingDeviceRecord(
            "$owner/$repo",
            ProjectDevice(
                deployKeyId = keyId,
                keyFingerprint = DeviceKeyRequest.fingerprint(request.publicKeyLine),
                repository = "$owner/$repo",
                deviceName = request.deviceName,
                hostUserId = hostUserId,
                hostLogin = hostLogin,
                requestNumber = requestNumber,
                addedAt = System.currentTimeMillis() / 1000,
                addedBy = addedBy,
            ),
        )
        val elsewhere = RecordOutcome.NotSaved("the project doesn't sync with ${pending.repository} any more")
        if (!PendingDeviceRecords.add(context, projectId, pending)) {
            // Not queued: record it now, or not at all.
            return runCatching { writeRecord(projectId, pending) }.fold(
                onSuccess = { written ->
                    if (written) {
                        GitSyncScheduler.syncAfterChange(context)
                        RecordOutcome.Recorded
                    } else {
                        elsewhere
                    }
                },
                onFailure = { RecordOutcome.NotSaved(it.message ?: it::class.java.simpleName) },
            )
        }
        val run = recordPendingDevices(context, projectId)
        val mine = { it: PendingDeviceRecord -> it.repository.equals(pending.repository, ignoreCase = true) && it.device.deployKeyId == keyId }
        return when {
            run.written.any(mine) -> RecordOutcome.Recorded
            // Kept queued, but the issue stays open: this project may never sync there again.
            run.elsewhere.any(mine) -> elsewhere
            else -> RecordOutcome.Queued(run.error ?: "not written yet")
        }
    }

    private suspend fun writeRecord(projectId: String, pending: PendingDeviceRecord): Boolean =
        withContext(Dispatchers.IO) { HolderNative.recordProjectDeviceFor(projectId, pending.repository, pending.device) }

    /** What a [recordPendingDevices] run did: the records it [written], those it left queued as
     * the project syncs [elsewhere] now, and why the first that failed did, if any. */
    class PendingRecordRun(
        val written: List<PendingDeviceRecord>,
        val elsewhere: List<PendingDeviceRecord>,
        val error: String?,
    )

    /** Records [projectId]'s queued devices, and syncs to share them. One queued for a
     * repository the project doesn't sync with now stays queued, in case it does again: its key
     * is still live there, and its record would describe another repository's key here. */
    suspend fun recordPendingDevices(context: Context, projectId: String): PendingRecordRun {
        val written = mutableListOf<PendingDeviceRecord>()
        val elsewhere = mutableListOf<PendingDeviceRecord>()
        var error: String? = null
        for (pending in PendingDeviceRecords.pending(context, projectId)) {
            runCatching { writeRecord(projectId, pending) }
                .onSuccess { ok ->
                    if (ok) {
                        PendingDeviceRecords.remove(context, projectId, pending)
                        written += pending
                    } else {
                        elsewhere += pending
                    }
                }
                .onFailure { if (error == null) error = it.message ?: it::class.java.simpleName }
        }
        if (written.isNotEmpty()) GitSyncScheduler.syncAfterChange(context)
        return PendingRecordRun(written, elsewhere, error)
    }

    /** The actual paved-road compound operation: [createRepository] then [registerDeployKey],
     * returning the resulting `ssh_url` for `HolderNative.updateProjectGitRemote`. Safe to
     * call repeatedly for the same project -- every step underneath is idempotent, so a
     * retried call after a transient failure never produces a duplicate repo or deploy key.
     *
     * The repo's GitHub `name` is `holder-<slug>-<project id>` ([repoNameFor]) -- Holder
     * project names are freeform and GitHub repo names are not, so the slug is a best-effort,
     * lossy readability aid only; uniqueness always comes from the trailing `project.projectId`. */
    suspend fun ensureProjectRepo(context: Context, project: HolderProject, private: Boolean = true): GitHubResult<String> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return withPersonalInstallation(context, authority) { installation ->
            when (
                val createResult = createRepositoryWithAuthority(
                    context = context,
                    authority = authority,
                    client = githubApiHttpClient,
                    login = installation.accountLogin,
                    name = repoNameFor(project),
                    description = project.name,
                    private = private,
                )
            ) {
                is GitHubResult.Failure -> createResult
                is GitHubResult.Success -> addDeployKeyWithAuthority(
                    context = context,
                    authority = authority,
                    client = githubApiHttpClient,
                    installation = installation,
                    owner = createResult.value.ownerLogin,
                    repo = createResult.value.name,
                    publicKeyLine = GitIdentity.sshPublicKeyLine(
                        alias = GitIdentity.aliasForProject(project.projectId),
                    ),
                ).map { createResult.value.sshUrl }
            }
        }
    }

    internal fun repoNameFor(project: HolderProject): String {
        val slug = slugify(project.name)
        return if (slug.isEmpty()) "holder-${project.projectId}" else "holder-$slug-${project.projectId}"
    }

    internal fun slugify(name: String): String =
        name.lowercase()
            .replace(Regex("[^a-z0-9]+"), "-")
            .trim('-')
            .take(40)
            .trim('-')

    /** One gated repository POST followed, only for a collision response, by a fresh gated GET
     * against the same credential authority. [beforeVerification] is a deterministic test seam
     * at the lock-free boundary between those requests. */
    internal suspend fun createRepositoryWithAuthority(
        context: Context,
        authority: GitHubConnectionCoordinator.ControlPlaneRequestAuthority,
        client: OkHttpClient,
        login: String,
        name: String,
        description: String,
        private: Boolean,
        beforeVerification: suspend () -> Unit = {},
    ): GitHubResult<GitHubRepo> {
        val postResult = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.createRepository(client, accessToken, name, description, private)
        }
        return when (postResult) {
            is GitHubResult.Failure -> GitHubResult.Failure(postResult.error)
            is GitHubResult.Success -> when (val response = postResult.value) {
                is CreateRepositoryResponse.Created -> GitHubResult.Success(response.repository)
                is CreateRepositoryResponse.NameAlreadyExists -> {
                    beforeVerification()
                    val existing = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                        GitHubApi.getRepository(client, accessToken, login, name)
                    }
                    // An earlier public setup, or a change on GitHub, can leave a public repository
                    // under this name: never put a project meant to be private in it.
                    if (private && existing is GitHubResult.Success && !existing.value.private) {
                        val repo = existing.value
                        GitHubResult.Failure(
                            GitHubError.RepositoryIsPublic(
                                "${repo.ownerLogin}/${repo.name}",
                                "https://github.com/${repo.ownerLogin}/${repo.name}/settings",
                            ),
                        )
                    } else {
                        existing
                    }
                }
            }
        }
    }

    /** One gated deploy-key POST followed, only for an already-used response, by a fresh gated
     * key-list GET against the same credential authority. [beforeVerification] is a test seam
     * at the lock-free boundary between those requests. */
    internal suspend fun addDeployKeyWithAuthority(
        context: Context,
        authority: GitHubConnectionCoordinator.ControlPlaneRequestAuthority,
        client: OkHttpClient,
        installation: GitHubInstallation,
        owner: String,
        repo: String,
        publicKeyLine: String,
        title: String = "Holder — $repo",
        beforeVerification: suspend () -> Unit = {},
    ): GitHubResult<Long?> {
        val postResult = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.addDeployKey(
                client = client,
                accessToken = accessToken,
                owner = owner,
                repo = repo,
                title = title,
                publicKeyLine = publicKeyLine,
                installationSettingsUrl = installation.settingsUrl,
            )
        }
        return when (postResult) {
            is GitHubResult.Failure -> GitHubResult.Failure(postResult.error)
            is GitHubResult.Success -> when (val response = postResult.value) {
                is AddDeployKeyResponse.Added -> if (response.keyId != null) {
                    GitHubResult.Success(response.keyId)
                } else {
                    // GitHub's answer should carry it; failing that, the repository's key list does.
                    when (
                        val listed = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                            GitHubResult.Success(GitHubApi.findKeyOnThisRepo(client, accessToken, owner, repo, publicKeyLine))
                        }
                    ) {
                        is GitHubResult.Failure -> GitHubResult.Success(null)
                        is GitHubResult.Success -> GitHubResult.Success(listed.value.keyId)
                    }
                }
                is AddDeployKeyResponse.KeyAlreadyInUse -> {
                    beforeVerification()
                    when (
                        val verification = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                            GitHubResult.Success(
                                GitHubApi.findKeyOnThisRepo(
                                    client,
                                    accessToken,
                                    owner,
                                    repo,
                                    publicKeyLine,
                                ),
                            )
                        }
                    ) {
                        is GitHubResult.Failure -> GitHubResult.Failure(verification.error)
                        is GitHubResult.Success -> if (verification.value.found) {
                            Log.d("GitHubConnection", "addDeployKey: verified key is already registered for $owner/$repo")
                            GitHubResult.Success(verification.value.keyId)
                        } else {
                            Log.w("GitHubConnection", "addDeployKey: key is already in use, but not on $owner/$repo")
                            GitHubResult.Failure(GitHubError.Unexpected(422, response.responseBody))
                        }
                    }
                }
            }
        }
    }

    /** The identity and installation lookups are independently-gated direct GitHub requests.
     * [block] gates every follow-up request separately against the same captured authority, so
     * a compound setup operation never holds the mutex across calls or adopts newer authority. */
    private suspend fun <T> withPersonalInstallation(
        context: Context,
        authority: GitHubConnectionCoordinator.ControlPlaneRequestAuthority,
        block: suspend (installation: GitHubInstallation) -> GitHubResult<T>,
    ): GitHubResult<T> {
        val userResult = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.authenticatedUser(githubApiHttpClient, accessToken)
        }
        val user = when (userResult) {
            is GitHubResult.Failure -> return GitHubResult.Failure(userResult.error)
            is GitHubResult.Success -> userResult.value
        }
        val lookupResult = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.listInstallations(githubApiHttpClient, accessToken)
        }
        val installations = when (lookupResult) {
            is GitHubResult.Failure -> return GitHubResult.Failure(lookupResult.error)
            is GitHubResult.Success -> lookupResult.value
        }
        val installation = GitHubApi.personalInstallationFor(user, installations)
            ?: return GitHubResult.Failure(GitHubError.InstallationRequired(GitHubEnvironment.APP_URL))
        // The mutable installation login is never an identity binding. Use the authenticated
        // `/user` login only after `personalInstallationFor` matched numeric account IDs.
        return block(installation.copy(accountLogin = user.login))
    }

    private inline fun <T, R> GitHubResult<T>.flatMap(transform: (T) -> GitHubResult<R>): GitHubResult<R> = when (this) {
        is GitHubResult.Success -> transform(value)
        is GitHubResult.Failure -> GitHubResult.Failure(error)
    }

    private inline fun <T, R> GitHubResult<T>.map(transform: (T) -> R): GitHubResult<R> = flatMap { GitHubResult.Success(transform(it)) }
}
