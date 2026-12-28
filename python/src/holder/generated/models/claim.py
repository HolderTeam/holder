from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.claim_account import ClaimAccount
    from ..models.claim_from import ClaimFrom
    from ..models.claim_reference import ClaimReference
    from ..models.claim_relationship import ClaimRelationship
    from ..models.claim_text import ClaimText
    from ..models.claim_until import ClaimUntil


T = TypeVar("T", bound="Claim")


@_attrs_define
class Claim:
    """One assertion. Independent assertions keep distinct IDs even when their contents agree.

    Attributes:
        project_id (str):
        claim_id (str):
        subject (ClaimReference): An object in the enclosing claim's project. Its kind and ID together identify it
            there.
        property_ (str): What is asserted, such as known_as, email, account, worked_with or attributed_to.
        value (ClaimAccount | ClaimRelationship | ClaimText):
        validity (ClaimFrom | ClaimUntil | None): When this applied in the world, or null if neither boundary is known.
        recorded_at (int): When Holder recorded the assertion.
        asserted_by (None | str): Who made the assertion, if known. Project history records who saved it.
        source (ClaimReference | None): The cited evidence, such as a card or a particular edition of a work, if known.
        corrects (None | str): The earlier claim this one corrects, if any. Both remain independently addressable.
        withdrawn (bool): Whether this assertion has been withdrawn. Its original content remains available for
            citation.
    """

    project_id: str
    claim_id: str
    subject: ClaimReference
    property_: str
    value: ClaimAccount | ClaimRelationship | ClaimText
    validity: ClaimFrom | ClaimUntil | None
    recorded_at: int
    asserted_by: None | str
    source: ClaimReference | None
    corrects: None | str
    withdrawn: bool

    def to_dict(self) -> dict[str, Any]:
        from ..models.claim_account import ClaimAccount
        from ..models.claim_from import ClaimFrom
        from ..models.claim_reference import ClaimReference
        from ..models.claim_text import ClaimText
        from ..models.claim_until import ClaimUntil

        project_id = self.project_id

        claim_id = self.claim_id

        subject = self.subject.to_dict()

        property_ = self.property_

        value: dict[str, Any]
        if isinstance(self.value, ClaimText) or isinstance(self.value, ClaimAccount):
            value = self.value.to_dict()
        else:
            value = self.value.to_dict()

        validity: dict[str, Any] | None
        if isinstance(self.validity, ClaimFrom) or isinstance(
            self.validity, ClaimUntil
        ):
            validity = self.validity.to_dict()
        else:
            validity = self.validity

        recorded_at = self.recorded_at

        asserted_by: None | str
        asserted_by = self.asserted_by

        source: dict[str, Any] | None
        if isinstance(self.source, ClaimReference):
            source = self.source.to_dict()
        else:
            source = self.source

        corrects: None | str
        corrects = self.corrects

        withdrawn = self.withdrawn

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "claim_id": claim_id,
                "subject": subject,
                "property": property_,
                "value": value,
                "validity": validity,
                "recorded_at": recorded_at,
                "asserted_by": asserted_by,
                "source": source,
                "corrects": corrects,
                "withdrawn": withdrawn,
            }
        )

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
        project_id = d.pop("project_id")

        claim_id = d.pop("claim_id")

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

        def _parse_validity(data: object) -> ClaimFrom | ClaimUntil | None:
            if data is None:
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
            return cast(ClaimFrom | ClaimUntil | None, data)

        validity = _parse_validity(d.pop("validity"))

        recorded_at = d.pop("recorded_at")

        def _parse_asserted_by(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        asserted_by = _parse_asserted_by(d.pop("asserted_by"))

        def _parse_source(data: object) -> ClaimReference | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                source_type_0 = ClaimReference.from_dict(data)

                return source_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(ClaimReference | None, data)

        source = _parse_source(d.pop("source"))

        def _parse_corrects(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        corrects = _parse_corrects(d.pop("corrects"))

        withdrawn = d.pop("withdrawn")

        claim = cls(
            project_id=project_id,
            claim_id=claim_id,
            subject=subject,
            property_=property_,
            value=value,
            validity=validity,
            recorded_at=recorded_at,
            asserted_by=asserted_by,
            source=source,
            corrects=corrects,
            withdrawn=withdrawn,
        )

        return claim
