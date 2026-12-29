from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="TranslationGpuSettings")


@_attrs_define
class TranslationGpuSettings:
    """The device preference and whether the daemon has a supported GPU.

    Attributes:
        enabled (bool): Whether this device prefers GPU translation.
        available (bool): Whether this daemon detects a supported GPU backend.
    """

    enabled: bool
    available: bool

    def to_dict(self) -> dict[str, Any]:
        enabled = self.enabled

        available = self.available

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "enabled": enabled,
                "available": available,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        enabled = d.pop("enabled")

        available = d.pop("available")

        translation_gpu_settings = cls(
            enabled=enabled,
            available=available,
        )

        return translation_gpu_settings
