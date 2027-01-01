from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.my_commit_author_mode import MyCommitAuthorMode
from ..models.my_commit_author_source import MyCommitAuthorSource

T = TypeVar("T", bound="MyCommitAuthor")


@_attrs_define
class MyCommitAuthor:
    """The Git author and committer for the next Holder save on this device, or a preview.

    Attributes:
        project_id (str):
        revision (None | str): Current private preference revision. Null until the first choice, even for previews.
        mode (MyCommitAuthorMode): The selected or previewed policy. Automatic follows the host account then Git
            settings.
        source (MyCommitAuthorSource): Why this pair was selected. Unavailable and invalid use Holder's anonymous
            fallback.
        name (str): Name visible to everyone with Git history, even for encrypted projects.
        email (str): Address visible alongside the name. A no-reply address can identify an account.
    """

    project_id: str
    revision: None | str
    mode: MyCommitAuthorMode
    source: MyCommitAuthorSource
    name: str
    email: str

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        revision: None | str
        revision = self.revision

        mode = self.mode.value

        source = self.source.value

        name = self.name

        email = self.email

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "revision": revision,
                "mode": mode,
                "source": source,
                "name": name,
                "email": email,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        def _parse_revision(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        revision = _parse_revision(d.pop("revision"))

        mode = MyCommitAuthorMode(d.pop("mode"))

        source = MyCommitAuthorSource(d.pop("source"))

        name = d.pop("name")

        email = d.pop("email")

        my_commit_author = cls(
            project_id=project_id,
            revision=revision,
            mode=mode,
            source=source,
            name=name,
            email=email,
        )

        return my_commit_author
