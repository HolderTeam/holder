from enum import StrEnum


class MyCommitAuthorMode(StrEnum):
    ANONYMOUS = "anonymous"
    AUTOMATIC = "automatic"
    CUSTOM = "custom"
    GIT = "git"
    GITHUB = "github"
    PSEUDONYM = "pseudonym"

    def __str__(self) -> str:
        return str(self.value)
