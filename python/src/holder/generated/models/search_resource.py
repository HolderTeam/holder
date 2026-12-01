from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="SearchResource")


@_attrs_define
class SearchResource:
    """A resource whose descriptive metadata matches a full-text query.

    Attributes:
        resource_id (str): The matching resource's ID.
        label (str): The resource's current label.
        snippet (str): A highlighted excerpt from the matching metadata.
        rank (float): The FTS relevance score. Lower scores rank first.
    """

    resource_id: str
    label: str
    snippet: str
    rank: float

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        label = self.label

        snippet = self.snippet

        rank = self.rank

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "label": label,
                "snippet": snippet,
                "rank": rank,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        label = d.pop("label")

        snippet = d.pop("snippet")

        rank = d.pop("rank")

        search_resource = cls(
            resource_id=resource_id,
            label=label,
            snippet=snippet,
            rank=rank,
        )

        return search_resource
