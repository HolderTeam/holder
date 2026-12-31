// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

enum class ListIdentityMilestonesRole(val value: String) {
    ANY("any"),
    PARTICIPANT("participant"),
    RESPONSIBLE("responsible"),
    PROMISED_TO("promised_to"),
}

enum class ListIdentityMilestonesOutcome(val value: String) {
    ANY("any"),
    OUTSTANDING("outstanding"),
    COMPLETED("completed"),
    CANCELLED("cancelled"),
    SKIPPED("skipped"),
}

/** A participant has no implied obligation. A responsible person owes the action to the person promised_to. */
enum class MilestonePersonRole(val value: String) {
    PARTICIPANT("participant"),
    RESPONSIBLE("responsible"),
    PROMISED_TO("promised_to"),
}

/** Outstanding until explicitly completed, cancelled or skipped. Only outstanding milestones remain open. */
enum class MilestoneResolutionOutcome(val value: String) {
    OUTSTANDING("outstanding"),
    COMPLETED("completed"),
    CANCELLED("cancelled"),
    SKIPPED("skipped"),
}

/** One of a milestone's dates: a role and exactly one of a day or an instant. */
data class MilestoneDate(
    /** What the date is for. */
    val role: String,
    /** The calendar day; present when the date is a day. */
    val date: String? = null,
    /** The instant; present when the date is an instant. */
    val datetime: String? = null,
)

/** One person's role on this particular milestone. */
data class MilestonePerson(
    /** A person in the card's project. A name alone cannot identify them. */
    val identityId: String,
    /** A participant has no implied obligation. A responsible person owes the action to the person promised_to. */
    val role: MilestonePersonRole,
)

/** The current outcome recorded by the user. It neither requires nor supplies a date. */
data class MilestoneResolution(
    /** Outstanding until explicitly completed, cancelled or skipped. Only outstanding milestones remain open. */
    val outcome: MilestoneResolutionOutcome,
)

/** A milestone on a card: its dates, which may repeat a role or be none, and what it is. */
data class Milestone(
    /** The milestone's ID. */
    val milestoneId: String,
    /** The project of the card the milestone is on. */
    val projectId: String,
    /** The card the milestone is on. */
    val cardId: String,
    /** The milestone's dates, in the order they were given. */
    val dates: List<MilestoneDate>,
    /** What kind of milestone it is; null when it has none. */
    val kind: String? = null,
    /** A note on the milestone; null when it has none. */
    val description: String? = null,
    /** When the milestone was made. */
    val createdAt: Long,
    /** When the milestone was last changed. */
    val updatedAt: Long,
    /** People in recorded order. Each person and role pair can appear once. Roles do not imply completion. */
    val people: List<MilestonePerson>,
    /** The recorded outcome, independent of every date, including occurred and resolved. */
    val resolution: MilestoneResolution,
)

/** A milestone on a calendar, with the title of its card. */
data class CalendarMilestone(
    /** The milestone's ID. */
    val milestoneId: String,
    /** The project of the card the milestone is on. */
    val projectId: String,
    /** The card the milestone is on. */
    val cardId: String,
    /** The milestone's dates, in the order they were given. */
    val dates: List<MilestoneDate>,
    /** What kind of milestone it is; null when it has none. */
    val kind: String? = null,
    /** A note on the milestone; null when it has none. */
    val description: String? = null,
    /** When the milestone was made. */
    val createdAt: Long,
    /** When the milestone was last changed. */
    val updatedAt: Long,
    /** People in recorded order. Each person and role pair can appear once. Roles do not imply completion. */
    val people: List<MilestonePerson>,
    /** The recorded outcome, independent of every date, including occurred and resolved. */
    val resolution: MilestoneResolution,
    /** The title of the card the milestone is on. */
    val cardTitle: String,
)

/** What happens in a project over a window of time: its milestones, and the cards made and changed. */
data class Calendar(
    /** The milestones with a date in the window, as a day in its days or an instant in its instants, each once, by when they were made and then by ID. */
    val milestones: List<CalendarMilestone>,
    /** The live cards made in the window, without AI cards and threads, by when they were made and then by ID. */
    val createdCards: List<CardMetadata>,
    /** The live cards last changed in the window, other than by being made, without AI cards and threads, by when and then by ID. */
    val updatedCards: List<CardMetadata>,
)

/** A milestone to put on a card. */
data class NewMilestone(
    /** The milestone's dates, in order; empty for a milestone without a date. */
    val dates: List<MilestoneDate>,
    /** What kind of milestone it is; null or omitted for none. */
    val kind: String? = null,
    /** A note on the milestone; null or omitted for none. */
    val description: String? = null,
    /** People and their roles. Omit for none. */
    val people: List<MilestonePerson>? = null,
    /** Omit for an outstanding milestone. */
    val resolution: MilestoneResolution? = null,
)

/** A change to a milestone. Each field left out keeps its value. */
data class MilestoneUpdate(
    /** The milestone's new dates, replacing all of them; empty for none. */
    val dates: List<MilestoneDate>? = null,
    /** What kind of milestone it is; null for none. */
    val kind: Change<String> = Change.Keep,
    /** A note on the milestone; null for none. */
    val description: Change<String> = Change.Keep,
    /** Replace the people and roles. An empty list clears them. Omit to keep them. */
    val people: List<MilestonePerson>? = null,
    /** Record or correct the outcome. Set outstanding to reopen. Omit to keep it. */
    val resolution: MilestoneResolution? = null,
)

/** The milestones operations of core's C API. Each fails with a [ContractException]. */
object Milestones {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * List a card's milestones.
     * By when they were made, then by ID. A card in the trash or in another project is not found.
     */
    external fun listCardMilestones(
        contextHandle: Long,
        projectId: String,
        cardId: String,
    ): List<Milestone>

    /**
     * Put a milestone on a card.
     * The milestone gets a new ID. Each date must be a real day or instant. Use a person from the card's project
     * for each role. Repeating a person and role pair is invalid. A card in the trash or a card or person in
     * another project is not found.
     */
    external fun addCardMilestone(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        milestone: NewMilestone,
    ): Milestone

    /**
     * Change a milestone.
     * Each field left out keeps its value, and an update that changes nothing writes nothing. Each date must be a
     * real day or instant. Supplied people must exist in the card's project. Supply the full list of roles to
     * correct them. A card in the trash or in another project is not found, and neither is a milestone that is
     * not on the card.
     */
    external fun updateCardMilestone(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        milestoneId: String,
        update: MilestoneUpdate,
    ): Milestone

    /**
     * Take a milestone off a card.
     * Returns the card's remaining milestones, as list_card_milestones lists them. A card without the milestone is
     * left as it is. A card in the trash or in another project is not found.
     */
    external fun removeCardMilestone(
        contextHandle: Long,
        projectId: String,
        cardId: String,
        milestoneId: String,
    ): List<Milestone>

    /**
     * List a person's milestones on live cards in this project, including undated commitments.
     * Use responsible for what this person owes and promised_to for what they are waiting for.
     * A counterpart must have the opposite role, or also be a participant for a participant search.
     * Participation alone implies no promise. Both people must exist in the project.
     *
     * A date filter requires a matching date. Use day or instant bounds, never both. Either end may be
     * open. A search by day leaves out dates with a time, and a search by instant leaves out dates without one.
     * To find the latest of all, such as when two people last met, do both searches and compare.
     * With bounds, order by the latest matching value first, otherwise by newest creation first.
     * Break ties by milestone ID ascending. Each milestone appears once with all dates, roles and source IDs.
     * Use occurred for recorded events. Neither a planned date nor a resolution proves an event happened.
     */
    external fun listIdentityMilestones(
        contextHandle: Long,
        projectId: String,
        identityId: String,
        role: ListIdentityMilestonesRole = ListIdentityMilestonesRole.ANY,
        counterpartId: String? = null,
        outcome: ListIdentityMilestonesOutcome = ListIdentityMilestonesOutcome.ANY,
        kind: String? = null,
        dateRole: String? = null,
        firstDay: String? = null,
        lastDay: String? = null,
        firstInstant: Long? = null,
        lastInstant: Long? = null,
        limit: Int = 100,
        cursor: String? = null,
    ): Page<Milestone>

    /**
     * List a project's milestones with a day in a range.
     * The range holds first_day, last_day and the days between; it is empty when first_day is after last_day. A
     * milestone is listed once, by its first day in the range and then by ID. Milestones on cards in the trash are
     * left out.
     */
    external fun listMilestonesByDay(
        contextHandle: Long,
        projectId: String,
        firstDay: String,
        lastDay: String,
        role: String? = null,
    ): List<Milestone>

    /**
     * List a project's milestones with an instant in a range.
     * The range holds first_instant, last_instant and the instants between; it is empty when first_instant is after
     * last_instant. A milestone is listed once, by its first instant in the range and then by ID. Milestones on cards
     * in the trash are left out.
     */
    external fun listMilestonesByInstant(
        contextHandle: Long,
        projectId: String,
        firstInstant: Long,
        lastInstant: Long,
        role: String? = null,
    ): List<Milestone>

    /**
     * What happens in a project over a window of days in a time zone.
     * The window runs from the start of first_day to the end of last_day in the zone, so it is empty when first_day is
     * after last_day. A milestone is in it when one of its days is in the days, or one of its instants falls in the
     * window; a day has no time zone, so it is compared with the days, never turned into an instant. Cards are made and
     * changed at instants. Core works out the window's instants from the zone, across daylight-saving changes, so every
     * client gets the same answer. An unknown zone is an invalid argument. With include_cards false, created_cards and
     * updated_cards are empty, for a client that wants only the milestones over a long window.
     */
    external fun getCalendar(
        contextHandle: Long,
        projectId: String,
        firstDay: String,
        lastDay: String,
        timeZone: String? = null,
        includeCards: Boolean = true,
    ): Calendar
}
