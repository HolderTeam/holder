package team.holder.android.git.github

import android.content.Context
import android.net.Uri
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
import team.holder.android.git.keyFingerprint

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

    /** What the signed-in account may do with [owner]/[repo]. */
    suspend fun repositoryAccess(context: Context, owner: String, repo: String): GitHubResult<RepositoryAccess> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.repositoryAccess(githubApiHttpClient, accessToken, owner, repo)
        }
    }

    /** Invites [login] to [owner]/[repo] with push access, for the repository's admin. Their
     * Holder accepts it when they open the project's file, which names the invitation. Someone who can already push is left as they are: inviting them would change their role. */
    suspend fun inviteCollaborator(context: Context, owner: String, repo: String, login: String): GitHubResult<Invite> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        when (
            val permission = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.collaboratorPermission(githubApiHttpClient, accessToken, owner, repo, login)
            }
        ) {
            // A 404 may be no such account: the invitation below finds out, and inviting takes nothing away.
            is GitHubResult.Failure -> if ((permission.error as? GitHubError.Unexpected)?.httpStatus != 404) return permission
            is GitHubResult.Success -> if (GitHubNames.canPush(permission.value)) return GitHubResult.Success(Invite(InviteResult.AlreadyCollaborator))
        }
        val invited = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.inviteCollaborator(githubApiHttpClient, accessToken, owner, repo, login)
        }
        val refused = when (invited) {
            is GitHubResult.Failure -> return invited
            is GitHubResult.Success -> when (val response = invited.value) {
                is InviteResponse.Invited ->
                    return GitHubResult.Success(Invite(InviteResult.Invited, response.invitationId ?: invitationFor(context, authority, owner, repo, login)))
                // They couldn't push a moment ago, so GitHub has just let them.
                InviteResponse.AlreadyCollaborator -> return GitHubResult.Success(Invite(InviteResult.GrantedPush))
                is InviteResponse.Refused -> response.error
            }
        }
        // GitHub's refusal doesn't say whether the account exists. Only a clear "no such account"
        // replaces it; anything else, a failed lookup included, reports the refusal.
        val exists = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.accountExists(githubApiHttpClient, accessToken, login)
        }
        return if (exists is GitHubResult.Success && !exists.value) {
            GitHubResult.Success(Invite(InviteResult.NoSuchAccount))
        } else {
            GitHubResult.Failure(refused)
        }
    }

    /** [login]'s invitation, for when GitHub's answer didn't name it. Null if it can't be found:
     * they're invited all the same, and can accept it on GitHub. */
    private suspend fun invitationFor(
        context: Context,
        authority: GitHubConnectionCoordinator.ControlPlaneRequestAuthority,
        owner: String,
        repo: String,
        login: String,
    ): Long? {
        val invited = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.invitations(githubApiHttpClient, accessToken, owner, repo)
        }
        return (invited as? GitHubResult.Success)?.value?.firstOrNull { it.login.equals(login, ignoreCase = true) }?.invitationId
    }

    /** Joins [owner]/[repo], a project someone shared, as the account signed in. Needs no
     * installation of Holder's app: the owner's covers the repository. */
    suspend fun joinRepository(context: Context, owner: String, repo: String): GitHubResult<JoinOutcome> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        suspend fun <T> ask(request: (accessToken: String) -> GitHubResult<T>) =
            GitHubConnectionCoordinator.withAccessToken(context, authority) { request(it) }
        val steps = object : GitHubJoin.Steps {
            override suspend fun access() = ask { GitHubApi.repositoryAccess(githubApiHttpClient, it, owner, repo) }
            override suspend fun accept(invitationId: Long) = ask { GitHubApi.acceptInvitation(githubApiHttpClient, it, invitationId) }
            override suspend fun myInvitations() = ask { GitHubApi.myInvitations(githubApiHttpClient, it) }
        }
        return GitHubJoin.join(steps, "$owner/$repo")
    }

    /** Whether [login] is an organisation, and not a person. */
    suspend fun isOrganisation(context: Context, login: String): GitHubResult<Boolean> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.isOrganisation(githubApiHttpClient, accessToken, login)
        }
    }

    /** Everybody who can use [owner]/[repo], also through an organisation. */
    suspend fun everyoneWithAccess(context: Context, owner: String, repo: String): GitHubResult<List<Contributor>> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.collaborators(githubApiHttpClient, accessToken, owner, repo, throughOrganisation = true)
        }
    }

    /** The login of the account signed in, as GitHub last gave it; null when signed out. */
    fun signedInLogin(context: Context): String? = GitHubConnectionCoordinator.accountStore.read(context)?.login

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
        val userId = GitHubNames.keyTitleUserId(key.title) ?: return DeviceAccess.NoRequester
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
            is GitHubResult.Success -> if (GitHubNames.canPush(permission.value)) DeviceAccess.Kept(login) else DeviceAccess.Lost(login)
        }
    }

    /** A device's key as GitHub has it, for the owner to confirm before removing it: unlike the
     * record, which anyone who can push could have changed, this is the key [removeDevice]
     * deletes, since a key's ID and contents never change. */
    sealed interface KeyLookup {
        data class Found(val target: DeviceKeyTarget, val key: GitHubDeployKey) : KeyLookup {
            val fingerprint: String get() = keyFingerprint(key.key)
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
        val (owner, repo) = deviceRepository(device, current)?.let(GitHubNames::repositoryName)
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
        return GitHubNames.repositoryName(recorded)?.let { (owner, repo) -> "$owner/$repo" }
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

    /** Makes [project]'s repository, or finds the one an earlier try made, and returns its
     * `ssh_url` for `HolderNative.updateProjectGitRemote`. Sync then reaches it as the account
     * signed in, so no key is added. Safe to call repeatedly for the same project.
     *
     * The repo's GitHub `name` is `holder-<slug>-<project id>` ([repoNameFor]) -- Holder
     * project names are freeform and GitHub repo names are not, so the slug is a best-effort,
     * lossy readability aid only; uniqueness always comes from the trailing `project.projectId`. */
    suspend fun ensureProjectRepo(context: Context, project: HolderProject, private: Boolean = true): GitHubResult<String> {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        return withPersonalInstallation(context, authority) { installation ->
            ensureRepositoryWithAuthority(
                context = context,
                authority = authority,
                client = githubApiHttpClient,
                installation = installation,
                name = repoNameFor(project),
                description = project.name,
                private = private,
            ).map { it.sshUrl }
        }
    }

    /** The person's Home from another device, if GitHub has a repository that looks like one. [ownHome] hasn't got one yet,
     * or has it from an earlier try. Null too if GitHub can't say: it's only a hint, and setting up goes on without. */
    suspend fun otherHome(context: Context, ownHome: HolderProject): HomeOnGitHub? {
        val authority = GitHubConnectionCoordinator.captureControlPlaneRequestAuthority(context)
        val found = withPersonalInstallation(context, authority) { installation ->
            GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
                GitHubApi.installationRepositories(githubApiHttpClient, accessToken, installation.id)
            }.map { otherHomeIn(it, installation.accountLogin, ownHome.projectId) }
        }
        return (found as? GitHubResult.Success)?.value
    }

    /** [createRepositoryWithAuthority], then a check that Holder may use what it gave: with "Only
     * select repositories", one that Holder didn't just make itself may not be among them, which
     * GitHub shows as not found. */
    internal suspend fun ensureRepositoryWithAuthority(
        context: Context,
        authority: GitHubConnectionCoordinator.ControlPlaneRequestAuthority,
        client: OkHttpClient,
        installation: GitHubInstallation,
        name: String,
        description: String,
        private: Boolean,
    ): GitHubResult<GitHubRepo> {
        val login = installation.accountLogin
        val notAccessible = GitHubResult.Failure(GitHubError.RepositoryNotAccessible("$login/$name", installation.settingsUrl))
        if (!installation.allowsSyncing) return notAccessible
        val made = when (val created = createRepositoryWithAuthority(context, authority, client, login, name, description, private)) {
            is GitHubResult.Failure ->
                return if ((created.error as? GitHubError.Unexpected)?.httpStatus == 404) notAccessible else created
            is GitHubResult.Success -> created.value
        }
        val access = GitHubConnectionCoordinator.withAccessToken(context, authority) { accessToken ->
            GitHubApi.repositoryAccess(client, accessToken, made.ownerLogin, made.name)
        }
        return when (access) {
            is GitHubResult.Failure -> access
            is GitHubResult.Success -> if (access.value == RepositoryAccess.Admin) GitHubResult.Success(made) else notAccessible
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
