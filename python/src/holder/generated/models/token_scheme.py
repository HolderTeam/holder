from enum import StrEnum


class TokenScheme(StrEnum):
    INDEX = "index"
    STEMS = "stems"

    def __str__(self) -> str:
        return str(self.value)
