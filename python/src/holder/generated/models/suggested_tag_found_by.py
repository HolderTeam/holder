from enum import StrEnum


class SuggestedTagFoundBy(StrEnum):
    SIMILAR = "similar"
    VOCABULARY = "vocabulary"

    def __str__(self) -> str:
        return str(self.value)
