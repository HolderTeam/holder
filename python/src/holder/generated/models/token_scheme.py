from enum import StrEnum


class TokenScheme(StrEnum):
    INDEX = "index"
    STEMS = "stems"
    WORDS = "words"

    def __str__(self) -> str:
        return str(self.value)
