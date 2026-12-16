package team.holder.android.language

import android.content.Context
import androidx.core.app.LocaleManagerCompat
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.onStart
import team.holder.android.HolderSettings
import team.holder.android.resource.AttachmentTranslationNeeds

/**
 * The language Holder translates into: Settings → Languages → Primary language.
 */
internal object PrimaryLanguage {
    fun flow(context: Context): Flow<String> =
        HolderSettings.primaryLanguageTag(context)
            .onStart {
                if (HolderSettings.primaryLanguageTag(context).first() == null) {
                    val locales = LocaleManagerCompat.getSystemLocales(context)
                    val candidate = primaryLanguageFromLocales(locales.toLanguageTags().split(','))
                    if (candidate != null) HolderSettings.seedPrimaryLanguageTag(context, candidate)
                }
            }
            .map(::primaryLanguageOrDefault)

    suspend fun get(context: Context): String = flow(context).first()

    suspend fun set(context: Context, language: String) {
        HolderSettings.setPrimaryLanguageTag(context, primaryLanguageOrDefault(language))
        // Every wait needs working out again for the new language.
        AttachmentTranslationNeeds.retry(context, everything = true)
    }
}

/** A stored language ML Kit can translate into, or English. */
internal fun primaryLanguageOrDefault(stored: String?): String =
    stored?.let(::translatableLanguage) ?: TranslationModels.BUILT_IN

internal fun primaryLanguageFromLocales(tags: List<String>): String? =
    tags.firstNotNullOfOrNull { tag ->
        translatableLanguage(tag) ?: translatableLanguage(tag.substringBefore('-'))
    }

/**
 * Saves [language] as the Primary language and, when [offerDownload], offers to download it if
 * it isn't on the device. Nothing is offered if reading the downloaded languages fails (Holder
 * asks again when it needs the language) or if the user has chosen another language meanwhile.
 */
internal suspend fun choosePrimaryLanguage(
    language: String,
    offerDownload: Boolean,
    save: suspend (String) -> Unit,
    current: suspend () -> String,
    installed: suspend () -> Set<String>,
    request: (String) -> Unit,
) {
    save(language)
    if (!offerDownload) return
    val downloaded = try {
        installed()
    } catch (cancelled: CancellationException) {
        throw cancelled
    } catch (_: Exception) {
        return
    }
    if (language !in downloaded && current() == language) request(language)
}
