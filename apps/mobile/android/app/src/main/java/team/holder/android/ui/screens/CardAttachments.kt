package team.holder.android.ui.screens

import android.widget.Toast
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderOutgoingLink
import team.holder.android.R
import team.holder.android.resource.attachmentDisplayName
import team.holder.android.resource.openResourceExternally
import team.holder.android.resource.rememberAttachMenu
import team.holder.android.ui.markdown.ResourceAttachmentKind
import team.holder.android.ui.markdown.ResourceImage
import team.holder.android.ui.markdown.ResourceImageViewerDialog
import team.holder.android.ui.markdown.rememberResourceAttachmentKind

/** The card's attachments, shared by the strip under its text and the paperclip in the top bar. */
@Stable
internal class CardAttachmentsState {
    var list by mutableStateOf<List<HolderOutgoingLink>>(emptyList())
        internal set
    internal var reloadKey by mutableIntStateOf(0)
    fun reload() { reloadKey++ }
}

@Composable
internal fun rememberCardAttachments(projectId: String, cardId: String, refreshKey: Any): CardAttachmentsState {
    val state = remember(cardId) { CardAttachmentsState() }
    LaunchedEffect(projectId, cardId, refreshKey, state.reloadKey) {
        runCatching { withContext(Dispatchers.IO) { HolderNative.listCardLinks(projectId, cardId) } }
            .onSuccess { links -> state.list = links.outgoing.filter { it.toType == "resource" && it.kind == "attachment" } }
    }
    return state
}

/**
 * The editor's paperclip, for the card page's top bar. Attaching from here leaves the card's
 * text alone: the strip is where the attachment shows.
 */
@Composable
internal fun CardAttachButton(projectId: String, cardId: String, attachments: CardAttachmentsState, enabled: Boolean) {
    val context = LocalContext.current
    val menu = rememberAttachMenu(
        projectId = projectId,
        cardId = cardId,
        attachedIds = { attachments.list.map { it.toCardId }.toSet() },
        onError = { Toast.makeText(context, it, Toast.LENGTH_SHORT).show() },
    ) { attachments.reload() }
    if (menu.attaching) {
        Box(Modifier.size(48.dp), contentAlignment = Alignment.Center) {
            CircularProgressIndicator(Modifier.size(20.dp), strokeWidth = 2.dp)
        }
    } else {
        IconButton(onClick = { menu.show() }, enabled = enabled) {
            Icon(painterResource(R.drawable.ic_attach_file), contentDescription = "Attach")
        }
    }
}

/**
 * The card's attachments at the end of the card: a thumbnail for a photo, a name for anything
 * else. Tapping one opens it; a long press offers Remove.
 */
@Composable
internal fun CardAttachmentStrip(projectId: String, cardId: String, attachments: CardAttachmentsState, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var removing by remember { mutableStateOf<HolderOutgoingLink?>(null) }
    val toast = { message: String -> Toast.makeText(context, message, Toast.LENGTH_SHORT).show() }

    if (attachments.list.isNotEmpty()) {
        FlowRow(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
            modifier = modifier.fillMaxWidth(),
        ) {
            attachments.list.forEach { link -> AttachmentTile(projectId, link, onRemove = { removing = link }) }
        }
    }

    removing?.let { link ->
        AlertDialog(
            onDismissRequest = { removing = null },
            title = { Text("Remove attachment?") },
            text = { Text(removeAttachmentText(attachmentDisplayName(link.label))) },
            confirmButton = {
                TextButton(onClick = {
                    removing = null
                    scope.launch {
                        runCatching { withContext(Dispatchers.IO) { HolderNative.detachResource(projectId, cardId, link.toCardId) } }
                            .onSuccess { attachments.reload() }
                            .onFailure { toast("Couldn't remove: ${it.message}") }
                    }
                }) { Text("Remove") }
            },
            dismissButton = { TextButton(onClick = { removing = null }) { Text("Cancel") } },
        )
    }
}

/** One attachment: opens on tap (photos and PDFs in Holder, anything else in another app). */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun AttachmentTile(projectId: String, link: HolderOutgoingLink, onRemove: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val name = attachmentDisplayName(link.label)
    val kind = rememberResourceAttachmentKind(projectId, link.toCardId, name)
    var viewing by remember(link.toCardId) { mutableStateOf(false) }
    val open = {
        when (kind) {
            is ResourceAttachmentKind.Image, is ResourceAttachmentKind.Pdf -> viewing = true
            else -> scope.launch {
                runCatching { openResourceExternally(context, projectId, link.toCardId) }
                    .onFailure { Toast.makeText(context, "Couldn't open \"$name\": ${it.message}", Toast.LENGTH_SHORT).show() }
            }
        }
        Unit
    }
    val gestures = Modifier
        .semantics { contentDescription = name }
        .combinedClickable(
            enabled = kind !is ResourceAttachmentKind.Loading,
            onClick = open,
            onLongClick = onRemove,
        )
    if (kind is ResourceAttachmentKind.Image) {
        ResourceImage(
            projectId = projectId,
            resourceId = link.toCardId,
            altText = name,
            maxDimensionPx = 400,
            contentScale = ContentScale.Crop,
            modifier = Modifier.size(72.dp).clip(MaterialTheme.shapes.small).then(gestures),
        )
    } else {
        OutlinedCard(modifier = Modifier.clip(MaterialTheme.shapes.medium).then(gestures)) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                modifier = Modifier.heightIn(min = 40.dp).widthIn(max = 220.dp).padding(horizontal = 12.dp, vertical = 8.dp),
            ) {
                Icon(painterResource(R.drawable.ic_file), contentDescription = null, modifier = Modifier.size(20.dp).padding(end = 4.dp))
                Text(name, style = MaterialTheme.typography.labelLarge, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
        }
    }
    if (viewing) {
        when (kind) {
            is ResourceAttachmentKind.Image ->
                ResourceImageViewerDialog(projectId, link.toCardId, name) { viewing = false }
            is ResourceAttachmentKind.Pdf ->
                PdfAttachmentViewer(projectId, kind.asset, kind.displayName, showLayers = true, onDismiss = { viewing = false })
            else -> viewing = false
        }
    }
}
