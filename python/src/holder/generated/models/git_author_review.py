from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.git_author_review_action import GitAuthorReviewAction
from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.claim_from import ClaimFrom
    from ..models.claim_reference import ClaimReference
    from ..models.claim_until import ClaimUntil
    from ..models.reviewed_git_author import ReviewedGitAuthor


T = TypeVar("T", bound="GitAuthorReview")


@_attrs_define
class GitAuthorReview:
    """One confirmed review. Apply all links, any new person and any withdrawal together.

    Attributes:
        action (GitAuthorReviewAction): Correct and withdraw operate on one pair and require previous_claim_id.
        expected_head_oid (str): Project HEAD from list_git_contributors when the affected commits were reviewed.
        authors (list[ReviewedGitAuthor]): Distinct author pairs. A link can credit several pairs to the same person.
        previous_claim_id (None | str | Unset): Withdraw this association. A replacement cites it in corrects and keeps
            the exact pair.
        identity_id (None | str | Unset): Credit this existing project person. For a new person supply new_name instead.
        new_name (None | str | Unset): Create a person with this preferred name as part of the confirmed change.
        validity (ClaimFrom | ClaimUntil | None | Unset): Period for the new links, from an inclusive start to an
            exclusive end.
        asserted_by (None | str | Unset): Reviewer to cite on the new assertions, only with explicit consent.
        source (ClaimReference | None | Unset): Optional evidence to cite on the new Git author claims.
    """

    action: GitAuthorReviewAction
    expected_head_oid: str
    authors: list[ReviewedGitAuthor]
    previous_claim_id: None | str | Unset = UNSET
    identity_id: None | str | Unset = UNSET
    new_name: None | str | Unset = UNSET
    validity: ClaimFrom | ClaimUntil | None | Unset = UNSET
    asserted_by: None | str | Unset = UNSET
    source: ClaimReference | None | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        from ..models.claim_from import ClaimFrom
        from ..models.claim_reference import ClaimReference
        from ..models.claim_until import ClaimUntil

        action = self.action.value

        expected_head_oid = self.expected_head_oid

        authors = []
        for authors_item_data in self.authors:
            authors_item = authors_item_data.to_dict()
            authors.append(authors_item)

        previous_claim_id: None | str | Unset
        if isinstance(self.previous_claim_id, Unset):
            previous_claim_id = UNSET
        else:
            previous_claim_id = self.previous_claim_id

        identity_id: None | str | Unset
        if isinstance(self.identity_id, Unset):
            identity_id = UNSET
        else:
            identity_id = self.identity_id

        new_name: None | str | Unset
        if isinstance(self.new_name, Unset):
            new_name = UNSET
        else:
            new_name = self.new_name

        validity: dict[str, Any] | None | Unset
        if isinstance(self.validity, Unset):
            validity = UNSET
        elif isinstance(self.validity, ClaimFrom) or isinstance(
            self.validity, ClaimUntil
        ):
            validity = self.validity.to_dict()
        else:
            validity = self.validity

        asserted_by: None | str | Unset
        if isinstance(self.asserted_by, Unset):
            asserted_by = UNSET
        else:
            asserted_by = self.asserted_by

        source: dict[str, Any] | None | Unset
        if isinstance(self.source, Unset):
            source = UNSET
        elif isinstance(self.source, ClaimReference):
            source = self.source.to_dict()
        else:
            source = self.source

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "action": action,
                "expected_head_oid": expected_head_oid,
                "authors": authors,
            }
        )
        if previous_claim_id is not UNSET:
            field_dict["previous_claim_id"] = previous_claim_id
        if identity_id is not UNSET:
            field_dict["identity_id"] = identity_id
        if new_name is not UNSET:
            field_dict["new_name"] = new_name
        if validity is not UNSET:
            field_dict["validity"] = validity
        if asserted_by is not UNSET:
            field_dict["asserted_by"] = asserted_by
        if source is not UNSET:
            field_dict["source"] = source

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.claim_from import ClaimFrom
        from ..models.claim_reference import ClaimReference
        from ..models.claim_until import ClaimUntil
        from ..models.reviewed_git_author import ReviewedGitAuthor

        d = dict(src_dict)
        action = GitAuthorReviewAction(d.pop("action"))

        expected_head_oid = d.pop("expected_head_oid")

        authors = []
        _authors = d.pop("authors")
        for authors_item_data in _authors:
            authors_item = ReviewedGitAuthor.from_dict(authors_item_data)

            authors.append(authors_item)

        def _parse_previous_claim_id(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        previous_claim_id = _parse_previous_claim_id(d.pop("previous_claim_id", UNSET))

        def _parse_identity_id(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        identity_id = _parse_identity_id(d.pop("identity_id", UNSET))

        def _parse_new_name(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        new_name = _parse_new_name(d.pop("new_name", UNSET))

        def _parse_validity(data: object) -> ClaimFrom | ClaimUntil | None | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                componentsschemas_claim_validity_type_0 = ClaimFrom.from_dict(data)

                return componentsschemas_claim_validity_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                componentsschemas_claim_validity_type_1 = ClaimUntil.from_dict(data)

                return componentsschemas_claim_validity_type_1
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(ClaimFrom | ClaimUntil | None | Unset, data)

        validity = _parse_validity(d.pop("validity", UNSET))

        def _parse_asserted_by(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        asserted_by = _parse_asserted_by(d.pop("asserted_by", UNSET))

        def _parse_source(data: object) -> ClaimReference | None | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                source_type_0 = ClaimReference.from_dict(data)

                return source_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(ClaimReference | None | Unset, data)

        source = _parse_source(d.pop("source", UNSET))

        git_author_review = cls(
            action=action,
            expected_head_oid=expected_head_oid,
            authors=authors,
            previous_claim_id=previous_claim_id,
            identity_id=identity_id,
            new_name=new_name,
            validity=validity,
            asserted_by=asserted_by,
            source=source,
        )

        return git_author_review
