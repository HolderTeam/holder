from enum import StrEnum


class ClaimAccountIdentifierType(StrEnum):
    ID = "id"
    LOGIN = "login"

    def __str__(self) -> str:
        return str(self.value)
