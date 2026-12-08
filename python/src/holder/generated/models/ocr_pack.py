from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.ocr_pack_status import OcrPackStatus

T = TypeVar("T", bound="OcrPack")


@_attrs_define
class OcrPack:
    """A managed OCR language model supported by the daemon.

    Attributes:
        pack_id (str): The catalog identifier of the pack.
        language (str): The OCR language code to request in a preview.
        version (str): The catalog model version.
        sha256 (str): The SHA-256 of the pinned model file.
        download_bytes (int): The size of this model download in bytes.
        status (OcrPackStatus): Whether the daemon can use this language from a managed pack or its Tesseract data path.
    """

    pack_id: str
    language: str
    version: str
    sha256: str
    download_bytes: int
    status: OcrPackStatus

    def to_dict(self) -> dict[str, Any]:
        pack_id = self.pack_id

        language = self.language

        version = self.version

        sha256 = self.sha256

        download_bytes = self.download_bytes

        status = self.status.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "pack_id": pack_id,
                "language": language,
                "version": version,
                "sha256": sha256,
                "download_bytes": download_bytes,
                "status": status,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        pack_id = d.pop("pack_id")

        language = d.pop("language")

        version = d.pop("version")

        sha256 = d.pop("sha256")

        download_bytes = d.pop("download_bytes")

        status = OcrPackStatus(d.pop("status"))

        ocr_pack = cls(
            pack_id=pack_id,
            language=language,
            version=version,
            sha256=sha256,
            download_bytes=download_bytes,
            status=status,
        )

        return ocr_pack
