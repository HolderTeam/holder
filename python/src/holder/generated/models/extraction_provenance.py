from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="ExtractionProvenance")


@_attrs_define
class ExtractionProvenance:
    """The operation, tool and settings that produced this revision.

    Attributes:
        operation (str): The operation performed, such as pdf_embedded_text or image_ocr.
        processor (str): The name of the tool that produced the text.
        processor_version (str): The tool's version when it processed the file.
        text_layout (str): The text ordering used by the processor.
    """

    operation: str
    processor: str
    processor_version: str
    text_layout: str

    def to_dict(self) -> dict[str, Any]:
        operation = self.operation

        processor = self.processor

        processor_version = self.processor_version

        text_layout = self.text_layout

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "operation": operation,
                "processor": processor,
                "processor_version": processor_version,
                "text_layout": text_layout,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        operation = d.pop("operation")

        processor = d.pop("processor")

        processor_version = d.pop("processor_version")

        text_layout = d.pop("text_layout")

        extraction_provenance = cls(
            operation=operation,
            processor=processor,
            processor_version=processor_version,
            text_layout=text_layout,
        )

        return extraction_provenance
