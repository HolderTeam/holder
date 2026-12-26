package team.holder.android.editor

import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch
import kotlinx.coroutines.yield

/**
 * Saves in the background one write at a time, so an older write can never land after a newer
 * one. Values submitted while a write runs collapse into the newest, which is written next.
 * No delay: the first value is written at once. Call [submit] from the scope's thread.
 */
class LatestWinsSaver<T : Any, R>(
    private val scope: CoroutineScope,
    private val write: suspend (T) -> R,
    private val onResult: (value: T, result: Result<R>, newerWaiting: Boolean) -> Unit,
) {
    private var pending: T? = null
    private var running = false
    private var job: Job? = null

    fun submit(value: T) {
        pending = value
        if (running) return
        running = true
        job = scope.launch {
            try {
                while (true) {
                    val next = pending ?: break
                    pending = null
                    val result = runCatching { write(next) }
                    onResult(next, result, pending != null)
                }
            } finally {
                running = false
            }
        }
    }

    /** Returns once everything submitted has been written, or has failed. */
    suspend fun awaitIdle() {
        while (running) job?.join() ?: yield()
    }
}
