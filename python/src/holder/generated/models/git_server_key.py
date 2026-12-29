from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitServerKey")


@_attrs_define
class GitServerKey:
    """The SSH key a Git server says it is by.

    Attributes:
        host (str): The server's name or address.
        port (int): The port it was reached on.
        key (str): The key, as OpenSSH writes one: its type and base64.
        fingerprint (str): The key's fingerprint, SHA256:..., as ssh and Git servers' own pages show it.
    """

    host: str
    port: int
    key: str
    fingerprint: str

    def to_dict(self) -> dict[str, Any]:
        host = self.host

        port = self.port

        key = self.key

        fingerprint = self.fingerprint

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "host": host,
                "port": port,
                "key": key,
                "fingerprint": fingerprint,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        host = d.pop("host")

        port = d.pop("port")

        key = d.pop("key")

        fingerprint = d.pop("fingerprint")

        git_server_key = cls(
            host=host,
            port=port,
            key=key,
            fingerprint=fingerprint,
        )

        return git_server_key
