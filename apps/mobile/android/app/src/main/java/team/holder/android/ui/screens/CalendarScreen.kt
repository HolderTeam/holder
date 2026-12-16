package team.holder.android.ui.screens

import android.content.Context
import android.content.Intent
import android.provider.CalendarContract
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowLeft
import androidx.compose.material.icons.automirrored.filled.KeyboardArrowRight
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Edit
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FloatingActionButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.VerticalDivider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import java.time.DayOfWeek
import java.time.Instant
import java.time.LocalDate
import java.time.YearMonth
import java.time.ZoneId
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter
import java.time.format.FormatStyle
import java.time.format.TextStyle
import java.time.temporal.WeekFields
import java.util.Locale
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import team.holder.android.HolderCalendarCards
import team.holder.android.HolderCard
import team.holder.android.HolderMilestone
import team.holder.android.HolderNative
import team.holder.android.ui.CenteredMessage
import team.holder.android.ui.LoadState

// A generous, human-scale window rather than an unbounded query -- covers essentially any
// realistic milestone (birthdays, renewals, deadlines years out) without relying on SQL
// comparisons against Long extremes. The month grid pages within this same fetch (no re-query
// per month) since it's already wide enough for realistic browsing.
private const val YEARS_BACK = 5L
private const val YEARS_FORWARD = 10L
private val CALENDAR_ZONE = ZoneId.systemDefault()
private val DAY_HEADER_FORMAT = DateTimeFormatter.ofPattern("EEE, MMM d, yyyy")
private val MILESTONE_TIME_FORMAT = DateTimeFormatter.ofPattern("HH:mm").withZone(CALENDAR_ZONE)
private val MONTH_YEAR_FORMAT = DateTimeFormatter.ofPattern("MMMM yyyy")

private fun Long.toLocalDate(): LocalDate = Instant.ofEpochSecond(this).atZone(CALENDAR_ZONE).toLocalDate()

/** The day a milestone starts on. An all-day start is a date, held as UTC midnight, so it is read in
 * UTC; reading it in the device's zone would move it a day west of UTC. A timed start is an instant,
 * read where the device is. */
private fun HolderMilestone.startDay(): LocalDate =
    if (allDay) Instant.ofEpochSecond(startAt).atOffset(ZoneOffset.UTC).toLocalDate() else startAt.toLocalDate()

internal data class CalendarDayActivity(
    val milestoneDays: Set<LocalDate>,
    val createdDays: Set<LocalDate>,
    val updatedDays: Set<LocalDate>,
)

/** Buckets milestones/cards by local calendar day for the month grid's dots. Dedups created vs.
 * updated the same way the About screen does: a card touched only once shows as "created", not
 * "created and updated" -- otherwise every fresh card would light two dots instead of one. */
internal fun calendarDayActivity(milestones: List<HolderMilestone>, cards: List<HolderCard>): CalendarDayActivity =
    CalendarDayActivity(
        milestoneDays = milestones.map { it.startDay() }.toSet(),
        createdDays = cards.map { it.createdAt.toLocalDate() }.toSet(),
        updatedDays = cards.filter { it.updatedAt != it.createdAt }.map { it.updatedAt.toLocalDate() }.toSet(),
    )

/** The cards made and changed on [firstDay] to [lastDay], or null when they couldn't be read. */
private suspend fun loadCalendarCards(projectId: String, firstDay: LocalDate, lastDay: LocalDate): HolderCalendarCards? {
    val result = runCatching { withContext(Dispatchers.IO) { HolderNative.calendarCards(projectId, firstDay, lastDay) } }
    result.exceptionOrNull()?.let { if (it is CancellationException) throw it }
    return result.getOrNull()
}

/** The dates for a month grid, padded with leading/trailing days from adjacent months so the
 * grid is always a whole number of weeks starting on firstDayOfWeek. */
internal fun monthGridDates(month: YearMonth, firstDayOfWeek: DayOfWeek): List<LocalDate> {
    val firstOfMonth = month.atDay(1)
    val leadingDays = (firstOfMonth.dayOfWeek.value - firstDayOfWeek.value + 7) % 7
    val gridStart = firstOfMonth.minusDays(leadingDays.toLong())
    val totalCells = ((month.lengthOfMonth() + leadingDays + 6) / 7) * 7
    return (0 until totalCells).map { gridStart.plusDays(it.toLong()) }
}

/** Every milestone across projectId: a month grid (milestone/created/updated days marked) above
 * a chronological list, the project-level view MILESTONE_IDEA.md calls "the Calendar". The list
 * lands scrolled to today by default; tapping a day in the grid swaps it for that day's detail
 * (milestones due, cards created/updated) instead, since that's information the flat list -- Milestone
 * only -- doesn't otherwise show. */
@OptIn(ExperimentalMaterial3Api::class, ExperimentalFoundationApi::class)
@Composable
fun CalendarScreen(
    projectId: String,
    refreshKey: Any,
    onNavigateToCard: (cardId: String, title: String) -> Unit,
    onBack: () -> Unit,
    // Non-null only when reached from a specific card's Tools dashboard (see MainActivity's
    // .../cards/{cardId}/calendar route) -- the project-level Calendar entry point has no single
    // card to attach a new milestone to, so it leaves this null and gets no FAB.
    onAddMilestone: (() -> Unit)? = null,
    onEditMilestone: (HolderMilestone) -> Unit = {},
    // The pencil: write a card dated the selected day, or today.
    onWriteCard: (LocalDate) -> Unit = {},
) {
    val today = LocalDate.now(CALENDAR_ZONE)
    val context = LocalContext.current
    var state by remember(projectId) { mutableStateOf<LoadState<List<HolderMilestone>>>(LoadState.Loading) }
    // Only the cards made and changed in the weeks the grid shows, and on the selected day, not
    // the whole project's (issue #720).
    var gridCards by remember(projectId) { mutableStateOf<HolderCalendarCards?>(null) }
    var dayCards by remember(projectId) { mutableStateOf<Pair<LocalDate, LoadState<HolderCalendarCards>>?>(null) }
    var visibleMonth by remember(projectId) { mutableStateOf(YearMonth.from(today)) }
    var selectedDay by remember(projectId) { mutableStateOf<LocalDate?>(null) }
    var menuOpenFor by remember { mutableStateOf<String?>(null) }
    var pendingRemove by remember { mutableStateOf<HolderMilestone?>(null) }
    var isSubmitting by remember { mutableStateOf(false) }
    val listState = rememberLazyListState()
    val scope = rememberCoroutineScope()

    suspend fun refresh() {
        state = runCatching {
            withContext(Dispatchers.IO) {
                val now = System.currentTimeMillis() / 1000
                HolderNative.listMilestonesInRange(
                    projectId,
                    now - YEARS_BACK * 365 * 24 * 60 * 60,
                    now + YEARS_FORWARD * 365 * 24 * 60 * 60,
                )
            }
        }.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
    }

    LaunchedEffect(projectId, refreshKey) { refresh() }
    // A week either side of the month covers the days the grid pads it with.
    LaunchedEffect(projectId, refreshKey, visibleMonth) {
        gridCards = loadCalendarCards(projectId, visibleMonth.atDay(1).minusDays(7), visibleMonth.atEndOfMonth().plusDays(7))
    }
    LaunchedEffect(projectId, refreshKey, selectedDay) {
        val day = selectedDay ?: return@LaunchedEffect
        // Kept while the same day reloads; a new day starts as loading.
        if (dayCards?.first != day) dayCards = day to LoadState.Loading
        val result = runCatching { withContext(Dispatchers.IO) { HolderNative.calendarCards(projectId, day, day) } }
        result.exceptionOrNull()?.let { if (it is CancellationException) throw it }
        dayCards = day to result.fold(
            onSuccess = { LoadState.Success(it) },
            onFailure = { LoadState.Error(it.message ?: it::class.java.simpleName) },
        )
    }

    fun remove(milestone: HolderMilestone) {
        if (isSubmitting) return
        isSubmitting = true
        pendingRemove = null
        scope.launch {
            runCatching {
                withContext(Dispatchers.IO) {
                    HolderNative.removeCardMilestone(projectId, milestone.cardId, milestone.milestoneId)
                }
            }
            isSubmitting = false
            refresh()
        }
    }

    val milestones = (state as? LoadState.Success)?.value ?: emptyList()
    val activity = calendarDayActivity(
        milestones,
        gridCards?.let { (it.created + it.updated).distinctBy { card -> card.cardId } }.orEmpty(),
    )
    val (milestoneDays, createdDays, updatedDays) = activity

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Calendar") },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
                // + adds one of these (a milestone on this card); the corner is the pencil.
                actions = {
                    onAddMilestone?.let { addMilestone ->
                        IconButton(onClick = addMilestone) {
                            Icon(Icons.Filled.Add, contentDescription = "Add milestone")
                        }
                    }
                },
            )
        },
        floatingActionButton = {
            val day = selectedDay ?: today
            FloatingActionButton(onClick = { onWriteCard(day) }) {
                Icon(
                    Icons.Filled.Edit,
                    contentDescription = "Write a card for ${day.format(DateTimeFormatter.ofLocalizedDate(FormatStyle.LONG))}",
                )
            }
        },
    ) { innerPadding ->
        // A phone on its side has less height than the month grid needs, so stacking the day's
        // list under it left that list no room at all: side by side there instead.
        BoxWithConstraints(modifier = Modifier.fillMaxSize().padding(innerPadding)) {
            val grid = @Composable {
                MonthGrid(
                    month = visibleMonth,
                    today = today,
                    selectedDay = selectedDay,
                    milestoneDays = milestoneDays,
                    createdDays = createdDays,
                    updatedDays = updatedDays,
                    onPreviousMonth = { visibleMonth = visibleMonth.minusMonths(1) },
                    onNextMonth = { visibleMonth = visibleMonth.plusMonths(1) },
                    onToday = { visibleMonth = YearMonth.from(today) },
                    onDayClick = { date -> selectedDay = if (selectedDay == date) null else date },
                )
            }
            val details: @Composable ColumnScope.() -> Unit = {
                val selected = selectedDay
                if (selected != null) {
                    DayDetailPanel(
                        date = selected,
                        milestones = milestones.filter { it.startDay() == selected },
                        cards = dayCards?.takeIf { it.first == selected }?.second ?: LoadState.Loading,
                        menuOpenFor = menuOpenFor,
                        onDismiss = { selectedDay = null },
                        onNavigateToCard = onNavigateToCard,
                        onLongClickMilestone = { menuOpenFor = it },
                        onDismissMenu = { menuOpenFor = null },
                        onAddToCalendar = {
                            menuOpenFor = null
                            addMilestoneToDeviceCalendar(context, it)
                        },
                        onEditMilestone = {
                            menuOpenFor = null
                            onEditMilestone(it)
                        },
                        onRemoveRequested = {
                            menuOpenFor = null
                            pendingRemove = it
                        },
                        modifier = Modifier.weight(1f),
                    )
                } else {
                    when (val loaded = state) {
                        is LoadState.Loading -> CenteredMessage(Modifier.weight(1f)) { CircularProgressIndicator() }
                        is LoadState.Error -> CenteredMessage(Modifier.weight(1f)) {
                            Text("Failed to load milestones: ${loaded.message}")
                        }
                        is LoadState.Success -> {
                            if (loaded.value.isEmpty()) {
                                CenteredMessage(Modifier.weight(1f)) { Text("No milestones yet") }
                            } else {
                                val grouped = loaded.value
                                    .groupBy { it.startDay() }
                                    .toSortedMap()
                                var scrollTarget = 0
                                var flatIndex = 0
                                for ((date, dayMilestones) in grouped) {
                                    if (scrollTarget == 0 && !date.isBefore(today)) {
                                        scrollTarget = flatIndex
                                    }
                                    flatIndex += 1 + dayMilestones.size
                                }

                                LaunchedEffect(grouped.keys) {
                                    listState.animateScrollToItem(scrollTarget)
                                }

                                LazyColumn(state = listState, modifier = Modifier.weight(1f)) {
                                    grouped.forEach { (date, dayMilestones) ->
                                        item { DayHeader(date, today) }
                                        items(dayMilestones, key = { it.milestoneId }) { milestone ->
                                            MilestoneRow(
                                                milestone = milestone,
                                                expanded = menuOpenFor == milestone.milestoneId,
                                                onClick = {
                                                    onNavigateToCard(milestone.cardId, milestone.cardTitle ?: "")
                                                },
                                                onLongClick = { menuOpenFor = milestone.milestoneId },
                                                onDismissMenu = { menuOpenFor = null },
                                                onAddToCalendar = {
                                                    menuOpenFor = null
                                                    addMilestoneToDeviceCalendar(context, milestone)
                                                },
                                                onEditRequested = {
                                                    menuOpenFor = null
                                                    onEditMilestone(milestone)
                                                },
                                                onRemoveRequested = {
                                                    menuOpenFor = null
                                                    pendingRemove = milestone
                                                },
                                            )
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            if (maxWidth > maxHeight) {
                Row(modifier = Modifier.fillMaxSize()) {
                    Column(modifier = Modifier.weight(1f).fillMaxHeight().verticalScroll(rememberScrollState())) {
                        grid()
                    }
                    VerticalDivider()
                    Column(modifier = Modifier.weight(1f).fillMaxHeight()) { details() }
                }
            } else {
                Column(modifier = Modifier.fillMaxSize()) {
                    grid()
                    HorizontalDivider()
                    details()
                }
            }
        }
    }

    pendingRemove?.let { milestone ->
        AlertDialog(
            onDismissRequest = { pendingRemove = null },
            title = { Text("Remove this milestone?") },
            confirmButton = {
                TextButton(onClick = { remove(milestone) }) { Text("Remove") }
            },
            dismissButton = {
                TextButton(onClick = { pendingRemove = null }) { Text("Cancel") }
            },
        )
    }
}

@Composable
private fun MonthGrid(
    month: YearMonth,
    today: LocalDate,
    selectedDay: LocalDate?,
    milestoneDays: Set<LocalDate>,
    createdDays: Set<LocalDate>,
    updatedDays: Set<LocalDate>,
    onPreviousMonth: () -> Unit,
    onNextMonth: () -> Unit,
    onToday: () -> Unit,
    onDayClick: (LocalDate) -> Unit,
) {
    Column(modifier = Modifier.fillMaxWidth()) {
        Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
            IconButton(onClick = onPreviousMonth) {
                Icon(Icons.AutoMirrored.Filled.KeyboardArrowLeft, contentDescription = "Previous month")
            }
            Text(
                MONTH_YEAR_FORMAT.format(month),
                style = MaterialTheme.typography.titleMedium,
                textAlign = TextAlign.Center,
                modifier = Modifier.weight(1f),
            )
            IconButton(onClick = onNextMonth) {
                Icon(Icons.AutoMirrored.Filled.KeyboardArrowRight, contentDescription = "Next month")
            }
            TextButton(onClick = onToday) { Text("Today") }
        }

        val firstDayOfWeek = WeekFields.of(Locale.getDefault()).firstDayOfWeek
        Row(modifier = Modifier.fillMaxWidth()) {
            repeat(7) { offset ->
                val dow: DayOfWeek = firstDayOfWeek.plus(offset.toLong())
                Text(
                    dow.getDisplayName(TextStyle.NARROW, Locale.getDefault()),
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.weight(1f),
                )
            }
        }

        val gridDates = monthGridDates(month, firstDayOfWeek)
        for (weekStart in gridDates.indices step 7) {
            Row(modifier = Modifier.fillMaxWidth()) {
                for (offset in 0 until 7) {
                    val date = gridDates[weekStart + offset]
                    DayCell(
                        date = date,
                        inCurrentMonth = YearMonth.from(date) == month,
                        isToday = date == today,
                        isSelected = date == selectedDay,
                        hasMilestone = date in milestoneDays,
                        hasCreated = date in createdDays,
                        hasUpdated = date in updatedDays,
                        onClick = { onDayClick(date) },
                        modifier = Modifier.weight(1f),
                    )
                }
            }
        }
    }
}

@Composable
private fun DayCell(
    date: LocalDate,
    inCurrentMonth: Boolean,
    isToday: Boolean,
    isSelected: Boolean,
    hasMilestone: Boolean,
    hasCreated: Boolean,
    hasUpdated: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = modifier
            .aspectRatio(1f)
            .clickable(enabled = inCurrentMonth, onClick = onClick)
            .padding(2.dp),
    ) {
        Box(
            contentAlignment = Alignment.Center,
            modifier = Modifier
                .size(28.dp)
                .then(
                    if (isSelected) {
                        Modifier.background(MaterialTheme.colorScheme.primaryContainer, CircleShape)
                    } else {
                        Modifier
                    }
                ),
        ) {
            Text(
                date.dayOfMonth.toString(),
                style = MaterialTheme.typography.bodyMedium,
                fontWeight = if (isToday) FontWeight.Bold else FontWeight.Normal,
                color = when {
                    !inCurrentMonth -> MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.35f)
                    isSelected -> MaterialTheme.colorScheme.onPrimaryContainer
                    isToday -> MaterialTheme.colorScheme.primary
                    else -> MaterialTheme.colorScheme.onSurface
                },
            )
        }
        Row(horizontalArrangement = Arrangement.spacedBy(2.dp), modifier = Modifier.height(6.dp)) {
            // Order follows significance: a milestone matters more than a card merely having
            // been touched, and creating a card is more notable than editing one.
            if (hasMilestone) Dot(MaterialTheme.colorScheme.tertiary)
            if (hasCreated) Dot(MaterialTheme.colorScheme.primary)
            if (hasUpdated) Dot(MaterialTheme.colorScheme.secondary)
        }
    }
}

@Composable
private fun Dot(color: Color) {
    Box(modifier = Modifier.size(4.dp).background(color, CircleShape))
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun DayDetailPanel(
    date: LocalDate,
    milestones: List<HolderMilestone>,
    cards: LoadState<HolderCalendarCards>,
    menuOpenFor: String?,
    onDismiss: () -> Unit,
    onNavigateToCard: (cardId: String, title: String) -> Unit,
    onLongClickMilestone: (String) -> Unit,
    onDismissMenu: () -> Unit,
    onAddToCalendar: (HolderMilestone) -> Unit,
    onEditMilestone: (HolderMilestone) -> Unit,
    onRemoveRequested: (HolderMilestone) -> Unit,
    modifier: Modifier = Modifier,
) {
    Column(modifier = modifier.fillMaxSize()) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            modifier = Modifier.fillMaxWidth().padding(start = 16.dp),
        ) {
            Text(
                DAY_HEADER_FORMAT.format(date),
                style = MaterialTheme.typography.titleMedium,
                modifier = Modifier.weight(1f),
            )
            TextButton(onClick = onDismiss) { Text("Show all") }
        }

        val loaded = (cards as? LoadState.Success)?.value
        val createdCards = loaded?.created.orEmpty()
        val updatedCards = loaded?.updated.orEmpty()
        // "Nothing" only once the day's cards have loaded and there really are none.
        if (milestones.isEmpty() && loaded != null && createdCards.isEmpty() && updatedCards.isEmpty()) {
            CenteredMessage(Modifier.weight(1f)) { Text("Nothing on this day") }
        } else if (milestones.isEmpty() && cards is LoadState.Loading) {
            CenteredMessage(Modifier.weight(1f)) { CircularProgressIndicator() }
        } else if (milestones.isEmpty() && cards is LoadState.Error) {
            CenteredMessage(Modifier.weight(1f)) { Text("Couldn't load this day's cards") }
        } else {
            LazyColumn(modifier = Modifier.weight(1f)) {
                if (milestones.isNotEmpty()) {
                    item { CalendarSectionHeader("Milestones") }
                    items(milestones, key = { "m:${it.milestoneId}" }) { milestone ->
                        MilestoneRow(
                            milestone = milestone,
                            expanded = menuOpenFor == milestone.milestoneId,
                            onClick = { onNavigateToCard(milestone.cardId, milestone.cardTitle ?: "") },
                            onLongClick = { onLongClickMilestone(milestone.milestoneId) },
                            onDismissMenu = onDismissMenu,
                            onAddToCalendar = { onAddToCalendar(milestone) },
                            onEditRequested = { onEditMilestone(milestone) },
                            onRemoveRequested = { onRemoveRequested(milestone) },
                        )
                    }
                }
                when (cards) {
                    is LoadState.Loading -> item {
                        Box(Modifier.fillMaxWidth().padding(16.dp), contentAlignment = Alignment.Center) {
                            CircularProgressIndicator(Modifier.size(24.dp))
                        }
                    }
                    is LoadState.Error -> item {
                        Text(
                            "Couldn't load this day's cards",
                            color = MaterialTheme.colorScheme.error,
                            modifier = Modifier.padding(16.dp),
                        )
                    }
                    is LoadState.Success -> Unit
                }
                if (createdCards.isNotEmpty()) {
                    item { CalendarSectionHeader("Created") }
                    items(createdCards, key = { "c:${it.cardId}" }) { card ->
                        CardActivityRow(card.title) { onNavigateToCard(card.cardId, card.title) }
                    }
                }
                if (updatedCards.isNotEmpty()) {
                    item { CalendarSectionHeader("Updated") }
                    items(updatedCards, key = { "u:${it.cardId}" }) { card ->
                        CardActivityRow(card.title) { onNavigateToCard(card.cardId, card.title) }
                    }
                }
            }
        }
    }
}

@Composable
private fun CalendarSectionHeader(title: String) {
    Column(modifier = Modifier.padding(start = 16.dp, top = 12.dp, end = 16.dp, bottom = 4.dp)) {
        Text(title, style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
    }
}

@Composable
private fun CardActivityRow(title: String, onClick: () -> Unit) {
    ListItem(
        content = { Text(title) },
        modifier = Modifier.clickable(onClick = onClick),
    )
}

@Composable
private fun DayHeader(date: LocalDate, today: LocalDate) {
    Column(modifier = Modifier.padding(start = 16.dp, top = 12.dp, end = 16.dp, bottom = 4.dp)) {
        Text(
            if (date == today) "Today · ${DAY_HEADER_FORMAT.format(date)}" else DAY_HEADER_FORMAT.format(date),
            style = MaterialTheme.typography.labelLarge,
            color = MaterialTheme.colorScheme.primary,
        )
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun MilestoneRow(
    milestone: HolderMilestone,
    expanded: Boolean,
    onClick: () -> Unit,
    onLongClick: () -> Unit,
    onDismissMenu: () -> Unit,
    onAddToCalendar: () -> Unit,
    onEditRequested: () -> Unit,
    onRemoveRequested: () -> Unit,
) {
    Box {
        ListItem(
            content = { Text(milestone.cardTitle?.ifEmpty { "Untitled card" } ?: "Untitled card") },
            supportingContent = { Text(milestoneSupportingText(milestone)) },
            modifier = Modifier.combinedClickable(onClick = onClick, onLongClick = onLongClick),
        )
        DropdownMenu(expanded = expanded, onDismissRequest = onDismissMenu) {
            DropdownMenuItem(text = { Text("Add to calendar") }, onClick = onAddToCalendar)
            DropdownMenuItem(text = { Text("Edit") }, onClick = onEditRequested)
            DropdownMenuItem(text = { Text("Remove") }, onClick = onRemoveRequested)
        }
    }
}

/** Hands a milestone off to whatever calendar app is installed via ACTION_INSERT -- Android's
 * no-permission-needed contract for "let the user's own calendar app finish the save" (Level 1
 * of the calendar plan). Silently no-ops if no
 * calendar app can handle the intent, matching this codebase's convention for other
 * external-app hand-offs (e.g. [team.holder.android.ui.OpenUrl]). */
private fun addMilestoneToDeviceCalendar(context: Context, milestone: HolderMilestone) {
    val title = milestone.cardTitle?.takeIf { it.isNotBlank() } ?: "Untitled card"
    val eventTitle = milestone.displayKind?.let { "$it: $title" } ?: title
    val endAt = milestone.endAt ?: (milestone.startAt + if (milestone.allDay) 86400 else 3600)
    runCatching {
        context.startActivity(
            Intent(Intent.ACTION_INSERT, CalendarContract.Events.CONTENT_URI).apply {
                putExtra(CalendarContract.Events.TITLE, eventTitle)
                milestone.description?.takeIf { it.isNotBlank() }?.let {
                    putExtra(CalendarContract.Events.DESCRIPTION, it)
                }
                putExtra(CalendarContract.EXTRA_EVENT_BEGIN_TIME, milestone.startAt * 1000)
                putExtra(CalendarContract.EXTRA_EVENT_END_TIME, endAt * 1000)
                putExtra(CalendarContract.Events.ALL_DAY, milestone.allDay)
            },
        )
    }
}

/** "Renewal · 09:30 · Car insurance renewal" -- kind, then time (omitted for an all-day
 * milestone), then description, only the parts that are actually set. */
private fun milestoneSupportingText(milestone: HolderMilestone): String {
    val parts = mutableListOf<String>()
    milestone.displayKind?.let { parts.add(it) }
    if (!milestone.allDay) {
        parts.add(MILESTONE_TIME_FORMAT.format(Instant.ofEpochSecond(milestone.startAt)))
    }
    milestone.description?.takeIf { it.isNotBlank() }?.let { parts.add(it) }
    return if (parts.isEmpty()) "Milestone" else parts.joinToString(" · ")
}
