from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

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
        authored_at (int | Unset): Git author time used for attribution. Older servers return committed_at only.
    """

    oid: str
    author: HistoryAuthor
    committed_at: int
    message: str
    authored_at: int | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        oid = self.oid

        author = self.author.to_dict()

        committed_at = self.committed_at

        message = self.message

        authored_at = self.authored_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "oid": oid,
                "author": author,
                "committed_at": committed_at,
                "message": message,
            }
        )
        if authored_at is not UNSET:
            field_dict["authored_at"] = authored_at

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.history_author import HistoryAuthor

        d = dict(src_dict)
        oid = d.pop("oid")

        author = HistoryAuthor.from_dict(d.pop("author"))

        committed_at = d.pop("committed_at")

        message = d.pop("message")

        authored_at = d.pop("authored_at", UNSET)

        resource_history_revision = cls(
            oid=oid,
            author=author,
            committed_at=committed_at,
            message=message,
            authored_at=authored_at,
        )

        return resource_history_revision
