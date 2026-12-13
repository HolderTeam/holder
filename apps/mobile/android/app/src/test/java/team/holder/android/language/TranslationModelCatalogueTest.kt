package team.holder.android.language

import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.async
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import org.junit.Assert.assertEquals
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
        allowed: MutableStateFlow<Boolean?> = MutableStateFlow(true),
        unmetered: MutableStateFlow<Boolean> = MutableStateFlow(true),
    ) = TranslationModelCatalogue(this, store, allowed, unmetered, builtIn = "en")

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
}
