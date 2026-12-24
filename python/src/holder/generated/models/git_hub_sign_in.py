from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_sign_in_status import GitHubSignInStatus

T = TypeVar("T", bound="GitHubSignIn")


@_attrs_define
class GitHubSignIn:
    """An attempt to sign in with a code the person types on github.com, on any device.

    Attributes:
        attempt_id (str): The attempt's ID.
        status (GitHubSignInStatus):
        user_code (None | str): The code to type; null once the attempt is over.
        verification_url (str): Where to type it.
        expires_at (int): When the code stops working, in seconds since the Unix epoch.
        message (None | str): Why it ended without signing in, for the person; null otherwise.
    """

    attempt_id: str
    status: GitHubSignInStatus
    user_code: None | str
    verification_url: str
    expires_at: int
    message: None | str

    def to_dict(self) -> dict[str, Any]:
        attempt_id = self.attempt_id

        status = self.status.value

        user_code: None | str
        user_code = self.user_code

        verification_url = self.verification_url

        expires_at = self.expires_at

        message: None | str
        message = self.message

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "attempt_id": attempt_id,
                "status": status,
                "user_code": user_code,
                "verification_url": verification_url,
                "expires_at": expires_at,
                "message": message,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        attempt_id = d.pop("attempt_id")

        status = GitHubSignInStatus(d.pop("status"))

        def _parse_user_code(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        user_code = _parse_user_code(d.pop("user_code"))

        verification_url = d.pop("verification_url")

        expires_at = d.pop("expires_at")

        def _parse_message(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        message = _parse_message(d.pop("message"))

        git_hub_sign_in = cls(
            attempt_id=attempt_id,
            status=status,
            user_code=user_code,
            verification_url=verification_url,
            expires_at=expires_at,
            message=message,
        )

        return git_hub_sign_in
