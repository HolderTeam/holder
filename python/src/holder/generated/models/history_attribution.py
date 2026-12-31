from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.history_attribution_state import HistoryAttributionState

T = TypeVar("T", bound="HistoryAttribution")


@_attrs_define
class HistoryAttribution:
    """The project's current interpretation of a Git author. It confers no access or proof of authorship.

    Attributes:
        state (HistoryAttributionState): One matching person, competing people, no match, or different answers among
            grouped card saves.
        identity_id (None | str): The project Identity for a resolved author, otherwise null.
        display_name (None | str): The resolved person's current live preferred name, or null if none is selected.
    """

    state: HistoryAttributionState
    identity_id: None | str
    display_name: None | str

    def to_dict(self) -> dict[str, Any]:
        state = self.state.value

        identity_id: None | str
        identity_id = self.identity_id

        display_name: None | str
        display_name = self.display_name

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "state": state,
                "identity_id": identity_id,
                "display_name": display_name,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        state = HistoryAttributionState(d.pop("state"))

        def _parse_identity_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        identity_id = _parse_identity_id(d.pop("identity_id"))

        def _parse_display_name(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        display_name = _parse_display_name(d.pop("display_name"))

        history_attribution = cls(
            state=state,
            identity_id=identity_id,
            display_name=display_name,
        )

        return history_attribution
