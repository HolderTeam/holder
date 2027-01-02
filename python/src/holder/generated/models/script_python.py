from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.script_python_status import ScriptPythonStatus

T = TypeVar("T", bound="ScriptPython")


@_attrs_define
class ScriptPython:
    """The Python for scripts and its state on this daemon.

    Attributes:
        version (str): The Python version, such as 3.14.11.
        download_bytes (int): The size of the download in bytes, without Holder's own library and what it needs.
        status (ScriptPythonStatus): The local installation state. There is none to install on an unsupported computer.
        received_bytes (int): Bytes downloaded in the current or most recent install.
        error (None | str): A message describing the last failed install.
    """

    version: str
    download_bytes: int
    status: ScriptPythonStatus
    received_bytes: int
    error: None | str

    def to_dict(self) -> dict[str, Any]:
        version = self.version

        download_bytes = self.download_bytes

        status = self.status.value

        received_bytes = self.received_bytes

        error: None | str
        error = self.error

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "version": version,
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
        version = d.pop("version")

        download_bytes = d.pop("download_bytes")

        status = ScriptPythonStatus(d.pop("status"))

        received_bytes = d.pop("received_bytes")

        def _parse_error(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        error = _parse_error(d.pop("error"))

        script_python = cls(
            version=version,
            download_bytes=download_bytes,
            status=status,
            received_bytes=received_bytes,
            error=error,
        )

        return script_python
