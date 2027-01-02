from enum import StrEnum


class NewCardCardType(StrEnum):
    PLAIN = "plain"
    SCRIPT = "script"

    def __str__(self) -> str:
        return str(self.value)
