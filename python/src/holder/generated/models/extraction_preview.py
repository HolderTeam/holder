from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.extraction import Extraction


T = TypeVar("T", bound="ExtractionPreview")


@_attrs_define
class ExtractionPreview:
    """A temporary result of an explicit PDF rerun.

    Attributes:
        preview_id (str): The daemon's temporary ID for this preview.
        result (Extraction): A durable project resource containing extracted text and its source.
        base_revision (None | str): The Git commit containing the saved extraction reviewed for replacement, if
            selected.
    """

    preview_id: str
    result: Extraction
    base_revision: None | str

    def to_dict(self) -> dict[str, Any]:
        preview_id = self.preview_id

        result = self.result.to_dict()

        base_revision: None | str
        base_revision = self.base_revision

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "preview_id": preview_id,
                "result": result,
                "base_revision": base_revision,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.extraction import Extraction

        d = dict(src_dict)
        preview_id = d.pop("preview_id")

        result = Extraction.from_dict(d.pop("result"))

        def _parse_base_revision(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        base_revision = _parse_base_revision(d.pop("base_revision"))

        extraction_preview = cls(
            preview_id=preview_id,
            result=result,
            base_revision=base_revision,
        )

        return extraction_preview
