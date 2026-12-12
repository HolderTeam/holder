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
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderCardLinks
import team.holder.android.HolderNative
import team.holder.android.HolderOutgoingLink
import team.holder.android.HolderResource
import team.holder.android.HolderSettings
import team.holder.android.R
import team.holder.android.resource.AttachFlowConnectDialog
import team.holder.android.resource.createCameraCaptureUri
import team.holder.android.resource.openResourceExternally
import team.holder.android.resource.queueAttachmentIndex
import team.holder.android.resource.recognizeImageAttachment
import team.holder.android.resource.rememberAttachFlow
import team.holder.android.resource.supportsAttachmentTextRecognition
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.LoadState
import team.holder.android.ui.markdown.ResourceAttachmentKind
import team.holder.android.ui.markdown.ResourceImage
import team.holder.android.ui.markdown.ResourceImageViewerDialog
import team.holder.android.ui.markdown.rememberResourceAttachmentKind

/**
 * cardId's attached resources -- photos, files, anything attached to the card as a structural
 * record rather than referenced inline in its Markdown body (see AttachmentRow's doc comment
 * for that distinction). Reached from the Tools dashboard's Resources tile.
 *
 * Attaching happens here directly -- "attach to card" as a distinct operation from "insert a
 * reference into the body" -- via the Attach action, which opens a bottom sheet offering a
 * Photo (the curated system picker, no permission needed) or a File (any document, via SAF) so
 * neither loses out to the other. Both funnel into the same [rememberAttachFlow] the editor
 * uses, just discarding the Markdown reference it returns instead of inserting it.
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
    val strictPrivacy by HolderSettings.strictPrivacyMode(context).collectAsState(initial = null)
    var pendingRecognition by remember { mutableStateOf<String?>(null) }
    val allowOcr = strictPrivacy != true
    LaunchedEffect(strictPrivacy) {
        if (strictPrivacy == true) review.dismiss()
        if (strictPrivacy != null) {
            val resource = pendingRecognition
            pendingRecognition = null
            if (strictPrivacy == false && resource != null) {
                review.start { recognizeImageAttachment(context.applicationContext, projectId, resource) }
            }
        }
    }
    var linksState by remember(cardId) { mutableStateOf<LoadState<HolderCardLinks>>(LoadState.Loading) }
    var viewerAttachment by remember { mutableStateOf<HolderOutgoingLink?>(null) }
    var showAttachSheet by remember { mutableStateOf(false) }
    var showExistingSheet by remember { mutableStateOf(false) }
    var existingResources by remember { mutableStateOf<List<HolderResource>?>(null) }
    var detachCandidate by remember { mutableStateOf<HolderOutgoingLink?>(null) }
    val scope = rememberCoroutineScope()
    // Bumped after a successful attach so the list below notices without leaving this screen;
    // MainActivity's shared refreshKey handles noticing from everywhere else instead.
    var localRefreshKey by remember(cardId) { mutableIntStateOf(0) }
    val snackbarHostState = remember { SnackbarHostState() }

    val attachFlow = rememberAttachFlow(projectId, cardId) {
        // No Markdown reference to insert here -- importAsset already linked the card and
        // resource on its own; see attachPickedFile's doc comment.
        localRefreshKey++
    }
    LaunchedEffect(attachFlow.attachError) {
        attachFlow.attachError?.let { message -> snackbarHostState.showSnackbar("Couldn't attach: $message") }
    }

    val photoPickerLauncher = rememberLauncherForActivityResult(ActivityResultContracts.PickVisualMedia()) { uri ->
        if (uri != null) attachFlow.attach(uri)
    }
    val filePickerLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) attachFlow.attach(uri)
    }
    var pendingCameraUri by remember { mutableStateOf<Uri?>(null) }
    val cameraLauncher = rememberLauncherForActivityResult(ActivityResultContracts.TakePicture()) { success ->
        if (success) pendingCameraUri?.let { attachFlow.attach(it) }
        pendingCameraUri = null
    }

    LaunchedEffect(cardId, refreshKey, localRefreshKey) {
        linksState = runCatching {
            withContext(Dispatchers.IO) { HolderNative.listCardLinks(projectId, cardId) }
        }.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text(cardTitle.ifEmpty { "Card" })
                        Text(
                            "Resources",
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
            FloatingActionButton(onClick = { if (!attachFlow.attaching) showAttachSheet = true }) {
                if (attachFlow.attaching) {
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
                    CenteredMessage(Modifier.fillMaxSize()) { Text("Failed to load resources: ${state.message}") }
                is LoadState.Success -> {
                    val attachments = state.value.outgoing.filter {
                        it.toType == "resource" && it.kind == "attachment"
                    }
                    if (attachments.isEmpty()) {
                        CenteredMessage(Modifier.fillMaxSize()) {
                            Text(
                                "No resources yet",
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
                                    onExtractText = {
                                        val app = context.applicationContext
                                        if (strictPrivacy == null) {
                                            pendingRecognition = link.toCardId
                                            scope.launch { HolderSettings.requestAttachmentChoice(app) }
                                        } else {
                                            review.start { recognizeImageAttachment(app, projectId, link.toCardId) }
                                        }
                                    },
                                )
                            }
                        }
                    }
                }
            }
        }
    }

    if (allowOcr && review.open) AttachmentTextDialog(review, onInsertText)

    viewerAttachment?.let { link ->
        ResourceImageViewerDialog(
            projectId = projectId,
            resourceId = link.toCardId,
            altText = link.label ?: "Photo",
            onDismiss = { viewerAttachment = null },
        )
    }

    if (showAttachSheet) {
        ModalBottomSheet(onDismissRequest = { showAttachSheet = false }) {
            ListItem(
                content = { Text("Existing resource") },
                supportingContent = { Text("Attach a resource already in this project") },
                modifier = Modifier.clickable {
                    showAttachSheet = false
                    existingResources = null
                    showExistingSheet = true
                    scope.launch {
                        runCatching { withContext(Dispatchers.IO) { HolderNative.listResources(projectId) } }
                            .onSuccess { existingResources = it }
                            .onFailure {
                                showExistingSheet = false
                                snackbarHostState.showSnackbar("Couldn't load resources: ${it.message}")
                            }
                    }
                },
            )
            ListItem(
                content = { Text("Photo") },
                supportingContent = { Text("Pick from your photos") },
                leadingContent = {
                    Icon(painterResource(R.drawable.ic_attach_photo), contentDescription = null)
                },
                modifier = Modifier.clickable {
                    showAttachSheet = false
                    photoPickerLauncher.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly))
                },
            )
            ListItem(
                content = { Text("File") },
                supportingContent = { Text("Pick any document") },
                leadingContent = {
                    Icon(painterResource(R.drawable.ic_file), contentDescription = null)
                },
                modifier = Modifier.clickable {
                    showAttachSheet = false
                    filePickerLauncher.launch(arrayOf("*/*"))
                },
            )
            ListItem(
                content = { Text("Camera") },
                supportingContent = { Text("Take a photo") },
                leadingContent = {
                    Icon(painterResource(R.drawable.ic_camera), contentDescription = null)
                },
                modifier = Modifier.clickable {
                    showAttachSheet = false
                    val uri = createCameraCaptureUri(context)
                    pendingCameraUri = uri
                    cameraLauncher.launch(uri)
                },
            )
        }
    }

    if (showExistingSheet) {
        ModalBottomSheet(onDismissRequest = { showExistingSheet = false }) {
            val attachedIds = (linksState as? LoadState.Success)?.value?.outgoing
                ?.filter { it.toType == "resource" && it.kind == "attachment" }
                ?.map { it.toCardId }?.toSet().orEmpty()
            val available = existingResources?.filter { it.resourceId !in attachedIds }
            when {
                available == null -> CircularProgressIndicator(Modifier.padding(24.dp))
                available.isEmpty() -> Text("No other resources in this project", Modifier.padding(24.dp))
                else -> LazyColumn {
                    items(available, key = { it.resourceId }) { resource ->
                        ListItem(
                            content = { Text(resource.label.ifEmpty { "Resource" }) },
                            modifier = Modifier.clickable {
                                showExistingSheet = false
                                scope.launch {
                                    runCatching {
                                        withContext(Dispatchers.IO) {
                                            HolderNative.attachResource(projectId, cardId, resource.resourceId, resource.label)
                                            resource.assets.forEach { asset ->
                                                runCatching { queueAttachmentIndex(context, projectId, asset) }
                                            }
                                        }
                                    }.onSuccess { localRefreshKey++ }
                                        .onFailure { snackbarHostState.showSnackbar("Couldn't attach: ${it.message}") }
                                }
                            },
                        )
                    }
                }
            }
        }
    }

    detachCandidate?.let { link ->
        AlertDialog(
            onDismissRequest = { detachCandidate = null },
            title = { Text("Detach resource?") },
            text = { Text("The attachment entry will be removed. Links in the card text and the stored resource remain.") },
            confirmButton = {
                TextButton(onClick = {
                    detachCandidate = null
                    scope.launch {
                        runCatching {
                            withContext(Dispatchers.IO) { HolderNative.detachResource(projectId, cardId, link.toCardId) }
                        }.onSuccess { localRefreshKey++ }
                            .onFailure { snackbarHostState.showSnackbar("Couldn't detach: ${it.message}") }
                    }
                }) { Text("Detach") }
            },
            dismissButton = { TextButton(onClick = { detachCandidate = null }) { Text("Cancel") } },
        )
    }

    AttachFlowConnectDialog(attachFlow)
}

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
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var openError by remember(link.toCardId) { mutableStateOf<String?>(null) }
    val displayName = link.label ?: "Attachment"
    val kind = rememberResourceAttachmentKind(projectId, link.toCardId, displayName)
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
            content = { Text(displayName, maxLines = 1, overflow = TextOverflow.Ellipsis) },
            supportingContent = if (allowOcr && kind is ResourceAttachmentKind.Image &&
                supportsAttachmentTextRecognition(kind.mediaType)
            ) {
                { TextButton(onClick = onExtractText) { Text("Extract text") } }
            } else null,
            trailingContent = { TextButton(onClick = onDetach) { Text("Detach") } },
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
        if (pdfOpen && kind is ResourceAttachmentKind.Pdf) {
            PdfAttachmentViewer(projectId, kind.asset, kind.displayName, onDismiss = { pdfOpen = false })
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
