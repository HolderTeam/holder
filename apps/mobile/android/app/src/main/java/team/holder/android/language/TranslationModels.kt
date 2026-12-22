package team.holder.android.language

import android.app.DownloadManager
import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import com.google.mlkit.common.MlKitException
import com.google.mlkit.common.model.DownloadConditions
import com.google.mlkit.common.model.RemoteModelManager
import com.google.mlkit.nl.translate.TranslateLanguage
import com.google.mlkit.nl.translate.TranslateRemoteModel
import java.net.HttpURLConnection
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.channels.awaitClose
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.callbackFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.emitAll
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.flow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.tasks.await
import team.holder.android.OnDeviceMlKit
import team.holder.android.resource.AttachmentTranslationNeeds

/** A translation language's place on this device, as the Languages screen shows it. */
internal sealed interface LanguageModelState {
    data object NotDownloaded : LanguageModelState
    data object WaitingForWifi : LanguageModelState
    data object Downloading : LanguageModelState
    data object Downloaded : LanguageModelState
    data object Deleting : LanguageModelState
    data class Failed(
        val message: String,
        val mlKitErrorCode: Int? = null,
        val mlKitErrorDetail: String? = null,
    ) : LanguageModelState {
        val isTransientDownloadFailure: Boolean
            get() = when (mlKitErrorCode) {
                MlKitException.NETWORK_ISSUE, MlKitException.UNAVAILABLE, MlKitException.DEADLINE_EXCEEDED -> true
                // Translate 17.0.3 reports DownloadManager's terminal reason in the exception message.
                MlKitException.INTERNAL -> when (mlKitErrorDetail) {
                    "Downloading error ${DownloadManager.ERROR_HTTP_DATA_ERROR}",
                    "Downloading error ${HttpURLConnection.HTTP_INTERNAL_ERROR}",
                    "Downloading error ${HttpURLConnection.HTTP_UNAVAILABLE}" -> true
                    else -> false
                }
                else -> false
            }
    }
}

/** Where translation models live. Every call checks the privacy choice first. */
internal interface TranslationModelStore {
    suspend fun downloaded(): Set<String>
    suspend fun download(language: String, wifiOnly: Boolean)
    suspend fun delete(language: String)
}

/**
 * Downloads Holder asked for and hasn't seen finish, kept across restarts: Android can finish a
 * download, or Wi-Fi can arrive, after Holder's process is gone. The value is whether the
 * download may use mobile data.
 */
internal interface DownloadRequests {
    fun save(language: String, allowMeteredNetwork: Boolean)
    fun remove(language: String)
    fun all(): Map<String, Boolean>
}

internal class MemoryDownloadRequests : DownloadRequests {
    private val requests = java.util.concurrent.ConcurrentHashMap<String, Boolean>()
    override fun save(language: String, allowMeteredNetwork: Boolean) { requests[language] = allowMeteredNetwork }
    override fun remove(language: String) { requests.remove(language) }
    override fun all(): Map<String, Boolean> = requests.toMap()
}

/**
 * Downloads, deletes and lists translation models, and publishes their state.
 *
 * A download that waits for Wi-Fi waits here, not in Android's download queue, so the privacy
 * choice is checked again when Wi-Fi arrives. Turning on Strict Privacy drops waiting downloads,
 * and [OnDeviceMlKit.setAllowed] cancels any already handed to Android.
 */
internal class TranslationModelCatalogue(
    private val scope: CoroutineScope,
    private val store: TranslationModelStore,
    private val allowed: Flow<Boolean?>,
    private val unmetered: Flow<Boolean>,
    private val builtIn: String,
    private val onDownloaded: (String) -> Unit = {},
    private val requests: DownloadRequests = MemoryDownloadRequests(),
) {
    private val installed = MutableStateFlow<Set<String>?>(null)
    private val active = MutableStateFlow<Map<String, LanguageModelState>>(emptyMap())

    // Counts finished downloads and deletions, so a refresh that overlaps one can't undo it.
    private val lock = Any()

    // Held while a language is claimed for a download or deletion, with its saved request.
    private val claims = Any()
    private var completed = 0L

    val downloaded: StateFlow<Set<String>?> = installed.asStateFlow()
    val changes: StateFlow<Map<String, LanguageModelState>> = active.asStateFlow()

    suspend fun refresh() {
        while (true) {
            val before = synchronized(lock) { completed }
            val models = store.downloaded() + builtIn
            synchronized(lock) {
                if (completed == before) {
                    installed.value = models
                    return
                }
            }
        }
    }

    fun download(language: String, allowMeteredNetwork: Boolean, meteredNow: Boolean) =
        startDownload(language, meteredNow) { allowMeteredNetwork }

    /**
     * Starts downloading [language] unless it is already waiting or changing. [request] says
     * whether the download may use mobile data, or null not to start; it is read as the download
     * starts, together with the check that the language isn't busy.
     */
    private fun startDownload(language: String, meteredNow: Boolean, request: () -> Boolean?) {
        var allowMeteredNetwork = false
        val state = {
            request()?.let { allowed ->
                allowMeteredNetwork = allowed
                if (!allowed && meteredNow) LanguageModelState.WaitingForWifi else LanguageModelState.Downloading
            }
        }
        change(language, state, starting = { requests.save(language, allowMeteredNetwork) }) {
            val wifiOnly = !allowMeteredNetwork
            // Kept only when Holder's process stops first, so the next start can pick it up.
            var stopped = false
            try {
                // Checked again here, not only at the tap: Wi-Fi may have gone in between.
                if (wifiOnly) {
                    val (stillAllowed, _) = combine(allowed, unmetered) { allowed, unmetered -> allowed to unmetered }
                        .first { (allowed, unmetered) -> allowed != true || unmetered }
                    // Strict Privacy, or no choice at all, drops the wait without an error.
                    if (stillAllowed != true) return@change
                    active.update { it + (language to LanguageModelState.Downloading) }
                }
                store.download(language, wifiOnly)
                finish { (it ?: setOf(builtIn)) + language }
            } catch (cancelled: CancellationException) {
                stopped = true
                throw cancelled
            } finally {
                if (!stopped) requests.remove(language)
            }
            onDownloaded(language)
        }
    }

    /**
     * Asks again for the downloads Holder didn't see finish. One that finished meanwhile completes
     * at once; one still running or waiting for Wi-Fi carries on. Under Strict Privacy they are
     * dropped.
     */
    suspend fun resumeDownloads(meteredNow: Boolean) {
        val pending = requests.all()
        if (pending.isEmpty()) return
        if (allowed.first() != true) {
            pending.keys.forEach(requests::remove)
            return
        }
        // Read again as each starts: a deletion or a new request may have changed it meanwhile.
        for (language in pending.keys) startDownload(language, meteredNow) { requests.all()[language] }
    }

    fun delete(language: String) {
        if (language == builtIn) return
        change(language, { LanguageModelState.Deleting }, starting = { requests.remove(language) }) {
            store.delete(language)
            finish { it?.minus(language) }
        }
    }

    fun dismissFailure(language: String) {
        active.update { states -> if (states[language] is LanguageModelState.Failed) states - language else states }
    }

    private fun finish(update: (Set<String>?) -> Set<String>?) {
        synchronized(lock) {
            completed++
            installed.update(update)
        }
    }

    /**
     * Runs [work], after [starting], unless [language] is already waiting or changing or [state]
     * gives null. [state] is read together with that check.
     */
    private fun change(
        language: String,
        state: () -> LanguageModelState?,
        starting: () -> Unit = {},
        work: suspend () -> Unit,
    ) {
        // A lock, not only update: update can succeed after a whole deletion has come and gone,
        // and act on a saved request read before it.
        val chosen = synchronized(claims) {
            var started: LanguageModelState? = null
            active.update { states ->
                started = null
                val busy = states[language].let { it != null && it !is LanguageModelState.Failed }
                if (busy) return@update states
                val next = state() ?: return@update states
                started = next
                states + (language to next)
            }
            started?.also { starting() }
        } ?: return
        scope.launch {
            val failure = try {
                work()
                null
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                val mlKitError = error as? MlKitException
                LanguageModelState.Failed(failureMessage(chosen, error), mlKitError?.errorCode, mlKitError?.message)
            }
            active.update { states ->
                if (failure == null) states - language else states + (language to failure)
            }
        }
    }

    private fun failureMessage(state: LanguageModelState, error: Exception): String = when {
        error is OnDeviceMlKit.NotAllowedException -> error.message ?: "Text and language features are off."
        state == LanguageModelState.Deleting -> "Couldn’t delete. Try again."
        else -> "Download failed. Check your connection and try again."
    }
}

/**
 * ML Kit's downloadable translation models. Google publishes one model per language, about 30
 * MB each, and translates between any two installed languages. English needs no download.
 *
 * Downloads run in a process-wide scope: leaving the screen neither cancels nor forgets them.
 * Every model call goes through [OnDeviceMlKit.use], so nothing is downloaded under Strict Privacy.
 */
internal object TranslationModels {
    /** English is built into ML Kit Translation and can't be deleted. */
    const val BUILT_IN = TranslateLanguage.ENGLISH

    /** Languages ML Kit can translate, as ML Kit's BCP 47 tags. */
    val languages: List<String> = TranslateLanguage.getAllLanguages()

    // Set by every call that reaches ML Kit, before the catalogue needs it.
    @Volatile private var appContext: Context? = null

    private fun app(context: Context): Context = context.applicationContext.also { appContext = it }

    private fun requireApp(): Context = checkNotNull(appContext) { "TranslationModels used before a context" }

    private val catalogue = TranslationModelCatalogue(
        scope = CoroutineScope(SupervisorJob() + Dispatchers.Default),
        store = MlKitTranslationModelStore(::requireApp),
        allowed = flow { emitAll(OnDeviceMlKit.allowed(requireApp())) },
        unmetered = flow { emitAll(unmeteredNetwork(requireApp())) },
        builtIn = BUILT_IN,
        // Attachments waiting for a language can be translated now.
        onDownloaded = { AttachmentTranslationNeeds.retry(requireApp()) },
        requests = SavedDownloadRequests(::requireApp),
    )

    /** Downloaded languages, English included. Null until [refresh] first succeeds. */
    val downloaded: StateFlow<Set<String>?> = catalogue.downloaded

    /** Languages waiting, downloading or being deleted, and the last failure of each. */
    val changes: StateFlow<Map<String, LanguageModelState>> = catalogue.changes

    /** Reads which models are on the device. */
    suspend fun refresh(context: Context) {
        app(context)
        catalogue.refresh()
    }

    /** Whether the device is on a metered network, such as mobile data, right now. */
    fun onMeteredNetwork(context: Context): Boolean =
        context.getSystemService(ConnectivityManager::class.java)?.isActiveNetworkMetered ?: true

    /**
     * Downloads [language]. On a metered network it waits for Wi-Fi unless [allowMeteredNetwork]
     * is true. A language already waiting or changing is left alone.
     */
    fun download(context: Context, language: String, allowMeteredNetwork: Boolean) =
        catalogue.download(language, allowMeteredNetwork, onMeteredNetwork(app(context)))

    /** Run when Holder opens: picks up downloads requested before Holder's process last stopped. */
    suspend fun resumeDownloads(context: Context) =
        catalogue.resumeDownloads(onMeteredNetwork(app(context)))

    /** Deletes [language]'s model. Translations already saved are unaffected. */
    fun delete(context: Context, language: String) {
        app(context)
        catalogue.delete(language)
    }

    /** Forgets a failure so the language shows as not downloaded again. */
    fun dismissFailure(language: String) = catalogue.dismissFailure(language)

    /** True while the default network is unmetered, such as Wi-Fi. */
    private fun unmeteredNetwork(context: Context): Flow<Boolean> = callbackFlow {
        val connectivity = context.getSystemService(ConnectivityManager::class.java)
        if (connectivity == null) {
            trySend(false)
            awaitClose()
            return@callbackFlow
        }
        trySend(!connectivity.isActiveNetworkMetered)
        val callback = object : ConnectivityManager.NetworkCallback() {
            override fun onCapabilitiesChanged(network: Network, capabilities: NetworkCapabilities) {
                trySend(capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED))
            }

            override fun onLost(network: Network) {
                trySend(false)
            }
        }
        connectivity.registerDefaultNetworkCallback(callback)
        awaitClose { connectivity.unregisterNetworkCallback(callback) }
    }.distinctUntilChanged()
}

private class SavedDownloadRequests(private val context: () -> Context) : DownloadRequests {
    private fun prefs() =
        context().getSharedPreferences("translation_model_downloads", Context.MODE_PRIVATE)

    override fun save(language: String, allowMeteredNetwork: Boolean) {
        prefs().edit().putBoolean(language, allowMeteredNetwork).apply()
    }

    override fun remove(language: String) {
        prefs().edit().remove(language).apply()
    }

    override fun all(): Map<String, Boolean> =
        prefs().all.mapNotNull { (language, value) -> (value as? Boolean)?.let { language to it } }.toMap()
}

private class MlKitTranslationModelStore(private val context: () -> Context) : TranslationModelStore {
    override suspend fun downloaded(): Set<String> = OnDeviceMlKit.use(context()) {
        RemoteModelManager.getInstance().getDownloadedModels(TranslateRemoteModel::class.java).await()
            .mapTo(mutableSetOf()) { it.language }
    }

    override suspend fun download(language: String, wifiOnly: Boolean) = OnDeviceMlKit.use(context()) {
        val conditions = DownloadConditions.Builder().apply { if (wifiOnly) requireWifi() }.build()
        RemoteModelManager.getInstance().download(model(language), conditions).await()
        Unit
    }

    override suspend fun delete(language: String) = OnDeviceMlKit.use(context()) {
        RemoteModelManager.getInstance().deleteDownloadedModel(model(language)).await()
        Unit
    }

    private fun model(language: String) = TranslateRemoteModel.Builder(language).build()
}

/** Downloaded languages first, then the rest, each group sorted by name in [names]. */
internal fun orderTranslationLanguages(
    languages: List<String>,
    downloaded: Set<String>,
    names: (String) -> String,
): List<String> = languages.sortedWith(compareBy<String>({ it !in downloaded }, { names(it).lowercase() }))
