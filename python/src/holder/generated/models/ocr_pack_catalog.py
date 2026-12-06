from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.ocr_pack import OcrPack


T = TypeVar("T", bound="OcrPackCatalog")


@_attrs_define
class OcrPackCatalog:
    """The OCR language packs the daemon can install.

    Attributes:
        packs (list[OcrPack]): The supported packs with their local status.
    """

    packs: list[OcrPack]

    def to_dict(self) -> dict[str, Any]:
        packs = []
        for packs_item_data in self.packs:
            packs_item = packs_item_data.to_dict()
            packs.append(packs_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "packs": packs,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ocr_pack import OcrPack

        d = dict(src_dict)
        packs = []
        _packs = d.pop("packs")
        for packs_item_data in _packs:
            packs_item = OcrPack.from_dict(packs_item_data)

            packs.append(packs_item)

        ocr_pack_catalog = cls(
            packs=packs,
        )

        return ocr_pack_catalog
