from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.suggested_link import SuggestedLink
    from ..models.suggested_tag import SuggestedTag


T = TypeVar("T", bound="CardConnections")


@_attrs_define
class CardConnections:
    """Tags and links to suggest for a card, best first. Suggestions are never stored.

    Attributes:
        language (None | str): The primary subtag the card and its project's vocabulary were tokenised with, or null.
        version (int): Holder's version of suggesting connections. Raised when the same cards may give another
            answer.
        live_cards (int): How many live cards the project has, as term statistics report it.
        counted_cards (int): How many of them rarity was measured across, as term statistics report it.
        complete (bool): Whether the card was checked against every tag and title, and rarity and similar cards cover
            every live card. When false, ask again: once people's work is done, or for more cards.
        tags (list[SuggestedTag]): Tags the card doesn't carry yet, best first: those the card mentions and similar
            cards
            carry, then those its title mentions and that match exactly, then the rest similar cards
            carry, then the rest it mentions.
        links (list[SuggestedLink]): Cards it doesn't link to yet, best first.
    """

    language: None | str
    version: int
    live_cards: int
    counted_cards: int
    complete: bool
    tags: list[SuggestedTag]
    links: list[SuggestedLink]

    def to_dict(self) -> dict[str, Any]:
        language: None | str
        language = self.language

        version = self.version

        live_cards = self.live_cards

        counted_cards = self.counted_cards

        complete = self.complete

        tags = []
        for tags_item_data in self.tags:
            tags_item = tags_item_data.to_dict()
            tags.append(tags_item)

        links = []
        for links_item_data in self.links:
            links_item = links_item_data.to_dict()
            links.append(links_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "language": language,
                "version": version,
                "live_cards": live_cards,
                "counted_cards": counted_cards,
                "complete": complete,
                "tags": tags,
                "links": links,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.suggested_link import SuggestedLink
        from ..models.suggested_tag import SuggestedTag

        d = dict(src_dict)

        def _parse_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        language = _parse_language(d.pop("language"))

        version = d.pop("version")

        live_cards = d.pop("live_cards")

        counted_cards = d.pop("counted_cards")

        complete = d.pop("complete")

        tags = []
        _tags = d.pop("tags")
        for tags_item_data in _tags:
            tags_item = SuggestedTag.from_dict(tags_item_data)

            tags.append(tags_item)

        links = []
        _links = d.pop("links")
        for links_item_data in _links:
            links_item = SuggestedLink.from_dict(links_item_data)

            links.append(links_item)

        card_connections = cls(
            language=language,
            version=version,
            live_cards=live_cards,
            counted_cards=counted_cards,
            complete=complete,
            tags=tags,
            links=links,
        )

        return card_connections
