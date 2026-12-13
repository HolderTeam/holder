package team.holder.android.language

import android.content.Context
import android.net.ConnectivityManager
import com.google.mlkit.common.model.DownloadConditions
import com.google.mlkit.common.model.RemoteModelManager
import com.google.mlkit.nl.translate.TranslateLanguage
import com.google.mlkit.nl.translate.TranslateRemoteModel
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.tasks.await
import team.holder.android.OnDeviceMlKit

/** A translation language's place on this device, as the Languages screen shows it. */
internal sealed interface LanguageModelState {
    data object NotDownloaded : LanguageModelState
    data object Downloading : LanguageModelState
    data object Downloaded : LanguageModelState
    data object Deleting : LanguageModelState
    data class Failed(val message: String) : LanguageModelState
}

/**
 * ML Kit's downloadable translation models. Google publishes one model per language, about 30
 * MB each, and translates between any two installed languages. English needs no download.
 *
 * Downloads run in a process-wide scope: leaving the screen neither cancels nor forgets them.
 * Every call goes through [OnDeviceMlKit.use], so nothing is downloaded under Strict Privacy.
 */
internal object TranslationModels {
    /** English is built into ML Kit Translation and can't be deleted. */
    const val BUILT_IN = TranslateLanguage.ENGLISH

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private val installed = MutableStateFlow<Set<String>?>(null)
    private val active = MutableStateFlow<Map<String, LanguageModelState>>(emptyMap())

    /** Languages ML Kit can translate, as ML Kit's BCP 47 tags. */
    val languages: List<String> = TranslateLanguage.getAllLanguages()

    /** Downloaded languages, English included. Null until [refresh] first succeeds. */
    val downloaded: StateFlow<Set<String>?> = installed.asStateFlow()

    /** Languages being downloaded or deleted, and the last failure of each. */
    val changes: StateFlow<Map<String, LanguageModelState>> = active.asStateFlow()

    /** Reads which models are on the device. */
    suspend fun refresh(context: Context) {
        val models = OnDeviceMlKit.use(context) {
            RemoteModelManager.getInstance().getDownloadedModels(TranslateRemoteModel::class.java).await()
        }
        installed.value = models.mapTo(mutableSetOf(BUILT_IN)) { it.language }
    }

    /** Whether the device is on a metered network, such as mobile data, right now. */
    fun onMeteredNetwork(context: Context): Boolean =
        context.getSystemService(ConnectivityManager::class.java)?.isActiveNetworkMetered ?: true

    /**
     * Starts downloading [language]. Over a metered network it waits for Wi-Fi unless
     * [allowMeteredNetwork] is true. A download already running is left alone.
     */
    fun download(context: Context, language: String, allowMeteredNetwork: Boolean) {
        change(language, LanguageModelState.Downloading) {
            val conditions = DownloadConditions.Builder().apply { if (!allowMeteredNetwork) requireWifi() }.build()
            OnDeviceMlKit.use(context) {
                RemoteModelManager.getInstance().download(model(language), conditions).await()
            }
            installed.update { (it ?: setOf(BUILT_IN)) + language }
        }
    }

    /** Deletes [language]'s model. Translations already saved are unaffected. */
    fun delete(context: Context, language: String) {
        if (language == BUILT_IN) return
        change(language, LanguageModelState.Deleting) {
            OnDeviceMlKit.use(context) {
                RemoteModelManager.getInstance().deleteDownloadedModel(model(language)).await()
            }
            installed.update { it?.minus(language) }
        }
    }

    /** Forgets a failure so the language shows as not downloaded again. */
    fun dismissFailure(language: String) {
        active.update { states -> if (states[language] is LanguageModelState.Failed) states - language else states }
    }

    private fun change(language: String, state: LanguageModelState, work: suspend () -> Unit) {
        var started = false
        active.update { states ->
            val busy = states[language].let {
                it == LanguageModelState.Downloading || it == LanguageModelState.Deleting
            }
            if (busy) states else states + (language to state).also { started = true }
        }
        if (!started) return
        scope.launch {
            val failure = try {
                work()
                null
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                failureMessage(state, error)
            }
            active.update { states ->
                if (failure == null) states - language else states + (language to LanguageModelState.Failed(failure))
            }
        }
    }

    private fun failureMessage(state: LanguageModelState, error: Exception): String = when {
        error is OnDeviceMlKit.NotAllowedException -> error.message ?: "Text and language features are off."
        state == LanguageModelState.Deleting -> "Couldn’t delete. Try again."
        else -> "Download failed. Check your connection and try again."
    }

    private fun model(language: String) = TranslateRemoteModel.Builder(language).build()
}

/** Downloaded languages first, then the rest, each group sorted by name in [names]. */
internal fun orderTranslationLanguages(
    languages: List<String>,
    downloaded: Set<String>,
    names: (String) -> String,
): List<String> = languages.sortedWith(compareBy<String>({ it !in downloaded }, { names(it).lowercase() }))
