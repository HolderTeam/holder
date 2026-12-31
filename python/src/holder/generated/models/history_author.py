from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.history_attribution import HistoryAttribution


T = TypeVar("T", bound="HistoryAuthor")


@_attrs_define
class HistoryAuthor:
    """The author recorded on a Git commit.

    Attributes:
        name (str): The author's name.
        email (str): The author's email address.
        username (None | str): A username suggested by a recognised no-reply address, or null. This does not establish
            account ownership.
        attribution (HistoryAttribution | Unset): The project's current interpretation of a Git author. It confers no
            access or proof of authorship.
    """

    name: str
    email: str
    username: None | str
    attribution: HistoryAttribution | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        name = self.name

        email = self.email

        username: None | str
        username = self.username

        attribution: dict[str, Any] | Unset = UNSET
        if not isinstance(self.attribution, Unset):
            attribution = self.attribution.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "name": name,
                "email": email,
                "username": username,
            }
        )
        if attribution is not UNSET:
            field_dict["attribution"] = attribution

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.history_attribution import HistoryAttribution

        d = dict(src_dict)
        name = d.pop("name")

        email = d.pop("email")

        def _parse_username(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        username = _parse_username(d.pop("username"))

        _attribution = d.pop("attribution", UNSET)
        attribution: HistoryAttribution | Unset
        if isinstance(_attribution, Unset):
            attribution = UNSET
        else:
            attribution = HistoryAttribution.from_dict(_attribution)

        history_author = cls(
            name=name,
            email=email,
            username=username,
            attribution=attribution,
        )

        return history_author
