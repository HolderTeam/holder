from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.card_history_save import CardHistorySave
    from ..models.history_author import HistoryAuthor


T = TypeVar("T", bound="CardHistoryEntry")


@_attrs_define
class CardHistoryEntry:
    """One displayed card change, possibly grouping adjacent autosaves.

    Attributes:
        first_oid (str): The first commit in the entry.
        last_oid (str): The last commit in the entry.
        parent_oids (list[str]): Parents of the first commit.
        visible_parent_oids (list[str]): Direct parents represented on this page; omitted connections must not be
            inferred.
        author (HistoryAuthor): The author recorded on a Git commit.
        started_at (int): When the first commit was authored.
        ended_at (int): When the last commit was committed.
        kind (str): The kind of change shown: attached, detached, attachment_text and attachment_translation are
            events of the card's attachments.
        summary (str): A short description of the change.
        commit_count (int): The number of commits grouped in this entry.
        is_merge (bool): Whether this entry includes a merge commit.
        saves (list[CardHistorySave]): Exact saved commits in chronological order.
        resource_id (str | Unset):
        linked_resource_id (str | Unset):
        resource_title (str | Unset): For an attachment event, the first line of the file's text, else its file name;
            for an
            attachment that no longer exists, its label.
        language (str | Unset): For a translation event, the language translated into.
    """

    first_oid: str
    last_oid: str
    parent_oids: list[str]
    visible_parent_oids: list[str]
    author: HistoryAuthor
    started_at: int
    ended_at: int
    kind: str
    summary: str
    commit_count: int
    is_merge: bool
    saves: list[CardHistorySave]
    resource_id: str | Unset = UNSET
    linked_resource_id: str | Unset = UNSET
    resource_title: str | Unset = UNSET
    language: str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        first_oid = self.first_oid

        last_oid = self.last_oid

        parent_oids = self.parent_oids

        visible_parent_oids = self.visible_parent_oids

        author = self.author.to_dict()

        started_at = self.started_at

        ended_at = self.ended_at

        kind = self.kind

        summary = self.summary

        commit_count = self.commit_count

        is_merge = self.is_merge

        saves = []
        for saves_item_data in self.saves:
            saves_item = saves_item_data.to_dict()
            saves.append(saves_item)

        resource_id = self.resource_id

        linked_resource_id = self.linked_resource_id

        resource_title = self.resource_title

        language = self.language

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "first_oid": first_oid,
                "last_oid": last_oid,
                "parent_oids": parent_oids,
                "visible_parent_oids": visible_parent_oids,
                "author": author,
                "started_at": started_at,
                "ended_at": ended_at,
                "kind": kind,
                "summary": summary,
                "commit_count": commit_count,
                "is_merge": is_merge,
                "saves": saves,
            }
        )
        if resource_id is not UNSET:
            field_dict["resource_id"] = resource_id
        if linked_resource_id is not UNSET:
            field_dict["linked_resource_id"] = linked_resource_id
        if resource_title is not UNSET:
            field_dict["resource_title"] = resource_title
        if language is not UNSET:
            field_dict["language"] = language

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card_history_save import CardHistorySave
        from ..models.history_author import HistoryAuthor

        d = dict(src_dict)
        first_oid = d.pop("first_oid")

        last_oid = d.pop("last_oid")

        parent_oids = cast(list[str], d.pop("parent_oids"))

        visible_parent_oids = cast(list[str], d.pop("visible_parent_oids"))

        author = HistoryAuthor.from_dict(d.pop("author"))

        started_at = d.pop("started_at")

        ended_at = d.pop("ended_at")

        kind = d.pop("kind")

        summary = d.pop("summary")

        commit_count = d.pop("commit_count")

        is_merge = d.pop("is_merge")

        saves = []
        _saves = d.pop("saves")
        for saves_item_data in _saves:
            saves_item = CardHistorySave.from_dict(saves_item_data)

            saves.append(saves_item)

        resource_id = d.pop("resource_id", UNSET)

        linked_resource_id = d.pop("linked_resource_id", UNSET)

        resource_title = d.pop("resource_title", UNSET)

        language = d.pop("language", UNSET)

        card_history_entry = cls(
            first_oid=first_oid,
            last_oid=last_oid,
            parent_oids=parent_oids,
            visible_parent_oids=visible_parent_oids,
            author=author,
            started_at=started_at,
            ended_at=ended_at,
            kind=kind,
            summary=summary,
            commit_count=commit_count,
            is_merge=is_merge,
            saves=saves,
            resource_id=resource_id,
            linked_resource_id=linked_resource_id,
            resource_title=resource_title,
            language=language,
        )

        return card_history_entry
