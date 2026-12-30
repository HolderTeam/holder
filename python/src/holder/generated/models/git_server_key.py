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
        trusted_elsewhere (bool): Whether another of the person's devices already trusts this key for the server, as
            Home has it.
    """

    host: str
    port: int
    key: str
    fingerprint: str
    trusted_elsewhere: bool

    def to_dict(self) -> dict[str, Any]:
        host = self.host

        port = self.port

        key = self.key

        fingerprint = self.fingerprint

        trusted_elsewhere = self.trusted_elsewhere

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "host": host,
                "port": port,
                "key": key,
                "fingerprint": fingerprint,
                "trusted_elsewhere": trusted_elsewhere,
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

        trusted_elsewhere = d.pop("trusted_elsewhere")

        git_server_key = cls(
            host=host,
            port=port,
            key=key,
            fingerprint=fingerprint,
            trusted_elsewhere=trusted_elsewhere,
        )

        return git_server_key
