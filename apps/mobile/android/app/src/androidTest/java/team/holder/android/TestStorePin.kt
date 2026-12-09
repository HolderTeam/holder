package team.holder.android

import androidx.test.platform.app.InstrumentationRegistry
import androidx.work.WorkManager
import java.io.File

/**
 * For a test that uses its own store: pins Holder to [dataDir], then waits for background
 * workers to exit. Pinned, a worker starting now can't open the app's store, so it stops
 * straight away; one already running finishes on the app's store before the test swaps stores.
 * Also cancels queued work, to cut that noise. Undo with [unpinTestStore].
 */
fun pinTestStore(dataDir: File, timeoutMs: Long = 120_000) {
    HolderNative.pinnedDataDir = dataDir
    WorkManager.getInstance(InstrumentationRegistry.getInstrumentation().targetContext).cancelAllWork()
    val deadline = System.currentTimeMillis() + timeoutMs
    while (HolderNative.activeWorkers.get() > 0) {
        check(System.currentTimeMillis() < deadline) { "a background worker still running after $timeoutMs ms" }
        Thread.sleep(50)
    }
}

fun unpinTestStore() {
    HolderNative.pinnedDataDir = null
}
