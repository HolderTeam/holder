package team.holder.android.ui.screens

import androidx.compose.foundation.Image
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.calculateCentroid
import androidx.compose.foundation.gestures.calculatePan
import androidx.compose.foundation.gestures.calculateZoom
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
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
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.geometry.isSpecified
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChanged
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.toSize
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import java.io.File
import java.util.Locale
import kotlin.math.abs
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
    val turnPage by rememberUpdatedState<(Int) -> Unit> { delta ->
        if (page + delta in 1..pageCount) page += delta
    }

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
                    TextButton(onClick = { turnPage(-1) }, enabled = page > 1) { Text("Previous") }
                    Text(if (pageCount > 0) "Page $page of $pageCount" else "Page $page", style = MaterialTheme.typography.bodyMedium)
                    TextButton(onClick = { turnPage(1) }, enabled = page < pageCount) { Text("Next") }
                }
                Box(
                    modifier = Modifier.fillMaxWidth().weight(1f).padding(16.dp)
                        .pointerInput(textView != null && pageCount > 1) {
                            if (textView == null || pageCount <= 1) return@pointerInput
                            val threshold = maxOf(48.dp.toPx(), size.width * 0.12f)
                            var distance = 0f
                            detectHorizontalDragGestures(
                                onDragStart = { distance = 0f },
                                onDragEnd = {
                                    if (abs(distance) >= threshold) turnPage(if (distance < 0) 1 else -1)
                                },
                                onHorizontalDrag = { change, delta ->
                                    change.consume()
                                    distance += delta
                                },
                            )
                        },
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
                                PdfPageImage(
                                    bitmap = bitmap.asImageBitmap(),
                                    page = page,
                                    onTurnPage = turnPage,
                                )
                            }
                        }
                    }
                }
            }
        }
    }
}

private const val PDF_TAP_ZOOM = 2f
private const val PDF_MAX_ZOOM = 4f
private const val PDF_FIT_SNAP_SCALE = 1.03f

@Composable
private fun PdfPageImage(bitmap: ImageBitmap, page: Int, onTurnPage: (Int) -> Unit) {
    val imageSize = remember(bitmap) { Size(bitmap.width.toFloat(), bitmap.height.toFloat()) }
    var scale by remember(page) { mutableFloatStateOf(1f) }
    var pan by remember(page) { mutableStateOf(Offset.Zero) }
    val turnPage by rememberUpdatedState(onTurnPage)

    fun transform(targetScale: Float, focalPoint: Offset, movement: Offset, viewport: Size) {
        val newScale = targetScale.coerceIn(1f, PDF_MAX_ZOOM)
        val ratio = newScale / scale
        val center = Offset(viewport.width / 2f, viewport.height / 2f)
        pan = if (newScale == 1f) {
            Offset.Zero
        } else {
            boundedPdfPan(pan * ratio + (center - focalPoint) * (ratio - 1f) + movement, imageSize, viewport, newScale)
        }
        scale = newScale
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .clipToBounds()
            .semantics(mergeDescendants = true) {
                stateDescription = if (scale > 1f) "Zoomed in" else "Fit to screen"
                onClick(label = if (scale > 1f) "Zoom out" else "Zoom in") {
                    scale = if (scale > 1f) 1f else PDF_TAP_ZOOM
                    pan = Offset.Zero
                    true
                }
            }
            .pointerInput(page, imageSize) {
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = false)
                    val viewport = size.toSize()
                    var hadMultiplePointers = false
                    var dragging = false
                    var travel = Offset.Zero

                    // Arbitrate all PDF gestures together. A pinch owns the gesture until
                    // every finger lifts, including a remaining finger after scaling to fit.
                    do {
                        val event = awaitPointerEvent()
                        if (event.changes.any { it.isConsumed }) return@awaitEachGesture
                        hadMultiplePointers = hadMultiplePointers || event.changes.count { it.pressed || it.previousPressed } > 1
                        val movement = event.calculatePan()
                        if (hadMultiplePointers) {
                            val focalPoint = event.calculateCentroid(useCurrent = false)
                            if (focalPoint.isSpecified) {
                                transform(scale * event.calculateZoom(), focalPoint, movement, viewport)
                            }
                        } else {
                            travel += movement
                            val wasDragging = dragging
                            dragging = dragging || travel.getDistance() >= viewConfiguration.touchSlop
                            if (dragging && scale > 1f) {
                                val panDelta = if (wasDragging) movement else travel
                                pan = boundedPdfPan(pan + panDelta, imageSize, viewport, scale)
                            }
                        }
                        if (dragging || hadMultiplePointers) {
                            event.changes.forEach { change -> if (change.positionChanged()) change.consume() }
                        }
                    } while (event.changes.any { it.pressed })

                    if (hadMultiplePointers) {
                        if (scale <= PDF_FIT_SNAP_SCALE) {
                            scale = 1f
                            pan = Offset.Zero
                        }
                        return@awaitEachGesture
                    }
                    if (!dragging) {
                        val target = if (scale > 1f) 1f else PDF_TAP_ZOOM
                        transform(target, down.position, Offset.Zero, viewport)
                    } else if (scale == 1f) {
                        val threshold = maxOf(48.dp.toPx(), size.width * 0.12f)
                        if (abs(travel.x) >= threshold && abs(travel.x) > abs(travel.y)) {
                            turnPage(if (travel.x < 0f) 1 else -1)
                        }
                    }
                }
            },
    ) {
        Image(
            bitmap = bitmap,
            contentDescription = "PDF page $page",
            modifier = Modifier.fillMaxSize().graphicsLayer {
                val boundedPan = boundedPdfPan(pan, imageSize, size, scale)
                scaleX = scale
                scaleY = scale
                translationX = boundedPan.x
                translationY = boundedPan.y
            },
        )
    }
}

private fun boundedPdfPan(pan: Offset, image: Size, viewport: Size, scale: Float): Offset {
    val fit = ContentScale.Fit.computeScaleFactor(image, viewport)
    val maxX = ((image.width * fit.scaleX * scale - viewport.width) / 2f).coerceAtLeast(0f)
    val maxY = ((image.height * fit.scaleY * scale - viewport.height) / 2f).coerceAtLeast(0f)
    return Offset(pan.x.coerceIn(-maxX, maxX), pan.y.coerceIn(-maxY, maxY))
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
