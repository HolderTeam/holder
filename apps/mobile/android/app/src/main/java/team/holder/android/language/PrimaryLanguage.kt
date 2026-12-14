package team.holder.android.language

import android.content.Context
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import team.holder.android.HolderSettings

/**
 * The language Holder translates into: Settings → Languages → Primary language. English until
 * the user chooses another.
 */
internal object PrimaryLanguage {
    fun flow(context: Context): Flow<String> =
        HolderSettings.primaryLanguageTag(context).map(::primaryLanguageOrDefault)

    suspend fun get(context: Context): String = flow(context).first()

    suspend fun set(context: Context, language: String) {
        HolderSettings.setPrimaryLanguageTag(context, primaryLanguageOrDefault(language))
    }
}

/** A stored language ML Kit can translate into, or English. */
internal fun primaryLanguageOrDefault(stored: String?): String =
    stored?.let(::translatableLanguage) ?: TranslationModels.BUILT_IN
