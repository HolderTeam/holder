from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="MyIdentity")


@_attrs_define
class MyIdentity:
    """The owner's private choice in this project. It grants no access and proves no authorship.

    Attributes:
        project_id (str):
        identity_id (None | str): The saved person, even before their record arrives on this device. Null means no
            choice.
        available (bool): True when the chosen person is present here and can be cited in a claim.
    """

    project_id: str
    identity_id: None | str
    available: bool

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        identity_id: None | str
        identity_id = self.identity_id

        available = self.available

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "identity_id": identity_id,
                "available": available,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        def _parse_identity_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        identity_id = _parse_identity_id(d.pop("identity_id"))

        available = d.pop("available")

        my_identity = cls(
            project_id=project_id,
            identity_id=identity_id,
            available=available,
        )

        return my_identity
