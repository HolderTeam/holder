// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

enum class GetMyCommitAuthorPreview(val value: String) {
    CURRENT("current"),
    AUTOMATIC("automatic"),
    ANONYMOUS("anonymous"),
    GIT("git"),
    GITHUB("github"),
    PSEUDONYM("pseudonym"),
}

enum class ListClaimsObjectType(val value: String) {
    IDENTITY("identity"),
    CARD("card"),
    RESOURCE("resource"),
    CLAIM("claim"),
}

enum class ListClaimsScope(val value: String) {
    ABOUT("about"),
    INCOMING("incoming"),
    RELATIONSHIPS("relationships"),
}

enum class ListResourceAttributionsRole(val value: String) {
    CREATOR("creator"),
    SENDER("sender"),
    RECIPIENT("recipient"),
    DEPICTED_PERSON("depicted_person"),
}

enum class ListIdentityAttributionsRole(val value: String) {
    CREATOR("creator"),
    SENDER("sender"),
    RECIPIENT("recipient"),
    DEPICTED_PERSON("depicted_person"),
}

/** The selected or previewed policy. Automatic follows the host account then Git settings. */
enum class MyCommitAuthorMode(val value: String) {
    AUTOMATIC("automatic"),
    ANONYMOUS("anonymous"),
    GIT("git"),
    GITHUB("github"),
    CUSTOM("custom"),
    PSEUDONYM("pseudonym"),
}

/** Why this pair was selected. Unavailable and invalid use Holder's anonymous fallback. */
enum class MyCommitAuthorSource(val value: String) {
    HOST("host"),
    GIT("git"),
    GITHUB("github"),
    CUSTOM("custom"),
    PSEUDONYM("pseudonym"),
    ANONYMOUS("anonymous"),
    UNAVAILABLE("unavailable"),
    INVALID("invalid"),
}

/** The kind of object being referenced. */
enum class ClaimReferenceObjectType(val value: String) {
    IDENTITY("identity"),
    CARD("card"),
    RESOURCE("resource"),
    CLAIM("claim"),
}

/** Selects a text value. */
enum class ClaimTextKind(val value: String) {
    TEXT("text"),
}

/** Selects an account value. */
enum class ClaimAccountKind(val value: String) {
    ACCOUNT("account"),
}

/** Whether the service assigned a stable account ID or only a login is known. */
enum class ClaimAccountIdentifierType(val value: String) {
    ID("id"),
    LOGIN("login"),
}

/** Selects a reference value. */
enum class ClaimRelationshipKind(val value: String) {
    REFERENCE("reference"),
}

/** Selects a period with a known start. */
enum class ClaimFromKind(val value: String) {
    FROM("from"),
}

/** Selects a period with only a known end. */
enum class ClaimUntilKind(val value: String) {
    UNTIL("until"),
}

/** Fallback and invalid authors are never assigned to people. Ambiguous means competing claims. */
enum class GitContributorState(val value: String) {
    RESOLVED("resolved"),
    AMBIGUOUS("ambiguous"),
    UNKNOWN("unknown"),
    FALLBACK("fallback"),
    INVALID("invalid"),
}

/** Resolved only for exactly one distinct Identity with applicable claims. */
enum class GitAuthorResolutionState(val value: String) {
    RESOLVED("resolved"),
    AMBIGUOUS("ambiguous"),
    UNKNOWN("unknown"),
}

/** Why this author was resolved or left unresolved. */
enum class GitAuthorResolutionReason(val value: String) {
    EXACT_AUTHOR("exact_author"),
    COMPETING_IDENTITIES("competing_identities"),
    NO_MATCHING_CLAIM("no_matching_claim"),
    HOLDER_FALLBACK("holder_fallback"),
    INVALID_AUTHOR("invalid_author"),
}

/** Only a confirmed pair connects records. Active confirmations and declines together mean disputed. */
enum class IdentityMatchState(val value: String) {
    PROPOSED("proposed"),
    CONFIRMED("confirmed"),
    DECLINED("declined"),
    DISPUTED("disputed"),
}

/** Git and GitHub pin the previewed pair. Any later mismatch gives anonymous credit. */
enum class MyCommitAuthorChoiceMode(val value: String) {
    AUTOMATIC("automatic"),
    ANONYMOUS("anonymous"),
    GIT("git"),
    GITHUB("github"),
    CUSTOM("custom"),
    PSEUDONYM("pseudonym"),
}

/** Correct and withdraw operate on one pair and require previous_claim_id. */
enum class GitAuthorReviewAction(val value: String) {
    LINK("link"),
    CORRECT("correct"),
    WITHDRAW("withdraw"),
}

/** Confirm or decline the proposed association. */
enum class IdentityMatchReviewDecision(val value: String) {
    CONFIRM("confirm"),
    DECLINE("decline"),
}

/** This person's role on this Resource. */
enum class NewResourceAttributionRole(val value: String) {
    CREATOR("creator"),
    SENDER("sender"),
    RECIPIENT("recipient"),
    DEPICTED_PERSON("depicted_person"),
}

sealed interface ClaimValue

sealed interface ClaimValidity

/** The owner's private choice in this project. It grants no access and proves no authorship. */
data class MyIdentity(
    /** The project in which the person was chosen. */
    val projectId: String,
    /** The saved person, even before their record arrives on this device. Null means no choice. */
    val identityId: String? = null,
    /** True when the chosen person is present here and can be cited in a claim. */
    val available: Boolean,
)

/** The Git author and committer for the next Holder save on this device, or a preview. */
data class MyCommitAuthor(
    /** The project whose local Git checkout supplied the settings. */
    val projectId: String,
    /** Current private preference revision. Null until the first choice, even for previews. */
    val revision: String? = null,
    /** The selected or previewed policy. Automatic follows the host account then Git settings. */
    val mode: MyCommitAuthorMode,
    /** Why this pair was selected. Unavailable and invalid use Holder's anonymous fallback. */
    val source: MyCommitAuthorSource,
    /** Name visible to everyone with Git history, even for encrypted projects. */
    val name: String,
    /** Address visible alongside the name. A no-reply address can identify an account. */
    val email: String,
)

/** A person a project refers to, whether or not they use Holder. */
data class Identity(
    /** The project that owns this Identity and scopes its references. */
    val projectId: String,
    /** The person's ID, unchanged by a change of name, address or account. */
    val identityId: String,
    /** When the project created this record. */
    val createdAt: Long,
    /** The chosen known_as claim for this person, or null if none is chosen. Other names are aliases. */
    val preferredNameClaimId: String? = null,
)

/** The best matching live name or alias, with its original spelling. */
data class IdentityNameMatch(
    /** Open this claim to see the evidence for the name. */
    val claimId: String,
    /** The spelling as recorded. */
    val name: String,
    /** Whether this is the selected name claim. */
    val preferred: Boolean,
    /** True if matching required ignoring Latin accents or treating straight and curly apostrophes alike. */
    val spellingVariant: Boolean,
)

/** One matching live card explicitly linked to this person. */
data class IdentityCardMatch(
    /** Open this card in the searched project. */
    val cardId: String,
    /** The card title. */
    val title: String,
    /** Matching text from the title, body or tags, with matches in square brackets. */
    val excerpt: String,
    /** Up to three recorded link kinds, in lexical order. A mention alone says nothing about expertise. */
    val roles: List<String>,
    /** How many roles the person has on this card, including any omitted above. */
    val roleCount: Long,
    /** True for a phrase match. False when all the words occur on this card in any order. */
    val phraseMatch: Boolean,
)

/** One person and the reasons they matched, even when someone else shares their name. */
data class IdentitySearchHit(
    /** Use this ID for the person and their backlinks. */
    val identityId: String,
    /** The selected live spelling, or null if none is available. */
    val preferredName: String? = null,
    /** The highest-ranked matching name, breaking ties by folded spelling then claim ID, or null for a card-only match. */
    val matchedName: IdentityNameMatch? = null,
    /** Up to three matching cards by relevance, breaking ties by card ID. */
    val cards: List<IdentityCardMatch>,
    /** The total number of distinct live cards matching this query for this person. */
    val matchingCardCount: Long,
)

/** One live card link, including the recorded reason for showing the card. */
data class BriefingCard(
    /** Open this card in the briefing's project. */
    val cardId: String,
    /** The card title. */
    val title: String,
    /** The link kind as recorded, such as mentions or authored_by. */
    val role: String,
    /** When the card changed. This says nothing about when the people met. */
    val updatedAt: Long,
)

/** One unwithdrawn assertion about a person and a Resource, including correspondence. */
data class BriefingResource(
    /** Open this Resource in the briefing's project. */
    val resourceId: String,
    /** The Resource label. */
    val label: String,
    /** Open this claim to check its source, attribution and validity. */
    val claimId: String,
    /** The recorded relationship property, such as sender or recipient. */
    val role: String,
    /** When the Resource changed. Delivery and reading status are unknown. */
    val updatedAt: Long,
)

/** Evidence about a person, with independent limits for each section. */
data class IdentityBriefing(
    /** The project in which every source ID must be opened. */
    val projectId: String,
    /** The person the briefing concerns. */
    val identityId: String,
    /** The explicitly requested other person, or null for any counterpart. */
    val viewerId: String? = null,
    /** Live links by card update descending, then card ID and link kind. */
    val recentCards: List<BriefingCard>,
    /** Resource claims by Resource update descending, then Resource ID and claim ID. */
    val recentResources: List<BriefingResource>,
    /** Meetings with an occurred day, latest matching day first. */
    val recordedDays: List<Milestone>,
    /** Meetings with an occurred instant, latest matching instant first. */
    val recordedInstants: List<Milestone>,
    /** Outstanding meetings with a start day before the as_of day, latest matching day first. */
    val unconfirmedDays: List<Milestone>,
    /** Outstanding meetings with a start instant before as_of, latest matching instant first. */
    val unconfirmedInstants: List<Milestone>,
    /** Outstanding meetings with a start day, earliest matching day first. */
    val upcomingDays: List<Milestone>,
    /** Outstanding meetings with a start instant, earliest matching instant first. */
    val upcomingInstants: List<Milestone>,
    /** Open work this person owes, newest creation first. The viewer, if supplied, is promised_to. */
    val responsible: List<Milestone>,
    /** Open work promised to this person, newest creation first. The viewer, if supplied, is responsible. */
    val promisedTo: List<Milestone>,
    /** Names of sections with omitted results. Increase limit or use the underlying reads to explore further. */
    val more: List<String>,
)

/** An object in the enclosing claim's project. Its kind and ID together identify it there. */
data class ClaimReference(
    /** The kind of object being referenced. */
    val objectType: ClaimReferenceObjectType,
    /** The object's ID within that kind, preserved even if the object becomes unavailable. */
    val objectId: String,
)

/** A literal spelling, such as a name or email address. */
data class ClaimText(
    /** Selects a text value. */
    val kind: ClaimTextKind,
    /** The text as recorded, retaining the original spelling. */
    val text: String,
) : ClaimValue

/** An external account identifier scoped to a particular service and installation. */
data class ClaimAccount(
    /** Selects an account value. */
    val kind: ClaimAccountKind,
    /** The service, such as github or gitlab. */
    val service: String,
    /** The service host, such as github.com or git.example.org. */
    val host: String,
    /** Whether the service assigned a stable account ID or only a login is known. */
    val identifierType: ClaimAccountIdentifierType,
    /** The account ID or login as text, scoped to this service and host. */
    val identifier: String,
) : ClaimValue

/** A relationship from the subject to another object. */
data class ClaimRelationship(
    /** Selects a reference value. */
    val kind: ClaimRelationshipKind,
    /** The other end of the relationship. */
    val target: ClaimReference,
) : ClaimValue

/** A period with a known beginning and possibly a known length. */
data class ClaimFrom(
    /** Selects a period with a known start. */
    val kind: ClaimFromKind,
    /** The first second for which the assertion applies. */
    val validFrom: Long,
    /** The length of the period in seconds, or null if its end is unknown. */
    val durationSeconds: Long? = null,
) : ClaimValidity

/** A period whose end alone is known. */
data class ClaimUntil(
    /** Selects a period with only a known end. */
    val kind: ClaimUntilKind,
    /** The first second for which the assertion no longer applies. */
    val validUntil: Long,
) : ClaimValidity

/** One assertion. Independent assertions keep distinct IDs even when their contents agree. */
data class Claim(
    /** The owning project. All Holder references in this record are local to it. */
    val projectId: String,
    /** The stable ID used to cite, correct or challenge this assertion. */
    val claimId: String,
    /** Who or what the assertion concerns. */
    val subject: ClaimReference,
    /** What is asserted, such as known_as, email, account, worked_with or attributed_to. */
    val property: String,
    /** The asserted value or the other end of a relationship. */
    val value: ClaimValue,
    /** When this applied in the world, or null if neither boundary is known. */
    val validity: ClaimValidity? = null,
    /** When Holder recorded the assertion. */
    val recordedAt: Long,
    /** Who made the assertion, if known. Project history records who saved it. */
    val assertedBy: String? = null,
    /** The cited evidence, such as a card or a particular edition of a work, if known. */
    val source: ClaimReference? = null,
    /** The earlier claim this one corrects, if any. Both remain independently addressable. */
    val corrects: String? = null,
    /** Whether this assertion has been withdrawn. Its original content remains available for citation. */
    val withdrawn: Boolean,
)

/** The original Git author on one commit reachable from this project's HEAD. */
data class GitAuthorObservation(
    /** Full commit ID for checking the evidence. */
    val oid: String,
    /** Name from the author field, preserving the recorded spelling. */
    val name: String,
    /** Address from the author field. A no-reply address does not establish a service login. */
    val email: String,
    /** Author time in Unix seconds. Use this time when resolving this observation. */
    val authoredAt: Long,
)

/** One exact Git author pair in a contributor's share of this page. */
data class GitContributorAuthor(
    /** Recorded Git name. */
    val name: String,
    /** Recorded Git address. */
    val email: String,
    /** Commits attributed to this group under this pair on this page. */
    val commitCount: Long,
    /** First commit seen for the pair in this group, in Git walk order. */
    val exampleOid: String,
    /** Use this author time with resolve_git_author to check the example. */
    val exampleAuthoredAt: Long,
)

/** One project person or one unresolved pair with a particular attribution state. */
data class GitContributor(
    /** Fallback and invalid authors are never assigned to people. Ambiguous means competing claims. */
    val state: GitContributorState,
    /** The project person for a resolved group. All other groups have no person. */
    val identityId: String? = null,
    /** Current preferred name, if available. Names are never grouping keys. */
    val displayName: String? = null,
    /** Number of commits in this group on this page, including merges. */
    val commitCount: Long,
    /** Earliest author time in this group on this page. */
    val firstAuthoredAt: Long,
    /** Latest author time in this group on this page. */
    val lastAuthoredAt: Long,
    /** Exact author pairs in order of first appearance in this group. */
    val authors: List<GitContributorAuthor>,
)

/** A bounded portion of the contributor directory, grouped after resolving individual commits. */
data class GitContributorPage(
    /** Project HEAD for this walk, null for an empty repository. */
    val headOid: String? = null,
    /** Groups in order of first appearance. A group may continue on another page. */
    val items: List<GitContributor>,
    /** Resume at the same HEAD. Restart from the first page if the project changed. */
    val nextCursor: String? = null,
)

/** The project records changed in the single review commit. */
data class GitAuthorReviewResult(
    /** Withdrawn original, new preferred name and new associations, as applicable. */
    val changes: List<Claim>,
)

/** Which project person, if any, the evidence identifies at the given author time. */
data class GitAuthorResolution(
    /** Resolved only for exactly one distinct Identity with applicable claims. */
    val state: GitAuthorResolutionState,
    /** That Identity's ID, or null for ambiguous and unknown authors. */
    val identityId: String? = null,
    /** Why this author was resolved or left unresolved. */
    val reason: GitAuthorResolutionReason,
    /** All applicable claims in ID order. Open each with get_claim to inspect its subject, source and dates. */
    val claimIds: List<String>,
)

/** Live evidence for one unordered pair. Open each claim ID with get_claim. */
data class IdentityMatch(
    /** The smaller Identity ID in lexical order. */
    val firstId: String,
    /** The other Identity ID. */
    val secondId: String,
    /** Only a confirmed pair connects records. Active confirmations and declines together mean disputed. */
    val state: IdentityMatchState,
    /** Unwithdrawn same_person_as claims in either direction, by ID. */
    val proposalIds: List<String>,
    /** Live confirmations of those proposals, by ID. Each decision's subject identifies its proposal. */
    val confirmationIds: List<String>,
    /** Live declines of those proposals, by ID. */
    val declineIds: List<String>,
)

/** The records connected by confirmed matches in one project snapshot. */
data class IdentityGroup(
    /** The project that owns all the records and evidence. */
    val projectId: String,
    /** The starting record. */
    val identityId: String,
    /** The starting record and everyone reachable through confirmed pairs, once each in ID order. */
    val identityIds: List<String>,
    /** All pairs touching these records, including unresolved proposals, ordered by first and second ID. */
    val matches: List<IdentityMatch>,
)

/** Confirm, correct or clear the owner's choice without changing earlier claims. */
data class MyIdentityChoice(
    /** The previous choice, or null if none was set. */
    val expectedIdentityId: String? = null,
    /** An existing person in this project, or null to clear the choice. */
    val identityId: String? = null,
)

/** Confirm an exact preview or provide a custom pair. This never publishes an attribution claim. */
data class MyCommitAuthorChoice(
    /** Revision read before choosing. Null if no preference was saved. */
    val expectedRevision: String? = null,
    /** Git and GitHub pin the previewed pair. Any later mismatch gives anonymous credit. */
    val mode: MyCommitAuthorChoiceMode,
    /** Exact Git name to accept. */
    val name: String,
    /** Exact address to accept. Holder's fallback is reserved for anonymous or automatic credit. */
    val email: String,
)

/** Select a display name only if the previous choice is still current. */
data class PreferredName(
    /** The preferred claim ID last read, or null if none was chosen. */
    val expectedClaimId: String? = null,
    /** A live known_as claim about this person, or null to clear the choice. */
    val claimId: String? = null,
)

/** An assertion to record. Holder supplies the project, ID and recording time. */
data class NewClaim(
    /** Who or what the assertion concerns. */
    val subject: ClaimReference,
    /** Use known_as with a text value and an Identity subject for a name or alias. */
    val property: String,
    /** The asserted value or the other end of a relationship. */
    val value: ClaimValue,
    /** When the assertion applies. A former name can have an end date and still be an alias. */
    val validity: ClaimValidity? = null,
    /** Who made this assertion, if known. */
    val assertedBy: String? = null,
    /** The evidence for this particular assertion, if known. */
    val source: ClaimReference? = null,
    /** An earlier assertion about this subject and property. It remains available independently. */
    val corrects: String? = null,
)

/** One explicit association for an exact Git author name and address in this project. */
data class GitAuthorConfirmation(
    /** The person the user identified. */
    val identityId: String,
    /** Author name exactly as recorded. */
    val name: String,
    /** Author address exactly as recorded. The Holder fallback is reserved. */
    val email: String,
    /** Optional period of authorship. A start is inclusive and an end exclusive. */
    val validity: ClaimValidity? = null,
    /** Optional supporting evidence, such as a card or an independently verified account claim. */
    val source: ClaimReference? = null,
    /** Who confirmed this association, if known. */
    val assertedBy: String? = null,
)

/** One recorded author pair and all live claims seen during review, including other periods. */
data class ReviewedGitAuthor(
    /** Exact name from list_git_authors. */
    val name: String,
    /** Exact address from the same commit. */
    val email: String,
    /** All live git_author claim IDs for this pair in claim ID order, empty for an unlinked pair. */
    val expectedClaimIds: List<String>,
)

/** One confirmed review. Apply all links, any new person and any withdrawal together. */
data class GitAuthorReview(
    /** Correct and withdraw operate on one pair and require previous_claim_id. */
    val action: GitAuthorReviewAction,
    /** Project HEAD from list_git_contributors when the affected commits were reviewed. */
    val expectedHeadOid: String,
    /** Distinct author pairs. A link can credit several pairs to the same person. */
    val authors: List<ReviewedGitAuthor>,
    /** Withdraw this association. A replacement cites it in corrects and keeps the exact pair. */
    val previousClaimId: String? = null,
    /** Credit this existing project person. For a new person supply new_name instead. */
    val identityId: String? = null,
    /** Create a person with this preferred name as part of the confirmed change. */
    val newName: String? = null,
    /** Period for the new links, from an inclusive start to an exclusive end. */
    val validity: ClaimValidity? = null,
    /** Reviewer to cite on the new assertions, only with explicit consent. */
    val assertedBy: String? = null,
    /** Optional evidence to cite on the new Git author claims. */
    val source: ClaimReference? = null,
)

/** Ask whether two existing records in this project describe the same person. */
data class IdentityMatchProposal(
    /** The second Identity, distinct from the first. */
    val otherId: String,
    /** Evidence for the proposal, such as a card or a letter. */
    val source: ClaimReference? = null,
    /** Who proposed the match, if known. */
    val assertedBy: String? = null,
)

/** One independent decision about a particular proposal. */
data class IdentityMatchReview(
    /** Confirm or decline the proposed association. */
    val decision: IdentityMatchReviewDecision,
    /** Evidence for this decision. */
    val source: ClaimReference? = null,
    /** Who made this decision, if known. */
    val assertedBy: String? = null,
)

/** A specific entry in the Resource metadata the caller inspected. */
data class ResourceCredit(
    /** The metadata name, such as author. */
    val field: String,
    /** Zero-based position in that field's ordered values. */
    val index: Int,
    /** The exact spelling at this position. A change before saving causes a conflict. */
    val text: String,
)

/** An explicit match between a Resource and one person in this project. */
data class NewResourceAttribution(
    /** The person the caller has identified. */
    val identityId: String,
    /** This person's role on this Resource. */
    val role: NewResourceAttributionRole,
    /** Quote a metadata entry in a separate text claim cited by this attribution. */
    val credit: ResourceCredit? = null,
    /** Supporting evidence. With a credit, the credit claim cites this source. */
    val source: ClaimReference? = null,
    /** Who made this assertion, if known. */
    val assertedBy: String? = null,
    /** Withdraw this live attribution for the same Resource and role as part of saving its correction. */
    val replaces: String? = null,
)

/** The identities operations of core's C API. Each fails with a [ContractException]. */
object Identities {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Read the private choice of who I am in this project.
     * If unset, offer existing people or create one on request. Never infer a choice from a name.
     * Wait for a saved person to sync before using their ID as asserted_by.
     */
    external fun getMyIdentity(
        contextHandle: Long,
        projectId: String,
    ): MyIdentity

    /**
     * Remember who I am in this project privately in Home, or on this device until Home is ready.
     * A stale choice is a conflict. This never changes the person, any claims or Git author details.
     */
    external fun setMyIdentity(
        contextHandle: Long,
        projectId: String,
        choice: MyIdentityChoice,
    ): MyIdentity

    /**
     * Show the next save's public Git fields privately, without changing any settings.
     * Preview a different policy before choosing it. A pseudonym preview proposes a random
     * address if this checkout has none. A custom choice supplies both fields directly.
     */
    external fun getMyCommitAuthor(
        contextHandle: Long,
        projectId: String,
        preview: GetMyCommitAuthorPreview = GetMyCommitAuthorPreview.CURRENT,
    ): MyCommitAuthor

    /**
     * Choose Git credit here. Encrypted Home remembers the choice for new checkouts of this project.
     * This makes no shared attribution claim or access change. Existing choices on other devices stay local.
     *
     * A stale revision or changed preview is a conflict. Automatic may disclose a different
     * name or address as accounts, remotes or Git configuration change.
     */
    external fun setMyCommitAuthor(
        contextHandle: Long,
        projectId: String,
        choice: MyCommitAuthorChoice,
    ): MyCommitAuthor

    /**
     * Create an unnamed person in this project.
     * Record names as known_as claims. People can share names and need no account.
     */
    external fun createIdentity(
        contextHandle: Long,
        projectId: String,
    ): Identity

    /**
     * List people by ID, optionally matching a whole name.
     * Each person appears once. Omit the filter to include unnamed people. A blank filter is invalid.
     */
    external fun listIdentities(
        contextHandle: Long,
        projectId: String,
        name: String? = null,
        limit: Int = 100,
        cursor: String? = null,
    ): Page<Identity>

    /**
     * Find people by name, alias or the subject of a linked card.
     * Ignore case and surrounding whitespace for names. Whole names come first, then prefixes at
     * the start of a name, then prefixes starting at later words. Repeat that order for spelling
     * variants ignoring Latin accents and matching straight and curly apostrophes.
     *
     * Search titles, bodies and tags for the phrase. If no live card linked to a person in
     * this project matches it, try all the words in any order on one card. Quotes and words
     * like OR never act as operators. People found only through cards follow by best card
     * relevance. Ties use identity ID. A mention does not establish expertise.
     */
    external fun searchIdentities(
        contextHandle: Long,
        projectId: String,
        q: String,
        limit: Int = 20,
        cursor: String? = null,
    ): Page<IdentitySearchHit>

    /**
     * Catch up on one person from explicit project records.
     * Give ordered RFC 3339 seconds with offsets. Calendar days use the written dates of the bounds.
     * Recent card links and Resource claims use source updates. Meeting participants need kind meeting
     * and a matching occurred or start date. Neither participation nor a scheduled start proves attendance.
     * For outstanding meetings without any occurred date, starts from since up to but excluding as_of
     * are unconfirmed. Starts from as_of through until are upcoming. A start today without a time
     * stays upcoming all day. Check both recorded_days and recorded_instants for the latest recorded meeting.
     * Compare matching dates in the caller's time zone. A calendar day has no time of day.
     * Open responsibilities and promises include overdue and undated work outside the window.
     * Milestone ties use ascending milestone ID. The more list identifies truncated sections.
     *
     * Supply viewer_id to narrow meetings and promises to two people. Without it, never assume the
     * caller is the other party. Open the returned cards, Resources and claims to check the evidence.
     */
    external fun getIdentityBriefing(
        contextHandle: Long,
        projectId: String,
        identityId: String,
        since: String,
        asOf: String,
        until: String,
        viewerId: String? = null,
        limit: Int = 5,
    ): IdentityBriefing

    /** Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name. */
    external fun getIdentity(
        contextHandle: Long,
        projectId: String,
        identityId: String,
    ): Identity

    /**
     * List the cards that refer to a person in this project, newest link first.
     * Group by kind to distinguish authorship, mentions and subject matter. Open each card by source_id.
     * Purged cards never appear. An Identity missing from this project is not found.
     */
    external fun listIdentityBacklinks(
        contextHandle: Long,
        projectId: String,
        identityId: String,
        includeDeleted: Boolean = false,
    ): List<Link>

    /**
     * Choose or clear a person's display name, keeping all their aliases.
     * A stale choice is a conflict. The new name must be a live text claim about this person.
     */
    external fun setPreferredName(
        contextHandle: Long,
        projectId: String,
        identityId: String,
        choice: PreferredName,
    ): Identity

    /**
     * Record a name, fact, relationship or correction with its own ID.
     * Names must contain a non-whitespace character. Holder keeps the original spelling.
     * References must be in this project. A correction cites the original without withdrawing it.
     * Record independent accounts separately, even when they agree.
     * Use confirm_git_author for git_author claims. The exact text is Name <email> on an Identity.
     * Use propose_identity_match and decide_identity_match for same_person_as and same_person_decision.
     * These two properties require undated claims without corrects. Withdraw a mistaken one by ID.
     */
    external fun addClaim(
        contextHandle: Long,
        projectId: String,
        claim: NewClaim,
    ): Claim

    /** Read a claim by ID, including a withdrawn claim or one whose evidence is no longer available. */
    external fun getClaim(
        contextHandle: Long,
        projectId: String,
        claimId: String,
    ): Claim

    /**
     * Read claims about an object, incoming relationships or relationships in either direction.
     * Pages are ordered by claim ID, including withdrawn assertions and references to unavailable objects.
     * A relationship to the same object appears once.
     */
    external fun listClaims(
        contextHandle: Long,
        projectId: String,
        objectType: ListClaimsObjectType,
        objectId: String,
        scope: ListClaimsScope = ListClaimsScope.ABOUT,
        limit: Int = 100,
        cursor: String? = null,
    ): Page<Claim>

    /**
     * Review recorded Git authors, one observation per commit, newest first in project history order.
     * Repeated authors retain their individual commit IDs and author times. No host lookup is made.
     */
    external fun listGitAuthors(
        contextHandle: Long,
        projectId: String,
        limit: Int = 50,
        cursor: String? = null,
    ): Page<GitAuthorObservation>

    /**
     * Group a page of local commits by contributor, resolving every pair at its own author time.
     * Walk from HEAD in the same order as list_git_authors. Combine pages by identity_id for resolved
     * people and by state, name and email otherwise. Counts and date ranges cover this page only.
     */
    external fun listGitContributors(
        contextHandle: Long,
        projectId: String,
        limit: Int = 200,
        cursor: String? = null,
    ): GitContributorPage

    /**
     * Record the user's explicit Git author association. This creates a git_author text claim on the person.
     * Use the exact name and email from list_git_authors. Both must be nonblank with no angle brackets or
     * line breaks. Never infer consent or account ownership from an address. Use withdraw_claim to undo.
     */
    external fun confirmGitAuthor(
        contextHandle: Long,
        projectId: String,
        confirmation: GitAuthorConfirmation,
    ): Claim

    /**
     * Apply a confirmed contributor review after checking HEAD and each pair's live evidence.
     * Review commits with list_git_authors, resolve_git_author and list_git_author_claims.
     * On conflict preview again. A correction can change the person or dates for the same pair.
     * A withdrawal alone takes no new person, period, reviewer or source. No private choice changes.
     */
    external fun applyGitAuthorReview(
        contextHandle: Long,
        projectId: String,
        review: GitAuthorReview,
    ): GitAuthorReviewResult

    /** Inspect unwithdrawn Git author associations in claim ID order, including past and future periods. */
    external fun listGitAuthorClaims(
        contextHandle: Long,
        projectId: String,
        identityId: String? = null,
        limit: Int = 100,
        cursor: String? = null,
    ): Page<Claim>

    /**
     * List explicit account claims about people in this project, in claim ID order.
     * Only unwithdrawn account values applicable at as_of. These associations confer no access and
     * establish no authorship. Compare account IDs only within their service and host.
     */
    external fun listContributorAccounts(
        contextHandle: Long,
        projectId: String,
        asOf: Long,
        limit: Int = 100,
        cursor: String? = null,
    ): Page<Claim>

    /**
     * Resolve the exact author pair at the commit's author time using only explicit project claims.
     * Competing people remain ambiguous. The fallback holder@localhost always stays unknown.
     * Contact details, host logins, the current remote and same-person links never assign commits.
     */
    external fun resolveGitAuthor(
        contextHandle: Long,
        projectId: String,
        name: String,
        email: String,
        authoredAt: Long,
    ): GitAuthorResolution

    /**
     * Propose that two project records describe one person. This records a same_person_as claim.
     * A proposal alone never joins the records. Keep the returned claim_id to confirm, decline or withdraw it.
     */
    external fun proposeIdentityMatch(
        contextHandle: Long,
        projectId: String,
        identityId: String,
        proposal: IdentityMatchProposal,
    ): Claim

    /**
     * Record an explicit confirmation or decline of a live same_person_as proposal.
     * Never infer a decision from a name, email address or account. Conflicting decisions stay disputed.
     * Use withdraw_claim on a decision to undo it or on its proposal to retire all its decisions.
     */
    external fun decideIdentityMatch(
        contextHandle: Long,
        projectId: String,
        claimId: String,
        review: IdentityMatchReview,
    ): Claim

    /**
     * Find the records currently treated as one person and the evidence for each link.
     * Follow confirmed pairs in either direction, including chains and cycles. A decline blocks that direct
     * pair, even with a confirmation. Other confirmed paths can still connect its endpoints.
     * Use get_claim to inspect sources. Read each member separately for its original cards and commitments.
     * Grouping changes no IDs, private choices, attribution or permissions.
     */
    external fun getIdentityGroup(
        contextHandle: Long,
        projectId: String,
        identityId: String,
    ): IdentityGroup

    /**
     * Record one person's role on a Resource without editing the Resource.
     * Only link a person explicitly identified by the caller. A spelling alone cannot identify someone.
     * A cited credit must match the current metadata. Open the returned source claim for its exact text.
     * For disputed authorship add independent claims. Supply replaces only to correct a specific match.
     * The new claim cites the withdrawn original in corrects. Use withdraw_claim to retract without replacing.
     */
    external fun addResourceAttribution(
        contextHandle: Long,
        projectId: String,
        resourceId: String,
        attribution: NewResourceAttribution,
    ): Claim

    /**
     * List active attributions on this Resource in claim ID order, one per assertion.
     * Open each target Identity and follow source for evidence. Independent assertions may disagree.
     * Read the Resource itself for the original credit order.
     */
    external fun listResourceAttributions(
        contextHandle: Long,
        projectId: String,
        resourceId: String,
        role: ListResourceAttributionsRole? = null,
        limit: Int = 100,
        cursor: String? = null,
    ): Page<Claim>

    /**
     * List this person's active Resource attributions in claim ID order, one per assertion.
     * Open the subject Resource for the work and follow source for evidence. Withdrawn claims and
     * unavailable Resources are absent. Use list_claims for the full history.
     */
    external fun listIdentityAttributions(
        contextHandle: Long,
        projectId: String,
        identityId: String,
        role: ListIdentityAttributionsRole? = null,
        limit: Int = 100,
        cursor: String? = null,
    ): Page<Claim>

    /**
     * Withdraw one assertion without deleting it or changing any other assertions.
     * Repeating this operation returns the same record. A withdrawn name stops matching name searches.
     */
    external fun withdrawClaim(
        contextHandle: Long,
        projectId: String,
        claimId: String,
    ): Claim
}
