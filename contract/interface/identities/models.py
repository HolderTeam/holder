"""Project identities and individually attributable statements about people and their work."""

from typing import Annotated, Literal

from authoring import Field, Int32, Int64, Record, Timestamp

from ..cards.models import CardId
from ..projects.ids import ProjectId

type IdentityId = Annotated[str, Field(min_length=1)]
"""A person's stable ID within a project. Holder assigns a UUID."""

type ClaimId = Annotated[str, Field(min_length=1)]
"""One assertion's stable ID within a project. Holder assigns a UUID."""


class Identity(Record):
    """A person a project refers to, whether or not they use Holder."""

    project_id: ProjectId
    """The project that owns this Identity and scopes its references."""
    identity_id: IdentityId
    """The person's ID, unchanged by a change of name, address or account."""
    created_at: Timestamp
    """When the project created this record."""
    preferred_name_claim_id: ClaimId | None
    """The chosen known_as claim for this person, or null if none is chosen. Other names are aliases."""


class MyIdentity(Record):
    """The owner's private choice in this project. It grants no access and proves no authorship."""

    project_id: ProjectId
    """The project in which the person was chosen."""
    identity_id: IdentityId | None
    """The saved person, even before their record arrives on this device. Null means no choice."""
    available: bool
    """True when the chosen person is present here and can be cited in a claim."""


class MyIdentityChoice(Record):
    """Confirm, correct or clear the owner's choice without changing earlier claims."""

    expected_identity_id: IdentityId | None
    """The previous choice, or null if none was set."""
    identity_id: IdentityId | None
    """An existing person in this project, or null to clear the choice."""


class MyCommitAuthor(Record):
    """The Git author and committer for the next Holder save on this device, or a preview."""

    project_id: ProjectId
    """The project whose local Git checkout supplied the settings."""
    revision: str | None
    """Current private preference revision. Null until the first choice, even for previews."""
    mode: Literal["automatic", "anonymous", "git", "github", "custom", "pseudonym"]
    """The selected or previewed policy. Automatic follows the host account then Git settings."""
    source: Literal["host", "git", "github", "custom", "pseudonym", "anonymous", "unavailable", "invalid"]
    """Why this pair was selected. Unavailable and invalid use Holder's anonymous fallback."""
    name: str
    """Name visible to everyone with Git history, even for encrypted projects."""
    email: str
    """Address visible alongside the name. A no-reply address can identify an account."""


class MyCommitAuthorChoice(Record):
    """Confirm an exact preview or provide a custom pair. This never publishes an attribution claim."""

    expected_revision: str | None
    """Revision read before choosing. Null if no preference was saved."""
    mode: Literal["automatic", "anonymous", "git", "github", "custom", "pseudonym"]
    """Git and GitHub pin the previewed pair. Any later mismatch gives anonymous credit."""
    name: str
    """Exact Git name to accept."""
    email: str
    """Exact address to accept. Holder's fallback is reserved for anonymous or automatic credit."""


class IdentityNameMatch(Record):
    """The best matching live name or alias, with its original spelling."""

    claim_id: ClaimId
    """Open this claim to see the evidence for the name."""
    name: str
    """The spelling as recorded."""
    preferred: bool
    """Whether this is the selected name claim."""
    spelling_variant: bool
    """True if matching required ignoring Latin accents or treating straight and curly apostrophes alike."""


class IdentityCardMatch(Record):
    """One matching live card explicitly linked to this person."""

    card_id: CardId
    """Open this card in the searched project."""
    title: str
    """The card title."""
    excerpt: str
    """Matching text from the title, body or tags, with matches in square brackets."""
    roles: list[str]
    """Up to three recorded link kinds, in lexical order. A mention alone says nothing about expertise."""
    role_count: Int64
    """How many roles the person has on this card, including any omitted above."""
    phrase_match: bool
    """True for a phrase match. False when all the words occur on this card in any order."""


class IdentitySearchHit(Record):
    """One person and the reasons they matched, even when someone else shares their name."""

    identity_id: IdentityId
    """Use this ID for the person and their backlinks."""
    preferred_name: str | None
    """The selected live spelling, or null if none is available."""
    matched_name: IdentityNameMatch | None
    """The highest-ranked matching name, breaking ties by folded spelling then claim ID, or null for a card-only match."""
    cards: list[IdentityCardMatch]
    """Up to three matching cards by relevance, breaking ties by card ID."""
    matching_card_count: Int64
    """The total number of distinct live cards matching this query for this person."""


class ClaimReference(Record):
    """An object in the enclosing claim's project. Its kind and ID together identify it there."""

    object_type: Literal["identity", "card", "resource", "claim"]
    """The kind of object being referenced."""
    object_id: Annotated[str, Field(min_length=1)]
    """The object's ID within that kind, preserved even if the object becomes unavailable."""


class ClaimText(Record):
    """A literal spelling, such as a name or email address."""

    kind: Literal["text"]
    """Selects a text value."""
    text: Annotated[str, Field(min_length=1)]
    """The text as recorded, retaining the original spelling."""


class ClaimAccount(Record):
    """An external account identifier scoped to a particular service and installation."""

    kind: Literal["account"]
    """Selects an account value."""
    service: Annotated[str, Field(min_length=1)]
    """The service, such as github or gitlab."""
    host: Annotated[str, Field(min_length=1)]
    """The service host, such as github.com or git.example.org."""
    identifier_type: Literal["id", "login"]
    """Whether the service assigned a stable account ID or only a login is known."""
    identifier: Annotated[str, Field(min_length=1)]
    """The account ID or login as text, scoped to this service and host."""


class ClaimRelationship(Record):
    """A relationship from the subject to another object."""

    kind: Literal["reference"]
    """Selects a reference value."""
    target: ClaimReference
    """The other end of the relationship."""


type ClaimValue = Annotated[ClaimText | ClaimAccount | ClaimRelationship, Field(discriminator="kind")]
"""Exactly one text, external account or reference value."""


class ClaimFrom(Record):
    """A period with a known beginning and possibly a known length."""

    kind: Literal["from"]
    """Selects a period with a known start."""
    valid_from: Timestamp
    """The first second for which the assertion applies."""
    duration_seconds: Annotated[Int64, Field(ge=1)] | None
    """The length of the period in seconds, or null if its end is unknown."""


class ClaimUntil(Record):
    """A period whose end alone is known."""

    kind: Literal["until"]
    """Selects a period with only a known end."""
    valid_until: Timestamp
    """The first second for which the assertion no longer applies."""


type ClaimValidity = Annotated[ClaimFrom | ClaimUntil, Field(discriminator="kind")]
"""The period described by an assertion, independent of when it was recorded."""


class Claim(Record):
    """One assertion. Independent assertions keep distinct IDs even when their contents agree."""

    project_id: ProjectId
    """The owning project. All Holder references in this record are local to it."""
    claim_id: ClaimId
    """The stable ID used to cite, correct or challenge this assertion."""
    subject: ClaimReference
    """Who or what the assertion concerns."""
    property: Annotated[str, Field(min_length=1)]
    """What is asserted, such as known_as, email, account, worked_with or attributed_to."""
    value: ClaimValue
    """The asserted value or the other end of a relationship."""
    validity: ClaimValidity | None
    """When this applied in the world, or null if neither boundary is known."""
    recorded_at: Timestamp
    """When Holder recorded the assertion."""
    asserted_by: IdentityId | None
    """Who made the assertion, if known. Project history records who saved it."""
    source: ClaimReference | None
    """The cited evidence, such as a card or a particular edition of a work, if known."""
    corrects: ClaimId | None
    """The earlier claim this one corrects, if any. Both remain independently addressable."""
    withdrawn: bool
    """Whether this assertion has been withdrawn. Its original content remains available for citation."""


class NewClaim(Record):
    """An assertion to record. Holder supplies the project, ID and recording time."""

    subject: ClaimReference
    """Who or what the assertion concerns."""
    property: Annotated[str, Field(min_length=1)]
    """Use known_as with a text value and an Identity subject for a name or alias."""
    value: ClaimValue
    """The asserted value or the other end of a relationship."""
    validity: ClaimValidity | None = None
    """When the assertion applies. A former name can have an end date and still be an alias."""
    asserted_by: IdentityId | None = None
    """Who made this assertion, if known."""
    source: ClaimReference | None = None
    """The evidence for this particular assertion, if known."""
    corrects: ClaimId | None = None
    """An earlier assertion about this subject and property. It remains available independently."""


class GitAuthorObservation(Record):
    """The original Git author on one commit reachable from this project's HEAD."""

    oid: str
    """Full commit ID for checking the evidence."""
    name: str
    """Name from the author field, preserving the recorded spelling."""
    email: str
    """Address from the author field. A no-reply address does not establish a service login."""
    authored_at: Timestamp
    """Author time in Unix seconds. Use this time when resolving this observation."""


class GitContributorAuthor(Record):
    """One exact Git author pair in a contributor's share of this page."""

    name: str
    """Recorded Git name."""
    email: str
    """Recorded Git address."""
    commit_count: Int64
    """Commits attributed to this group under this pair on this page."""
    example_oid: str
    """First commit seen for the pair in this group, in Git walk order."""
    example_authored_at: Timestamp
    """Use this author time with resolve_git_author to check the example."""


class GitContributor(Record):
    """One project person or one unresolved pair with a particular attribution state."""

    state: Literal["resolved", "ambiguous", "unknown", "fallback", "invalid"]
    """Fallback and invalid authors are never assigned to people. Ambiguous means competing claims."""
    identity_id: IdentityId | None
    """The project person for a resolved group. All other groups have no person."""
    display_name: str | None
    """Current preferred name, if available. Names are never grouping keys."""
    commit_count: Int64
    """Number of commits in this group on this page, including merges."""
    first_authored_at: Timestamp
    """Earliest author time in this group on this page."""
    last_authored_at: Timestamp
    """Latest author time in this group on this page."""
    authors: list[GitContributorAuthor]
    """Exact author pairs in order of first appearance in this group."""


class GitContributorPage(Record):
    """A bounded portion of the contributor directory, grouped after resolving individual commits."""

    head_oid: str | None
    """Project HEAD for this walk, null for an empty repository."""
    items: list[GitContributor]
    """Groups in order of first appearance. A group may continue on another page."""
    next_cursor: str | None
    """Resume at the same HEAD. Restart from the first page if the project changed."""


class GitAuthorConfirmation(Record):
    """One explicit association for an exact Git author name and address in this project."""

    identity_id: IdentityId
    """The person the user identified."""
    name: Annotated[str, Field(min_length=1)]
    """Author name exactly as recorded."""
    email: Annotated[str, Field(min_length=1)]
    """Author address exactly as recorded. The Holder fallback is reserved."""
    validity: ClaimValidity | None = None
    """Optional period of authorship. A start is inclusive and an end exclusive."""
    source: ClaimReference | None = None
    """Optional supporting evidence, such as a card or an independently verified account claim."""
    asserted_by: IdentityId | None = None
    """Who confirmed this association, if known."""


class ReviewedGitAuthor(Record):
    """One recorded author pair and all live claims seen during review, including other periods."""

    name: Annotated[str, Field(min_length=1)]
    """Exact name from list_git_authors."""
    email: Annotated[str, Field(min_length=1)]
    """Exact address from the same commit."""
    expected_claim_ids: list[str]
    """All live git_author claim IDs for this pair in claim ID order, empty for an unlinked pair."""


class GitAuthorReview(Record):
    """One confirmed review. Apply all links, any new person and any withdrawal together."""

    action: Literal["link", "correct", "withdraw"]
    """Correct and withdraw operate on one pair and require previous_claim_id."""
    expected_head_oid: Annotated[str, Field(min_length=1)]
    """Project HEAD from list_git_contributors when the affected commits were reviewed."""
    authors: Annotated[list[ReviewedGitAuthor], Field(min_length=1, max_length=200)]
    """Distinct author pairs. A link can credit several pairs to the same person."""
    previous_claim_id: ClaimId | None = None
    """Withdraw this association. A replacement cites it in corrects and keeps the exact pair."""
    identity_id: IdentityId | None = None
    """Credit this existing project person. For a new person supply new_name instead."""
    new_name: Annotated[str, Field(min_length=1)] | None = None
    """Create a person with this preferred name as part of the confirmed change."""
    validity: ClaimValidity | None = None
    """Period for the new links, from an inclusive start to an exclusive end."""
    asserted_by: IdentityId | None = None
    """Reviewer to cite on the new assertions, only with explicit consent."""
    source: ClaimReference | None = None
    """Optional evidence to cite on the new Git author claims."""


class GitAuthorReviewResult(Record):
    """The project records changed in the single review commit."""

    changes: list[Claim]
    """Withdrawn original, new preferred name and new associations, as applicable."""


class GitAuthorResolution(Record):
    """Which project person, if any, the evidence identifies at the given author time."""

    state: Literal["resolved", "ambiguous", "unknown"]
    """Resolved only for exactly one distinct Identity with applicable claims."""
    identity_id: IdentityId | None
    """That Identity's ID, or null for ambiguous and unknown authors."""
    reason: Literal["exact_author", "competing_identities", "no_matching_claim", "holder_fallback", "invalid_author"]
    """Why this author was resolved or left unresolved."""
    claim_ids: list[str]
    """All applicable claims in ID order. Open each with get_claim to inspect its subject, source and dates."""


class IdentityMatchProposal(Record):
    """Ask whether two existing records in this project describe the same person."""

    other_id: IdentityId
    """The second Identity, distinct from the first."""
    source: ClaimReference | None = None
    """Evidence for the proposal, such as a card or a letter."""
    asserted_by: IdentityId | None = None
    """Who proposed the match, if known."""


class IdentityMatchReview(Record):
    """One independent decision about a particular proposal."""

    decision: Literal["confirm", "decline"]
    """Confirm or decline the proposed association."""
    source: ClaimReference | None = None
    """Evidence for this decision."""
    asserted_by: IdentityId | None = None
    """Who made this decision, if known."""


class IdentityMatch(Record):
    """Live evidence for one unordered pair. Open each claim ID with get_claim."""

    first_id: IdentityId
    """The smaller Identity ID in lexical order."""
    second_id: IdentityId
    """The other Identity ID."""
    state: Literal["proposed", "confirmed", "declined", "disputed"]
    """Only a confirmed pair connects records. Active confirmations and declines together mean disputed."""
    proposal_ids: list[str]
    """Unwithdrawn same_person_as claims in either direction, by ID."""
    confirmation_ids: list[str]
    """Live confirmations of those proposals, by ID. Each decision's subject identifies its proposal."""
    decline_ids: list[str]
    """Live declines of those proposals, by ID."""


class IdentityGroup(Record):
    """The records connected by confirmed matches in one project snapshot."""

    project_id: ProjectId
    """The project that owns all the records and evidence."""
    identity_id: IdentityId
    """The starting record."""
    identity_ids: list[str]
    """The starting record and everyone reachable through confirmed pairs, once each in ID order."""
    matches: list[IdentityMatch]
    """All pairs touching these records, including unresolved proposals, ordered by first and second ID."""


type ResourceRole = Literal["creator", "sender", "recipient", "depicted_person"]
"""How a person is associated with a Resource."""


class ResourceCredit(Record):
    """A specific entry in the Resource metadata the caller inspected."""

    field: Annotated[str, Field(min_length=1)]
    """The metadata name, such as author."""
    index: Annotated[Int32, Field(ge=0)]
    """Zero-based position in that field's ordered values."""
    text: Annotated[str, Field(min_length=1)]
    """The exact spelling at this position. A change before saving causes a conflict."""


class NewResourceAttribution(Record):
    """An explicit match between a Resource and one person in this project."""

    identity_id: IdentityId
    """The person the caller has identified."""
    role: ResourceRole
    """This person's role on this Resource."""
    credit: ResourceCredit | None = None
    """Quote a metadata entry in a separate text claim cited by this attribution."""
    source: ClaimReference | None = None
    """Supporting evidence. With a credit, the credit claim cites this source."""
    asserted_by: IdentityId | None = None
    """Who made this assertion, if known."""
    replaces: ClaimId | None = None
    """Withdraw this live attribution for the same Resource and role as part of saving its correction."""


class PreferredName(Record):
    """Select a display name only if the previous choice is still current."""

    expected_claim_id: ClaimId | None
    """The preferred claim ID last read, or null if none was chosen."""
    claim_id: ClaimId | None
    """A live known_as claim about this person, or null to clear the choice."""
