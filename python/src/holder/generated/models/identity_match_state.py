from enum import StrEnum


class IdentityMatchState(StrEnum):
    CONFIRMED = "confirmed"
    DECLINED = "declined"
    DISPUTED = "disputed"
    PROPOSED = "proposed"

    def __str__(self) -> str:
        return str(self.value)
