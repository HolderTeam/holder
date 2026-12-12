from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.translation_pack_status import TranslationPackStatus

T = TypeVar("T", bound="TranslationPack")


@_attrs_define
class TranslationPack:
    """A downloadable translation model and its state on this daemon.

    Attributes:
        pack_id (str): The catalog ID, such as de-en.
        source_language (str): The source language tag.
        source_name (str): The source language display name for this model.
        target_language (str): The target language tag.
        version (str): The catalog model version.
        sha256 (str): The SHA-256 of the approved archive.
        download_bytes (int): The size of the approved archive in bytes.
        status (TranslationPackStatus): The local installation state.
        received_bytes (int): Bytes downloaded in the current or most recent install.
        error (None | str): A message describing the last failed install.
    """

    pack_id: str
    source_language: str
    source_name: str
    target_language: str
    version: str
    sha256: str
    download_bytes: int
    status: TranslationPackStatus
    received_bytes: int
    error: None | str

    def to_dict(self) -> dict[str, Any]:
        pack_id = self.pack_id

        source_language = self.source_language

        source_name = self.source_name

        target_language = self.target_language

        version = self.version

        sha256 = self.sha256

        download_bytes = self.download_bytes

        status = self.status.value

        received_bytes = self.received_bytes

        error: None | str
        error = self.error

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "pack_id": pack_id,
                "source_language": source_language,
                "source_name": source_name,
                "target_language": target_language,
                "version": version,
                "sha256": sha256,
                "download_bytes": download_bytes,
                "status": status,
                "received_bytes": received_bytes,
                "error": error,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        pack_id = d.pop("pack_id")

        source_language = d.pop("source_language")

        source_name = d.pop("source_name")

        target_language = d.pop("target_language")

        version = d.pop("version")

        sha256 = d.pop("sha256")

        download_bytes = d.pop("download_bytes")

        status = TranslationPackStatus(d.pop("status"))

        received_bytes = d.pop("received_bytes")

        def _parse_error(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        error = _parse_error(d.pop("error"))

        translation_pack = cls(
            pack_id=pack_id,
            source_language=source_language,
            source_name=source_name,
            target_language=target_language,
            version=version,
            sha256=sha256,
            download_bytes=download_bytes,
            status=status,
            received_bytes=received_bytes,
            error=error,
        )

        return translation_pack
