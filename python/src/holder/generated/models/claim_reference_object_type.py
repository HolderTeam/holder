from enum import StrEnum


class ClaimReferenceObjectType(StrEnum):
    CARD = "card"
    CLAIM = "claim"
    IDENTITY = "identity"
    RESOURCE = "resource"

    def __str__(self) -> str:
        return str(self.value)
