from enum import StrEnum


class GitAuthorReviewAction(StrEnum):
    CORRECT = "correct"
    LINK = "link"
    WITHDRAW = "withdraw"

    def __str__(self) -> str:
        return str(self.value)
