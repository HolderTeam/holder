package team.holder.android.git.github

import android.content.Context
import java.io.IOException
import kotlinx.coroutines.runBlocking
import team.holder.android.contract.GitSignIn
import team.holder.android.contract.GitSignInHosts

/** Which account is signed in to GitHub, kept on this device: changes name their author without
 * asking GitHub, also offline and once GitHub wants a new sign-in. */
internal interface GitHubAccountStore {
    fun read(context: Context): GitHubAuthenticatedUser?
    fun write(context: Context, account: GitHubAuthenticatedUser?)
}

internal object RealGitHubAccountStore : GitHubAccountStore {
    private const val ID = "id"
    private const val LOGIN = "login"

    private fun prefs(context: Context) =
        context.applicationContext.getSharedPreferences("github_account", Context.MODE_PRIVATE)

    override fun read(context: Context): GitHubAuthenticatedUser? {
        val saved = prefs(context)
        val login = saved.getString(LOGIN, null)?.takeIf { it.isNotEmpty() } ?: return null
        return GitHubAuthenticatedUser(saved.getLong(ID, 0).takeIf { it > 0 } ?: return null, login)
    }

    override fun write(context: Context, account: GitHubAuthenticatedUser?) {
        if (account == read(context)) return
        prefs(context).edit().apply {
            if (account == null) clear() else putLong(ID, account.id).putString(LOGIN, account.login)
        }.apply()
    }
}

/** The GitHub sign-in as Holder's core syncs with it: projects on GitHub are reached as the person
 * signed in, so being invited to one is all anybody needs. Core uses this device's SSH key when
 * there's no sign-in, or GitHub refuses it, and for every other host. */
internal class GitHubGitSignIn(private val context: Context) : GitSignIn {
    override fun accessToken(): String? {
        // The mock's sign-in is no use on the real github.com, which is where Git goes.
        if (GitHubEnvironment.MOCK_URL.isNotEmpty()) return null
        // Called on the native lane doing the sync, never the main thread.
        val token = runBlocking {
            GitHubConnectionCoordinator.withAccessToken(context) { GitHubResult.Success(it) }
        }
        return when (token) {
            is GitHubResult.Success -> token.value
            is GitHubResult.Failure ->
                // Signed out is ordinary: the project may sync with a key.
                if (token.error is GitHubError.AuthorizationRequired) null
                else throw IOException("GitHub sign-in unavailable: ${token.error}")
        }
    }

    override fun account(): String? =
        GitHubConnectionCoordinator.accountStore.read(context)?.let { "${it.id}+${it.login}" }

    companion object {
        fun register(context: Context) = GitSignInHosts.registerGitSignIn(GitHubGitSignIn(context.applicationContext))
    }
}
