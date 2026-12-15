package team.holder.android.language

import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.height
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import team.holder.android.R

// Google's attribution rules for ML Kit Translation, recorded in #778:
// https://docs.cloud.google.com/translate/attribution

/** Google's required label for the action. */
internal const val TRANSLATE_WITH_GOOGLE = "Translate with Google"

/** What Google's badge says, for screen readers. */
internal const val TRANSLATED_BY_GOOGLE = "Translated by Google"

/** Google's prescribed disclaimer for unedited results, word for word. */
internal const val GOOGLE_TRANSLATION_DISCLAIMER =
    "THIS SERVICE MAY CONTAIN TRANSLATIONS POWERED BY GOOGLE. GOOGLE DISCLAIMS ALL WARRANTIES RELATED TO THE " +
        "TRANSLATIONS, EXPRESS OR IMPLIED, INCLUDING ANY WARRANTIES OF ACCURACY, RELIABILITY, AND ANY IMPLIED " +
        "WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT."

/**
 * Google's "translated by Google" badge, shown beside unedited ML Kit output. Google's images are
 * used unaltered: the greyscale one on light surfaces, the white one on dark. Tapping it shows the
 * disclaimer.
 */
@Composable
internal fun TranslatedByGoogleBadge(modifier: Modifier = Modifier) {
    var showDisclaimer by rememberSaveable { mutableStateOf(false) }
    val dark = MaterialTheme.colorScheme.surface.luminance() < 0.5f
    Image(
        painterResource(if (dark) R.drawable.translated_by_google_white else R.drawable.translated_by_google_greyscale),
        contentDescription = TRANSLATED_BY_GOOGLE,
        modifier = modifier
            .clickable(onClickLabel = "Show Google’s disclaimer", role = Role.Button) { showDisclaimer = true }
            .height(16.dp),
    )
    if (showDisclaimer) {
        AlertDialog(
            onDismissRequest = { showDisclaimer = false },
            title = { Text("Google Translate") },
            text = { Text(GOOGLE_TRANSLATION_DISCLAIMER) },
            confirmButton = { TextButton(onClick = { showDisclaimer = false }) { Text("OK") } },
        )
    }
}
