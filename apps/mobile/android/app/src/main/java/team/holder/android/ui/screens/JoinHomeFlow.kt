package team.holder.android.ui.screens

import kotlin.coroutines.cancellation.CancellationException
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.job
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.contract.HomeToJoin
import team.holder.android.contract.InvalidArgumentException
import team.holder.android.git.github.GitHubResult
import team.holder.android.git.github.RepositoryAccess
import team.holder.android.git.github.parseGitHubOwnerRepo
import team.holder.android.sync.JoinState
import team.holder.android.sync.JoiningGivenUp
import team.holder.android.sync.sinceBoot
import team.holder.android.ui.githubErrorMessage

/** What the screen for joining Home from another device shows. */
/** This phone's Home before it joins another, and how many cards it has, if that's known. */
data class OwnHome(val cards: Int?, val syncs: Boolean)

sealed interface JoinHomeStep {
    data object Start : JoinHomeStep
    /** [hint] is about what the camera saw last. */
    data class Scanning(val hint: String? = null) : JoinHomeStep
    /** Where the code leads, to compare with what the computer shows. [cards] are in this phone's
     * own Home, and would move; null when they can't be counted. */
    data class IsItYours(val home: HomeToJoin, val cards: Int?, val ownSyncs: Boolean = false) : JoinHomeStep
    data class SignIn(val owner: String, val error: String? = null) : JoinHomeStep
    data class Checking(val what: String) : JoinHomeStep
    /** GitHub has to be changed first, at [url] if that's known. */
    data class NotAllowed(val reason: String, val url: String? = null) : JoinHomeStep
    /** [others] can use [repository] too, so the person has to know whose Home it is. */
    data class NotOnlyYou(val repository: String, val others: List<String>) : JoinHomeStep
    /** The person's own server doesn't let this phone in, as [reason] says. They add [key] to their account
     * there. [tried] is whether they've said before that they did. */
    data class AddKey(val server: String, val key: String, val reason: String, val tried: Boolean) : JoinHomeStep
    data class Joining(val state: JoinState) : JoinHomeStep
    data class Stopped(val reason: String) : JoinHomeStep
}

/** What GitHub says about this phone and Home's repository. */
sealed interface HomeAccess {
    /** [others] can use an organisation's repository too. */
    data class Ready(val others: List<String> = emptyList()) : HomeAccess
    data class SignedOut(val error: String? = null) : HomeAccess
    data class Refused(val reason: String, val url: String? = null) : HomeAccess
}

/** What GitHub says about Home's repository, asked as the account signed in. */
internal interface HomeRepository {
    suspend fun access(): GitHubResult<RepositoryAccess>
    suspend fun isOrganisations(): GitHubResult<Boolean>
    /** Everybody else who can use it. In a person's own account, also those who have been invited to. */
    suspend fun others(): GitHubResult<List<String>>
}

/** Whether [login] can join the Home in [owner]'s repository. The code may be somebody else's, and what is on this
 * phone would go there. So it has to be the person's own account or an organisation's, and nobody else's in their
 * own. It never accepts an invitation: nobody needs one for their own Home. */
internal suspend fun homeAccess(owner: String, repo: String, login: String?, asks: HomeRepository, settings: String?): HomeAccess {
    val own = login.equals(owner, ignoreCase = true)
    if (!own) {
        val organisation = asks.isOrganisations().orRefuse { return it }
        if (!organisation) {
            return HomeAccess.Refused(
                "This Home is in $owner's GitHub account, and you're signed in as ${login ?: "somebody else"}. If $owner is " +
                    "you too, sign in with that account in Settings, under Sync, and scan the code again. If not, it isn't your Home.",
            )
        }
    }
    if (!asks.access().orRefuse { return it }.canPush) {
        return HomeAccess.Refused(
            if (own) {
                "Holder isn't allowed to use $owner/$repo yet. Open GitHub and add it to the repositories Holder may use."
            } else {
                "$login can't change $owner/$repo on GitHub, or Holder isn't allowed to use it there."
            },
            settings,
        )
    }
    val others = asks.others().orRefuse { return it }
    if (own) {
        if (others.isNotEmpty()) {
            return HomeAccess.Refused(
                "${others.joinToString()} can use $owner/$repo too, and Home is only for you. If you made this Home, take them " +
                    "off that repository on GitHub, and scan the code again.",
                "https://github.com/$owner/$repo/settings/access",
            )
        }
    }
    return HomeAccess.Ready(others)
}

private inline fun <T> GitHubResult<T>.orRefuse(leave: (HomeAccess.Refused) -> Nothing): T = when (this) {
    is GitHubResult.Failure -> leave(HomeAccess.Refused(githubErrorMessage(error)))
    is GitHubResult.Success -> value
}

/** The steps from the code to this phone's Home, without the screen. All of it on one thread. */
class JoinHomeFlow(
    private val scope: CoroutineScope,
    private val read: (code: String) -> HomeToJoin,
    private val access: suspend (owner: String, repo: String, signIn: Boolean) -> HomeAccess,
    private val join: suspend (code: String, scannedAt: Long, wasAdded: suspend () -> Unit, report: (JoinState) -> Unit) -> Unit,
    private val ownHome: () -> OwnHome?,
    /** This phone's public key, as a line to paste. */
    private val key: () -> String,
    /** Keeps the code while Android may close the app: during the sign-in in a browser, or while the person adds the key. */
    private val keep: (code: String?, scannedAt: Long) -> Unit = { _, _ -> },
    private val now: () -> Long = ::sinceBoot,
) {
    private val steps = MutableStateFlow<JoinHomeStep>(JoinHomeStep.Start)
    val step: StateFlow<JoinHomeStep> = steps.asStateFlow()

    private var code = ""
    private var scannedAt = 0L
    private var notOne = ""
    private var home: HomeToJoin? = null
    private var work: Job? = null
    private var saidKeyIsThere = false

    fun scan() {
        stop()
        notOne = ""
        steps.value = JoinHomeStep.Scanning()
    }

    /** The camera gives the same code many times. */
    fun scanned(text: String) {
        if (steps.value !is JoinHomeStep.Scanning || work?.isActive == true || text == notOne) return
        open(text, now())
    }

    fun open(text: String, at: Long) = doing {
        try {
            val found = withContext(Dispatchers.IO) { read(text) }
            home = found
            code = text
            scannedAt = at
            saidKeyIsThere = false
            val own = withContext(Dispatchers.IO) { runCatching { ownHome() }.getOrNull() }
            steps.value = JoinHomeStep.IsItYours(found, own?.cards, own?.syncs == true)
        } catch (_: InvalidArgumentException) {
            notOne = text
            steps.value = JoinHomeStep.Scanning("That isn't a code from Holder. On your computer, choose Add your phone.")
        }
    }

    /** The person said that the Home is theirs. */
    fun itsMine() = goOn(signIn = false)

    fun signIn() = goOn(signIn = true)

    fun tryAgain() = goOn(signIn = false)

    /** The person added this phone's key to their account on the server. */
    fun keyIsThere() {
        if (steps.value !is JoinHomeStep.AddKey) return
        saidKeyIsThere = true
        goOn(signIn = false)
    }

    private fun goOn(signIn: Boolean) = doing {
        val found = home ?: return@doing
        val (owner, repo) = parseGitHubOwnerRepo(found.address) ?: run {
            if (found.address.startsWith("https://")) {
                steps.value = JoinHomeStep.Stopped(
                    "Your Home is on ${found.server} with an https address, and Holder can't use a code for that yet. " +
                        "Use a recovery file instead.",
                )
            } else {
                joinNow()
            }
            return@doing
        }
        steps.value = JoinHomeStep.Checking(if (signIn) "Signing in to GitHub…" else "Checking GitHub…")
        if (signIn) keep(code, scannedAt)
        val can = access(owner, repo, signIn)
        keep(null, 0)
        when (can) {
            is HomeAccess.SignedOut -> steps.value = JoinHomeStep.SignIn(owner, can.error)
            is HomeAccess.Refused -> steps.value = JoinHomeStep.NotAllowed(can.reason, can.url)
            is HomeAccess.Ready ->
                if (can.others.isEmpty()) joinNow() else steps.value = JoinHomeStep.NotOnlyYou("$owner/$repo", can.others)
        }
    }

    /** The code is from the person's own computer, though others can use Home's repository. */
    fun itsMyOwnCode() {
        if (steps.value is JoinHomeStep.NotOnlyYou) doing { joinNow() }
    }

    private var added = CompletableDeferred<Unit>()

    /** The person's computer says that this phone can open Home now. */
    fun itWasAdded() {
        if ((steps.value as? JoinHomeStep.Joining)?.state is JoinState.WasItAdded) added.complete(Unit)
    }

    private var attempt: Job? = null

    private suspend fun joinNow() {
        // The one before may still wait for the network, and what it does last would end this one.
        steps.value = JoinHomeStep.Joining(JoinState.Asking())
        attempt?.join()
        attempt = currentCoroutineContext().job
        added = CompletableDeferred()
        keep(null, 0)
        var refused: String? = null
        join(code, scannedAt, added::await) { state ->
            if (state is JoinState.NotLetIn) refused = state.reason else steps.value = JoinHomeStep.Joining(state)
        }
        refused?.let { notLetIn(it) }
    }

    private suspend fun notLetIn(reason: String) {
        val found = home ?: return
        val sentence = reason.replaceFirstChar { it.uppercase() } + "."
        if (parseGitHubOwnerRepo(found.address) != null) {
            steps.value = JoinHomeStep.NotAllowed(sentence)
            return
        }
        val line = withContext(Dispatchers.IO) { key() }
        keep(code, scannedAt)
        steps.value = JoinHomeStep.AddKey(found.server, line, sentence, saidKeyIsThere)
    }

    /** Home is here, but its cards don't come. What came of it goes again, which waits for a fetch to end. */
    fun giveUp() {
        val joining = work
        val state = (steps.value as? JoinHomeStep.Joining)?.state
        val waits = state is JoinState.Fetching || (state is JoinState.Switching && state.trouble != null)
        if (!waits || joining == null) return
        steps.value = JoinHomeStep.Joining(JoinState.Stopping)
        joining.cancel(JoiningGivenUp())
        work = scope.launch {
            joining.join()
            // Unless it says that it couldn't.
            if ((steps.value as? JoinHomeStep.Joining)?.state is JoinState.Stopping) steps.value = JoinHomeStep.Start
        }
    }

    fun failed(reason: String) {
        stop()
        steps.value = JoinHomeStep.Stopped(reason)
    }

    fun startOver() {
        work?.cancel(JoiningGivenUp()) // A Home can arrive at this very moment.
        stop()
        steps.value = JoinHomeStep.Start
    }

    private fun stop() {
        work?.cancel()
        work = null
        code = ""
        home = null
        keep(null, 0)
    }

    private fun doing(block: suspend () -> Unit) {
        work?.cancel()
        work = scope.launch {
            try {
                block()
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                steps.value = JoinHomeStep.Stopped(
                    error.message?.removePrefix("conflict: ")?.replaceFirstChar { it.uppercase() }
                        ?: error::class.java.simpleName,
                )
            }
        }
    }
}
