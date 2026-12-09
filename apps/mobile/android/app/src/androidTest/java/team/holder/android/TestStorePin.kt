package team.holder.android

import androidx.test.platform.app.InstrumentationRegistry
import androidx.work.WorkManager
import java.io.File

/**
 * For a test that uses its own store: pins Holder to [dataDir], so a sync or snapshot worker
 * left by an earlier test fails rather than opening the app's store while the test has Holder
 * closed. Also cancels queued work, to cut that noise; nothing relies on it having stopped.
 * Undo with [unpinTestStore].
 */
fun pinTestStore(dataDir: File) {
    HolderNative.pinnedDataDir = dataDir
    WorkManager.getInstance(InstrumentationRegistry.getInstrumentation().targetContext).cancelAllWork()
}

fun unpinTestStore() {
    HolderNative.pinnedDataDir = null
}
