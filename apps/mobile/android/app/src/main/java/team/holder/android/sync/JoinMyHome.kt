package team.holder.android.sync

import java.io.IOException
import kotlin.coroutines.cancellation.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.contract.AccessDeniedException
import team.holder.android.contract.ConflictException
import team.holder.android.contract.DataCorruptedException
import team.holder.android.contract.HomeJoinProgress
import team.holder.android.contract.InvalidArgumentException
import team.holder.android.contract.KeyMissingException

/** How joining the Home of the person's other device stands. A trouble is what is in the way while
 * Holder keeps trying. */
sealed interface JoinState {
    data class Asking(val trouble: String? = null) : JoinState
    data class Waiting(val trouble: String? = null) : JoinState
    /** The person types [number] on the other device. */
    data class ShowNumber(val number: String, val trouble: String? = null) : JoinState
    /** The number was typed, but only the person can tell whether it was on their own computer. */
    data object WasItAdded : JoinState
    /** Home is here without its cards. From now on, it's finished even if the app is closed. */
    data class Fetching(val trouble: String? = null) : JoinState
    /** The cards are here, and it becomes this phone's Home. That can't be stopped halfway, only between tries: if
     * this phone's own Home syncs, its other devices are told first, which needs the network. */
    data class Switching(val trouble: String? = null) : JoinState
    /** The person cancelled, and Home and its key are being removed again. */
    data object Stopping : JoinState
    data object Joined : JoinState
    /** The code was closed on the other device, or nobody typed the number in time. */
    data object TooLate : JoinState
    data class Failed(val reason: String) : JoinState
    /** The server answered, but the person has to let this phone in there first. */
    data class NotLetIn(val reason: String) : JoinState
    /** The person cancelled, but Home couldn't be removed, so Holder may still finish joining it. */
    data class NotRemoved(val reason: String) : JoinState
    /** The person cancelled, but this phone's other devices may have been told where its Home goes. The background sync finishes it. */
    data object TooLateToCancel : JoinState
}

/** What joining needs from [HolderNative]. Each waits, often for the network. */
interface JoinSteps {
    fun ask(code: String, deviceName: String)
    fun check(confirmed: Boolean): HomeJoinProgress
    fun stop()
    fun projectIds(): Set<String>
    /** Throws when the cards couldn't be fetched. */
    fun fetch(projectId: String)
    fun useAsHome(projectId: String)
    fun remove(projectId: String)
}

object NativeJoinSteps : JoinSteps {
    override fun ask(code: String, deviceName: String) = HolderNative.askToJoinHome(code, deviceName)
    override fun check(confirmed: Boolean) = HolderNative.checkJoiningHome(confirmed)
    override fun stop() = HolderNative.stopJoiningHome()
    override fun projectIds() = HolderNative.listProjects().map { it.projectId }.toSet()
    override fun fetch(projectId: String) {
        val pulled = HolderNative.pullGit(projectId)
        if (pulled.status != "succeeded") throw IOException(pulled.errorMessage ?: pulled.status)
    }
    override fun useAsHome(projectId: String) { HolderNative.useProjectAsHome(projectId) }
    override fun remove(projectId: String) = HolderNative.deleteProject(projectId)
}

/** How long the other device's code lasts, as in Core. */
internal const val CODE_LASTS_MS = 10 * 60_000L
/** What it sends last can still be on its way when the code has run out. */
private const val LAST_MESSAGE_MS = 60_000L
private const val LOOK_EVERY_MS = 3_000L

/** Milliseconds that also go on while the phone sleeps. */
internal fun sinceBoot(): Long = android.os.SystemClock.elapsedRealtime()

/** What the job is cancelled with when the person wants the Home gone again, not only to leave the screen. */
class JoiningGivenUp : CancellationException("the person cancelled joining Home")

/** Joins the Home that [code] leads to, which was scanned at [scannedAt]. Only after the person said that it is theirs, and signed in to
 * its server. Tries again after anything that can pass, such as a lost connection. [wasAdded] returns once the person has said
 * that their computer says this phone can open Home now; it's only asked if this phone has something of its own. Cancelling
 * before Home is here forgets the attempt. After that it only does with [JoiningGivenUp]. */
suspend fun joinMyHome(
    code: String,
    deviceName: String,
    scannedAt: Long,
    steps: JoinSteps = NativeJoinSteps,
    now: () -> Long = ::sinceBoot,
    pause: suspend (Long) -> Unit = { delay(it) },
    wasAdded: suspend () -> Unit,
    report: (JoinState) -> Unit,
) {
    val codeEnds = scannedAt + CODE_LASTS_MS

    /** What [step] gives, or null once it is too late. */
    suspend fun <T : Any> keepTrying(until: Long, trouble: (String?) -> JoinState, step: () -> T?): T? {
        while (now() < until) {
            try {
                withContext(Dispatchers.IO) { step() }?.let { return it }
                report(trouble(null))
            } catch (error: Exception) {
                currentCoroutineContext().ensureActive() // Once cancelled, it doesn't matter what went wrong.
                if (!canPass(error)) throw error
                report(trouble(reasonOf(error)))
            }
            pause(LOOK_EVERY_MS)
        }
        report(JoinState.TooLate)
        return null
    }

    var arrived: String? = null
    suspend fun removeAgain(): Throwable? = arrived?.let { home ->
        withContext(NonCancellable + Dispatchers.IO) { runCatching { steps.remove(home) }.exceptionOrNull() }
    }

    try {
        val before: Set<String>
        val home: String
        try {
            before = withContext(Dispatchers.IO) { steps.projectIds() }
            report(JoinState.Asking())
            keepTrying(codeEnds, JoinState::Asking) { steps.ask(code, deviceName) } ?: return
            report(JoinState.Waiting())
            var number: String? = null
            val shown = { trouble: String? ->
                // An old number could be typed for another code.
                number?.takeIf { now() < codeEnds }?.let { JoinState.ShowNumber(it, trouble) } ?: JoinState.Waiting(trouble)
            }
            // Noted at once: a cancel during the step has to find it.
            fun check(confirmed: Boolean) = steps.check(confirmed).also { arrived = it.project?.projectId }
            keepTrying(codeEnds + LAST_MESSAGE_MS, shown) {
                val progress = check(confirmed = false)
                number = progress.number ?: number
                progress.takeIf { it.needsConfirming || it.project != null }
            } ?: return
            home = arrived ?: run {
                report(JoinState.WasItAdded)
                wasAdded()
                report(JoinState.Fetching())
                // It has all it needs, so this doesn't depend on the code any more.
                keepTrying(Long.MAX_VALUE, JoinState::Fetching) { check(confirmed = true).project?.projectId }
            } ?: return
        } finally {
            withContext(NonCancellable + Dispatchers.IO) { runCatching { steps.stop() } }
        }

        report(JoinState.Fetching())
        while (true) {
            try {
                withContext(Dispatchers.IO) { steps.fetch(home) }
                break
            } catch (error: Exception) {
                currentCoroutineContext().ensureActive()
                if (!canPass(error)) {
                    if (error !is CancellationException && home !in before) removeAgain()
                    throw error
                }
                report(JoinState.Fetching(reasonOf(error)))
            }
            pause(LOOK_EVERY_MS)
        }
        report(JoinState.Switching())
        var switched = false
        while (!switched) {
            try {
                withContext(Dispatchers.IO) {
                    steps.useAsHome(home)
                    switched = true
                }
            } catch (error: ConflictException) {
                // Left as it was found: a second Home among the projects would only confuse.
                if (home !in before) removeAgain()
                throw error
            } catch (error: Exception) {
                if (switched) break // A cancel meanwhile came too late: it's this phone's Home now.
                currentCoroutineContext().ensureActive()
                if (!canPass(error)) throw error
                report(JoinState.Switching(reasonOf(error)))
                pause(LOOK_EVERY_MS)
            }
        }
        report(JoinState.Joined)
    } catch (error: Exception) {
        if (error is JoiningGivenUp) (removeAgain() as? Exception)?.let {
            report(if (it is ConflictException) JoinState.TooLateToCancel else JoinState.NotRemoved(reasonOf(it)))
        }
        if (error is CancellationException) throw error
        report(if (error is AccessDeniedException) JoinState.NotLetIn(reasonOf(error)) else JoinState.Failed(reasonOf(error)))
    }
}

/** Whether trying again can help. */
private fun canPass(error: Exception): Boolean = when (error) {
    is CancellationException, is ConflictException, is InvalidArgumentException, is DataCorruptedException,
    is KeyMissingException, is AccessDeniedException -> false
    else -> true
}

private fun reasonOf(error: Exception): String =
    error.message?.removePrefix("conflict: ")?.takeIf { it.isNotBlank() } ?: error::class.java.simpleName
