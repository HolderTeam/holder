package team.holder.android.ui.screens

import android.graphics.Bitmap
import androidx.compose.foundation.Image
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.calculateCentroid
import androidx.compose.foundation.gestures.calculatePan
import androidx.compose.foundation.gestures.calculateZoom
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.FilterChip
import androidx.compose.material3.FilledTonalIconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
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
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.toSize
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import java.io.File
import java.util.Locale
import kotlin.math.abs
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.filterNotNull
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderAsset
import team.holder.android.HolderNative
import team.holder.android.OnDeviceMlKit
import team.holder.android.rememberOnDeviceMlKitLauncher
import team.holder.android.language.ML_KIT_TRANSLATION
import team.holder.android.language.PdfTranslationDialog
import team.holder.android.language.TranslatedByGoogleBadge
import team.holder.android.language.TRANSLATE_WITH_GOOGLE
import team.holder.android.R
import team.holder.android.contract.Extraction
import team.holder.android.contract.ExtractionPage
import team.holder.android.contract.Translation
import team.holder.android.resource.PdfDocumentSession
import team.holder.android.resource.PdfRendererDisconnectedException
import team.holder.android.resource.loadPdfFile
import team.holder.android.resource.withPdfDocument

private data class PdfTextView(
    val id: String,
    val label: String,
    val pages: Map<Int, String>,
    /** Unedited ML Kit output, which Google's terms ask to label. */
    val byGoogle: Boolean = false,
)

private sealed interface CachedPdfPage {
    data class Rendered(val bitmap: Bitmap) : CachedPdfPage
    data object FailedPrefetch : CachedPdfPage
    data object FailedRender : CachedPdfPage
}

@Composable
internal fun PdfAttachmentViewer(
    projectId: String,
    asset: HolderAsset,
    displayName: String,
    renderPage: suspend (PdfDocumentSession, Int) -> Bitmap = PdfDocumentSession::render,
    initialTranslationId: String? = null,
    showLayers: Boolean = false,
    /** The header's title. Without one, the first line of the saved text, then [displayName]. */
    title: String? = null,
    onDismiss: () -> Unit,
) {
    val context = LocalContext.current
    var file by remember(asset) { mutableStateOf<Result<File>?>(null) }
    var savedExtraction by remember(projectId, asset) { mutableStateOf<Result<Extraction?>?>(null) }
    var savedTranslations by remember(projectId, asset) { mutableStateOf<Result<List<Translation>>?>(null) }
    var page by rememberSaveable { mutableIntStateOf(1) }
    // Until the user picks a view, follow initialTranslationId: it can arrive after the viewer opens.
    var pickedView by rememberSaveable { mutableStateOf<PickedView?>(null) }
    val selectedView = selectedPdfView(pickedView, initialTranslationId)
    var fullScreen by rememberSaveable { mutableStateOf(false) }
    var document by remember(asset) { mutableStateOf<Result<PdfDocumentSession>?>(null) }
    var documentAttempt by remember(asset) { mutableIntStateOf(0) }
    var pdfPageCount by remember(asset) { mutableIntStateOf(0) }
    val session = document?.getOrNull()
    val documentError = document?.exceptionOrNull()
    val cachedPages = remember(session) { mutableStateMapOf<Int, CachedPdfPage>() }
    val render by rememberUpdatedState(renderPage)
    val pager = rememberPagerState(initialPage = page - 1) { pdfPageCount }
    val scope = rememberCoroutineScope()
    var swipeBlockedPage by remember { mutableStateOf<Int?>(null) }
    val mlKitAllowed by remember(context) { OnDeviceMlKit.allowed(context) }.collectAsState(initial = null)
    var translating by rememberSaveable { mutableStateOf(false) }
    val translate = rememberOnDeviceMlKitLauncher { translating = true }
    LaunchedEffect(mlKitAllowed) { if (mlKitAllowed == false) translating = false }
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
                    add(
                        PdfTextView(
                            translation.resourceId,
                            label,
                            translation.pages.associate { it.sourcePageNumber to it.text },
                            byGoogle = translation.provenance.processor == ML_KIT_TRANSLATION.processor,
                        ),
                    )
                }
            }
        }
    }
    val textView = textViews.firstOrNull { it.id == selectedView }
    val showingPdf = textView == null
    val pageCount = if (showingPdf && pdfPageCount > 0) {
        pdfPageCount
    } else {
        maxOf(pdfPageCount, textViews.maxOfOrNull { it.pages.keys.maxOrNull() ?: 0 } ?: 0)
    }
    val turnPage by rememberUpdatedState<(Int) -> Unit> { delta ->
        if (showingPdf && session != null) {
            val destination = pager.targetPage + delta
            if (destination in 0 until pdfPageCount) scope.launch { pager.animateScrollToPage(destination) }
        } else if (page + delta in 1..pageCount) {
            page += delta
        }
    }

    LaunchedEffect(asset) { file = runCatching { withContext(Dispatchers.IO) { loadPdfFile(context, asset) } } }
    var textRevision by remember(projectId, asset) { mutableIntStateOf(0) }
    LaunchedEffect(projectId, asset) {
        HolderNative.projectDataChanged.collect { if (it == projectId) textRevision++ }
    }
    LaunchedEffect(projectId, asset, textRevision) {
        savedExtraction = runCatching { withContext(Dispatchers.IO) { HolderNative.readAttachmentExtraction(projectId, asset) } }
        savedTranslations = runCatching { withContext(Dispatchers.IO) { HolderNative.readPdfTranslations(projectId, asset) } }
    }

    val localFile = file?.getOrNull()
    LaunchedEffect(localFile, documentAttempt) {
        val source = localFile ?: return@LaunchedEffect
        try {
            withPdfDocument(context, source) {
                pdfPageCount = it.pageCount
                document = Result.success(it)
                it.awaitDisconnect()
            }
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            // Dropping the session also discards its cached pages and cancels its prefetch.
            document = Result.failure(error)
            swipeBlockedPage = null
        }
    }
    LaunchedEffect(session, showingPdf) {
        if (session == null || !showingPdf) return@LaunchedEffect
        pager.scrollToPage((page - 1).coerceIn(0, pdfPageCount - 1))
        snapshotFlow { pager.settledPage }.collect { index ->
            page = index + 1
            if (swipeBlockedPage != index) swipeBlockedPage = null
        }
    }

    LaunchedEffect(session, showingPdf, page) {
        if (session != null && showingPdf) {
            cachedPages.keys.retainAll(pdfPageWindow(page, pdfPageCount).toSet())
        }
    }
    LaunchedEffect(session, showingPdf) {
        if (session == null || !showingPdf) return@LaunchedEffect
        while (true) {
            val requested = snapshotFlow {
                pdfPageWindow(page, pdfPageCount).firstOrNull {
                    val cached = cachedPages[it]
                    cached == null || (it == page && cached == CachedPdfPage.FailedPrefetch)
                }
            }.filterNotNull().first()
            // Keep the original request type if the user reaches the page while it renders.
            val prefetch = requested != page
            val result = try {
                CachedPdfPage.Rendered(render(session, requested))
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                if (prefetch) CachedPdfPage.FailedPrefetch else CachedPdfPage.FailedRender
            }
            if (requested in pdfPageWindow(page, pdfPageCount)) cachedPages[requested] = result
        }
    }
    Dialog(
        onDismissRequest = { if (fullScreen) fullScreen = false else onDismiss() },
        properties = DialogProperties(usePlatformDefaultWidth = false, decorFitsSystemWindows = false),
    ) {
        val extractionId = savedExtraction?.getOrNull()?.extractionId
        if (translating && mlKitAllowed == true && extractionId != null) {
            PdfTranslationDialog(
                projectId = projectId,
                extractionId = extractionId,
                onDismiss = { translating = false },
                onSaved = { saved ->
                    translating = false
                    pickedView = PickedView(saved.resourceId)
                    textRevision++
                },
            )
        }
        Surface(modifier = Modifier.fillMaxSize()) {
            Column(modifier = Modifier.safeDrawingPadding()) {
                if (!fullScreen) {
                    val selectView: (String?) -> Unit = { view ->
                        if (view == null && pdfPageCount > 0) {
                            pager.requestScrollToPage((page - 1).coerceIn(0, pdfPageCount - 1))
                        }
                        swipeBlockedPage = null
                        pickedView = PickedView(view)
                    }
                    Row(
                        modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        val extraction = savedExtraction?.getOrNull()
                        val heading = pdfViewerTitle(title ?: extraction?.title?.text, extraction?.pages, displayName)
                        Text(
                            heading,
                            modifier = Modifier.weight(1f).testTag(PDF_VIEWER_TITLE_TAG),
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                        if (!showLayers && textViews.isNotEmpty()) {
                            PdfViewSelector(textView?.label ?: "PDF", textViews, selectView)
                        }
                        if (mlKitAllowed != false && extraction != null && extraction.pages.any { it.text.isNotBlank() }) {
                            PdfMoreMenu(onTranslate = { translate(extraction.extractionId) })
                        }
                        TextButton(onClick = onDismiss) { Text("Close") }
                    }
                    if (showLayers && textViews.isNotEmpty()) {
                        PdfLayers(
                            textView?.id, extractionId, initialTranslationId, textViews, selectView,
                        )
                    }
                    if (savedExtraction?.isFailure == true) {
                        Text("Couldn't read saved PDF text", modifier = Modifier.padding(horizontal = 16.dp))
                    }
                    if (savedTranslations?.isFailure == true) {
                        Text("Couldn't read saved translations", modifier = Modifier.padding(horizontal = 16.dp))
                    }
                }
                Box(
                    modifier = Modifier.fillMaxWidth().weight(1f)
                        .padding(
                            horizontal = if (fullScreen && showingPdf) 0.dp else 16.dp,
                            vertical = if (showingPdf) 0.dp else 16.dp,
                        )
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
                                Text(
                                    textView.pages[page].orEmpty().ifBlank { "No saved text on this page" },
                                    // Room for the last line to scroll clear of the floating badge.
                                    Modifier.padding(bottom = if (fullScreen && textView.byGoogle) FLOATING_BADGE_SPACE else 0.dp),
                                )
                            }
                        }
                        file?.isFailure == true -> Text("PDF file is unavailable")
                        documentError != null -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                            val message = if (documentError is PdfRendererDisconnectedException) {
                                "PDF renderer disconnected"
                            } else {
                                "Couldn't open PDF"
                            }
                            Text(message)
                            TextButton(onClick = {
                                document = null
                                documentAttempt++
                            }) { Text("Retry") }
                        }
                        session == null -> CircularProgressIndicator()
                        else -> HorizontalPager(
                            state = pager,
                            modifier = Modifier.fillMaxSize(),
                            beyondViewportPageCount = 1,
                            userScrollEnabled = swipeBlockedPage != pager.settledPage,
                        ) { index ->
                            val number = index + 1
                            Box(modifier = Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                                when (val result = cachedPages[number]) {
                                    null, CachedPdfPage.FailedPrefetch -> CircularProgressIndicator()
                                    CachedPdfPage.FailedRender -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                                        Text("Couldn't render PDF page")
                                        if (number == page) {
                                            TextButton(onClick = { cachedPages.remove(number) }) { Text("Retry") }
                                        }
                                    }
                                    is CachedPdfPage.Rendered -> PdfPageImage(
                                        bitmap = result.bitmap.asImageBitmap(),
                                        page = number,
                                        active = index == pager.settledPage,
                                        onSwipeBlocked = { blocked ->
                                            if (blocked && index == pager.settledPage) {
                                                swipeBlockedPage = index
                                            } else if (swipeBlockedPage == index) {
                                                swipeBlockedPage = null
                                            }
                                        },
                                    )
                                }
                            }
                        }
                    }
                    // Google asks for its badge beside translated text, full screen included: once,
                    // at the foot of the text, not on every page.
                    if (fullScreen && textView?.byGoogle == true) {
                        TranslatedByGoogleBadge(Modifier.align(Alignment.BottomCenter).padding(top = 8.dp))
                    }
                    if (fullScreen) {
                        FilledTonalIconButton(
                            onClick = { fullScreen = false },
                            modifier = Modifier.align(Alignment.TopEnd).padding(8.dp),
                        ) {
                            Icon(painterResource(R.drawable.ic_fullscreen_exit), contentDescription = "Exit full screen")
                        }
                    }
                }
                if (!fullScreen) {
                    if (textView?.byGoogle == true) {
                        TranslatedByGoogleBadge(Modifier.align(Alignment.CenterHorizontally).padding(top = 8.dp))
                    }
                    Row(
                        modifier = Modifier.fillMaxWidth().padding(horizontal = 8.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        TextButton(onClick = { turnPage(-1) }, enabled = page > 1) { Text("Previous", maxLines = 1) }
                        Text(
                            text = if (pageCount > 0) "Page $page of $pageCount" else "Page $page",
                            modifier = Modifier.weight(1f),
                            textAlign = TextAlign.Center,
                            style = MaterialTheme.typography.bodyMedium,
                        )
                        TextButton(onClick = { turnPage(1) }, enabled = page < pageCount) { Text("Next", maxLines = 1) }
                        IconButton(onClick = { fullScreen = true }) {
                            Icon(painterResource(R.drawable.ic_fullscreen), contentDescription = "Full screen")
                        }
                    }
                }
            }
        }
    }
}

internal const val PDF_VIEWER_TITLE_TAG = "pdf-viewer-title"

/**
 * The viewer's header: [title], else the first line of the saved text, else [fileName]. An older
 * file name can be a UUID, so it comes last.
 */
internal fun pdfViewerTitle(title: String?, savedPages: List<ExtractionPage>?, fileName: String): String =
    title ?: savedPages?.let { pages -> firstLine(pages.map { it.text }) } ?: fileName

/** The first line of [pages] with any text, trimmed, as core titles a saved text. */
internal fun firstLine(pages: List<String>): String? =
    pages.asSequence().flatMap { it.split('\r', '\n').asSequence() }
        .map { it.trim(' ', '\t', '\r', '\u000C', '\u000B') }
        .firstOrNull { it.isNotEmpty() }

/** A view the user picked: null [id] is the original PDF. */
internal data class PickedView(val id: String?) : java.io.Serializable

/** The view to show: the one the user picked, or else [default]. */
internal fun selectedPdfView(picked: PickedView?, default: String?): String? = if (picked != null) picked.id else default

private fun pdfPageWindow(page: Int, count: Int): List<Int> =
    listOf(page, page + 1, page - 1).filter { it in 1..count }

/** The full-screen badge's height and a gap above it. */
private val FLOATING_BADGE_SPACE = 24.dp

private const val PDF_TAP_ZOOM = 2f
private const val PDF_MAX_ZOOM = 4f
private const val PDF_FIT_SNAP_SCALE = 1.03f

@Composable
private fun PdfPageImage(
    bitmap: ImageBitmap,
    page: Int,
    active: Boolean,
    onSwipeBlocked: (Boolean) -> Unit,
) {
    val imageSize = remember(bitmap) { Size(bitmap.width.toFloat(), bitmap.height.toFloat()) }
    var scale by remember(page, active) { mutableFloatStateOf(1f) }
    var pan by remember(page, active) { mutableStateOf(Offset.Zero) }
    val blockSwipe by rememberUpdatedState(onSwipeBlocked)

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
                    blockSwipe(scale > 1f)
                    true
                }
            }
            .pointerInput(page, imageSize, active) {
                if (!active) return@pointerInput
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = false)
                    val viewport = size.toSize()
                    var pinching = false
                    var dragging = false
                    var travel = Offset.Zero
                    try {
                        do {
                            val event = awaitPointerEvent()
                            if (event.changes.any { it.isConsumed }) return@awaitEachGesture
                            val movement = event.calculatePan()
                            val hasMultiplePointers = event.changes.count { it.pressed || it.previousPressed } > 1
                            if (hasMultiplePointers && !pinching) {
                                pinching = true
                                blockSwipe(true)
                            }
                            if (pinching) {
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
                            // A one-finger drag at fit belongs to the pager. A pinch
                            // keeps the gesture until every finger lifts.
                            if (pinching || (dragging && scale > 1f)) {
                                event.changes.forEach { change -> if (change.positionChanged()) change.consume() }
                            }
                        } while (event.changes.any { it.pressed })

                        if (pinching && scale <= PDF_FIT_SNAP_SCALE) {
                            scale = 1f
                            pan = Offset.Zero
                        } else if (!pinching && !dragging) {
                            val target = if (scale > 1f) 1f else PDF_TAP_ZOOM
                            transform(target, down.position, Offset.Zero, viewport)
                        }
                    } finally {
                        blockSwipe(scale > 1f)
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
private fun PdfMoreMenu(onTranslate: () -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Box {
        IconButton(onClick = { expanded = true }) {
            Icon(Icons.Default.MoreVert, contentDescription = "More options")
        }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            DropdownMenuItem(text = { Text(TRANSLATE_WITH_GOOGLE) }, onClick = {
                expanded = false
                onTranslate()
            })
        }
    }
}

@Composable
private fun PdfLayers(
    selectedId: String?,
    extractionId: String?,
    primaryTranslationId: String?,
    views: List<PdfTextView>,
    onSelect: (String?) -> Unit,
) {
    val orderedViews = remember(views, extractionId, primaryTranslationId) {
        views.sortedBy { view ->
            when (view.id) {
                extractionId -> 0
                primaryTranslationId -> 1
                else -> 2
            }
        }
    }
    Row(
        modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(horizontal = 16.dp),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        FilterChip(selected = selectedId == null, onClick = { onSelect(null) }, label = { Text("Original") })
        for (view in orderedViews) {
            FilterChip(
                selected = view.id == selectedId,
                onClick = { onSelect(view.id) },
                label = { Text(if (view.id == extractionId) "Text" else view.label) },
            )
        }
    }
}

@Composable
private fun PdfViewSelector(currentLabel: String, textViews: List<PdfTextView>, onSelect: (String?) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Box {
        TextButton(onClick = { expanded = true }, modifier = Modifier.widthIn(max = 144.dp)) {
            Text(currentLabel, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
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
