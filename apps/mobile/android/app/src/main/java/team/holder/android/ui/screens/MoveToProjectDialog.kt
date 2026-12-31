package team.holder.android.ui.screens

import android.widget.Toast
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowRight
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Icon
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderNative
import team.holder.android.HolderProject
import team.holder.android.homeFirst
import team.holder.android.ui.LoadState

/** Says where a card went, and which links didn't go with it or no longer work. */
internal fun movedToProjectMessage(
    cardTitle: String,
    projectName: String,
    peopleLeftBehind: Int,
    textLinksLeftBehind: Int = 0,
): String {
    val people = when (peopleLeftBehind) {
        0 -> ""
        1 -> " A link to 1 person stayed behind."
        else -> " Links to $peopleLeftBehind people stayed behind."
    }
    val textLinks = when (textLinksLeftBehind) {
        0 -> ""
        1 -> " 1 [[link]] in the text no longer works."
        else -> " $textLinksLeftBehind [[links]] in the text no longer work."
    }
    return "Moved “$cardTitle” to $projectName.$people$textLinks"
}

/** Whether a card moved there would no longer be encrypted. */
internal fun leavesEncryption(from: HolderProject?, to: HolderProject): Boolean =
    from?.privacyMode == "encrypted_git" && to.privacyMode != "encrypted_git"

@Composable
internal fun MoveToProjectDialog(
    projectId: String,
    cardId: String,
    cardTitle: String,
    onDismiss: () -> Unit,
    onMoved: () -> Unit,
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var projects by remember(projectId) { mutableStateOf<LoadState<List<HolderProject>>>(LoadState.Loading) }
    var moving by remember(projectId, cardId) { mutableStateOf(false) }
    var problem by remember(projectId, cardId) { mutableStateOf<String?>(null) }

    LaunchedEffect(projectId) {
        projects = try {
            LoadState.Success(withContext(Dispatchers.IO) { HolderNative.listProjects() }.homeFirst())
        } catch (error: CancellationException) {
            throw error
        } catch (error: Exception) {
            LoadState.Error(error.message ?: error::class.java.simpleName)
        }
    }

    fun move(target: HolderProject) {
        if (moving) return
        moving = true
        problem = null
        scope.launch(Dispatchers.Main.immediate) {
            val moved = try {
                withContext(Dispatchers.IO) { HolderNative.moveCardToProject(projectId, cardId, target.projectId) }
            } catch (error: CancellationException) {
                throw error
            } catch (error: Exception) {
                problem = "Couldn't move the card: ${error.message ?: error::class.java.simpleName}"
                return@launch
            } finally {
                moving = false
            }
            val message = movedToProjectMessage(
                cardTitle, target.name, moved.peopleLeftBehind.size, moved.textLinksLeftBehind,
            )
            Toast.makeText(context, message, Toast.LENGTH_LONG).show()
            onMoved()
        }
    }

    AlertDialog(
        onDismissRequest = { if (!moving) onDismiss() },
        title = { Text("Move “$cardTitle” to…") },
        text = {
            Column {
                when (val loaded = projects) {
                    LoadState.Loading -> Text("Loading…")
                    is LoadState.Error -> Text(loaded.message)
                    is LoadState.Success -> {
                        val here = loaded.value.firstOrNull { it.projectId == projectId }
                        val others = loaded.value.filter { it.projectId != projectId }
                        if (others.isEmpty()) {
                            Text("There is no other project here yet. Make one first.")
                        } else {
                            Text("Any cards inside it go too.")
                            if (here != null && here.canBeShared && !here.gitRemoteUrl.isNullOrBlank()) {
                                Text(
                                    "Anyone who shares this project can still find it in the project’s history.",
                                    style = MaterialTheme.typography.bodySmall,
                                    modifier = Modifier.padding(top = 8.dp),
                                )
                            }
                            LazyColumn(Modifier.heightIn(max = 320.dp).padding(top = 8.dp)) {
                                items(others, key = { it.projectId }) { project ->
                                    ListItem(
                                        content = { Text(project.name) },
                                        supportingContent = if (leavesEncryption(here, project)) {
                                            { Text("Not encrypted") }
                                        } else null,
                                        trailingContent = {
                                            Icon(
                                                Icons.AutoMirrored.Filled.KeyboardArrowRight,
                                                contentDescription = null,
                                            )
                                        },
                                        modifier = Modifier.clickable(
                                            enabled = !moving,
                                            onClickLabel = "Move to ${project.name}",
                                        ) { move(project) },
                                    )
                                }
                            }
                        }
                    }
                }
                if (moving) Text("Moving…")
                problem?.let { Text(it, color = MaterialTheme.colorScheme.error) }
            }
        },
        confirmButton = { TextButton(enabled = !moving, onClick = onDismiss) { Text("Cancel") } },
    )
}
