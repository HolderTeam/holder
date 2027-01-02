package team.holder.android

import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import androidx.work.NetworkType
import androidx.work.WorkInfo
import androidx.work.WorkManager
import java.io.File
import java.util.UUID
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import team.holder.android.contract.Projects
import team.holder.android.sync.GitSyncScheduler
import team.holder.android.sync.SHOWN_WORK_NAME

/** What was just written in the project on screen is sent before everything else. */
@RunWith(AndroidJUnit4::class)
class SendShownProjectTest {
    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private val work = WorkManager.getInstance(context)
    private val run = UUID.randomUUID().toString().take(8)
    private val servers = File(context.filesDir, "servers-$run")
    private val projects = mutableListOf<HolderProject>()

    @Before
    fun setUp() {
        HolderNative.initialize(
            context = context,
            dataDir = File(context.filesDir, "holder"),
            schemaSql = context.assets.open("schema.sql").bufferedReader().use { it.readText() },
        )
        runBlocking { HolderSettings.setGitSyncConsecutiveFailures(context, 2) }
    }

    @After
    fun tearDown() {
        GitSyncScheduler.shownProjectId = null
        runBlocking { HolderSettings.setGitSyncConsecutiveFailures(context, 0) }
        for (project in projects) {
            runCatching {
                val root = HolderNative.onContract { Projects.getProject(it, project.projectId) }.rootPath
                HolderNative.deleteProject(project.projectId)
                File(root).deleteRecursively()
            }
        }
        servers.deleteRecursively()
    }

    @Test
    fun theProjectOnScreenIsSentAlone_andWaitsForANetwork() {
        // As the work would: CI's emulators sometimes lose theirs (#912).
        assumeTrue("there is no network, so nothing is sent", isOnline())
        val shown = projectWithServer("shown")
        val other = projectWithServer("other")
        val earlier = infos().map { it.id }.toSet()

        GitSyncScheduler.shownProjectId = shown.projectId
        GitSyncScheduler.syncAfterChange(context)
        val sent = await { infos().firstOrNull { it.id !in earlier && it.state == WorkInfo.State.SUCCEEDED } }

        assertEquals(NetworkType.CONNECTED, sent.constraints.requiredNetworkType)
        assertEquals("pushed", HolderNative.gitSyncStatus(shown.projectId).lastPushStatus)
        assertNotNull(HolderNative.gitSyncStatus(shown.projectId).lastPushAt)
        assertNull(HolderNative.gitSyncStatus(other.projectId).lastPushAt)
        // That it worked says nothing about projects that have been failing.
        assertEquals(2, runBlocking { HolderSettings.gitSyncConsecutiveFailures(context).first() })
    }

    private fun isOnline(): Boolean {
        val connectivity = context.getSystemService(ConnectivityManager::class.java)
        return connectivity.getNetworkCapabilities(connectivity.activeNetwork)
            ?.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED) == true
    }

    private fun infos(): List<WorkInfo> = work.getWorkInfosForUniqueWork(SHOWN_WORK_NAME).get()

    private fun projectWithServer(name: String): HolderProject {
        val server = File(servers, "$name.git")
        for (folder in listOf("objects/info", "objects/pack", "refs/heads", "refs/tags")) {
            assertTrue(File(server, folder).mkdirs())
        }
        File(server, "HEAD").writeText("ref: refs/heads/main\n")
        File(server, "config").writeText("[core]\n\trepositoryformatversion = 0\n\tbare = true\n")
        val project = HolderNative.createProject("Send $name $run", "plain")
        projects += project
        HolderNative.updateProjectGitRemote(project.projectId, server.path)
        HolderNative.createCard(project.projectId, "Card $run", "Written just now")
        return project
    }

    // Less than the 30 seconds after which every project is synced.
    private fun <T : Any> await(find: () -> T?): T {
        val deadline = System.currentTimeMillis() + 25_000
        while (System.currentTimeMillis() < deadline) {
            find()?.let { return it }
            Thread.sleep(200)
        }
        throw AssertionError("The project on screen wasn't sent")
    }
}
