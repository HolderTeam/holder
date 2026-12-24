from enum import StrEnum


class GitHubRemovalOutcome(StrEnum):
    ACCESS_ELSEWHERE = "access_elsewhere"
    IS_OWNER = "is_owner"
    IS_YOURSELF = "is_yourself"
    REMOVED = "removed"
    STILL_THERE = "still_there"
    UNCONFIRMED = "unconfirmed"

    def __str__(self) -> str:
        return str(self.value)
