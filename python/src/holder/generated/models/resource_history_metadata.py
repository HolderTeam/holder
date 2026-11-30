from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.resource_metadata import ResourceMetadata


T = TypeVar("T", bound="ResourceHistoryMetadata")


@_attrs_define
class ResourceHistoryMetadata:
    """A resource's saved descriptive metadata.

    Attributes:
        type_ (str):
        label (str): The saved name of the resource.
        metadata (ResourceMetadata):
    """

    type_: str
    label: str
    metadata: ResourceMetadata

    def to_dict(self) -> dict[str, Any]:
        type_ = self.type_

        label = self.label

        metadata = self.metadata.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "type": type_,
                "label": label,
                "metadata": metadata,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.resource_metadata import ResourceMetadata

        d = dict(src_dict)
        type_ = d.pop("type")

        label = d.pop("label")

        metadata = ResourceMetadata.from_dict(d.pop("metadata"))

        resource_history_metadata = cls(
            type_=type_,
            label=label,
            metadata=metadata,
        )

        return resource_history_metadata
