from enum import StrEnum


class TokenScheme(StrEnum):
    INDEX = "index"
    SEGMENTS = "segments"
    STEMS = "stems"

    def __str__(self) -> str:
        return str(self.value)
