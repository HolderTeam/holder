from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.claim_account import ClaimAccount
    from ..models.claim_from import ClaimFrom
    from ..models.claim_reference import ClaimReference
    from ..models.claim_relationship import ClaimRelationship
    from ..models.claim_text import ClaimText
    from ..models.claim_until import ClaimUntil


T = TypeVar("T", bound="NewClaim")


@_attrs_define
class NewClaim:
    """An assertion to record. Holder supplies the project, ID and recording time.

    Attributes:
        subject (ClaimReference): An object in the enclosing claim's project. Its kind and ID together identify it
            there.
        property_ (str): Use known_as with a text value and an Identity subject for a name or alias.
        value (ClaimAccount | ClaimRelationship | ClaimText):
        validity (ClaimFrom | ClaimUntil | None | Unset): When the assertion applies. A former name can have an end date
            and still be an alias.
        asserted_by (None | str | Unset): Who made this assertion, if known.
        source (ClaimReference | None | Unset): The evidence for this particular assertion, if known.
        corrects (None | str | Unset): An earlier assertion about this subject and property. It remains available
            independently.
    """

    subject: ClaimReference
    property_: str
    value: ClaimAccount | ClaimRelationship | ClaimText
    validity: ClaimFrom | ClaimUntil | None | Unset = UNSET
    asserted_by: None | str | Unset = UNSET
    source: ClaimReference | None | Unset = UNSET
    corrects: None | str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        from ..models.claim_account import ClaimAccount
        from ..models.claim_from import ClaimFrom
        from ..models.claim_reference import ClaimReference
        from ..models.claim_text import ClaimText
        from ..models.claim_until import ClaimUntil

        subject = self.subject.to_dict()

        property_ = self.property_

        value: dict[str, Any]
        if isinstance(self.value, ClaimText) or isinstance(self.value, ClaimAccount):
            value = self.value.to_dict()
        else:
            value = self.value.to_dict()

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

        corrects: None | str | Unset
        if isinstance(self.corrects, Unset):
            corrects = UNSET
        else:
            corrects = self.corrects

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "subject": subject,
                "property": property_,
                "value": value,
            }
        )
        if validity is not UNSET:
            field_dict["validity"] = validity
        if asserted_by is not UNSET:
            field_dict["asserted_by"] = asserted_by
        if source is not UNSET:
            field_dict["source"] = source
        if corrects is not UNSET:
            field_dict["corrects"] = corrects

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.claim_account import ClaimAccount
        from ..models.claim_from import ClaimFrom
        from ..models.claim_reference import ClaimReference
        from ..models.claim_relationship import ClaimRelationship
        from ..models.claim_text import ClaimText
        from ..models.claim_until import ClaimUntil

        d = dict(src_dict)
        subject = ClaimReference.from_dict(d.pop("subject"))

        property_ = d.pop("property")

        def _parse_value(data: object) -> ClaimAccount | ClaimRelationship | ClaimText:
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                componentsschemas_claim_value_type_0 = ClaimText.from_dict(data)

                return componentsschemas_claim_value_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                componentsschemas_claim_value_type_1 = ClaimAccount.from_dict(data)

                return componentsschemas_claim_value_type_1
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            if not isinstance(data, dict):
                raise TypeError()
            componentsschemas_claim_value_type_2 = ClaimRelationship.from_dict(data)

            return componentsschemas_claim_value_type_2

        value = _parse_value(d.pop("value"))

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

        def _parse_corrects(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        corrects = _parse_corrects(d.pop("corrects", UNSET))

        new_claim = cls(
            subject=subject,
            property_=property_,
            value=value,
            validity=validity,
            asserted_by=asserted_by,
            source=source,
            corrects=corrects,
        )

        return new_claim
