package team.holder.android.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.isImeVisible
import androidx.compose.foundation.layout.navigationBars
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.union
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.KeyboardArrowDown
import androidx.compose.material.icons.filled.KeyboardArrowUp
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import team.holder.android.HolderSettings

/** What an output line is, so that once the pane can be hidden each kind can find its own place:
 * progress and success as the state of the controls, what needs the person near what it's about,
 * and detail only here. */
enum class OutputKind { Progress, Done, NeedsYou, Detail }

/** What an action reports: a line, and optionally the technical detail behind it. [onPage]
 * when the page already shows it, such as a failed sync in the Sync page's status line. */
data class Output(val kind: OutputKind, val text: String, val detail: String? = null, val onPage: Boolean = false) {
    companion object {
        fun done(text: String, detail: String? = null) = Output(OutputKind.Done, text, detail)
        fun needsYou(text: String, detail: String? = null) = Output(OutputKind.NeedsYou, text, detail)
    }
}

data class OutputEntry(val atMillis: Long, val source: String, val kind: OutputKind, val text: String, val onPage: Boolean = false)

/** A screen's output, oldest first, keeping the latest [limit] lines. */
class OutputLog(private val limit: Int = 200, private val now: () -> Long = System::currentTimeMillis) {
    val entries = mutableStateListOf<OutputEntry>()

    /** Lines added so far, cleared or not: it keeps rising once old lines make way for new. */
    var added by mutableLongStateOf(0L)
        private set

    fun add(source: String, kind: OutputKind, text: String, onPage: Boolean = false) {
        entries.add(OutputEntry(now(), source, kind, text, onPage))
        added++
        if (entries.size > limit) entries.removeRange(0, entries.size - limit)
    }

    fun add(source: String, output: Output) {
        add(source, output.kind, output.text, output.onPage)
        output.detail?.takeIf(String::isNotBlank)?.let { add(source, OutputKind.Detail, it) }
    }

    fun clear() = entries.clear()
}

/** The line the closed pane shows: the latest that isn't detail, which follows the message it
 * explains. */
internal fun latestToShow(entries: List<OutputEntry>): OutputEntry? = entries.lastOrNull { it.kind != OutputKind.Detail }

/** Whether the pane shows at all. With sync details on, always. Off, only while the latest line
 * needs the person and the page doesn't already say it: progress and success show in the page's
 * controls, and a retry that starts clears the problem away. */
internal fun paneShown(entries: List<OutputEntry>, showDetails: Boolean): Boolean =
    showDetails || latestToShow(entries)?.let { it.kind == OutputKind.NeedsYou && !it.onPage } == true

private val TIME = DateTimeFormatter.ofPattern("HH:mm:ss")

internal fun formatEntry(entry: OutputEntry, zone: ZoneId = ZoneId.systemDefault()): String =
    "${TIME.withZone(zone).format(Instant.ofEpochMilli(entry.atMillis))} ${entry.source}: ${entry.text}"

/** The log as plain text, for pasting into an issue. */
internal fun formatLog(entries: List<OutputEntry>, zone: ZoneId = ZoneId.systemDefault()): String =
    entries.joinToString("\n") { formatEntry(it, zone) }

@Composable
private fun OutputKind.color(): Color = when (this) {
    OutputKind.NeedsYou -> MaterialTheme.colorScheme.error
    OutputKind.Detail, OutputKind.Progress -> MaterialTheme.colorScheme.onSurfaceVariant
    OutputKind.Done -> MaterialTheme.colorScheme.onSurface
}

/** The output pane, for a Scaffold's bottom bar: one line, the latest, until tapped open. It
 * rides above the keyboard, closed while the keyboard is up so the fields keep their room. With
 * the "Show sync details" setting off it's there only when something needs the person
 * ([paneShown]). */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
fun OutputPane(log: OutputLog, onCopy: (String) -> Unit, modifier: Modifier = Modifier) {
    var open by remember { mutableStateOf(false) }
    val showDetails by HolderSettings.showSyncDetails(LocalContext.current).collectAsState(initial = false)
    if (!paneShown(log.entries, showDetails)) return
    val keyboardUp = WindowInsets.isImeVisible
    val showOpen = open && !keyboardUp
    val entries = log.entries
    Surface(
        tonalElevation = 3.dp,
        modifier = modifier.fillMaxWidth(),
    ) {
        Column(modifier = Modifier.windowInsetsPadding(WindowInsets.navigationBars.union(WindowInsets.ime))) {
            HorizontalDivider()
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clickable { open = !open }
                    .padding(horizontal = 16.dp, vertical = 8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                val latest = latestToShow(entries)
                if (showOpen) {
                    Text("Output", style = MaterialTheme.typography.titleSmall, modifier = Modifier.weight(1f))
                    TextButton(enabled = entries.isNotEmpty(), onClick = { onCopy(formatLog(entries)) }) { Text("Copy") }
                    TextButton(enabled = entries.isNotEmpty(), onClick = { log.clear() }) { Text("Clear") }
                } else {
                    Text(
                        latest?.let { "${it.source}: ${it.text}" } ?: "No output yet",
                        style = MaterialTheme.typography.bodySmall,
                        color = latest?.kind?.color() ?: MaterialTheme.colorScheme.onSurfaceVariant,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f),
                    )
                }
                Icon(
                    if (showOpen) Icons.Filled.KeyboardArrowDown else Icons.Filled.KeyboardArrowUp,
                    contentDescription = if (showOpen) "Close output" else "Open output",
                )
            }
            if (showOpen) {
                val listState = rememberLazyListState()
                LaunchedEffect(log.added) { if (entries.isNotEmpty()) listState.scrollToItem(entries.size - 1) }
                LazyColumn(
                    state = listState,
                    modifier = Modifier.fillMaxWidth().height(240.dp).padding(horizontal = 16.dp),
                ) {
                    items(entries) { entry ->
                        Text(
                            formatEntry(entry),
                            style = MaterialTheme.typography.bodySmall,
                            color = entry.kind.color(),
                            modifier = Modifier.padding(vertical = 2.dp),
                        )
                    }
                }
            }
        }
    }
}
