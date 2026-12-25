package team.holder.android.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Close
import androidx.compose.material3.AssistChip
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.InputChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.heightIn
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.contract.InvalidArgumentException
import team.holder.android.contract.SuggestedTag
import team.holder.android.language.PrimaryLanguage

/** A card's tags as chips, with Add tag and suggestions from the project's tags: those whose
 * words the card mentions, or that similar cards carry, arrive once Add tag opens. Shown on the card itself and on its Details
 * page. [onMessage] reports a tag that couldn't be added or removed. */
@Composable
fun CardTags(
    projectId: String,
    cardId: String,
    refreshKey: Any,
    onTagClick: (String) -> Unit,
    onMessage: (String) -> Unit,
    modifier: Modifier = Modifier,
    // A small "+ Tag" in place of the Add tag chip: on the card itself, where most cards have none.
    compact: Boolean = false,
) {
    var tags by remember(cardId) { mutableStateOf<List<String>>(emptyList()) }
    // The ones removeCardTag would take off the card: only these get a remove ("x") control,
    // rather than one on every chip that might fail.
    var removableTags by remember(cardId) { mutableStateOf<List<String>>(emptyList()) }
    var projectTags by remember(projectId) { mutableStateOf<List<String>>(emptyList()) }
    var tagRefreshKey by remember { mutableStateOf(0) }
    // Asked for each time Add tag opens, on the derived lane, unless they are already loaded for
    // the card as it now is: a sync (refreshKey) or a tag added asks again. A failure keeps the
    // last ones and asks again next time. Kept per card, so another card's never show.
    var suggestedTags by remember(projectId, cardId) { mutableStateOf<List<SuggestedTag>>(emptyList()) }
    var suggestedFor by remember(projectId, cardId) { mutableStateOf<Any?>(null) }
    var suggestionAsks by remember(projectId, cardId) { mutableStateOf(0) }
    val context = LocalContext.current
    val scope = rememberCoroutineScope()

    suspend fun refreshTags() {
        runCatching {
            withContext(Dispatchers.IO) { HolderNative.cardTags(projectId, cardId) }
        }.onSuccess { cardTags ->
            tags = cardTags.tags
            removableTags = cardTags.removable
        }
    }

    LaunchedEffect(cardId, refreshKey) { refreshTags() }
    LaunchedEffect(projectId, cardId, refreshKey, tagRefreshKey, suggestionAsks) {
        val wanted = refreshKey to tagRefreshKey
        if (suggestionAsks == 0 || suggestedFor == wanted) return@LaunchedEffect
        val language = PrimaryLanguage.get(context)
        val found = runCatching {
            withContext(Dispatchers.IO) { HolderNative.cardConnections(projectId, cardId, language) }
        }
        found.exceptionOrNull()?.let { if (it is CancellationException) throw it }
        found.getOrNull()?.let { connections ->
            suggestedTags = connections.tags
            suggestedFor = wanted
        }
    }
    LaunchedEffect(projectId, refreshKey, tagRefreshKey) {
        projectTags = runCatching {
            withContext(Dispatchers.IO) { HolderNative.listProjectTags(projectId) }
        }.getOrDefault(emptyList()).map { it.tag }
    }

    TagsRow(
        tags = tags,
        removableTags = removableTags,
        suggestions = projectTags,
        suggested = suggestedTags,
        onStartAdding = { suggestionAsks++ },
        onAdd = { tag ->
            if (tag.isNotBlank()) scope.launch {
                runCatching { withContext(Dispatchers.IO) { HolderNative.addCardTag(projectId, cardId, tag) } }
                    .onFailure {
                        // Leaving the page isn't a failure: the tag may well have been added.
                        if (it is CancellationException) throw it
                        onMessage(
                            if (it is InvalidArgumentException) "\"$tag\" isn't a valid tag." else "Couldn't add \"$tag\".",
                        )
                    }
                refreshTags()
                tagRefreshKey++ // A brand new tag should appear as a suggestion later.
            }
        },
        onRemove = { tag ->
            scope.launch {
                val result = runCatching {
                    withContext(Dispatchers.IO) { HolderNative.removeCardTag(projectId, cardId, tag) }
                }.onFailure { if (it is CancellationException) throw it }.getOrNull()
                if (result == HolderNative.RemoveTagResult.WRITTEN_IN_TEXT) {
                    onMessage("\"$tag\" appears in the card text: edit it there to remove it.")
                } else {
                    if (result == null) onMessage("Couldn't remove \"$tag\".")
                    refreshTags()
                }
            }
        },
        onTagClick = onTagClick,
        modifier = modifier,
        compact = compact,
    )
}

/** Tags as removable chips, always visible right at the top of the page -- small, cheap, and
 * glanceable enough that, unlike Connections/Resources/Milestones, they don't need a dedicated
 * destination screen for *managing* them. Tapping a chip's body (not its "x") goes to the same
 * cards-with-this-tag list reached by tapping a #tag inline in the card body -- tags are still
 * a real navigable connection, just to a set of cards rather than one. Tapping "+" opens an
 * inline text field with live suggestions from the project's other tags (tap one to add it
 * directly), rather than navigating away.
 *
 * A chip only gets a remove ("x") control when the tag is in [removableTags] -- i.e. it is not
 * written in the card's text, so removeCardTag will take it off the card. A tag written in the
 * text gets no "x" at all, rather than one that's greyed out or that fails when tapped: an
 * always-present control that sometimes silently doesn't work reads as broken, whereas a chip
 * that simply has no remove control doesn't promise anything it can't deliver. The reactive
 * snackbar in onRemove stays as a defensive fallback (e.g. removableTags going stale between a
 * fetch and a tap), not the primary signal anymore.
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun TagsRow(
    tags: List<String>,
    removableTags: List<String>,
    suggestions: List<String>,
    // Tags the card mentions or similar cards carry, best first: shown in a row of their own below [suggestions], so
    // arriving late moves nothing already shown.
    suggested: List<SuggestedTag> = emptyList(),
    onStartAdding: () -> Unit = {},
    onAdd: (String) -> Unit,
    onRemove: (String) -> Unit,
    onTagClick: (String) -> Unit,
    modifier: Modifier = Modifier,
    compact: Boolean = false,
) {
    var adding by remember { mutableStateOf(false) }
    var input by remember { mutableStateOf("") }
    val focusRequester = remember { FocusRequester() }
    val keyboard = LocalSoftwareKeyboardController.current

    fun submit(tag: String) {
        val trimmed = tag.trim()
        if (trimmed.isNotEmpty()) onAdd(trimmed)
        input = ""
        adding = false
        keyboard?.hide()
    }

    FlowRow(
        horizontalArrangement = Arrangement.spacedBy(8.dp),
        modifier = modifier.fillMaxWidth(),
    ) {
        tags.forEach { tag ->
            InputChip(
                selected = false,
                onClick = { onTagClick(tag) },
                label = { Text(tag) },
                trailingIcon = if (tag in removableTags) {
                    {
                        Icon(
                            Icons.Filled.Close,
                            contentDescription = "Remove $tag",
                            modifier = Modifier.size(16.dp).clickable { onRemove(tag) },
                        )
                    }
                } else {
                    null
                },
            )
        }
        if (adding) {
            OutlinedTextField(
                value = input,
                onValueChange = { input = it },
                placeholder = { Text("Tag") },
                singleLine = true,
                textStyle = MaterialTheme.typography.bodyMedium,
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                keyboardActions = KeyboardActions(onDone = { submit(input) }),
                modifier = Modifier.focusRequester(focusRequester),
            )
        } else {
            if (compact) {
                TextButton(
                    onClick = {
                        adding = true
                        onStartAdding()
                    },
                    contentPadding = PaddingValues(end = 8.dp),
                    modifier = Modifier.heightIn(min = 32.dp).defaultMinSize(minWidth = 1.dp).semantics { contentDescription = "Add tag" },
                ) { Text("+ Tag", style = MaterialTheme.typography.labelLarge) }
            } else {
                AssistChip(
                    onClick = {
                        adding = true
                        onStartAdding()
                    },
                    label = { Text("Add tag") },
                    leadingIcon = { Icon(Icons.Filled.Add, contentDescription = null, modifier = Modifier.size(18.dp)) },
                )
            }
        }
    }

    if (adding) {
        LaunchedEffect(Unit) { focusRequester.requestFocus() }
        val matches = suggestions
            .filter { it !in tags && (input.isBlank() || it.startsWith(input.trim(), ignoreCase = true)) }
            .take(5)
        if (matches.isNotEmpty()) {
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                modifier = modifier.fillMaxWidth(),
            ) {
                matches.forEach { suggestion ->
                    AssistChip(onClick = { submit(suggestion) }, label = { Text(suggestion) })
                }
            }
        }
        val shown = suggestedTagsToShow(suggested.map { it.tag }, tags, matches, input)
        if (shown.isNotEmpty()) {
            Text(
                "Suggested",
                style = MaterialTheme.typography.labelMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(top = 4.dp),
            )
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                modifier = modifier.fillMaxWidth(),
            ) {
                shown.forEach { tag ->
                    val similar = suggested.first { it.tag == tag }.similarCards.size
                    AssistChip(onClick = { submit(tag) }, label = { Text(suggestedTagLabel(tag, similar)) })
                }
            }
        }
    }
}
