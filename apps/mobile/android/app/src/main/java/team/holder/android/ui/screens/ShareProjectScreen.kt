package team.holder.android.ui.screens

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.foundation.text.input.clearText
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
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
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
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
import team.holder.android.git.github.DeviceRequests
import team.holder.android.git.github.GitHubConnection
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.GitHubStatus
import team.holder.android.git.github.InviteResult
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.shareFile
import team.holder.android.ui.githubErrorMessage

@Composable
fun ShareProjectScreen(projectId: String, onBack: () -> Unit, onSetUpSync: () -> Unit) {
    ProjectPage(projectId, "Share project", onBack) { project ->
        Text(project.name, style = MaterialTheme.typography.titleLarge)
        val remote = project.gitRemoteUrl?.takeIf(String::isNotBlank)
        if (remote == null) {
            Text(
                "This project is stored on this device. Set up sync before sharing it with someone.",
                modifier = Modifier.padding(top = 8.dp),
            )
            TextButton(onClick = onSetUpSync) { Text("Set up sync") }
        } else {
            ShareProjectActions(project, remote)
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun ShareProjectActions(project: HolderProject, remote: String) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val focusManager = LocalFocusManager.current
    val keyboard = LocalSoftwareKeyboardController.current
    val repository = parseGitHubOwnerRepo(remote)
    val encrypted = project.privacyMode == "encrypted_git"

    val githubStatus by GitHubConnection.statusFlow.collectAsState()
    val connectedLogin = (githubStatus as? GitHubStatus.Connected)?.login
    var access by remember(repository, connectedLogin) { mutableStateOf<GitHubResult<RepositoryAccess>?>(null) }
    var accessCheck by remember { mutableIntStateOf(0) }
    LaunchedEffect(repository, accessCheck) {
        if (repository != null) GitHubConnection.status(context)
    }
    LaunchedEffect(repository, connectedLogin, accessCheck) {
        access = null
        if (repository != null && connectedLogin != null) {
            access = GitHubConnection.repositoryAccess(context, repository.first, repository.second)
        }
    }

    var username by rememberSaveable(project.projectId, remote) { mutableStateOf("") }
    var invitedLogin by rememberSaveable(project.projectId, remote) { mutableStateOf<String?>(null) }
    var grantMessage by rememberSaveable(project.projectId, remote) { mutableStateOf<String?>(null) }
    var grantError by rememberSaveable(project.projectId, remote) { mutableStateOf<String?>(null) }
    var granting by remember { mutableStateOf(false) }
    val password = remember(project.projectId) { TextFieldState() }
    var sending by remember { mutableStateOf(false) }
    var sendError by remember { mutableStateOf<String?>(null) }

    Text("Grant access", style = MaterialTheme.typography.titleMedium, modifier = Modifier.padding(top = 16.dp))
    val repositoryAccess = access
    when {
        repository == null -> Text("Give the recipient access through your Git provider.")
        connectedLogin == null -> Text("Sign in to GitHub in Settings to grant access from Holder.")
        repositoryAccess == null -> Text("Checking repository access…")
        repositoryAccess is GitHubResult.Failure -> {
            Text("Couldn't check repository access. ${githubErrorMessage(repositoryAccess.error)}")
            TextButton(onClick = { accessCheck++ }) { Text("Try again") }
        }
        (repositoryAccess as? GitHubResult.Success)?.value != RepositoryAccess.Admin ->
            Text("Ask the repository administrator to grant access on GitHub.")
        else -> {
            val (owner, repo) = repository
            Text(
                "Grant push access to $owner/$repo. GitHub may grant it immediately to someone who already has access.",
                modifier = Modifier.padding(top = 4.dp),
            )
            OutlinedTextField(
                value = username,
                onValueChange = { username = it },
                enabled = !granting && !sending,
                label = { Text("GitHub username") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
            )
            Button(
                enabled = !granting && !sending && username.isNotBlank(),
                onClick = {
                    val login = DeviceRequests.loginName(username)
                    grantError = null
                    if (login == null) {
                        grantError = "Enter a valid GitHub username."
                    } else {
                        granting = true
                        scope.launch {
                            try {
                                when (val result = GitHubConnection.inviteCollaborator(context, owner, repo, login)) {
                                    is GitHubResult.Success -> when (result.value) {
                                        InviteResult.Invited -> {
                                            invitedLogin = login
                                            grantMessage = "Invited $login. They need to accept on GitHub."
                                        }
                                        InviteResult.AlreadyCollaborator, InviteResult.GrantedPush -> {
                                            if (login.equals(invitedLogin, ignoreCase = true)) invitedLogin = null
                                            grantMessage = if (result.value == InviteResult.GrantedPush) {
                                                "$login now has push access."
                                            } else {
                                                "$login already has push access."
                                            }
                                        }
                                        InviteResult.NoSuchAccount -> grantError = "GitHub has no account called $login."
                                    }
                                    is GitHubResult.Failure -> grantError = "Couldn't grant access to $login. ${githubErrorMessage(result.error)}"
                                }
                            } catch (cancelled: CancellationException) {
                                throw cancelled
                            } catch (error: Exception) {
                                grantError = "Couldn't grant access to $login. ${error.message ?: error::class.java.simpleName}"
                            } finally {
                                granting = false
                            }
                        }
                    }
                },
                modifier = Modifier.padding(top = 8.dp),
            ) { Text(if (granting) "Granting access…" else "Grant access") }
        }
    }
    grantMessage?.let { Text(it, modifier = Modifier.padding(top = 8.dp)) }
    grantError?.let { Text(it, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 8.dp)) }

    HorizontalDivider(modifier = Modifier.padding(vertical = 16.dp))
    Text("Send project file", style = MaterialTheme.typography.titleMedium)
    Text(
        "Send a file the recipient can open in Holder. They’ll need access to the remote repository.",
        modifier = Modifier.padding(top = 4.dp),
    )
    if (encrypted) {
        OutlinedSecureTextField(
            state = password,
            enabled = !sending,
            label = { Text("Password for the file") },
            supportingText = {
                Text("A few unrelated words make a stronger password. Send it separately from the file.")
            },
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password, imeAction = ImeAction.Done),
            modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
        )
    }
    Button(
        enabled = !granting && !sending && (!encrypted || password.text.isNotBlank()),
        onClick = {
            val pin = if (encrypted) password.text.toString() else ""
            val invitationUrl = if (invitedLogin != null && invitedLogin.equals(username.trim(), ignoreCase = true)) {
                repository?.let { (owner, repo) -> "https://github.com/$owner/$repo/invitations" }
            } else {
                null
            }
            sendError = null
            sending = true
            scope.launch {
                try {
                    val file = withContext(Dispatchers.IO) { HolderNative.exportRecoveryToken(project.projectId, pin) }
                    focusManager.clearFocus()
                    keyboard?.hide()
                    shareFile(
                        context,
                        fileName = "${project.name}.hrk",
                        content = file.recoveryToken,
                        chooserTitle = "Send ${project.name}",
                        subject = "Holder project: ${project.name}",
                        text = shareProjectMessage(project.name, invitationUrl, encrypted),
                    )
                    password.clearText()
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (error: Exception) {
                    sendError = "Couldn't prepare or share the project file. ${error.message ?: error::class.java.simpleName}"
                } finally {
                    sending = false
                }
            }
        },
        modifier = Modifier.padding(top = 8.dp),
    ) { Text(if (sending) "Preparing file…" else "Send project file") }
    sendError?.let { Text(it, color = MaterialTheme.colorScheme.error, modifier = Modifier.padding(top = 8.dp)) }
}

internal fun shareProjectMessage(projectName: String, invitationUrl: String?, encrypted: Boolean): String {
    val openFile = "Open the attached file in Holder." + if (encrypted) " I'll send you its password separately." else ""
    val instructions = if (invitationUrl == null) openFile else "1. Accept the invitation: $invitationUrl\n2. $openFile"
    return "I've shared my Holder project \"$projectName\" with you.\n$instructions"
}
