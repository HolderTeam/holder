"""Public cards operations."""

from typing import Annotated, Literal

from fastapi import Body, Path, Query

from authoring import (
    Contract,
    Editable,
    Field,
    Int32,
    Listed,
    McpTool,
    Parameter,
    ProjectAuthority,
    Prompted,
    Runnable,
    Taggable,
)
from authoring.routes import ResourceOperation

from ..errors import Conflict, DataCorrupted, KeyMissing, KeyringUnavailable, NotFound, RepositoryLocked
from ..pagination.models import Page
from ..projects.ids import ProjectId
from .errors import HierarchyInvalid, InvalidMove
from .models import (
    Card,
    CardBreadcrumb,
    CardId,
    CardListItem,
    CardMetadata,
    CardMove,
    CardMoveToProject,
    CardNeighbours,
    CardsMoved,
    CardVersionToKeep,
    KeptCardVersions,
    Tag,
    TagCount,
)
from .references import (
    CardReferenceCandidatePage,
    CardReferenceCandidatesRequest,
    CardReferenceResolveData,
    CardReferenceResolveRequest,
)


def register(contract: Contract) -> None:
    contract.resource_type(
        Card, None,
        doc="A plain card, which a person writes.",
        traits=(Editable, Listed, Taggable),
        without={
            Prompted: "No prompt produced it.",
            Runnable: "Python in a card is often only an example. A script is made on purpose.",
        },
    )
    contract.resource_type(
        Card, "ai",
        doc="A prompt and its reply.",
        traits=(Prompted,),
        without={
            Editable: "It records what the model wrote. Copying it to a plain card is how to build on it.",
            Listed: "It shows in its conversation, so the bot can't fill the main lists.",
            Taggable: "The tags in a reply are the model's, not the person's.",
            Runnable: "Code in a reply can be copied to a script.",
        },
    )
    contract.resource_type(
        Card, "thread",
        doc="A conversation, whose AI cards are its children.",
        traits=(),
        without={
            Editable: "Only its title is meant to be changed.",
            Listed: "The Assistant lists conversations.",
            Taggable: "It has no text of its own.",
            Prompted: "Each of its cards has its own prompt.",
            Runnable: "It has no text of its own.",
        },
    )
    contract.resource_type(
        Card, "script",
        doc="A small program: a description, and a block of Python.",
        traits=(Editable, Taggable, Runnable),
        without={
            Listed: "The project's Scripts list it, apart from what the person writes.",
            Prompted: "A person is responsible for it, whoever wrote it.",
        },
    )

    contract.resource(
        Card,
        "read",
        name="get_card",
        doc="""Fetch a card.

        A card in the trash or in another project is not found.
        """,
        errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
    )

    @contract.route("GET", "/projects/{project_id}/cards/{card_id}/metadata",
                    authority=ProjectAuthority("read"), errors=[NotFound])
    def get_card_metadata(project_id: Annotated[ProjectId, Path()], card_id: Annotated[CardId, Path()]) -> CardMetadata:
        """Fetch a live card's metadata without reading its content.

        A card in the trash or in another project is not found.
        """

    @contract.core_operation(errors=[NotFound])
    def get_card_any_state(project_id: ProjectId, card_id: CardId) -> CardMetadata:
        """Read a card's metadata in its owning project, including a card in Trash.

        Embedders use this to keep a card handle usable for restore and purge. It does
        not read the card's content or expose a cross-project lookup.
        """

    contract.resource(
        Card,
        "breadcrumbs",
        name="get_card_breadcrumbs",
        returns=list[CardBreadcrumb],
        doc="""Read a live card's path from its project root.

        The project comes first, then live ancestor cards and the requested card. A missing or trashed
        card is not found; a broken or cyclic ancestor chain is invalid.
        """,
        errors=[NotFound, HierarchyInvalid],
    )

    @contract.route("GET", "/projects/{project_id}/cards/{card_id}/neighbours",
                    authority=ProjectAuthority("read"), errors=[NotFound])
    def get_card_neighbours(project_id: Annotated[ProjectId, Path()], card_id: Annotated[CardId, Path()]) -> CardNeighbours:
        """Read the cards around a live card: edited just before and after it, and beside it among its siblings.

        Lets a client offer next and previous cards without listing the project. For a card the main views show, these
        are other cards they show; for an AI card or a thread, others of its type. A missing or trashed card is not
        found.
        """

    @contract.route("POST", "/card-references/resolve",
                    authority=ProjectAuthority("read", project_argument="request.project_id"), errors=[NotFound])
    def resolve_card_reference(
        request: Annotated[CardReferenceResolveRequest, Body()],
    ) -> CardReferenceResolveData:
        """Resolve a card reference within a project and deletion scope."""

    @contract.route("POST", "/card-references/candidates",
                    authority=ProjectAuthority("read", project_argument="request.project_id"), errors=[NotFound])
    def list_card_reference_candidates(
        request: Annotated[CardReferenceCandidatesRequest, Body()],
    ) -> CardReferenceCandidatePage:
        """List live card candidates for a reference, preserving the resolver's winning match kind."""

    contract.resource(
        Card,
        "list",
        name="list_cards",
        mcp=McpTool(
            page_limit=100,
            page_default=50,
            fixed={"include_content": False},
            description_note="This tool lists metadata. Use get_card to read one card body.",
        ),
        doc="""Page through a project's live cards.

        By default this is what the main views show: plain cards, and with tag also the AI cards and threads someone
        gave that tag. Pass card_type for the others, such as a conversation's cards with its ID as parent.

        Tag result views use updated_desc, which puts the latest card update first and breaks ties by descending card ID.
        Rebuilding the projection from the same card files preserves this order.

        Filters combine. Each page reads current data; iterating is not a snapshot.
        """,
        errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
        parameters=(
            Parameter(
                "parent",
                Annotated[
                    Literal["roots"] | CardId | None,
                    Query(
                        description="Omit for every level; roots selects root cards; a card ID selects its children."
                    ),
                ],
                default=None,
            ),
            Parameter("tag", Annotated[Tag | None, Query(description="Only cards with this tag.")], default=None),
            Parameter(
                "order",
                Annotated[
                    Literal["card_id_asc", "updated_desc", "sort_key_asc", "created_desc", "title_asc"],
                    Query(
                        description="updated_desc and created_desc put the latest first and break ties by descending "
                        "card ID; sort_key_asc follows sibling order; title_asc orders titles ignoring case (full Unicode "
                        "case folding with canonical normalisation, compared on the first 1,024 bytes) and breaks ties by card ID."
                    ),
                ],
                default="card_id_asc",
            ),
            Parameter(
                "limit",
                Annotated[Int32, Query(ge=1, le=5000, description="At most 1000 when include_content is true.")],
                default=200,
            ),
            Parameter(
                "cursor",
                Annotated[
                    Annotated[str, Field(min_length=1, max_length=8192)] | None,
                    Query(
                        description="The previous page's next_cursor. Keep the project, filters and order unchanged."
                    ),
                ],
                default=None,
            ),
            Parameter(
                "include_content", Annotated[bool, Query(description="Include each card's body, and an AI card's prompt.")], default=False
            ),
            Parameter(
                "include_child_count",
                Annotated[
                    bool,
                    Query(
                        description="Include each card's count of live children: those the main views show, or every "
                        "one when card_type is given."
                    ),
                ],
                default=False,
            ),
            Parameter(
                "card_type",
                Annotated[
                    Literal["any", "ai", "thread", "script"] | None,
                    Query(
                        description="Omit for the cards the main views show; any selects every card, including types "
                        "this Holder doesn't know; ai, thread and script select only that type."
                    ),
                ],
                default=None,
            ),
        ),
        returns=Page[CardListItem],
    )

    contract.resource(
        Card,
        "create",
        name="create_card",
        mcp=McpTool(receipt_fields=("card_id",)),
        doc="""Create a card.

        Fails with NotFound when the project or the parent does not exist. A parent that is a conversation, an AI
        card or a script is an InvalidArgument: the main views don't show those, so they wouldn't show the card either.
        """,
        errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
        body="card",
    )

    contract.resource(
        Card,
        "update",
        name="update_card",
        mcp=McpTool(destructive=True),
        doc="""Change a card.

        Each field left out keeps its value, and an update that leaves every field out changes nothing. The title and
        content are written first, then the parent and place, each as its own change in the project's history. A card
        in the trash or in another project is not found, and neither is a new parent that does not exist or is in the
        trash; a parent under the card itself, or a conversation, AI card or script as the parent of a plain card, is
        an InvalidMove.

        A new title or content needs base_revision, the revision it was written from. When the card has changed since,
        both changes are merged as Git merges a file, so the card returned may hold more than was sent. Changes to
        the same lines or lines next to each other, two different new titles, and a revision Holder can't find are a
        Conflict, and nothing is saved: read the card again and redo the change.
        """,
        errors=[NotFound, Conflict, InvalidMove, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
        body="update",
    )

    @contract.route("POST", "/projects/{project_id}/cards/{card_id}/keep-both",
                    authority=ProjectAuthority("write"),
                    errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def keep_both_card_versions(
        project_id: Annotated[ProjectId, Path()],
        card_id: Annotated[CardId, Path()],
        version: Annotated[CardVersionToKeep, Body()],
    ) -> KeptCardVersions:
        """Save a card's new text and keep the version it replaces as a separate card.

        For an editor whose text clashes with a change made elsewhere: update_card refuses it with Conflict, and this
        saves it without losing the other version. The version replaced becomes a new card, the last of the card's
        siblings, titled "<title> (conflicted copy)", with that version's text, tags, links and milestones. It is a
        conflict copy like those a sync makes, so compare_conflict_copy and the operations beside it work on it.

        Both cards are written as one change in the project's history. When the card is no longer at replaced_revision
        nothing is written and the error is Conflict: get the card again to see which version would now be replaced.
        """

    contract.resource(
        Card,
        "trash",
        name="trash_card",
        authority=ProjectAuthority("write", full_arguments=("children",)),
        mcp=McpTool(
            destructive=True,
            description_note="Omit children to promote live children into the card's place.",
        ),
        doc="""Move a card to the trash.

        The card and every card that changes with it are written as one change in the project's history. A card already
        in the trash, or in another project, is not found. A conversation always takes its cards with it, whatever
        children says. Returns the card as it is in the trash.
        """,
        errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
        parameters=(
            Parameter(
                "children",
                Annotated[
                    Literal["promote", "trash_subtree"],
                    Query(
                        description="promote moves the card's live children into its place among its siblings, keeping their own "
                        "descendants; trash_subtree moves every live descendant to the trash with it."
                    ),
                ],
                default="promote",
            ),
        ),
    )

    contract.resource(
        Card,
        "restore",
        name="restore_card",
        doc="""Restore a card from the trash.

        Restores this card only, except that a conversation brings back the cards trashed with it, and a reply brings
        back its conversation when that is in the trash too. It returns to its
        parent when that parent is live and reachable, otherwise to its nearest live, reachable ancestor or the top
        level. Children promoted when it was trashed stay where they are;
        descendants trashed with it stay in the trash, and come back under it when restored. A card in another
        project is not found, and one that is not in the trash is a Conflict.
        """,
        errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
    )

    contract.resource(
        Card,
        "move",
        name="move_card",
        parameters=(Parameter("move", Annotated[CardMove, Body()]),),
        doc="""Move a card in its project's hierarchy.

        When the card's new neighbours leave no room between their places, nearby siblings are re-spaced in the same
        change, keeping their order; other cards' sort_key values a caller holds may then be out of date. A card in the
        trash or in another project is not found, and neither is a target or parent that does not exist or is in the
        trash. A plain card can't go in a conversation or under an AI card, which the main views don't show: that is an
        InvalidMove. A move that changes nothing writes nothing.
        """,
        errors=[NotFound, InvalidMove, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked],
    )

    @contract.route("POST", "/projects/{project_id}/cards/{card_id}/move-to-project",
                    errors=[NotFound, Conflict, InvalidMove, KeyringUnavailable, KeyMissing, DataCorrupted,
                            RepositoryLocked])
    def move_card_to_project(
        project_id: Annotated[ProjectId, Path()],
        card_id: Annotated[CardId, Path()],
        destination: Annotated[CardMoveToProject, Body()],
    ) -> CardsMoved:
        """Move a card, and the cards below it, to another project.

        They go to the end of that project's top level, with their text, tags, milestones and attached files. Each gets
        a new ID, and its history there starts now. The originals go to the trash of the project they came from, whose
        history still has them, so anyone who shares that project can still read them.

        Links between these cards and others keep working, in both directions. [[Links]] in the text only do so between
        cards that move together, as they can't lead to another project. Links to people and to conversations
        with the Assistant stay behind, and so does text read from an attached file, which can be read again.

        Nothing moves, and the error is a Conflict, when an attached file can't be fetched, when the project has
        nowhere to keep it or several places and location_id doesn't say which, or when a script or a
        conversation with the Assistant is among the cards. Moving a card to the project it is in is an InvalidMove.
        """

    @contract.route("PUT", "/projects/{project_id}/cards/{card_id}/tags/{tag}",
                    authority=ProjectAuthority("write"),
                    resource_operation=ResourceOperation("Card", "card_id", "taggable", "add_tag"),
                    mcp=McpTool(idempotent=True),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def add_card_tag(
        project_id: Annotated[ProjectId, Path()],
        card_id: Annotated[CardId, Path()],
        tag: Annotated[Tag, Path()],
    ) -> Card:
        """Tag a card.

        The tag is kept with the card, apart from its content, which is not changed. A card that already carries the
        tag, kept with it or written in its content, is left as it is. A card in the trash or in another project is
        not found.
        """

    @contract.route("DELETE", "/projects/{project_id}/cards/{card_id}/tags/{tag}",
                    authority=ProjectAuthority("write"),
                    resource_operation=ResourceOperation("Card", "card_id", "taggable", "remove_tag"),
                    mcp=McpTool(destructive=True, idempotent=True),
                    errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def remove_card_tag(
        project_id: Annotated[ProjectId, Path()],
        card_id: Annotated[CardId, Path()],
        tag: Annotated[Tag, Path()],
    ) -> Card:
        """Take a tag off a card.

        A card that does not carry the tag is left as it is. Holder does not rewrite a card's content, so a tag that
        is written there is a Conflict, and the card is left as it is. A card in the trash or in another project is
        not found.
        """

    @contract.route("GET", "/projects/{project_id}/tags",
                    authority=ProjectAuthority("read"),
                    resource_operation=ResourceOperation("Project", "project_id", "taggable", "tag_counts"),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def list_project_tags(project_id: Annotated[ProjectId, Path()]) -> list[TagCount]:
        """List a project's tags.

        Each tag carried by a live card in the project, with how many carry it, by descending count and then by tag.
        """
