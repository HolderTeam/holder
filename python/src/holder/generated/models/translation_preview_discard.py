from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="TranslationPreviewDiscard")


@_attrs_define
class TranslationPreviewDiscard:
    """Whether a translation preview job was removed.

    Attributes:
        discarded (bool): False if the job is absent or belongs to another project.
    """

    discarded: bool

    def to_dict(self) -> dict[str, Any]:
        discarded = self.discarded

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "discarded": discarded,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        discarded = d.pop("discarded")

        translation_preview_discard = cls(
            discarded=discarded,
        )

        return translation_preview_discard
