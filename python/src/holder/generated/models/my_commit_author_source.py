from enum import StrEnum


class MyCommitAuthorSource(StrEnum):
    ANONYMOUS = "anonymous"
    CUSTOM = "custom"
    GIT = "git"
    GITHUB = "github"
    HOST = "host"
    INVALID = "invalid"
    PSEUDONYM = "pseudonym"
    UNAVAILABLE = "unavailable"

    def __str__(self) -> str:
        return str(self.value)
