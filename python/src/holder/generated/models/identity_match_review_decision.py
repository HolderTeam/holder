from enum import StrEnum


class IdentityMatchReviewDecision(StrEnum):
    CONFIRM = "confirm"
    DECLINE = "decline"

    def __str__(self) -> str:
        return str(self.value)
