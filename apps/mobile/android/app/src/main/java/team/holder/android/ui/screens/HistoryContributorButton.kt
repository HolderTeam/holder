package team.holder.android.ui.screens

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import team.holder.android.HistoryContributor
import team.holder.android.HolderCardHistoryEntry
import team.holder.android.HolderCardHistorySave
import team.holder.android.HolderNative
import team.holder.android.contract.ClaimFrom
import team.holder.android.contract.ClaimUntil
import team.holder.android.contract.HistoryAttributionState
import team.holder.android.ui.LoadState
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter

private val exactFormat = DateTimeFormatter.ofPattern("d MMM yyyy, HH:mm:ss xx").withZone(ZoneId.systemDefault())

internal fun exactTime(seconds: Long): String =
    runCatching { exactFormat.format(Instant.ofEpochSecond(seconds)) }.getOrDefault(seconds.toString())

@Composable
internal fun HistoryContributorButton(projectId: String, entry: HolderCardHistoryEntry, save: HolderCardHistorySave) {
    val match = save.attribution ?: return
    val contested = match.state == HistoryAttributionState.AMBIGUOUS
    if (!contested && (match.state != HistoryAttributionState.RESOLVED || match.identityId.isNullOrBlank())) return
    var open by remember(save) { mutableStateOf(false) }
    TextButton(onClick = { open = true }) {
        Text(if (contested) "Review competing claims" else "View contributor")
    }
    if (!open) return

    var evidence by remember { mutableStateOf<LoadState<List<HistoryContributor>>>(LoadState.Loading) }
    LaunchedEffect(projectId, entry, save) {
        evidence = try {
            val people = withContext(Dispatchers.IO) { HolderNative.contributorsForSave(projectId, entry, save) }
            if (people.isEmpty()) LoadState.Error("Attribution changed. Refresh History.")
            else LoadState.Success(people)
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            LoadState.Error("Evidence unavailable. Refresh History and try again.")
        }
    }
    AlertDialog(
        onDismissRequest = { open = false },
        title = { Text(if (contested) "Competing claims" else "Contributor") },
        text = {
            SelectionContainer {
                Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("${entry.authorName} <${entry.authorEmail}>")
                    Text("Authored ${exactTime(save.authoredAt)}")
                    Text(save.oid, style = MaterialTheme.typography.bodySmall)
                    when (val result = evidence) {
                        LoadState.Loading -> Text("Loading evidence…")
                        is LoadState.Error -> Text(result.message)
                        is LoadState.Success -> result.value.forEach { ContributorDetails(it) }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = { open = false }) { Text("Close") } },
    )
}

@Composable
private fun ContributorDetails(person: HistoryContributor) {
    HorizontalDivider()
    Text(person.displayName?.takeIf { it.isNotBlank() } ?: "Unnamed person", style = MaterialTheme.typography.titleMedium)
    Text("Person: ${person.identityId}", style = MaterialTheme.typography.bodySmall)
    person.recent?.let { recent ->
        val scope = if (person.partialDirectory) "in the latest 200" else "in this project"
        Text("Commits: ${recent.commitCount} $scope")
        recent.authors.forEach { Text("${it.name} <${it.email}>") }
    }
    for (claim in person.claims) {
        Text("Supporting claim", style = MaterialTheme.typography.titleSmall)
        Text(claim.claimId, style = MaterialTheme.typography.bodySmall)
        when (val period = claim.validity) {
            is ClaimFrom -> {
                Text("From: ${exactTime(period.validFrom)}")
                period.durationSeconds?.let { Text("Before: ${exactTime(period.validFrom + it)}") }
            }
            is ClaimUntil -> Text("Before: ${exactTime(period.validUntil)}")
            null -> Text("All author times")
        }
        claim.assertedBy?.let { Text("Asserted by: $it") }
        claim.source?.let { Text("Source: ${it.objectType.value} ${it.objectId}") }
        claim.corrects?.let { Text("Corrects: $it") }
    }
}
