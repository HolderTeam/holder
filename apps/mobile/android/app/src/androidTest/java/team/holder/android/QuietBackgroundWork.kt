package team.holder.android

import androidx.test.platform.app.InstrumentationRegistry
import androidx.work.WorkInfo
import androidx.work.WorkManager
import androidx.work.WorkQuery

/**
 * Cancels queued background work and waits for any running worker to finish. Call before a test
 * closes Holder to open its own store: a sync or snapshot worker left by an earlier test would
 * otherwise reopen the app's store in the gap.
 */
fun quietBackgroundWork(timeoutMs: Long = 60_000) {
    val workManager = WorkManager.getInstance(InstrumentationRegistry.getInstrumentation().targetContext)
    workManager.cancelAllWork().result.get()
    val running = WorkQuery.fromStates(WorkInfo.State.RUNNING)
    val deadline = System.currentTimeMillis() + timeoutMs
    while (workManager.getWorkInfos(running).get().isNotEmpty()) {
        check(System.currentTimeMillis() < deadline) { "background work still running after $timeoutMs ms" }
        Thread.sleep(100)
    }
}
