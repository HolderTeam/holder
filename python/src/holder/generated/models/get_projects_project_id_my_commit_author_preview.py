from enum import StrEnum


class GetProjectsProjectIdMyCommitAuthorPreview(StrEnum):
    ANONYMOUS = "anonymous"
    AUTOMATIC = "automatic"
    CURRENT = "current"
    GIT = "git"
    GITHUB = "github"
    PSEUDONYM = "pseudonym"

    def __str__(self) -> str:
        return str(self.value)
