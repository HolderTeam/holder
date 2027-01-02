"""Project people and their individually attributable claims."""

from typing import Annotated, Literal

from fastapi import Body, Path, Query

from authoring import Contract, Int32, McpTool, ProjectAuthority, Timestamp
from authoring.routes import ResourceOperation

from ..errors import Conflict, DataCorrupted, KeyMissing, KeyringUnavailable, NotFound, RepositoryLocked
from ..history.errors import HistoryUnavailable
from ..links.models import Link
from ..milestones.models import DateTime
from ..pagination.models import Page
from ..projects.ids import ProjectId
from ..resources.models import ResourceId
from .briefing import IdentityBriefing
from .models import (
    Claim,
    ClaimId,
    GitAuthorConfirmation,
    GitAuthorObservation,
    GitAuthorResolution,
    GitAuthorReview,
    GitAuthorReviewResult,
    GitContributorPage,
    Identity,
    IdentityGroup,
    IdentityId,
    IdentityMatchProposal,
    IdentityMatchReview,
    IdentitySearchHit,
    MyCommitAuthor,
    MyCommitAuthorChoice,
    MyIdentity,
    MyIdentityChoice,
    NewClaim,
    NewResourceAttribution,
    PreferredName,
    ResourceRole,
)


def register(contract: Contract) -> None:
    @contract.route("GET", "/projects/{project_id}/my-identity",
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def get_my_identity(project_id: Annotated[ProjectId, Path()]) -> MyIdentity:
        """Read the private choice of who I am in this project.

        If unset, offer existing people or create one on request. Never infer a choice from a name.
        Wait for a saved person to sync before using their ID as asserted_by.
        """

    @contract.route("PUT", "/projects/{project_id}/my-identity",
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict])
    def set_my_identity(
        project_id: Annotated[ProjectId, Path()],
        choice: Annotated[MyIdentityChoice, Body()],
    ) -> MyIdentity:
        """Remember who I am in this project privately in Home, or on this device until Home is ready.

        A stale choice is a conflict. This never changes the person, any claims or Git author details.
        """

    @contract.route("GET", "/projects/{project_id}/my-commit-author",
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, HistoryUnavailable])
    def get_my_commit_author(
        project_id: Annotated[ProjectId, Path()],
        preview: Annotated[Literal["current", "automatic", "anonymous", "git", "github", "pseudonym"], Query()] = "current",
    ) -> MyCommitAuthor:
        """Show the next save's public Git fields privately, without changing any settings.

        Preview a different policy before choosing it. A pseudonym preview proposes a random
        address if this checkout has none. A custom choice supplies both fields directly.
        """

    @contract.route("PUT", "/projects/{project_id}/my-commit-author",
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, HistoryUnavailable, Conflict])
    def set_my_commit_author(
        project_id: Annotated[ProjectId, Path()],
        choice: Annotated[MyCommitAuthorChoice, Body()],
    ) -> MyCommitAuthor:
        """Choose Git credit here. Encrypted Home remembers the choice for new checkouts of this project.

        This makes no shared attribution claim or access change. Existing choices on other devices stay local.

        A stale revision or changed preview is a conflict. Automatic may disclose a different
        name or address as accounts, remotes or Git configuration change.
        """

    @contract.route("POST", "/projects/{project_id}/identities", authority=ProjectAuthority("write"),
                    mcp=McpTool(receipt_fields=("identity_id",)),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict])
    def create_identity(project_id: Annotated[ProjectId, Path()]) -> Identity:
        """Create an unnamed person in this project.

        Record names as known_as claims. People can share names and need no account.
        """

    @contract.route("GET", "/projects/{project_id}/identities", authority=ProjectAuthority("read"),
                    mcp=McpTool(page_limit=100),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_identities(
        project_id: Annotated[ProjectId, Path()],
        name: Annotated[str | None, Query(min_length=1, description="Match a name or alias, ignoring case and surrounding whitespace.")] = None,
        limit: Annotated[Int32, Query(ge=1, le=1000)] = 100,
        cursor: Annotated[str | None, Query(min_length=1, description="Continue this project's same listing.")] = None,
    ) -> Page[Identity]:
        """List people by ID, optionally matching a whole name.

        Each person appears once. Omit the filter to include unnamed people. A blank filter is invalid.
        """

    @contract.route("GET", "/search/identities", authority=ProjectAuthority("read"),
                    mcp=McpTool(page_limit=100),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def search_identities(
        project_id: Annotated[ProjectId, Query(description="The project to search.")],
        q: Annotated[str, Query(min_length=1, max_length=256, description="The start of any word in a name or alias, or words remembered from a linked card.")],
        limit: Annotated[Int32, Query(ge=1, le=100)] = 20,
        cursor: Annotated[str | None, Query(min_length=1, max_length=8192, description="Continue the same project and query.")] = None,
    ) -> Page[IdentitySearchHit]:
        """Find people by name, alias or the subject of a linked card.

        Ignore case and surrounding whitespace for names. Whole names come first, then prefixes at
        the start of a name, then prefixes starting at later words. Repeat that order for spelling
        variants ignoring Latin accents and matching straight and curly apostrophes.

        Search titles, bodies and tags for the phrase. If no live card linked to a person in
        this project matches it, try all the words in any order on one card. Quotes and words
        like OR never act as operators. People found only through cards follow by best card
        relevance. Ties use identity ID. A mention does not establish expertise.
        """

    @contract.route("GET", "/projects/{project_id}/identities/{identity_id}/briefing",
                    authority=ProjectAuthority("read"), mcp=McpTool(page_limit=20),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def get_identity_briefing(
        project_id: Annotated[ProjectId, Path()],
        identity_id: Annotated[IdentityId, Path()],
        since: Annotated[DateTime, Query(description="Start of recent activity, inclusive.")],
        as_of: Annotated[DateTime, Query(description="End of recent activity and start of upcoming meetings, inclusive.")],
        until: Annotated[DateTime, Query(description="End of upcoming meetings, inclusive.")],
        viewer_id: Annotated[IdentityId | None, Query(description="Require this co-participant or opposite promise role.")] = None,
        limit: Annotated[Int32, Query(ge=1, le=20, description="Maximum items in each section.")] = 5,
    ) -> IdentityBriefing:
        """Catch up on one person from explicit project records.

        Give ordered RFC 3339 seconds with offsets. Calendar days use the written dates of the bounds.
        Recent card links and Resource claims use source updates. Meeting participants need kind meeting
        and a matching occurred or start date. Neither participation nor a scheduled start proves attendance.
        For outstanding meetings without any occurred date, starts from since up to but excluding as_of
        are unconfirmed. Starts from as_of through until are upcoming. A start today without a time
        stays upcoming all day. Check both recorded_days and recorded_instants for the latest recorded meeting.
        Compare matching dates in the caller's time zone. A calendar day has no time of day.
        Open responsibilities and promises include overdue and undated work outside the window.
        Milestone ties use ascending milestone ID. The more list identifies truncated sections.

        Supply viewer_id to narrow meetings and promises to two people. Without it, never assume the
        caller is the other party. Open the returned cards, Resources and claims to check the evidence.
        """

    @contract.route("GET", "/projects/{project_id}/identities/{identity_id}", authority=ProjectAuthority("read"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def get_identity(
        project_id: Annotated[ProjectId, Path()],
        identity_id: Annotated[IdentityId, Path()],
    ) -> Identity:
        """Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name."""

    @contract.route("GET", "/projects/{project_id}/identities/{identity_id}/backlinks",
                    authority=ProjectAuthority("read"),
                    resource_operation=ResourceOperation("Identity", "identity_id", "linkable", "backlinks"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_identity_backlinks(
        project_id: Annotated[ProjectId, Path()],
        identity_id: Annotated[IdentityId, Path()],
        include_deleted: Annotated[bool, Query(description="Include links from cards in the trash.")] = False,
    ) -> list[Link]:
        """List the cards that refer to a person in this project, newest link first.

        Group by kind to distinguish authorship, mentions and subject matter. Open each card by source_id.
        Purged cards never appear. An Identity missing from this project is not found.
        """

    @contract.route("PUT", "/projects/{project_id}/identities/{identity_id}/preferred-name",
                    authority=ProjectAuthority("write"),
                    mcp=McpTool(destructive=True),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict])
    def set_preferred_name(
        project_id: Annotated[ProjectId, Path()],
        identity_id: Annotated[IdentityId, Path()],
        choice: Annotated[PreferredName, Body()],
    ) -> Identity:
        """Choose or clear a person's display name, keeping all their aliases.

        A stale choice is a conflict. The new name must be a live text claim about this person.
        """

    @contract.route("POST", "/projects/{project_id}/claims", authority=ProjectAuthority("write"),
                    mcp=McpTool(receipt_fields=("claim_id",)),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict])
    def add_claim(project_id: Annotated[ProjectId, Path()], claim: Annotated[NewClaim, Body()]) -> Claim:
        """Record a name, fact, relationship or correction with its own ID.

        Names must contain a non-whitespace character. Holder keeps the original spelling.
        References must be in this project. A correction cites the original without withdrawing it.
        Record independent accounts separately, even when they agree.
        Use confirm_git_author for git_author claims. The exact text is Name <email> on an Identity.
        Use propose_identity_match and decide_identity_match for same_person_as and same_person_decision.
        These two properties require undated claims without corrects. Withdraw a mistaken one by ID.
        """

    @contract.route("GET", "/projects/{project_id}/claims/{claim_id}", authority=ProjectAuthority("read"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def get_claim(project_id: Annotated[ProjectId, Path()], claim_id: Annotated[ClaimId, Path()]) -> Claim:
        """Read a claim by ID, including a withdrawn claim or one whose evidence is no longer available."""

    @contract.route("GET", "/projects/{project_id}/claims", authority=ProjectAuthority("read"),
                    mcp=McpTool(page_limit=100),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_claims(
        project_id: Annotated[ProjectId, Path()],
        object_type: Annotated[Literal["identity", "card", "resource", "claim"], Query()],
        object_id: Annotated[str, Query(min_length=1)],
        scope: Annotated[Literal["about", "incoming", "relationships"], Query()] = "about",
        limit: Annotated[Int32, Query(ge=1, le=1000)] = 100,
        cursor: Annotated[str | None, Query(min_length=1, description="Continue for the same project, object and scope.")] = None,
    ) -> Page[Claim]:
        """Read claims about an object, incoming relationships or relationships in either direction.

        Pages are ordered by claim ID, including withdrawn assertions and references to unavailable objects.
        A relationship to the same object appears once.
        """

    @contract.route("GET", "/projects/{project_id}/git-authors",
                    authority=ProjectAuthority("read"), mcp=McpTool(page_limit=50),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, HistoryUnavailable])
    def list_git_authors(
        project_id: Annotated[ProjectId, Path()],
        limit: Annotated[Int32, Query(ge=1, le=200)] = 50,
        cursor: Annotated[str | None, Query(min_length=1, description="Continue the same project's commit walk.")] = None,
    ) -> Page[GitAuthorObservation]:
        """Review recorded Git authors, one observation per commit, newest first in project history order.

        Repeated authors retain their individual commit IDs and author times. No host lookup is made.
        """

    @contract.route("GET", "/projects/{project_id}/git-contributors",
                    authority=ProjectAuthority("read"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, HistoryUnavailable])
    def list_git_contributors(
        project_id: Annotated[ProjectId, Path()],
        limit: Annotated[Int32, Query(ge=1, le=200, description="Commits to examine before grouping.")] = 200,
        cursor: Annotated[str | None, Query(min_length=1, description="Resume this project's contributor walk.")] = None,
    ) -> GitContributorPage:
        """Group a page of local commits by contributor, resolving every pair at its own author time.

        Walk from HEAD in the same order as list_git_authors. Combine pages by identity_id for resolved
        people and by state, name and email otherwise. Counts and date ranges cover this page only.
        """

    @contract.route("POST", "/projects/{project_id}/git-authors/claims",
                    authority=ProjectAuthority("write"), mcp=McpTool(destructive=True, receipt_fields=("claim_id",)),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict])
    def confirm_git_author(
        project_id: Annotated[ProjectId, Path()],
        confirmation: Annotated[GitAuthorConfirmation, Body()],
    ) -> Claim:
        """Record the user's explicit Git author association. This creates a git_author text claim on the person.

        Use the exact name and email from list_git_authors. Both must be nonblank with no angle brackets or
        line breaks. Never infer consent or account ownership from an address. Use withdraw_claim to undo.
        """

    @contract.route("POST", "/projects/{project_id}/git-authors/review",
                    authority=ProjectAuthority("write"), mcp=McpTool(destructive=True),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, HistoryUnavailable, Conflict])
    def apply_git_author_review(
        project_id: Annotated[ProjectId, Path()],
        review: Annotated[GitAuthorReview, Body()],
    ) -> GitAuthorReviewResult:
        """Apply a confirmed contributor review after checking HEAD and each pair's live evidence.

        Review commits with list_git_authors, resolve_git_author and list_git_author_claims.
        On conflict preview again. A correction can change the person or dates for the same pair.
        A withdrawal alone takes no new person, period, reviewer or source. No private choice changes.
        """

    @contract.route("GET", "/projects/{project_id}/git-authors/claims",
                    authority=ProjectAuthority("read"), mcp=McpTool(page_limit=100),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_git_author_claims(
        project_id: Annotated[ProjectId, Path()],
        identity_id: Annotated[IdentityId | None, Query(description="Only this person's associations.")] = None,
        limit: Annotated[Int32, Query(ge=1, le=1000)] = 100,
        cursor: Annotated[str | None, Query(min_length=1, description="Continue the same listing.")] = None,
    ) -> Page[Claim]:
        """Inspect unwithdrawn Git author associations in claim ID order, including past and future periods."""

    @contract.route("GET", "/projects/{project_id}/contributor-accounts",
                    authority=ProjectAuthority("read"), mcp=McpTool(page_limit=100),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_contributor_accounts(
        project_id: Annotated[ProjectId, Path()],
        as_of: Annotated[Timestamp, Query(description="When the association must apply, in Unix seconds.")],
        limit: Annotated[Int32, Query(ge=1, le=1000)] = 100,
        cursor: Annotated[str | None, Query(min_length=1, description="Continue the same project and time.")] = None,
    ) -> Page[Claim]:
        """List explicit account claims about people in this project, in claim ID order.

        Only unwithdrawn account values applicable at as_of. These associations confer no access and
        establish no authorship. Compare account IDs only within their service and host.
        """

    @contract.route("GET", "/projects/{project_id}/git-authors/resolve",
                    authority=ProjectAuthority("read"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def resolve_git_author(
        project_id: Annotated[ProjectId, Path()],
        name: Annotated[str, Query(description="Exact Git author name.")],
        email: Annotated[str, Query(description="Exact Git author email.")],
        authored_at: Annotated[Timestamp, Query(description="Author time in Unix seconds.")],
    ) -> GitAuthorResolution:
        """Resolve the exact author pair at the commit's author time using only explicit project claims.

        Competing people remain ambiguous. The fallback holder@localhost always stays unknown.
        Contact details, host logins, the current remote and same-person links never assign commits.
        """

    @contract.route("POST", "/projects/{project_id}/identities/{identity_id}/matches",
                    authority=ProjectAuthority("write"), mcp=McpTool(receipt_fields=("claim_id",)),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict])
    def propose_identity_match(
        project_id: Annotated[ProjectId, Path()],
        identity_id: Annotated[IdentityId, Path()],
        proposal: Annotated[IdentityMatchProposal, Body()],
    ) -> Claim:
        """Propose that two project records describe one person. This records a same_person_as claim.

        A proposal alone never joins the records. Keep the returned claim_id to confirm, decline or withdraw it.
        """

    @contract.route("POST", "/projects/{project_id}/claims/{claim_id}/decision",
                    authority=ProjectAuthority("write"), mcp=McpTool(destructive=True, receipt_fields=("claim_id",)),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict])
    def decide_identity_match(
        project_id: Annotated[ProjectId, Path()],
        claim_id: Annotated[ClaimId, Path()],
        review: Annotated[IdentityMatchReview, Body()],
    ) -> Claim:
        """Record an explicit confirmation or decline of a live same_person_as proposal.

        Never infer a decision from a name, email address or account. Conflicting decisions stay disputed.
        Use withdraw_claim on a decision to undo it or on its proposal to retire all its decisions.
        """

    @contract.route("GET", "/projects/{project_id}/identities/{identity_id}/group",
                    authority=ProjectAuthority("read"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def get_identity_group(
        project_id: Annotated[ProjectId, Path()],
        identity_id: Annotated[IdentityId, Path()],
    ) -> IdentityGroup:
        """Find the records currently treated as one person and the evidence for each link.

        Follow confirmed pairs in either direction, including chains and cycles. A decline blocks that direct
        pair, even with a confirmation. Other confirmed paths can still connect its endpoints.
        Use get_claim to inspect sources. Read each member separately for its original cards and commitments.
        Grouping changes no IDs, private choices, attribution or permissions.
        """

    @contract.route("POST", "/projects/{project_id}/resources/{resource_id}/attributions",
                    authority=ProjectAuthority("write"), mcp=McpTool(destructive=True, receipt_fields=("claim_id",)),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict])
    def add_resource_attribution(
        project_id: Annotated[ProjectId, Path()],
        resource_id: Annotated[ResourceId, Path()],
        attribution: Annotated[NewResourceAttribution, Body()],
    ) -> Claim:
        """Record one person's role on a Resource without editing the Resource.

        Only link a person explicitly identified by the caller. A spelling alone cannot identify someone.
        A cited credit must match the current metadata. Open the returned source claim for its exact text.
        For disputed authorship add independent claims. Supply replaces only to correct a specific match.
        The new claim cites the withdrawn original in corrects. Use withdraw_claim to retract without replacing.
        """

    @contract.route("GET", "/projects/{project_id}/resources/{resource_id}/attributions",
                    authority=ProjectAuthority("read"), mcp=McpTool(page_limit=100),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_resource_attributions(
        project_id: Annotated[ProjectId, Path()],
        resource_id: Annotated[ResourceId, Path()],
        role: Annotated[ResourceRole | None, Query(description="Only this role.")] = None,
        limit: Annotated[Int32, Query(ge=1, le=1000)] = 100,
        cursor: Annotated[str | None, Query(min_length=1, description="Continue for the same Resource and role.")] = None,
    ) -> Page[Claim]:
        """List active attributions on this Resource in claim ID order, one per assertion.

        Open each target Identity and follow source for evidence. Independent assertions may disagree.
        Read the Resource itself for the original credit order.
        """

    @contract.route("GET", "/projects/{project_id}/identities/{identity_id}/attributions",
                    authority=ProjectAuthority("read"), mcp=McpTool(page_limit=100),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_identity_attributions(
        project_id: Annotated[ProjectId, Path()],
        identity_id: Annotated[IdentityId, Path()],
        role: Annotated[ResourceRole | None, Query(description="Only this role.")] = None,
        limit: Annotated[Int32, Query(ge=1, le=1000)] = 100,
        cursor: Annotated[str | None, Query(min_length=1, description="Continue for the same person and role.")] = None,
    ) -> Page[Claim]:
        """List this person's active Resource attributions in claim ID order, one per assertion.

        Open the subject Resource for the work and follow source for evidence. Withdrawn claims and
        unavailable Resources are absent. Use list_claims for the full history.
        """

    @contract.route("POST", "/projects/{project_id}/claims/{claim_id}/withdraw",
                    authority=ProjectAuthority("write"),
                    mcp=McpTool(destructive=True, idempotent=True),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict])
    def withdraw_claim(project_id: Annotated[ProjectId, Path()], claim_id: Annotated[ClaimId, Path()]) -> Claim:
        """Withdraw one assertion without deleting it or changing any other assertions.

        Repeating this operation returns the same record. A withdrawn name stops matching name searches.
        """
