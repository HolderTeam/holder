"""Cards: the notes a project holds, arranged in a hierarchy."""

from typing import Annotated, Literal

from authoring import (
    MISSING,
    Editable,
    Field,
    Float64,
    Input,
    Int32,
    Int64,
    Linkable,
    Listed,
    Prompted,
    Record,
    Resource,
    ResourceField,
    Runnable,
    Searchable,
    Taggable,
    Timestamp,
    Trashable,
    Tree,
    Versioned,
)

from ..projects.ids import ProjectId

type CardId = Annotated[str, Field(min_length=1)]
"""A card's ID, unique within its project. Copies of a project, such as a fork, keep their card IDs."""

type Tag = Annotated[str, Field(min_length=1)]
"""A tag, without the leading #, matched without case. A tag starts with an ASCII letter and holds only ASCII
letters, digits, _, / and -; a hex colour such as fff is not a tag."""


class CardSummary(Record):
    """Just enough to name a card, as in a reference or a backlink."""

    card_id: CardId
    """The card's ID."""
    title: str
    """The card's title."""
    deleted_at: Timestamp | None
    """When the card was moved to the trash; null when it is not in the trash."""


class CardNeighbours(Record):
    """The cards around a live card: edited just before and after it, and beside it among its siblings."""

    newer: CardSummary | None
    """The live card in the project edited next after this one; null when this one was edited last. Cards edited in
    the same second are ordered by card ID."""
    older: CardSummary | None
    """The live card in the project edited just before this one; null when this one was edited first."""
    next_sibling: CardSummary | None
    """The live sibling after this one, in sibling order; null when it is the last."""
    previous_sibling: CardSummary | None
    """The live sibling before this one, in sibling order; null when it is the first."""


class CardBreadcrumb(Record):
    """One project or live card in a card's path from its project root."""

    kind: Literal["project", "card"]
    """Whether this step names the project or a card."""
    id: str
    """The project or card ID."""
    title: str
    """The project or card title."""


type CardRevision = Annotated[str, Field(min_length=40, max_length=40)]
"""The Git blob ID of a card's file, exactly as Holder read it. Two reads with one revision found the same file."""


class CardMetadata(Resource):
    """Everything about a card except its content."""

    card_id: CardId
    """The card's ID."""
    project_id: ProjectId
    """The project the card belongs to."""
    title: Annotated[
        str,
        ResourceField(
            input_type=Annotated[str, Field(min_length=1)], create=Input(), update=Input(doc="The card's new title.")
        ),
    ]
    """The card's title."""
    rel_path: str
    """The card's file, relative to the project's root."""
    parent_card_id: Annotated[
        CardId | None,
        ResourceField(
            create=Input(default=None, doc="The card's parent; null or omitted for a root card."),
            update=Input(doc="The card's new parent; null makes it a root card."),
        ),
    ]
    """The card's parent; null for a root card."""
    sort_key: Annotated[
        Float64,
        ResourceField(
            create=Input(default=MISSING, doc="The card's place among its siblings; omit to let Holder choose."),
            update=Input(doc="The card's new place among its siblings."),
        ),
    ]
    """The card's place among its siblings; lower comes first."""
    created_at: Annotated[
        Timestamp,
        ResourceField(create=Input(default=MISSING, doc="When the card was created, for imports; omit for now.")),
    ]
    """When the card was created."""
    updated_at: Annotated[
        Timestamp,
        ResourceField(
            create=Input(default=MISSING, doc="When the card was last changed, for imports; omit to use created_at."),
            update=Input(doc="When the card was changed, for imports; omit for now."),
        ),
    ]
    """When the card was last changed."""
    deleted_at: Timestamp | None
    """When the card was moved to the trash; null when it is not in the trash."""
    card_type: Annotated[
        str | None,
        ResourceField(
            input_type=Literal["plain", "script"],
            create=Input(
                default="plain",
                doc="script for a program, whose first block of Python is its code. "
                "Holder makes the other types itself.",
            ),
        ),
    ]
    """What kind of card this is: null for a plain card, ai for a prompt and its reply, thread for the parent
    of a conversation's cards, and script for a program. It is set when the card is made. A newer Holder may write others: show such a card,
    but don't offer to edit it."""


class CardPrompt(Record):
    """What an AI card was asked, what answered, and how that ended. The answer is the card's content."""

    prompt: str
    """What was asked."""
    provider: str | None
    """The service that answered, or null when it isn't known."""
    model: str | None
    """The model that answered, or null when it isn't known."""
    outcome: str | None
    """How the run ended: answered; length, filtered or other when the service stopped before the reply was
    finished; declined when the reply is the model's explanation for not answering; or failed. Null while it runs,
    or if Holder stopped before it ended."""
    failure: str | None
    """Why a failed run failed, in Holder's words."""
    proposal: str | None
    """Holder's details, as JSON, of the changes the reply proposes for a person to review; null when it proposes
    none."""


class CardListItem(CardMetadata):
    """A card in a listing."""

    child_count: Int32 | MISSING = MISSING
    """The card's live children; present when asked for."""
    content: str | MISSING = MISSING
    """The card's body; present when asked for."""
    revision: CardRevision | MISSING = MISSING
    """The revision the content came from; present with it."""
    prompted: CardPrompt | MISSING = MISSING
    """What an AI card was asked and how that ended; present with the content, for AI cards only."""


class TagOccurrence(Record):
    """A tag written in a card's content."""

    tag: str
    """The normalized tag."""
    byte_start: Int64
    """Inclusive byte offset of the leading # in the content."""
    byte_end: Int64
    """Exclusive byte offset after the tag's name."""


class Card(
    CardMetadata,
    Versioned,
    Linkable,
    Searchable,
    Trashable,
    Tree,
    Editable,
    Listed,
    Taggable,
    Prompted,
    Runnable,
    collection="/projects/{project_id}/cards",
    identity="card_id",
    project_authority=True,
):
    """A card, with its content and tags."""

    content: Annotated[str, ResourceField(create=Input(default=""), update=Input(doc="The card's new body."))]
    """The card's body."""
    revision: CardRevision
    """Which saved state of the card this is. Send it as base_revision when changing the title or content."""
    tags: list[str]
    """The card's normalized tags: those Holder keeps with the card, and those written in its content. Tags written
    in an AI card's or a thread's content don't count, as nobody chose them."""
    tag_occurrences: list[TagOccurrence]
    """Each tag written in the content that counts as the card's, in order."""
    removable_tags: list[str]
    """The tags remove_card_tag would take off the card: those not written in its content. A tag written in the
    content stays until the content is edited."""
    prompted: CardPrompt | None
    """The prompt behind the card's content; null for a card with none, such as a plain one."""
    written_by_ai: Annotated[
        bool,
        ResourceField(create=Input(default=False, doc="Credit an assistant for this card's initial text.")),
    ]
    """Whether the title and body still match text credited to an assistant. An attribution, never a permission."""


NewCard = Card.create_record(
    "NewCard",
    doc="A card to create.",
    fields=(
        "title", "content", "parent_card_id", "sort_key", "created_at", "updated_at", "written_by_ai", "card_type",
    ),
)


class CardUpdateOptions(Record):
    """How to change a card's text."""

    base_revision: CardRevision | MISSING = MISSING
    """The revision the new title or content was written from. Required to change either, unless overwrite is true."""
    overwrite: bool = False
    """Replace the title and content whatever they are now, losing any change made since they were read. Not with
    base_revision."""


CardUpdate = Card.update_record(
    "CardUpdate",
    doc="Changes to a card. Each field left out keeps its value.",
    fields=("title", "content", "parent_card_id", "sort_key", "updated_at"),
    options=CardUpdateOptions,
)


class CardVersionToKeep(Record):
    """New text for a card, and the version of the card it replaces."""

    replaced_revision: CardRevision
    """The revision the new text replaces, which is kept as a separate card."""
    title: Annotated[str, Field(min_length=1)] | MISSING = MISSING
    """The card's new title. Left out, the title stays as it is."""
    content: str
    """The card's new body, which can be empty."""


class KeptCardVersions(Record):
    """A card's two versions, each now a card."""

    card: Card
    """The card, with the new text."""
    copy_card: Card | None
    """A new card holding the version that was replaced; null when the new text is what the card already had."""


class CardMove(Record):
    """Where to move a card, relative to another card or among its siblings."""

    intent: Literal["into", "before", "after", "left", "right", "to_start", "to_end", "up_level"]
    """into makes the card target_card_id's last child; before and after place it beside target_card_id, as its
    sibling; left and right move it past its previous or next sibling, and past any the main lists leave out, or
    for an AI card or thread any of another type; to_start and to_end make it the first or
    last of its siblings; up_level makes it its grandparent's last child."""
    target_card_id: CardId | MISSING = MISSING
    """The card to move into, before or after; required for those intents, and ignored by the others."""
    parent_card_id: CardId | None | MISSING = MISSING
    """For left, right, to_start and to_end: the parent among whose children to place it, null for the root
    cards; omit for its current parent. Ignored by the other intents."""


class CardMoveToProject(Record):
    """The project a card moves to, and where that project keeps the files attached to it."""

    project_id: ProjectId
    """The project to move the card to."""
    location_id: Annotated[str, Field(min_length=1)] | MISSING = MISSING
    """The storage location, in that project, for the attached files. May be left out when it has only one, or when
    nothing is attached."""


class MovedCard(Record):
    """The ID a card had, and the one it has in its new project."""

    old_card_id: CardId
    """The card's ID in the project it came from, where it is in the trash."""
    new_card_id: CardId
    """The card's ID in the project it moved to."""


class CardsMoved(Record):
    """A card in its new project, with what came along and what didn't."""

    card: Card
    """The card, in the project it moved to."""
    moved: list[MovedCard]
    """The card and every card below it, parents before their children."""
    people_left_behind: list[str]
    """The IDs of people the cards were linked to, or who are credited on their attached files. They are only known in
    the project the cards came from, so those links stayed there."""
    text_links_left_behind: Annotated[Int32, Field(ge=0)]
    """How many [[links]] in cards' text no longer find their card, because it is now in another project than the text,
    or because the other project had a card with that title already. The text is as it was."""


class TagCount(Record):
    """A tag and how many of a project's live cards carry it."""

    tag: Tag
    """The tag, normalized: in lower case."""
    card_count: Annotated[Int32, Field(ge=1)]
    """The live cards in the project that carry the tag: at least one, or the tag is not listed."""
