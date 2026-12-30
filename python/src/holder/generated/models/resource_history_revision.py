from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.history_author import HistoryAuthor


T = TypeVar("T", bound="ResourceHistoryRevision")


@_attrs_define
class ResourceHistoryRevision:
    """A commit that created, removed or changed resource metadata against its first parent.

    Attributes:
        oid (str): The full commit ID.
        author (HistoryAuthor): The author recorded on a Git commit.
        committed_at (int): When the revision was committed.
        message (str): The commit message. Where Git's history has only the ID of a card, file or storage location, this
            has its name.
    """

    oid: str
    author: HistoryAuthor
    committed_at: int
    message: str

    def to_dict(self) -> dict[str, Any]:
        oid = self.oid

        author = self.author.to_dict()

        committed_at = self.committed_at

        message = self.message

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "oid": oid,
                "author": author,
                "committed_at": committed_at,
                "message": message,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.history_author import HistoryAuthor

        d = dict(src_dict)
        oid = d.pop("oid")

        author = HistoryAuthor.from_dict(d.pop("author"))

        committed_at = d.pop("committed_at")

        message = d.pop("message")

        resource_history_revision = cls(
            oid=oid,
            author=author,
            committed_at=committed_at,
            message=message,
        )

        return resource_history_revision
