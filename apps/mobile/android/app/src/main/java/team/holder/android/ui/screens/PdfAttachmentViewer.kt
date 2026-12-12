package team.holder.android.ui.screens

import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import java.io.File
import java.util.Locale
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import team.holder.android.HolderAsset
import team.holder.android.HolderNative
import team.holder.android.contract.Extraction
import team.holder.android.contract.Translation
import team.holder.android.resource.RenderedPdfPage
import team.holder.android.resource.loadPdfFile
import team.holder.android.resource.renderPdfPage

private data class PdfTextView(val id: String, val label: String, val pages: Map<Int, String>)

@Composable
internal fun PdfAttachmentViewer(projectId: String, asset: HolderAsset, displayName: String, onDismiss: () -> Unit) {
    val context = LocalContext.current
    var file by remember(asset) { mutableStateOf<Result<File>?>(null) }
    var savedExtraction by remember(projectId, asset) { mutableStateOf<Result<Extraction?>?>(null) }
    var savedTranslations by remember(projectId, asset) { mutableStateOf<Result<List<Translation>>?>(null) }
    var page by rememberSaveable { mutableIntStateOf(1) }
    var selectedView by rememberSaveable { mutableStateOf<String?>(null) }
    var rendered by remember(asset, page) { mutableStateOf<Result<RenderedPdfPage>?>(null) }
    var pdfPageCount by remember(asset) { mutableIntStateOf(0) }
    val textViews = remember(savedExtraction, savedTranslations) {
        buildList {
            savedExtraction?.getOrNull()?.let { extraction ->
                add(PdfTextView(extraction.extractionId, "Extracted text", extraction.pages.associate { it.pageNumber to it.text }))
            }
            val translations = savedTranslations?.getOrNull().orEmpty().groupBy { it.targetLanguage }
            for ((language, versions) in translations) {
                val name = Locale.forLanguageTag(language).displayName.ifBlank { language }
                versions.forEachIndexed { index, translation ->
                    val label = if (versions.size == 1) name else "$name (${index + 1})"
                    add(PdfTextView(translation.resourceId, label, translation.pages.associate { it.sourcePageNumber to it.text }))
                }
            }
        }
    }
    val textView = textViews.firstOrNull { it.id == selectedView }
    val pageCount = maxOf(pdfPageCount, textViews.maxOfOrNull { it.pages.keys.maxOrNull() ?: 0 } ?: 0)

    LaunchedEffect(asset) { file = runCatching { withContext(Dispatchers.IO) { loadPdfFile(context, asset) } } }
    LaunchedEffect(projectId, asset) {
        savedExtraction = runCatching { withContext(Dispatchers.IO) { HolderNative.readPdfExtraction(projectId, asset) } }
        savedTranslations = runCatching { withContext(Dispatchers.IO) { HolderNative.readPdfTranslations(projectId, asset) } }
    }

    val localFile = file?.getOrNull()
    LaunchedEffect(localFile, page, textView?.id) {
        val source = localFile ?: return@LaunchedEffect
        if (textView != null) return@LaunchedEffect
        rendered = null
        rendered = runCatching {
            renderPdfPage(context, source, page).also { pdfPageCount = it.pageCount }
        }
    }
    Dialog(onDismissRequest = onDismiss, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(modifier = Modifier.fillMaxSize()) {
            Column {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(displayName, modifier = Modifier.weight(1f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                    TextButton(onClick = onDismiss) { Text("Close") }
                }
                if (textViews.isNotEmpty()) {
                    PdfViewSelector(textView?.label ?: "PDF", textViews, { selectedView = it })
                }
                if (savedExtraction?.isFailure == true) {
                    Text("Couldn't read saved PDF text", modifier = Modifier.padding(horizontal = 16.dp))
                }
                if (savedTranslations?.isFailure == true) {
                    Text("Couldn't read saved translations", modifier = Modifier.padding(horizontal = 16.dp))
                }
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceEvenly,
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    TextButton(onClick = { page-- }, enabled = page > 1) { Text("Previous") }
                    Text(if (pageCount > 0) "Page $page of $pageCount" else "Page $page", style = MaterialTheme.typography.bodyMedium)
                    TextButton(onClick = { page++ }, enabled = page < pageCount) { Text("Next") }
                }
                Box(
                    modifier = Modifier.fillMaxWidth().weight(1f).padding(16.dp),
                    contentAlignment = Alignment.Center,
                ) {
                    when {
                        textView != null -> key(page, textView.id) {
                            SelectionContainer(Modifier.fillMaxSize().verticalScroll(rememberScrollState())) {
                                Text(textView.pages[page].orEmpty().ifBlank { "No saved text on this page" })
                            }
                        }
                        file?.isFailure == true -> Text("PDF file is unavailable")
                        rendered?.isFailure == true -> Text("Couldn't render PDF")
                        file == null || rendered == null -> CircularProgressIndicator()
                        else -> {
                            val bitmap = rendered?.getOrNull()?.bitmap
                            if (bitmap == null) {
                                Text("PDF page is unavailable")
                            } else {
                                Image(bitmap.asImageBitmap(), contentDescription = "PDF page $page", modifier = Modifier.fillMaxSize())
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun PdfViewSelector(currentLabel: String, textViews: List<PdfTextView>, onSelect: (String?) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Box(modifier = Modifier.padding(horizontal = 16.dp)) {
        TextButton(onClick = { expanded = true }) { Text(currentLabel) }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            DropdownMenuItem(text = { Text("PDF") }, onClick = {
                expanded = false
                onSelect(null)
            })
            for (view in textViews) {
                DropdownMenuItem(text = { Text(view.label) }, onClick = {
                    expanded = false
                    onSelect(view.id)
                })
            }
        }
    }
}
