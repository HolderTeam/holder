from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.translation_pack import TranslationPack


T = TypeVar("T", bound="TranslationPackCatalog")


@_attrs_define
class TranslationPackCatalog:
    """The translation packages supported by this daemon.

    Attributes:
        packs (list[TranslationPack]): The supported packages and their local installation state.
    """

    packs: list[TranslationPack]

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
        from ..models.translation_pack import TranslationPack

        d = dict(src_dict)
        packs = []
        _packs = d.pop("packs")
        for packs_item_data in _packs:
            packs_item = TranslationPack.from_dict(packs_item_data)

            packs.append(packs_item)

        translation_pack_catalog = cls(
            packs=packs,
        )

        return translation_pack_catalog
