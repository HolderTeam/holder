package team.holder.android.language

import com.google.mlkit.common.MlKitException
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.cancel
import kotlinx.coroutines.async
import kotlinx.coroutines.cancelChildren
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.flow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import kotlinx.coroutines.yield
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class TranslationModelCatalogueTest {
    private class FakeStore : TranslationModelStore {
        val models = mutableSetOf<String>()
        val downloads = mutableListOf<Pair<String, Boolean>>()

        // When set, the next listing reads the models now but returns only once released.
        var heldListing: CompletableDeferred<Unit>? = null
        val listingRead = CompletableDeferred<Unit>()

        override suspend fun downloaded(): Set<String> {
            val snapshot = models.toSet()
            heldListing?.let { hold ->
                heldListing = null
                listingRead.complete(Unit)
                hold.await()
            }
            return snapshot
        }

        override suspend fun download(language: String, wifiOnly: Boolean) {
            downloads += language to wifiOnly
            models += language
        }

        override suspend fun delete(language: String) {
            models -= language
        }
    }

    private fun CoroutineScope.catalogue(
        store: TranslationModelStore,
        allowed: Flow<Boolean?> = MutableStateFlow(true),
        unmetered: MutableStateFlow<Boolean> = MutableStateFlow(true),
        requests: DownloadRequests = MemoryDownloadRequests(),
        onDownloaded: (String) -> Unit = {},
    ) = TranslationModelCatalogue(this, store, allowed, unmetered, builtIn = "en", onDownloaded, requests)

    @Test
    fun refreshThatOverlapsAFinishedDownloadDoesNotUndoIt() = runBlocking {
        val store = FakeStore()
        val catalogue = catalogue(store)
        val release = CompletableDeferred<Unit>()
        store.heldListing = release

        val refresh = async { catalogue.refresh() }
        store.listingRead.await()
        catalogue.download("fr", allowMeteredNetwork = false, meteredNow = false)
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }
        release.complete(Unit)
        refresh.await()

        assertEquals(setOf("en", "fr"), catalogue.downloaded.value)
    }

    @Test
    fun refreshThatOverlapsAFinishedDeletionDoesNotUndoIt() = runBlocking {
        val store = FakeStore().apply { models += "fr" }
        val catalogue = catalogue(store)
        catalogue.refresh()
        val release = CompletableDeferred<Unit>()
        store.heldListing = release

        val refresh = async { catalogue.refresh() }
        store.listingRead.await()
        catalogue.delete("fr")
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }
        release.complete(Unit)
        refresh.await()

        assertEquals(setOf("en"), catalogue.downloaded.value)
    }

    @Test
    fun downloadWaitingForWifiStartsWhenWifiArrives() = runBlocking {
        val store = FakeStore()
        val unmetered = MutableStateFlow(false)
        val catalogue = catalogue(store, unmetered = unmetered)

        catalogue.download("fr", allowMeteredNetwork = false, meteredNow = true)
        assertEquals(LanguageModelState.WaitingForWifi, catalogue.changes.value["fr"])
        unmetered.value = true
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }

        assertEquals(listOf("fr" to true), store.downloads)
        assertTrue("fr" in catalogue.downloaded.value.orEmpty())
    }

    @Test
    fun strictPrivacyDropsADownloadWaitingForWifi() = runBlocking {
        val store = FakeStore()
        val allowed = MutableStateFlow<Boolean?>(true)
        val unmetered = MutableStateFlow(false)
        val catalogue = catalogue(store, allowed, unmetered)

        catalogue.download("fr", allowMeteredNetwork = false, meteredNow = true)
        allowed.value = false
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }
        unmetered.value = true

        assertEquals(emptyList<Pair<String, Boolean>>(), store.downloads)
        assertEquals(null, catalogue.downloaded.value)
    }

    @Test
    fun wifiOnlyDownloadChecksTheNetworkAgainBeforeHandingOver() = runBlocking {
        val store = FakeStore()
        val allowed = MutableStateFlow<Boolean?>(true)
        // On Wi-Fi at the tap, gone by the time the download would start.
        val unmetered = MutableStateFlow(false)
        val catalogue = catalogue(store, allowed, unmetered)

        catalogue.download("fr", allowMeteredNetwork = false, meteredNow = false)
        allowed.value = false
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }

        assertEquals(emptyList<Pair<String, Boolean>>(), store.downloads)
    }

    @Test
    fun downloadOverMobileDataDoesNotWaitForWifi() = runBlocking {
        val store = FakeStore()
        val catalogue = catalogue(store, unmetered = MutableStateFlow(false))

        catalogue.download("fr", allowMeteredNetwork = true, meteredNow = true)
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }

        assertEquals(listOf("fr" to false), store.downloads)
    }

    @Test
    fun aWaitingLanguageIgnoresAnotherRequest() = runBlocking {
        val store = FakeStore()
        val unmetered = MutableStateFlow(false)
        val catalogue = catalogue(store, unmetered = unmetered)

        catalogue.download("fr", allowMeteredNetwork = false, meteredNow = true)
        catalogue.download("fr", allowMeteredNetwork = false, meteredNow = true)
        unmetered.value = true
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }

        assertEquals(listOf("fr" to true), store.downloads)
    }

    @Test
    fun aFinishedDownloadIsNoLongerSaved() = runBlocking {
        val requests = MemoryDownloadRequests()
        val catalogue = catalogue(FakeStore(), requests = requests)
        catalogue.download("fr", allowMeteredNetwork = true, meteredNow = false)
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }
        assertTrue(requests.all().isEmpty())
    }

    @Test
    fun aDownloadWaitingForWifiStaysSavedWhenHoldersProcessStops() = runBlocking {
        val requests = MemoryDownloadRequests()
        val catalogue = catalogue(FakeStore(), unmetered = MutableStateFlow(false), requests = requests)
        catalogue.download("fr", allowMeteredNetwork = false, meteredNow = true)
        coroutineContext.cancelChildren()
        yield()
        assertEquals(mapOf("fr" to false), requests.all())
    }

    @Test
    fun deletingALanguageForgetsItsDownload() = runBlocking {
        val requests = MemoryDownloadRequests().apply { save("fr", true) }
        val catalogue = catalogue(FakeStore().apply { models += "fr" }, requests = requests)
        catalogue.delete("fr")
        assertTrue(requests.all().isEmpty())
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }
        Unit
    }

    @Test
    fun aFailedDownloadKeepsItsErrorCodeAndCanBeRetried() = runBlocking {
        val requests = MemoryDownloadRequests()
        var attempts = 0
        val store = object : TranslationModelStore {
            override suspend fun downloaded() = emptySet<String>()
            override suspend fun download(language: String, wifiOnly: Boolean) {
                if (++attempts == 1) throw MlKitException("offline", MlKitException.NETWORK_ISSUE)
            }
            override suspend fun delete(language: String) = Unit
        }
        val catalogue = catalogue(store, requests = requests)
        catalogue.download("fr", allowMeteredNetwork = true, meteredNow = false)
        val failure = withTimeout(5_000) {
            catalogue.changes.first { it["fr"] is LanguageModelState.Failed }
        }["fr"] as LanguageModelState.Failed
        assertEquals(MlKitException.NETWORK_ISSUE, failure.mlKitErrorCode)
        assertTrue(failure.isTransientDownloadFailure)
        assertTrue(requests.all().isEmpty())

        catalogue.download("fr", allowMeteredNetwork = true, meteredNow = false)
        withTimeout(5_000) { catalogue.changes.first { "fr" !in it } }
        assertEquals(2, attempts)
        assertEquals(setOf("en", "fr"), catalogue.downloaded.value)
        assertTrue(requests.all().isEmpty())
    }

    @Test
    fun terminalDownloadErrorsRetainTheSdkDetailAndOnlyRetrySelectedReasons() = runBlocking {
        val cases = mapOf(
            "Downloading error 1004" to true,
            "Downloading error 500" to true,
            "Downloading error 503" to true,
            "Downloading error 404" to false,
            "Downloading error 501" to false,
            "Downloading error 1001" to false,
            "Downloading error 1006" to false,
            "Could not unzip translate model file" to false,
        )
        for ((detail, transient) in cases) {
            val store = object : TranslationModelStore {
                override suspend fun downloaded() = emptySet<String>()
                override suspend fun download(language: String, wifiOnly: Boolean) {
                    throw MlKitException(detail, MlKitException.INTERNAL)
                }
                override suspend fun delete(language: String) = Unit
            }
            val catalogue = catalogue(store)
            catalogue.download("fr", allowMeteredNetwork = true, meteredNow = false)
            val failure = withTimeout(5_000) {
                catalogue.changes.first { it["fr"] is LanguageModelState.Failed }
            }["fr"] as LanguageModelState.Failed
            assertEquals("Download failed. Check your connection and try again.", failure.message)
            assertEquals(MlKitException.INTERNAL, failure.mlKitErrorCode)
            assertEquals(detail, failure.mlKitErrorDetail)
            assertEquals(detail, transient, failure.isTransientDownloadFailure)
        }
    }

    @Test
    fun aDownloadSavedBeforeARestartIsAskedForAgain() = runBlocking {
        val store = FakeStore().apply { models += "fr" }
        val requests = MemoryDownloadRequests().apply { save("fr", true) }
        val finished = mutableListOf<String>()
        val catalogue = catalogue(store, requests = requests, onDownloaded = { finished += it })
        catalogue.resumeDownloads(meteredNow = false)
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }
        assertEquals(listOf("fr" to false), store.downloads)
        assertEquals(listOf("fr"), finished)
        assertTrue(requests.all().isEmpty())
    }

    @Test
    fun savedDownloadsAreDroppedUnderStrictPrivacy() = runBlocking {
        val store = FakeStore()
        val requests = MemoryDownloadRequests().apply { save("fr", true) }
        val catalogue = catalogue(store, allowed = MutableStateFlow(false), requests = requests)
        catalogue.resumeDownloads(meteredNow = false)
        assertTrue(store.downloads.isEmpty())
        assertTrue(requests.all().isEmpty())
    }

    // Holds the privacy check that resuming makes first, so a test can act in between.
    private class HeldPrivacyCheck {
        val reached = CompletableDeferred<Unit>()
        val release = CompletableDeferred<Unit>()
        var held = true
        val allowed: Flow<Boolean?> = flow {
            if (held) {
                held = false
                reached.complete(Unit)
                release.await()
            }
            emit(true)
        }
    }

    @Test
    fun aDeletionWhileResumingIsNotUndone() = runBlocking {
        val store = FakeStore().apply { models += "fr" }
        val requests = MemoryDownloadRequests().apply { save("fr", true) }
        val check = HeldPrivacyCheck()
        val catalogue = catalogue(store, allowed = check.allowed, requests = requests)
        catalogue.refresh()

        val resume = async { catalogue.resumeDownloads(meteredNow = false) }
        check.reached.await()
        catalogue.delete("fr")
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }
        check.release.complete(Unit)
        resume.await()

        assertTrue(store.downloads.isEmpty())
        assertEquals(setOf("en"), catalogue.downloaded.value)
    }

    @Test
    fun aResumedDownloadUsesTheMobileDataChoiceSavedNow() = runBlocking {
        val store = FakeStore()
        val requests = MemoryDownloadRequests().apply { save("fr", true) }
        val check = HeldPrivacyCheck()
        val catalogue = catalogue(store, allowed = check.allowed, requests = requests)

        val resume = async { catalogue.resumeDownloads(meteredNow = false) }
        check.reached.await()
        requests.save("fr", false)
        check.release.complete(Unit)
        resume.await()
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }

        // Wi-Fi only now.
        assertEquals(listOf("fr" to true), store.downloads)
    }

    @Test
    fun aDeletionDuringTheResumedClaimIsNeverUndone() = runBlocking {
        val done = java.util.Collections.synchronizedList(mutableListOf<String>())
        val store = object : TranslationModelStore {
            val models = java.util.Collections.synchronizedSet(mutableSetOf("fr"))
            override suspend fun downloaded() = models.toSet()
            override suspend fun download(language: String, wifiOnly: Boolean) {
                done += "download"
                models += language
            }
            override suspend fun delete(language: String) {
                done += "delete"
                models -= language
            }
        }
        lateinit var catalogue: TranslationModelCatalogue
        val saved = MemoryDownloadRequests().apply { save("fr", true) }
        var reads = 0
        val requests = object : DownloadRequests by saved {
            override fun all(): Map<String, Boolean> {
                val now = saved.all()
                // The second read is the resumed download's claim: delete French meanwhile, and give
                // the deletion time to finish if nothing holds it back.
                if (++reads == 2) {
                    Thread { catalogue.delete("fr") }.apply { start() }
                    Thread.sleep(1_000)
                }
                return now
            }
        }
        val scope = CoroutineScope(Dispatchers.Default)
        catalogue = scope.catalogue(store, requests = requests)
        catalogue.refresh()

        catalogue.resumeDownloads(meteredNow = false)
        withTimeout(5_000) { catalogue.changes.first { it.isEmpty() } }
        scope.cancel()

        // Deleted and then downloaded would undo the user's deletion. The other way round is fine:
        // the download can finish before the deletion gets its turn.
        assertFalse(done.toString(), done.toList().zipWithNext().any { it == "delete" to "download" })
    }
}
