from enum import StrEnum


class GitHubCancellationOutcome(StrEnum):
    ACCEPTED_FIRST = "accepted_first"
    CANCELLED = "cancelled"
    STILL_THERE = "still_there"
    UNCONFIRMED = "unconfirmed"

    def __str__(self) -> str:
        return str(self.value)
