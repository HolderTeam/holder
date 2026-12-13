package team.holder.android.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowRight
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import team.holder.android.OnDeviceMlKit
import team.holder.android.rememberOnDeviceMlKitLauncher

/** Settings → Languages. Translation comes first; other language settings can join it. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun LanguagesSettingsScreen(onBack: () -> Unit, onTranslationClick: () -> Unit) {
    val context = LocalContext.current.applicationContext
    val allowed by remember(context) { OnDeviceMlKit.allowed(context) }.collectAsState(initial = null)
    // Translation is an ML Kit feature: before the choice this asks once, then opens.
    val openTranslation = rememberOnDeviceMlKitLauncher { onTranslationClick() }
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Languages") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
    ) { innerPadding ->
        Column(Modifier.fillMaxWidth().padding(innerPadding)) {
            val off = allowed == false
            ListItem(
                content = { Text("Translation") },
                supportingContent = {
                    Text(if (off) "Off under Strict Privacy" else "Download languages to translate on this device")
                },
                trailingContent = {
                    if (!off) Icon(Icons.AutoMirrored.Filled.KeyboardArrowRight, contentDescription = null)
                },
                modifier = Modifier.fillMaxWidth().clickable(enabled = !off) { openTranslation(TRANSLATION) },
            )
        }
    }
}

private const val TRANSLATION = "translation"
