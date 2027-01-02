from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.card_prompt import CardPrompt
    from ..models.tag_occurrence import TagOccurrence


T = TypeVar("T", bound="Card")


@_attrs_define
class Card:
    """A card, with its content and tags.

    Attributes:
        card_id (str):
        project_id (str):
        title (str): The card's title.
        rel_path (str): The card's file, relative to the project's root.
        parent_card_id (None | str): The card's parent; null for a root card.
        sort_key (float): The card's place among its siblings; lower comes first.
        created_at (int): When the card was created.
        updated_at (int): When the card was last changed.
        deleted_at (int | None): When the card was moved to the trash; null when it is not in the trash.
        card_type (None | str): What kind of card this is: null for a plain card, ai for a prompt and its reply, thread
            for the parent
            of a conversation's cards, and script for a program. It is set when the card is made. A newer Holder may write
            others: show such a card,
            but don't offer to edit it.
        content (str): The card's body.
        revision (str):
        tags (list[str]): The card's normalized tags: those Holder keeps with the card, and those written in its
            content. Tags written
            in an AI card's or a thread's content don't count, as nobody chose them.
        tag_occurrences (list[TagOccurrence]): Each tag written in the content that counts as the card's, in order.
        removable_tags (list[str]): The tags remove_card_tag would take off the card: those not written in its content.
            A tag written in the
            content stays until the content is edited.
        prompted (CardPrompt | None): The prompt behind the card's content; null for a card with none, such as a plain
            one.
        written_by_ai (bool): Whether the title and body still match text credited to an assistant. An attribution,
            never a permission.
    """

    card_id: str
    project_id: str
    title: str
    rel_path: str
    parent_card_id: None | str
    sort_key: float
    created_at: int
    updated_at: int
    deleted_at: int | None
    card_type: None | str
    content: str
    revision: str
    tags: list[str]
    tag_occurrences: list[TagOccurrence]
    removable_tags: list[str]
    prompted: CardPrompt | None
    written_by_ai: bool

    def to_dict(self) -> dict[str, Any]:
        from ..models.card_prompt import CardPrompt

        card_id = self.card_id

        project_id = self.project_id

        title = self.title

        rel_path = self.rel_path

        parent_card_id: None | str
        parent_card_id = self.parent_card_id

        sort_key = self.sort_key

        created_at = self.created_at

        updated_at = self.updated_at

        deleted_at: int | None
        deleted_at = self.deleted_at

        card_type: None | str
        card_type = self.card_type

        content = self.content

        revision = self.revision

        tags = self.tags

        tag_occurrences = []
        for tag_occurrences_item_data in self.tag_occurrences:
            tag_occurrences_item = tag_occurrences_item_data.to_dict()
            tag_occurrences.append(tag_occurrences_item)

        removable_tags = self.removable_tags

        prompted: dict[str, Any] | None
        if isinstance(self.prompted, CardPrompt):
            prompted = self.prompted.to_dict()
        else:
            prompted = self.prompted

        written_by_ai = self.written_by_ai

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card_id": card_id,
                "project_id": project_id,
                "title": title,
                "rel_path": rel_path,
                "parent_card_id": parent_card_id,
                "sort_key": sort_key,
                "created_at": created_at,
                "updated_at": updated_at,
                "deleted_at": deleted_at,
                "card_type": card_type,
                "content": content,
                "revision": revision,
                "tags": tags,
                "tag_occurrences": tag_occurrences,
                "removable_tags": removable_tags,
                "prompted": prompted,
                "written_by_ai": written_by_ai,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card_prompt import CardPrompt
        from ..models.tag_occurrence import TagOccurrence

        d = dict(src_dict)
        card_id = d.pop("card_id")

        project_id = d.pop("project_id")

        title = d.pop("title")

        rel_path = d.pop("rel_path")

        def _parse_parent_card_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        parent_card_id = _parse_parent_card_id(d.pop("parent_card_id"))

        sort_key = d.pop("sort_key")

        created_at = d.pop("created_at")

        updated_at = d.pop("updated_at")

        def _parse_deleted_at(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        deleted_at = _parse_deleted_at(d.pop("deleted_at"))

        def _parse_card_type(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        card_type = _parse_card_type(d.pop("card_type"))

        content = d.pop("content")

        revision = d.pop("revision")

        tags = cast(list[str], d.pop("tags"))

        tag_occurrences = []
        _tag_occurrences = d.pop("tag_occurrences")
        for tag_occurrences_item_data in _tag_occurrences:
            tag_occurrences_item = TagOccurrence.from_dict(tag_occurrences_item_data)

            tag_occurrences.append(tag_occurrences_item)

        removable_tags = cast(list[str], d.pop("removable_tags"))

        def _parse_prompted(data: object) -> CardPrompt | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                prompted_type_0 = CardPrompt.from_dict(data)

                return prompted_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(CardPrompt | None, data)

        prompted = _parse_prompted(d.pop("prompted"))

        written_by_ai = d.pop("written_by_ai")

        card = cls(
            card_id=card_id,
            project_id=project_id,
            title=title,
            rel_path=rel_path,
            parent_card_id=parent_card_id,
            sort_key=sort_key,
            created_at=created_at,
            updated_at=updated_at,
            deleted_at=deleted_at,
            card_type=card_type,
            content=content,
            revision=revision,
            tags=tags,
            tag_occurrences=tag_occurrences,
            removable_tags=removable_tags,
            prompted=prompted,
            written_by_ai=written_by_ai,
        )

        return card
