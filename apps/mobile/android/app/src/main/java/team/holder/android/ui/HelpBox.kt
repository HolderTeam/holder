package team.holder.android.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Info
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import team.holder.android.HolderSettings

/** How many visits open a help box by itself, before it folds down to a link. */
internal const val HELP_OPEN_VIEWS = 3

/** Whether a help box is open: null until read, then open for the first [HELP_OPEN_VIEWS] visits
 * to its page (unless hidden by hand), and folded down to a link after. */
class HelpState(internal val topic: String) {
    var open by mutableStateOf<Boolean?>(null)
        internal set
}

/** A help box's state for [topic], counting this visit. */
@Composable
fun rememberHelpState(topic: String): HelpState {
    val context = LocalContext.current
    val state = remember(topic) { HelpState(topic) }
    LaunchedEffect(topic) {
        val views = HolderSettings.helpViews(context, topic).first()
        state.open = views < HELP_OPEN_VIEWS
        if (views < HELP_OPEN_VIEWS) HolderSettings.setHelpViews(context, topic, views + 1)
    }
    return state
}

/** A short explanation, open as a box with Hide, or folded down to a link that opens it. Hidden by
 * hand, it doesn't open by itself again. Nothing shows until the state is read. */
@Composable
fun HelpBox(state: HelpState, title: String, paragraphs: List<String>, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    when (state.open) {
        null -> Unit
        true -> OutlinedCard(modifier.fillMaxWidth()) {
            Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(title, style = MaterialTheme.typography.titleMedium)
                paragraphs.forEach { Text(it, style = MaterialTheme.typography.bodyMedium) }
                TextButton(
                    onClick = {
                        state.open = false
                        scope.launch { HolderSettings.setHelpViews(context, state.topic, HELP_OPEN_VIEWS) }
                    },
                    modifier = Modifier.align(Alignment.End),
                ) { Text("Hide") }
            }
        }
        false -> TextButton(onClick = { state.open = true }, modifier = modifier) {
            Icon(Icons.Filled.Info, contentDescription = null, modifier = Modifier.padding(end = 8.dp))
            Text(title)
        }
    }
}
