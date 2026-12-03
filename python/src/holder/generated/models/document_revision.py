from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="DocumentRevision")


@_attrs_define
class DocumentRevision:
    """A saved text resource at a particular revision of its project.

    Attributes:
        resource_id (str):
        revision_oid (str): The full lowercase hexadecimal Git commit ID containing the source snapshot.
    """

    resource_id: str
    revision_oid: str

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        revision_oid = self.revision_oid

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "revision_oid": revision_oid,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        revision_oid = d.pop("revision_oid")

        document_revision = cls(
            resource_id=resource_id,
            revision_oid=revision_oid,
        )

        return document_revision
