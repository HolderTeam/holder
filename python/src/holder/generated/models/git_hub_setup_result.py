from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_hub_setup_outcome import GitHubSetupOutcome

T = TypeVar("T", bound="GitHubSetupResult")


@_attrs_define
class GitHubSetupResult:
    """What setting up a project's repository did.

    Attributes:
        outcome (GitHubSetupOutcome):
        repository (None | str): The repository, as owner/repo; null before there is one.
        url (None | str): The page on GitHub where it can be put right; null when it's ready.
    """

    outcome: GitHubSetupOutcome
    repository: None | str
    url: None | str

    def to_dict(self) -> dict[str, Any]:
        outcome = self.outcome.value

        repository: None | str
        repository = self.repository

        url: None | str
        url = self.url

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "outcome": outcome,
                "repository": repository,
                "url": url,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        outcome = GitHubSetupOutcome(d.pop("outcome"))

        def _parse_repository(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        repository = _parse_repository(d.pop("repository"))

        def _parse_url(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        url = _parse_url(d.pop("url"))

        git_hub_setup_result = cls(
            outcome=outcome,
            repository=repository,
            url=url,
        )

        return git_hub_setup_result
