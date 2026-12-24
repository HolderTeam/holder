from enum import StrEnum


class GitHubDeclineOutcome(StrEnum):
    DECLINED = "declined"
    HAS_ACCESS = "has_access"
    NOT_OPEN = "not_open"

    def __str__(self) -> str:
        return str(self.value)
