from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.remote_test_result_status import RemoteTestResultStatus

if TYPE_CHECKING:
    from ..models.git_server_key import GitServerKey


T = TypeVar("T", bound="RemoteTestResult")


@_attrs_define
class RemoteTestResult:
    """Whether a Git remote can be reached with this device's credentials.

    Attributes:
        project_id (str):
        status (RemoteTestResultStatus): What testing the remote found; remote_unset when there was none to test.
            unknown_server when this device has
            no key for the SSH server, and server_changed when the server has a different key from the one it knows.
        remote_url (None | str): The remote tested; null when there was none.
        remote_has_head (bool): Whether the remote has any commits.
        error_message (None | str): Why the remote could not be reached; null when it could.
        server (GitServerKey | None): The key the server showed, for the person to check, with unknown_server and
            server_changed; null otherwise.
    """

    project_id: str
    status: RemoteTestResultStatus
    remote_url: None | str
    remote_has_head: bool
    error_message: None | str
    server: GitServerKey | None

    def to_dict(self) -> dict[str, Any]:
        from ..models.git_server_key import GitServerKey

        project_id = self.project_id

        status = self.status.value

        remote_url: None | str
        remote_url = self.remote_url

        remote_has_head = self.remote_has_head

        error_message: None | str
        error_message = self.error_message

        server: dict[str, Any] | None
        if isinstance(self.server, GitServerKey):
            server = self.server.to_dict()
        else:
            server = self.server

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "status": status,
                "remote_url": remote_url,
                "remote_has_head": remote_has_head,
                "error_message": error_message,
                "server": server,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.git_server_key import GitServerKey

        d = dict(src_dict)
        project_id = d.pop("project_id")

        status = RemoteTestResultStatus(d.pop("status"))

        def _parse_remote_url(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        remote_url = _parse_remote_url(d.pop("remote_url"))

        remote_has_head = d.pop("remote_has_head")

        def _parse_error_message(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        error_message = _parse_error_message(d.pop("error_message"))

        def _parse_server(data: object) -> GitServerKey | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                server_type_0 = GitServerKey.from_dict(data)

                return server_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(GitServerKey | None, data)

        server = _parse_server(d.pop("server"))

        remote_test_result = cls(
            project_id=project_id,
            status=status,
            remote_url=remote_url,
            remote_has_head=remote_has_head,
            error_message=error_message,
            server=server,
        )

        return remote_test_result
