from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.claim_from import ClaimFrom
    from ..models.claim_reference import ClaimReference
    from ..models.claim_until import ClaimUntil


T = TypeVar("T", bound="GitAuthorConfirmation")


@_attrs_define
class GitAuthorConfirmation:
    """One explicit association for an exact Git author name and address in this project.

    Attributes:
        identity_id (str):
        name (str): Author name exactly as recorded.
        email (str): Author address exactly as recorded. The Holder fallback is reserved.
        validity (ClaimFrom | ClaimUntil | None | Unset): Optional period of authorship. A start is inclusive and an end
            exclusive.
        source (ClaimReference | None | Unset): Optional supporting evidence, such as a card or an independently
            verified account claim.
        asserted_by (None | str | Unset): Who confirmed this association, if known.
    """

    identity_id: str
    name: str
    email: str
    validity: ClaimFrom | ClaimUntil | None | Unset = UNSET
    source: ClaimReference | None | Unset = UNSET
    asserted_by: None | str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        from ..models.claim_from import ClaimFrom
        from ..models.claim_reference import ClaimReference
        from ..models.claim_until import ClaimUntil

        identity_id = self.identity_id

        name = self.name

        email = self.email

        validity: dict[str, Any] | None | Unset
        if isinstance(self.validity, Unset):
            validity = UNSET
        elif isinstance(self.validity, ClaimFrom) or isinstance(
            self.validity, ClaimUntil
        ):
            validity = self.validity.to_dict()
        else:
            validity = self.validity

        source: dict[str, Any] | None | Unset
        if isinstance(self.source, Unset):
            source = UNSET
        elif isinstance(self.source, ClaimReference):
            source = self.source.to_dict()
        else:
            source = self.source

        asserted_by: None | str | Unset
        if isinstance(self.asserted_by, Unset):
            asserted_by = UNSET
        else:
            asserted_by = self.asserted_by

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "identity_id": identity_id,
                "name": name,
                "email": email,
            }
        )
        if validity is not UNSET:
            field_dict["validity"] = validity
        if source is not UNSET:
            field_dict["source"] = source
        if asserted_by is not UNSET:
            field_dict["asserted_by"] = asserted_by

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.claim_from import ClaimFrom
        from ..models.claim_reference import ClaimReference
        from ..models.claim_until import ClaimUntil

        d = dict(src_dict)
        identity_id = d.pop("identity_id")

        name = d.pop("name")

        email = d.pop("email")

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

        def _parse_asserted_by(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        asserted_by = _parse_asserted_by(d.pop("asserted_by", UNSET))

        git_author_confirmation = cls(
            identity_id=identity_id,
            name=name,
            email=email,
            validity=validity,
            source=source,
            asserted_by=asserted_by,
        )

        return git_author_confirmation
