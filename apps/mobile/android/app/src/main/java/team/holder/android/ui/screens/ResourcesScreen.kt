package team.holder.android.ui.screens

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.filled.Add
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FloatingActionButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.flow.filter
import kotlinx.coroutines.flow.onSubscription
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderCardLinks
import team.holder.android.HolderNative
import team.holder.android.HolderOutgoingLink
import team.holder.android.HolderResource
import team.holder.android.OnDeviceMlKit
import team.holder.android.rememberOnDeviceMlKitLauncher
import team.holder.android.R
import team.holder.android.contract.AttachmentSummary
import team.holder.android.language.LanguageDownloadPrompt
import team.holder.android.language.LanguageModelState
import team.holder.android.language.PrimaryLanguage
import team.holder.android.language.TranslationModels
import team.holder.android.language.languageDisplayName
import team.holder.android.language.rememberLanguageDownload
import team.holder.android.resource.AttachFlowConnectDialog
import team.holder.android.resource.AttachmentIndexStage
import team.holder.android.resource.AttachmentProgress
import team.holder.android.resource.AttachmentRowText
import team.holder.android.resource.RetryWork
import team.holder.android.resource.attachmentProgress
import team.holder.android.resource.attachmentRowText
import team.holder.android.resource.currentTranslation
import team.holder.android.resource.languageToOffer
import team.holder.android.resource.offerStillNeeded
import team.holder.android.resource.untranslatedExtractions
import team.holder.android.resource.waitKeys
import team.holder.android.resource.AttachmentTranslationNeeds
import team.holder.android.resource.attachmentIndexStage
import team.holder.android.resource.attachmentDisplayName
import team.holder.android.resource.createCameraCaptureUri
import team.holder.android.resource.openResourceExternally
import team.holder.android.resource.queueAttachmentIndex
import team.holder.android.resource.recognizeImageAttachment
import team.holder.android.resource.rememberAttachMenu
import team.holder.android.resource.supportsAttachmentTextRecognition
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.LoadState
import team.holder.android.ui.markdown.ResourceAttachmentKind
import team.holder.android.ui.markdown.ResourceImage
import team.holder.android.ui.markdown.ResourceImageViewerDialog
import team.holder.android.ui.markdown.rememberResourceAttachmentKind

/**
 * The card's Attachments page: photos, files, anything attached to the card, with text
 * extraction and translation for each. Reached from the card's attachment strip and from
 * Details. Attach opens the shared [rememberAttachMenu]; nothing goes into the card's text from
 * here.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ResourcesScreen(
    projectId: String,
    cardId: String,
    cardTitle: String,
    refreshKey: Any,
    onBack: () -> Unit,
    onInsertText: (String) -> Unit,
) {
    val context = LocalContext.current
    val review = viewModel<AttachmentTextReview>()
    val mlKitAllowed by remember(context) { OnDeviceMlKit.allowed(context) }.collectAsState(initial = null)
    val extractText = rememberOnDeviceMlKitLauncher { attachmentId ->
        val app = context.applicationContext
        review.start { recognizeImageAttachment(app, projectId, attachmentId) }
    }
    val allowOcr = mlKitAllowed != false
    val primaryLanguage by remember(context) { PrimaryLanguage.flow(context) }
        .collectAsState(initial = TranslationModels.BUILT_IN)
    // Null until the saved waits are read, so the waits already there can be told from new ones.
    val savedWaits by remember(context, projectId) { AttachmentTranslationNeeds.observe(context, projectId) }
        .collectAsState(initial = null)
    val waits = if (mlKitAllowed == true) savedWaits.orEmpty() else emptyMap()
    val retryWork by remember(context) { AttachmentTranslationNeeds.retryWork(context) }.collectAsState(initial = null)
    val downloaded by TranslationModels.downloaded.collectAsState()
    val modelChanges by TranslationModels.changes.collectAsState()
    val languageDownload = rememberLanguageDownload()
    // The "extraction/language" to ask about once, when one of this card's attachments turns out
    // to need it.
    var offer by rememberSaveable(projectId, cardId) { mutableStateOf<String?>(null) }
    var seenWaits by remember(projectId, cardId) { mutableStateOf<Set<String>?>(null) }
    var askedWaits by remember(projectId, cardId) { mutableStateOf(emptySet<String>()) }
    LaunchedEffect(mlKitAllowed) {
        if (mlKitAllowed == false) {
            review.dismiss()
            languageDownload.dismiss()
            offer = null
        }
    }
    var linksState by remember(cardId) { mutableStateOf<LoadState<HolderCardLinks>>(LoadState.Loading) }
    var summaries by remember(projectId, cardId) { mutableStateOf(emptyMap<String, AttachmentSummary>()) }
    var viewerAttachment by remember { mutableStateOf<HolderOutgoingLink?>(null) }
    var detachCandidate by remember { mutableStateOf<HolderOutgoingLink?>(null) }
    val scope = rememberCoroutineScope()
    // Bumped after a successful attach so the list below notices without leaving this screen;
    // MainActivity's shared refreshKey handles noticing from everywhere else instead.
    var localRefreshKey by remember(cardId) { mutableIntStateOf(0) }
    val snackbarHostState = remember { SnackbarHostState() }

    // The shared Attach menu. No reference goes into the text from here: the attachment is
    // listed on this page and on the card.
    val attachMenu = rememberAttachMenu(
        projectId = projectId,
        cardId = cardId,
        attachedIds = {
            (linksState as? LoadState.Success)?.value?.outgoing
                ?.filter { it.toType == "resource" && it.kind == "attachment" }
                ?.map { it.toCardId }?.toSet().orEmpty()
        },
        onError = { message -> scope.launch { snackbarHostState.showSnackbar(message) } },
    ) { localRefreshKey++ }

    LaunchedEffect(cardId, refreshKey, localRefreshKey) {
        linksState = runCatching {
            withContext(Dispatchers.IO) { HolderNative.listCardLinks(projectId, cardId) }
        }.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
    }

    LaunchedEffect(projectId, cardId, refreshKey, localRefreshKey) {
        HolderNative.projectDataChanged.onSubscription { emit(projectId) }.filter { it == projectId }.collectLatest {
            try {
                summaries = withContext(Dispatchers.IO) {
                    HolderNative.listCardAttachments(projectId, cardId).associateBy { it.assetId }
                }
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                // The attachment can still be opened even if its saved layers couldn't be listed.
                summaries = emptyMap()
            }
        }
    }

    LaunchedEffect(savedWaits, summaries, primaryLanguage, downloaded, modelChanges, mlKitAllowed) {
        val current = savedWaits ?: return@LaunchedEffect
        val seen = seenWaits ?: waitKeys(current).also { seenWaits = it }
        if (mlKitAllowed != true) return@LaunchedEffect
        // As in the rows: a current translation, such as one synced from the desktop, ends the wait.
        val extractions = untranslatedExtractions(summaries.values, primaryLanguage)
        offer?.let { key ->
            // Answered elsewhere meanwhile, such as by the row's button or another device.
            if (!offerStillNeeded(key, current, extractions, downloaded.orEmpty(), modelChanges.keys)) offer = null
            return@LaunchedEffect
        }
        val (key, _) = languageToOffer(
            waits = current,
            seen = seen,
            asked = askedWaits,
            extractions = extractions,
            installed = downloaded.orEmpty(),
            changing = modelChanges.keys,
        ) ?: return@LaunchedEffect
        askedWaits = askedWaits + key
        offer = key
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text(cardTitle.ifEmpty { "Card" })
                        Text(
                            "Attachments",
                            style = MaterialTheme.typography.labelMedium,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
            )
        },
        floatingActionButton = {
            // The only control on this screen, so it gets the FAB treatment (matching
            // CalendarScreen's own Add-milestone FAB) rather than a quieter app bar icon.
            FloatingActionButton(onClick = { attachMenu.show() }) {
                if (attachMenu.attaching) {
                    CircularProgressIndicator(modifier = Modifier.size(24.dp), strokeWidth = 2.dp)
                } else {
                    Icon(Icons.Filled.Add, contentDescription = "Attach")
                }
            }
        },
        snackbarHost = { SnackbarHost(snackbarHostState) },
    ) { innerPadding ->
        Box(modifier = Modifier.fillMaxSize()) {
            when (val state = linksState) {
                is LoadState.Loading -> CenteredMessage(Modifier.fillMaxSize()) { CircularProgressIndicator() }
                is LoadState.Error ->
                    CenteredMessage(Modifier.fillMaxSize()) { Text("Couldn't load attachments: ${state.message}") }
                is LoadState.Success -> {
                    val attachments = state.value.outgoing.filter {
                        it.toType == "resource" && it.kind == "attachment"
                    }
                    if (attachments.isEmpty()) {
                        CenteredMessage(Modifier.fillMaxSize()) {
                            Text(
                                "No attachments yet",
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    } else {
                        LazyColumn(modifier = Modifier.padding(innerPadding)) {
                            items(attachments, key = { "attachment:${it.toCardId}" }) { link ->
                                AttachmentRow(
                                    projectId = projectId,
                                    link = link,
                                    onOpenImage = { viewerAttachment = link },
                                    onDetach = { detachCandidate = link },
                                    allowOcr = allowOcr,
                                    onExtractText = { extractText(link.toCardId) },
                                    summaries = summaries,
                                    primaryLanguage = primaryLanguage,
                                    allowTranslation = mlKitAllowed == true,
                                    waits = waits,
                                    downloaded = downloaded.orEmpty(),
                                    modelChanges = modelChanges,
                                    retryWork = retryWork,
                                    onDownload = languageDownload::request,
                                    onRetry = { AttachmentTranslationNeeds.retry(context) },
                                )
                            }
                        }
                    }
                }
            }
        }
    }

    if (allowOcr && review.open) AttachmentTextDialog(review, onInsertText)
    offer?.let { key ->
        val language = key.substringAfterLast('/')
        val name = languageDisplayName(language)
        AlertDialog(
            onDismissRequest = { offer = null },
            title = { Text("Download $name?") },
            // The wait doesn't say whether the language is the document's or the Primary language.
            text = { Text("Holder needs $name to translate this document (about 30 MB).") },
            confirmButton = {
                TextButton(onClick = {
                    offer = null
                    languageDownload.request(language)
                }) { Text("Download") }
            },
            dismissButton = { TextButton(onClick = { offer = null }) { Text("Not now") } },
        )
    }
    if (mlKitAllowed == true) LanguageDownloadPrompt(languageDownload)

    viewerAttachment?.let { link ->
        ResourceImageViewerDialog(
            projectId = projectId,
            resourceId = link.toCardId,
            altText = link.label ?: "Photo",
            onDismiss = { viewerAttachment = null },
        )
    }

    detachCandidate?.let { link ->
        AlertDialog(
            onDismissRequest = { detachCandidate = null },
            title = { Text("Remove attachment?") },
            text = { Text(removeAttachmentText(attachmentDisplayName(link.label))) },
            confirmButton = {
                TextButton(onClick = {
                    detachCandidate = null
                    scope.launch {
                        runCatching {
                            withContext(Dispatchers.IO) { HolderNative.detachResource(projectId, cardId, link.toCardId) }
                        }.onSuccess { localRefreshKey++ }
                            .onFailure { snackbarHostState.showSnackbar("Couldn't remove: ${it.message}") }
                    }
                }) { Text("Remove") }
            },
            dismissButton = { TextButton(onClick = { detachCandidate = null }) { Text("Cancel") } },
        )
    }

}

/** What removing an attachment does, in plain words: the card loses it, the project keeps it. */
internal fun removeAttachmentText(name: String?): String =
    "“${name?.ifBlank { null } ?: "This attachment"}” will no longer be attached to this card. " +
        "It stays in the project, and any link to it in the card's text stays too."

/** Opens images and PDFs in Holder and hands other attachments to an installed app. */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun AttachmentRow(
    projectId: String,
    link: HolderOutgoingLink,
    onOpenImage: () -> Unit,
    onDetach: () -> Unit,
    allowOcr: Boolean,
    onExtractText: () -> Unit,
    summaries: Map<String, AttachmentSummary>,
    primaryLanguage: String,
    allowTranslation: Boolean,
    waits: Map<String, List<String>>,
    downloaded: Set<String>,
    modelChanges: Map<String, LanguageModelState>,
    retryWork: RetryWork?,
    onDownload: (String) -> Unit,
    onRetry: () -> Unit,
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var openError by remember(link.toCardId) { mutableStateOf<String?>(null) }
    val displayName = attachmentDisplayName(link.label)
    val kind = rememberResourceAttachmentKind(projectId, link.toCardId, displayName)
    val pdf = kind as? ResourceAttachmentKind.Pdf
    val summary = pdf?.let { summaries[it.asset.assetId] }
    val primary = currentTranslation(summary, primaryLanguage)
    val text = pdf?.let { attachmentRowText(summary, it.displayName, primaryLanguage, ::languageDisplayName) }
    val title = text?.headline ?: displayName
    var pdfOpen by rememberSaveable(projectId, link.toCardId) { mutableStateOf(false) }

    Column {
        ListItem(
            leadingContent = {
                if (kind is ResourceAttachmentKind.Image) {
                    ResourceImage(
                        projectId = projectId,
                        resourceId = link.toCardId,
                        altText = displayName,
                        modifier = Modifier.size(48.dp).clip(MaterialTheme.shapes.small),
                    )
                } else {
                    Icon(
                        painterResource(R.drawable.ic_file),
                        contentDescription = null,
                        modifier = Modifier.size(48.dp).padding(8.dp),
                    )
                }
            },
            content = { Text(title, maxLines = 2, overflow = TextOverflow.Ellipsis) },
            supportingContent = when {
                pdf != null && text != null -> ({
                    val stage by remember(context, projectId, pdf.asset) {
                        attachmentIndexStage(context, projectId, pdf.asset)
                    }.collectAsState(initial = null)
                    PdfAttachmentDetails(
                        text = text,
                        progress = attachmentProgress(
                            stage = stage.takeUnless {
                                it == AttachmentIndexStage.Translating && (!allowTranslation || primary != null)
                            },
                            waiting = if (primary == null) summary?.extractionId?.let(waits::get) else null,
                            installed = downloaded,
                            changing = modelChanges.keys,
                            retry = retryWork,
                            self = "$projectId/${summary?.extractionId}",
                        ),
                        modelChanges = modelChanges,
                        onDownload = onDownload,
                        onRetry = onRetry,
                    )
                })
                allowOcr && kind is ResourceAttachmentKind.Image && supportsAttachmentTextRecognition(kind.mediaType) ->
                    ({ TextButton(onClick = onExtractText) { Text("Extract text") } })
                else -> null
            },
            trailingContent = { TextButton(onClick = onDetach) { Text("Remove") } },
            modifier = Modifier.combinedClickable(
                enabled = kind !is ResourceAttachmentKind.Loading && kind !is ResourceAttachmentKind.Failed,
                onClick = {
                    if (kind is ResourceAttachmentKind.Image) {
                        onOpenImage()
                    } else if (kind is ResourceAttachmentKind.Pdf) {
                        pdfOpen = true
                    } else {
                        openError = null
                        scope.launch {
                            runCatching { openResourceExternally(context, projectId, link.toCardId) }
                                .onFailure { failure -> openError = failure.message ?: failure::class.java.simpleName }
                        }
                    }
                },
                onLongClick = onDetach,
            ),
        )
        if (pdfOpen && pdf != null) {
            // A readable title where there is one: an older file name can be a UUID. Without one,
            // the viewer falls back to its saved text, then the file name.
            val title = primary?.title
                ?: summary?.title
            PdfAttachmentViewer(
                projectId, pdf.asset, pdf.displayName,
                title = title,
                initialTranslationId = primary?.resourceId,
                showLayers = true,
                onDismiss = { pdfOpen = false },
            )
        }
        openError?.let { message ->
            Text(
                text = "Couldn't open \"$displayName\": $message",
                color = MaterialTheme.colorScheme.error,
                modifier = Modifier.padding(start = 16.dp, end = 16.dp, bottom = 8.dp),
            )
        }
    }
}

@Composable
private fun PdfAttachmentDetails(
    text: AttachmentRowText,
    progress: AttachmentProgress?,
    modelChanges: Map<String, LanguageModelState>,
    onDownload: (String) -> Unit,
    onRetry: () -> Unit,
) {
    Column {
        text.details?.let { Text(it, maxLines = 1, overflow = TextOverflow.Ellipsis) }
        text.layers?.let { Text(it) }
        when (progress) {
            is AttachmentProgress.NeedsLanguages -> progress.languages.forEach { language ->
                val name = languageDisplayName(language)
                when (modelChanges[language]) {
                    LanguageModelState.WaitingForWifi -> Text("$name download waiting for Wi-Fi")
                    LanguageModelState.Downloading -> Text("Downloading $name…")
                    else -> TextButton(onClick = { onDownload(language) }) { Text("Download $name (about 30 MB)") }
                }
            }
            AttachmentProgress.Reading -> Text("Reading text…")
            AttachmentProgress.Translating -> Text("Translating…")
            AttachmentProgress.Queued -> Text("Translation queued")
            AttachmentProgress.Stopped -> {
                // A download that has just finished starts the retry worker a moment later.
                var settled by remember { mutableStateOf(false) }
                LaunchedEffect(Unit) {
                    delay(STOPPED_SETTLE_MS)
                    settled = true
                }
                if (settled) TextButton(onClick = onRetry) { Text("Couldn't translate · Try again") }
            }
            null -> Unit
        }
    }
}

private const val STOPPED_SETTLE_MS = 2_000L
