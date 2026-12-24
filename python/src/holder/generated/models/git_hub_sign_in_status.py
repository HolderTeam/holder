from enum import StrEnum


class GitHubSignInStatus(StrEnum):
    CANCELLED = "cancelled"
    CONNECTED = "connected"
    DECLINED = "declined"
    EXPIRED = "expired"
    FAILED = "failed"
    PENDING = "pending"

    def __str__(self) -> str:
        return str(self.value)
