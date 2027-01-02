from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.my_commit_author_choice_mode import MyCommitAuthorChoiceMode

T = TypeVar("T", bound="MyCommitAuthorChoice")


@_attrs_define
class MyCommitAuthorChoice:
    """Confirm an exact preview or provide a custom pair. This never publishes an attribution claim.

    Attributes:
        expected_revision (None | str): Revision read before choosing. Null if no preference was saved.
        mode (MyCommitAuthorChoiceMode): Git and GitHub pin the previewed pair. Any later mismatch gives anonymous
            credit.
        name (str): Exact Git name to accept.
        email (str): Exact address to accept. Holder's fallback is reserved for anonymous or automatic credit.
    """

    expected_revision: None | str
    mode: MyCommitAuthorChoiceMode
    name: str
    email: str

    def to_dict(self) -> dict[str, Any]:
        expected_revision: None | str
        expected_revision = self.expected_revision

        mode = self.mode.value

        name = self.name

        email = self.email

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "expected_revision": expected_revision,
                "mode": mode,
                "name": name,
                "email": email,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)

        def _parse_expected_revision(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        expected_revision = _parse_expected_revision(d.pop("expected_revision"))

        mode = MyCommitAuthorChoiceMode(d.pop("mode"))

        name = d.pop("name")

        email = d.pop("email")

        my_commit_author_choice = cls(
            expected_revision=expected_revision,
            mode=mode,
            name=name,
            email=email,
        )

        return my_commit_author_choice
