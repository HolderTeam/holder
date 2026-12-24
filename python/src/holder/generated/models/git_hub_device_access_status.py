from enum import StrEnum


class GitHubDeviceAccessStatus(StrEnum):
    ADDED = "added"
    DECLINED = "declined"
    NOT_ASKED = "not_asked"
    WAITING = "waiting"

    def __str__(self) -> str:
        return str(self.value)
