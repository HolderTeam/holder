from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="TranslationGpuPreference")


@_attrs_define
class TranslationGpuPreference:
    """Whether the daemon should try experimental GPU translation for reviewed PDF previews.

    Attributes:
        enabled (bool): Use the GPU when it is available. Defaults to CPU on a new device.
    """

    enabled: bool

    def to_dict(self) -> dict[str, Any]:
        enabled = self.enabled

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "enabled": enabled,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        enabled = d.pop("enabled")

        translation_gpu_preference = cls(
            enabled=enabled,
        )

        return translation_gpu_preference
