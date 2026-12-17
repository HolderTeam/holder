package team.holder.android.resource

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.ListItem
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderResource
import team.holder.android.R

/**
 * The one Attach menu, the same in the editor, on the card and on its Attachments page: Photo,
 * Camera, File, or something already in this project. Each attaches to the card and hands back
 * the Markdown reference; the editor inserts it at the cursor, the others leave the text alone.
 */
class AttachMenu internal constructor() {
    // Replaced when the card changes, as when the editor creates its card on the first attach:
    // the menu itself stays the same object, so a pick finishing after that still lands.
    internal lateinit var flow: AttachFlowState
    internal var sheetOpen by mutableStateOf(false)
    internal var projectSheetOpen by mutableStateOf(false)
    internal var projectItems by mutableStateOf<List<HolderResource>?>(null)
    internal var preparing by mutableStateOf(false)
    internal var open: () -> Unit = {}

    /** True while a file is being attached. */
    val attaching: Boolean get() = flow.attaching || preparing

    /** Opens the menu. */
    fun show() = open()
}

/**
 * [beforeOpen] runs before the menu opens, and stops it by returning false: the editor uses it
 * to create a card that has nothing typed yet. [attachedIds] are what's already attached, left
 * out of "From this project". [onError] reports a failure in words.
 */
@Composable
fun rememberAttachMenu(
    projectId: String,
    cardId: String,
    attachedIds: () -> Set<String> = { emptySet() },
    beforeOpen: suspend () -> Boolean = { true },
    onError: (String) -> Unit,
    onAttached: (markdown: String) -> Unit,
): AttachMenu {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val currentCardId by rememberUpdatedState(cardId)
    val currentAttached by rememberUpdatedState(attachedIds)
    val currentBeforeOpen by rememberUpdatedState(beforeOpen)
    val currentOnAttached by rememberUpdatedState(onAttached)
    val currentOnError by rememberUpdatedState(onError)
    val flow = rememberAttachFlow(projectId, cardId) { currentOnAttached(it) }
    val menu = remember { AttachMenu() }
    menu.flow = flow
    LaunchedEffect(flow.attachError) { flow.attachError?.let { currentOnError("Couldn't attach: $it") } }

    val photoPicker = rememberLauncherForActivityResult(ActivityResultContracts.PickVisualMedia()) { uri ->
        if (uri != null) menu.flow.attach(uri)
    }
    val filePicker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) menu.flow.attach(uri)
    }
    var pendingCameraUri by remember { mutableStateOf<Uri?>(null) }
    val camera = rememberLauncherForActivityResult(ActivityResultContracts.TakePicture()) { success ->
        if (success) pendingCameraUri?.let { menu.flow.attach(it) }
        pendingCameraUri = null
    }

    menu.open = {
        if (!menu.attaching) scope.launch(Dispatchers.Main.immediate) {
            menu.preparing = true
            val go = try { currentBeforeOpen() } finally { menu.preparing = false }
            if (go) menu.sheetOpen = true
        }
    }

    AttachMenuSheets(
        menu = menu,
        onPhoto = { photoPicker.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) },
        onCamera = {
            val uri = createCameraCaptureUri(context)
            pendingCameraUri = uri
            camera.launch(uri)
        },
        onFile = { filePicker.launch(arrayOf("*/*")) },
        onFromProject = {
            menu.projectItems = null
            menu.projectSheetOpen = true
            scope.launch {
                runCatching { withContext(Dispatchers.IO) { HolderNative.listResources(projectId) } }
                    .onSuccess { all -> menu.projectItems = attachableFromProject(all, currentAttached()) }
                    .onFailure {
                        menu.projectSheetOpen = false
                        currentOnError("Couldn't list this project's attachments: ${it.message}")
                    }
            }
        },
        onPickFromProject = { item ->
            scope.launch {
                val target = currentCardId
                runCatching {
                    withContext(Dispatchers.IO) {
                        HolderNative.attachResource(projectId, target, item.resourceId, item.label)
                        item.assets.forEach { asset -> runCatching { queueAttachmentIndex(context, projectId, asset) } }
                    }
                }.onSuccess {
                    val label = attachmentDisplayName(item.label).substringBeforeLast('.').ifBlank { "Attachment" }
                    currentOnAttached("![$label](holder://resource/${item.resourceId})")
                }.onFailure { currentOnError("Couldn't attach: ${it.message}") }
            }
        },
    )
    AttachFlowConnectDialog(flow)
    return menu
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun AttachMenuSheets(
    menu: AttachMenu,
    onPhoto: () -> Unit,
    onCamera: () -> Unit,
    onFile: () -> Unit,
    onFromProject: () -> Unit,
    onPickFromProject: (HolderResource) -> Unit,
) {
    if (menu.sheetOpen) {
        ModalBottomSheet(onDismissRequest = { menu.sheetOpen = false }) {
            AttachOption("Photo", "Pick from your photos", R.drawable.ic_attach_photo) {
                menu.sheetOpen = false
                onPhoto()
            }
            AttachOption("Camera", "Take a photo", R.drawable.ic_camera) {
                menu.sheetOpen = false
                onCamera()
            }
            AttachOption("File", "Pick any document", R.drawable.ic_file) {
                menu.sheetOpen = false
                onFile()
            }
            AttachOption("From this project", "Something already attached to another card", R.drawable.ic_folder) {
                menu.sheetOpen = false
                onFromProject()
            }
        }
    }
    if (menu.projectSheetOpen) {
        ModalBottomSheet(onDismissRequest = { menu.projectSheetOpen = false }) {
            val items = menu.projectItems
            when {
                items == null -> CircularProgressIndicator(Modifier.padding(24.dp))
                items.isEmpty() -> Text("Nothing else in this project to attach", Modifier.padding(24.dp))
                else -> LazyColumn {
                    items(items, key = { it.resourceId }) { item ->
                        ListItem(
                            content = { Text(attachmentDisplayName(item.label)) },
                            modifier = Modifier.clickable {
                                menu.projectSheetOpen = false
                                onPickFromProject(item)
                            },
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun AttachOption(title: String, detail: String, icon: Int, onClick: () -> Unit) {
    ListItem(
        content = { Text(title) },
        supportingContent = { Text(detail) },
        leadingContent = { Icon(painterResource(icon), contentDescription = null) },
        modifier = Modifier.clickable(onClick = onClick),
    )
}

/** Types core gives text it made from a file (a PDF's extracted text, a translation), not
 * something anyone attached. */
private val DERIVED_TYPES = setOf("extraction", "holder.translation")

/** What "From this project" offers: files people attached, not text Holder made from them, and
 * not what's already on this card. */
internal fun attachableFromProject(all: List<HolderResource>, alreadyAttached: Set<String>): List<HolderResource> =
    all.filter { it.type !in DERIVED_TYPES && it.resourceId !in alreadyAttached }

private val LEADING_ID = Regex("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}[-_ ]")

/** An attachment's name to show: an older import can start with an internal ID, which is
 * dropped ("37dccde3-…-bibliotheque.pdf" shows as "bibliotheque.pdf"). */
fun attachmentDisplayName(label: String?): String {
    val name = label?.trim().orEmpty().replace(LEADING_ID, "")
    return name.ifBlank { "Attachment" }
}
