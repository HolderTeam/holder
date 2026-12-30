from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ai_card_outcome import AiCardOutcome


T = TypeVar("T", bound="AiCardDecisionResponse")


@_attrs_define
class AiCardDecisionResponse:
    """The result of applying or undoing a reviewed creation, edit, connection batch or mixed plan.

    Attributes:
        ok (bool): Whether the decision was processed. Check each individual outcome.
        data (list[AiCardOutcome]): Outcomes in review order.
    """

    ok: bool
    data: list[AiCardOutcome]

    def to_dict(self) -> dict[str, Any]:
        ok = self.ok

        data = []
        for data_item_data in self.data:
            data_item = data_item_data.to_dict()
            data.append(data_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "ok": ok,
                "data": data,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_card_outcome import AiCardOutcome

        d = dict(src_dict)
        ok = d.pop("ok")

        data = []
        _data = d.pop("data")
        for data_item_data in _data:
            data_item = AiCardOutcome.from_dict(data_item_data)

            data.append(data_item)

        ai_card_decision_response = cls(
            ok=ok,
            data=data,
        )

        return ai_card_decision_response
