from enum import StrEnum


class GitHubDeviceOutcome(StrEnum):
    NOT_FORGOTTEN = "not_forgotten"
    REMOVED = "removed"
    STILL_THERE = "still_there"
    UNSURE = "unsure"

    def __str__(self) -> str:
        return str(self.value)
