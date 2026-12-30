package team.holder.android.ui.screens

import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.relocation.BringIntoViewRequester
import androidx.compose.foundation.relocation.bringIntoViewRequester
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.foundation.text.input.TextFieldLineLimits
import androidx.compose.foundation.text.input.clearText
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedSecureTextField
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.OpenedFile
import team.holder.android.contract.HOME_IS_PRIVATE
import team.holder.android.contract.RecoveryTokenExportRequestPurpose
import team.holder.android.git.github.GitHubNames
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubError
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.Invite
import team.holder.android.git.github.InviteResult
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.shareFile
import team.holder.android.ui.Output
import team.holder.android.ui.OutputKind
import team.holder.android.ui.OutputLog
import team.holder.android.ui.githubErrorMessage

@Composable
fun ShareProjectScreen(projectId: String, onBack: () -> Unit, onSetUpSync: () -> Unit, onContributors: () -> Unit) {
    ProjectPage(projectId, "Share project", onBack) { project, output ->
        Text(project.name, style = MaterialTheme.typography.titleLarge)
        val remote = project.gitRemoteUrl?.takeIf(String::isNotBlank)
        if (!project.canBeShared) {
            Text(HOME_IS_PRIVATE, modifier = Modifier.padding(top = 8.dp))
        } else if (remote == null) {
            Text(
                "This project is only on this phone. Set up sync first: Holder keeps a private copy on your GitHub account, which only the people you invite can open.",
                modifier = Modifier.padding(top = 8.dp),
            )
            TextButton(onClick = onSetUpSync) { Text("Set up sync") }
        } else {
            ShareProjectActions(project, remote, output, onContributors)
        }
    }
}

/** What was last done: the access GitHub gave, kept even when the file then couldn't be made, and
 * the file once made, so it can be sent again (say the share sheet was closed) without inviting
 * again or retyping the password. */
internal class Sent(val login: String?, val invited: InviteResult?, val file: String?, val invitationId: Long? = null)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun ShareProjectActions(project: HolderProject, remote: String, output: OutputLog, onContributors: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val focusManager = LocalFocusManager.current
    val keyboard = LocalSoftwareKeyboardController.current
    val repository = parseGitHubOwnerRepo(remote)
    val encrypted = project.privacyMode == "encrypted_git"

    val githubStatus by GitHubConnection.statusFlow.collectAsState()
    val signedIn = githubStatus.isSignedIn
    var access by remember(repository, signedIn) { mutableStateOf<GitHubResult<RepositoryAccess>?>(null) }
    var accessCheck by remember { mutableIntStateOf(0) }
    // Until Holder's own GitHub status has loaded, "signed out" may only mean "not known yet".
    var statusLoaded by remember(repository) { mutableStateOf(repository == null) }
    LaunchedEffect(repository, accessCheck) {
        if (repository != null) {
            runCatching { GitHubConnection.status(context) }
            statusLoaded = true
        }
    }
    LaunchedEffect(repository, signedIn, accessCheck) {
        access = null
        if (repository != null && signedIn) {
            // Reading the stored sign-in can itself fail: that's a check that couldn't be made,
            // which leaves Send project, not a crash.
            access = try {
                GitHubConnection.repositoryAccess(context, repository.first, repository.second)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                GitHubResult.Failure(GitHubError.Unexpected(null, error.message ?: error::class.java.simpleName))
            }
        }
    }

    val username = remember(project.projectId, remote) { TextFieldState() }
    val password = remember(project.projectId) { TextFieldState() }
    var working by remember { mutableStateOf(false) }
    // While typing, the button stays in sight above the keyboard and the pane.
    val buttonView = remember { BringIntoViewRequester() }
    var fieldFocused by remember { mutableStateOf(false) }
    // Again as the keyboard slides up: until it's fully up, the page hasn't shrunk to fit.
    val keyboardHeight = WindowInsets.ime.getBottom(LocalDensity.current)
    LaunchedEffect(keyboardHeight, fieldFocused) {
        if (keyboardHeight > 0 && fieldFocused) buttonView.bringIntoView()
    }
    var sent by remember(project.projectId, remote) { mutableStateOf<Sent?>(null) }

    /** Opens the share sheet with [file]; false, reported, when it couldn't (say the disk is full). */
    fun share(label: String, file: String, invite: Invite?): Boolean = try {
        focusManager.clearFocus()
        keyboard?.hide()
        shareFile(
            context,
            fileName = "${project.name}.holder",
            content = file,
            chooserTitle = "Send ${project.name}",
            subject = "Holder project: ${project.name}",
            text = shareProjectMessage(
                project.name,
                // The file takes care of the invitation, unless it couldn't name it.
                invitationUrl = repository?.takeIf { invite?.result == InviteResult.Invited && invite.invitationId == null }
                    ?.let { (owner, repo) -> "https://github.com/$owner/$repo/invitations" },
                encrypted = encrypted,
            ),
        )
        true
    } catch (error: Exception) {
        output.add(label, Output.needsYou("Couldn't open the share sheet. Try again.", error.message ?: error::class.java.simpleName))
        false
    }

    fun owedFile(login: String?): Sent? = owedFile(sent, login)

    /** Invites [login] when given, then sends the project's file: never the file to someone
     * who couldn't be invited. */
    fun inviteAndSend(label: String, login: String?) {
        if (working) return
        working = true
        output.add(label, OutputKind.Progress, "Working…")
        val pin = if (encrypted) password.text.toString() else ""
        scope.launch {
            try {
                val owed = owedFile(login)
                val invite = if (owed != null) {
                    owed.invited?.let { Invite(it, owed.invitationId) }
                } else if (login != null && repository != null) {
                    val (owner, repo) = repository
                    val result = try {
                        GitHubConnection.inviteCollaborator(context, owner, repo, login)
                    } catch (cancelled: CancellationException) {
                        throw cancelled
                    } catch (error: Exception) {
                        GitHubResult.Failure(GitHubError.Unexpected(null, error.message ?: error::class.java.simpleName))
                    }
                    when (result) {
                        is GitHubResult.Failure -> {
                            output.add(label, Output.needsYou("Couldn't invite $login: ${githubErrorMessage(result.error)}"))
                            return@launch
                        }
                        is GitHubResult.Success -> if (result.value.result == InviteResult.NoSuchAccount) {
                            output.add(label, Output.needsYou("GitHub has no account called $login."))
                            return@launch
                        } else {
                            result.value
                        }
                    }
                } else {
                    null
                }
                val invited = invite?.result
                // Said at once: GitHub has changed who can push, whatever happens to the file.
                if (owed == null) sentSummary(login, invited)?.let { output.add(label, Output.done(it)) }
                sent = Sent(login, invited, file = null, invite?.invitationId)
                val file = try {
                    withContext(Dispatchers.IO) {
                        OpenedFile.withInvitation(HolderNative.exportRecoveryToken(
                            project.projectId, pin, RecoveryTokenExportRequestPurpose.SHARE,
                        ).recoveryToken, invite?.invitationId)
                    }
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (error: Exception) {
                    val retry = if (login != null) " Tap Send to $login to try again." else " Try again."
                    output.add(
                        label,
                        Output.needsYou("Couldn't make the project's file, so nothing was sent.$retry", error.message ?: error::class.java.simpleName),
                    )
                    return@launch
                }
                sent = Sent(login, invited, file, invite?.invitationId)
                username.clearText()
                password.clearText()
                // Unless the invite's outcome was just said, say the sheet opened, so the pane
                // never stops at "Working…".
                if (share(label, file, invite) && (owed != null || invited == null)) {
                    output.add(label, Output.done("Opened the share sheet."))
                }
            } finally {
                working = false
            }
        }
    }

    val repositoryAccess = access
    val canInvite = repository != null && (repositoryAccess as? GitHubResult.Success)?.value == RepositoryAccess.Admin
    // Only what Invite needs waits for GitHub; sending the file never does. Nothing is offered
    // while it's checked, so the page doesn't change from Send project to Invite under a thumb.
    val checking = repository != null && (!statusLoaded || (signedIn && repositoryAccess == null))
    Text(
        when {
            canInvite -> "Invite a contributor by GitHub username. Contributors can read, write and delete cards and " +
                "other project data. Only you can invite or remove contributors."
            repository == null -> "Send this project to someone who can already reach its repository. They open the file in Holder."
            checking -> "Checking what you can do with this repository…"
            !signedIn -> "Sign in to GitHub in Settings to invite someone from Holder. You can still send " +
                "this project to someone who can already push to it."
            repositoryAccess is GitHubResult.Failure -> "Couldn't reach GitHub to invite someone " +
                "(${githubErrorMessage(repositoryAccess.error)}). You can still send this project to someone who can already push to it."
            else -> "Only the repository's owner can invite someone. You can send this project to someone who can already push to it."
        },
        modifier = Modifier.padding(top = 8.dp),
    )
    if (repositoryAccess is GitHubResult.Failure) {
        TextButton(onClick = { accessCheck++ }) { Text("Try again") }
    }
    if (canInvite) {
        OutlinedTextField(
            state = username,
            enabled = !working,
            placeholder = { Text("GitHub username") },
            lineLimits = TextFieldLineLimits.SingleLine,
            modifier = Modifier.fillMaxWidth().padding(top = 8.dp).onFocusChanged { fieldFocused = it.isFocused },
        )
    }
    val canSend = !checking
    if (canSend && encrypted) {
        OutlinedSecureTextField(
            state = password,
            enabled = !working,
            label = { Text("Password for the file") },
            supportingText = {
                Text(
                    "Longer passwords are harder to guess. A few unrelated words are better than a short number. " +
                        "Keep the password separate from the file.",
                )
            },
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password, imeAction = ImeAction.Done),
            modifier = Modifier.fillMaxWidth().padding(top = 8.dp).onFocusChanged { fieldFocused = it.isFocused },
        )
    }
    if (canSend) {
        // A file still owed after an invite: the button only makes and sends it. Kept whatever
        // GitHub says now, since the invitation already happened.
        val owedTo = owedRetry(sent, canInvite, GitHubNames.loginName(username.text.toString()))?.login
        val passwordReady = !encrypted || password.text.isNotBlank()
        Button(
            enabled = !working && passwordReady && (!canInvite || owedTo != null || username.text.isNotBlank()),
            onClick = {
                if (owedTo != null) {
                    inviteAndSend("Send", owedTo)
                } else if (canInvite) {
                    val login = GitHubNames.loginName(username.text.toString())
                    if (login == null) {
                        output.add("Invite", Output.needsYou("That isn't a GitHub username."))
                    } else {
                        inviteAndSend("Invite", login)
                    }
                } else {
                    inviteAndSend("Send", null)
                }
            },
            modifier = Modifier.padding(top = 8.dp).bringIntoViewRequester(buttonView),
        ) {
            Text(
                when {
                    working -> if (canInvite && owedTo == null) "Inviting…" else "Preparing…"
                    owedTo != null -> "Send to $owedTo"
                    canInvite -> "Invite"
                    else -> "Send project"
                },
            )
        }
    }
    // What was done stays on the page, with a way to send the same file again.
    sent?.let { last ->
        val said = listOfNotNull(
            sentSummary(last.login, last.invited),
            if (encrypted && last.file != null) "Send the password some other way, such as by text or in person: never with the file." else null,
        )
        if (said.isNotEmpty()) Text(said.joinToString(" "), modifier = Modifier.padding(top = 16.dp))
        last.file?.let { file ->
            TextButton(enabled = !working, onClick = { share("Send again", file, last.invited?.let { Invite(it, last.invitationId) }) }) { Text("Send the file again") }
        }
    }
    // Who has access is its own page, so this one stays about inviting.
    if (canInvite) {
        TextButton(onClick = onContributors, modifier = Modifier.padding(top = 8.dp)) { Text("See contributors") }
    }
}

/** What GitHub already said about [login] when their file couldn't be made: retrying needs only
 * the file. */
internal fun owedFile(sent: Sent?, login: String?): Sent? =
    sent?.takeIf { it.file == null && it.invited != null && login != null && it.login.equals(login, ignoreCase = true) }

/** The file the button retries: for the person in the field ([typed]) when the page can invite,
 * so typing someone else means a new invite; otherwise whoever's file is owed, since the field is
 * gone. */
internal fun owedRetry(sent: Sent?, canInvite: Boolean, typed: String?): Sent? =
    if (canInvite) owedFile(sent, typed) else owedFile(sent, sent?.login)

/** What the invite did, as the page and the output say it: only what's known, since the share
 * sheet doesn't say whether the file went. */
internal fun sentSummary(login: String?, invited: InviteResult?): String? = when (invited) {
    InviteResult.Invited -> "Invited $login."
    InviteResult.AlreadyCollaborator -> "$login can already push."
    InviteResult.GrantedPush -> "$login can now push."
    InviteResult.NoSuchAccount, null -> null
}

/** What goes with a project's file: the recipient's steps, in order. */
internal fun shareProjectMessage(projectName: String, invitationUrl: String?, encrypted: Boolean): String {
    val openFile = "Open the attached file in Holder." + if (encrypted) " I'll send you its password separately." else ""
    val instructions = if (invitationUrl == null) openFile else "1. Accept the invitation: $invitationUrl\n2. $openFile"
    return "I've shared my Holder project \"$projectName\" with you.\n$instructions"
}
