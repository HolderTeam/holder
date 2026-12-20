from enum import StrEnum


class TokenKind(StrEnum):
    EMOJI = "emoji"
    NUMBER = "number"
    PUNCTUATION = "punctuation"
    SYMBOL = "symbol"
    WORD = "word"

    def __str__(self) -> str:
        return str(self.value)
