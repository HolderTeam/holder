from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.resource_role import ResourceRole
from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.claim_reference import ClaimReference
    from ..models.resource_credit import ResourceCredit


T = TypeVar("T", bound="NewResourceAttribution")


@_attrs_define
class NewResourceAttribution:
    """An explicit match between a Resource and one person in this project.

    Attributes:
        identity_id (str):
        role (ResourceRole):
        credit (None | ResourceCredit | Unset): Quote a metadata entry in a separate text claim cited by this
            attribution.
        source (ClaimReference | None | Unset): Supporting evidence. With a credit, the credit claim cites this source.
        asserted_by (None | str | Unset): Who made this assertion, if known.
        replaces (None | str | Unset): Withdraw this live attribution for the same Resource and role as part of saving
            its correction.
    """

    identity_id: str
    role: ResourceRole
    credit: None | ResourceCredit | Unset = UNSET
    source: ClaimReference | None | Unset = UNSET
    asserted_by: None | str | Unset = UNSET
    replaces: None | str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        from ..models.claim_reference import ClaimReference
        from ..models.resource_credit import ResourceCredit

        identity_id = self.identity_id

        role = self.role.value

        credit: dict[str, Any] | None | Unset
        if isinstance(self.credit, Unset):
            credit = UNSET
        elif isinstance(self.credit, ResourceCredit):
            credit = self.credit.to_dict()
        else:
            credit = self.credit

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

        replaces: None | str | Unset
        if isinstance(self.replaces, Unset):
            replaces = UNSET
        else:
            replaces = self.replaces

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "identity_id": identity_id,
                "role": role,
            }
        )
        if credit is not UNSET:
            field_dict["credit"] = credit
        if source is not UNSET:
            field_dict["source"] = source
        if asserted_by is not UNSET:
            field_dict["asserted_by"] = asserted_by
        if replaces is not UNSET:
            field_dict["replaces"] = replaces

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.claim_reference import ClaimReference
        from ..models.resource_credit import ResourceCredit

        d = dict(src_dict)
        identity_id = d.pop("identity_id")

        role = ResourceRole(d.pop("role"))

        def _parse_credit(data: object) -> None | ResourceCredit | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                credit_type_0 = ResourceCredit.from_dict(data)

                return credit_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(None | ResourceCredit | Unset, data)

        credit = _parse_credit(d.pop("credit", UNSET))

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

        def _parse_replaces(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        replaces = _parse_replaces(d.pop("replaces", UNSET))

        new_resource_attribution = cls(
            identity_id=identity_id,
            role=role,
            credit=credit,
            source=source,
            asserted_by=asserted_by,
            replaces=replaces,
        )

        return new_resource_attribution
