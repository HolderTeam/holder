from enum import StrEnum


class MyCommitAuthorChoiceMode(StrEnum):
    ANONYMOUS = "anonymous"
    AUTOMATIC = "automatic"
    CUSTOM = "custom"
    GIT = "git"
    GITHUB = "github"
    PSEUDONYM = "pseudonym"

    def __str__(self) -> str:
        return str(self.value)
