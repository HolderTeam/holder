"""Static conformance checks for the two Card operation adapters."""

from holder.cards import CardOperations, _DaemonCards, _EmbeddedCards


def _check_card_operations(
    daemon: _DaemonCards, embedded: _EmbeddedCards
) -> tuple[CardOperations, CardOperations]:
    return daemon, embedded
