package team.holder.android.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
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
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier

/**
 * The Settings index -- one row per subpage, each its own screen/back-stack entry
 * (AppearanceSettingsScreen, EditorSettingsScreen, BackupSettingsScreen, SyncSettingsScreen,
 * StorageSettingsScreen, YourDevicesScreen, PrivacySettingsScreen, LanguagesSettingsScreen, DevelopersSettingsScreen, AboutSettingsScreen). Split out of what used to be one long scrolling
 * screen once it grew too long to navigate comfortably -- Theme, Font, Editor prefs, Backup,
 * GitHub, Google Drive and S3 all stacked in a single Column. Each subpage now owns its own
 * scroll position and remembered dialog/menu state instead of all of it living together
 * whether the relevant section is in view or not.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun SettingsScreen(
    onBack: () -> Unit,
    onAppearanceClick: () -> Unit,
    onEditorClick: () -> Unit,
    onBackupClick: () -> Unit,
    onSyncClick: () -> Unit,
    onStorageClick: () -> Unit,
    onPrivacyClick: () -> Unit,
    onLanguagesClick: () -> Unit,
    onDevelopersClick: () -> Unit,
    onAboutClick: () -> Unit,
    onRecoverProjectClick: () -> Unit,
    onUseMyHomeClick: () -> Unit,
    onDevicesClick: () -> Unit,
) {
    var showMissing by rememberSaveable { mutableStateOf(false) }
    if (showMissing) MissingProjects(onChanged = {}, onDismiss = { showMissing = false })

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Settings") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
    ) { innerPadding ->
        Column(modifier = Modifier.fillMaxWidth().padding(innerPadding).verticalScroll(rememberScrollState())) {
            SettingsIndexRow("Appearance", "Theme, font size, font", onAppearanceClick)
            SettingsIndexRow("Editor", "Title field, trailing whitespace handling", onEditorClick)
            SettingsIndexRow("Backup", "Auto Backup snapshot, restore from backup", onBackupClick)
            SettingsIndexRow("Sync", "Background git sync, GitHub", onSyncClick)
            SettingsIndexRow("Storage", "Google Drive, S3-compatible storage", onStorageClick)
            SettingsIndexRow("Import Project", "Import an existing project", onRecoverProjectClick)
            SettingsIndexRow("Your Devices", "See which use your Home, or remove one", onDevicesClick)
            SettingsIndexRow("I Already Use Holder", "Import my existing data", onUseMyHomeClick)
            SettingsIndexRow("Projects Not on This Device", "See why, or bring one back") { showMissing = true }
            SettingsIndexRow("Privacy", "Text and language features", onPrivacyClick)
            SettingsIndexRow("Languages", "Translation", onLanguagesClick)
            SettingsIndexRow("Developers", "Detailed logs, diagnostics", onDevelopersClick)
            SettingsIndexRow("About", "Version", onAboutClick)
        }
    }
}

@Composable
private fun SettingsIndexRow(title: String, subtitle: String, onClick: () -> Unit) {
    ListItem(
        content = { Text(title) },
        supportingContent = { Text(subtitle) },
        trailingContent = {
            Icon(Icons.AutoMirrored.Filled.KeyboardArrowRight, contentDescription = null)
        },
        modifier = Modifier.fillMaxWidth().clickable(onClick = onClick),
    )
}
