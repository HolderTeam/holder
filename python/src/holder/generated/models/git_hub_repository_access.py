from enum import StrEnum


class GitHubRepositoryAccess(StrEnum):
    ADMIN = "admin"
    NOT_VISIBLE = "not_visible"
    READ = "read"
    UNKNOWN = "unknown"
    WRITE = "write"

    def __str__(self) -> str:
        return str(self.value)
