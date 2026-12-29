from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="IdentityCardMatch")


@_attrs_define
class IdentityCardMatch:
    """One matching live card explicitly linked to this person.

    Attributes:
        card_id (str):
        title (str): The card title.
        excerpt (str): Matching text from the title, body or tags, with matches in square brackets.
        roles (list[str]): Up to three recorded link kinds, in lexical order. A mention alone says nothing about
            expertise.
        role_count (int): How many roles the person has on this card, including any omitted above.
        phrase_match (bool): True for a phrase match. False when all the words occur on this card in any order.
    """

    card_id: str
    title: str
    excerpt: str
    roles: list[str]
    role_count: int
    phrase_match: bool

    def to_dict(self) -> dict[str, Any]:
        card_id = self.card_id

        title = self.title

        excerpt = self.excerpt

        roles = self.roles

        role_count = self.role_count

        phrase_match = self.phrase_match

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card_id": card_id,
                "title": title,
                "excerpt": excerpt,
                "roles": roles,
                "role_count": role_count,
                "phrase_match": phrase_match,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        card_id = d.pop("card_id")

        title = d.pop("title")

        excerpt = d.pop("excerpt")

        roles = cast(list[str], d.pop("roles"))

        role_count = d.pop("role_count")

        phrase_match = d.pop("phrase_match")

        identity_card_match = cls(
            card_id=card_id,
            title=title,
            excerpt=excerpt,
            roles=roles,
            role_count=role_count,
            phrase_match=phrase_match,
        )

        return identity_card_match
