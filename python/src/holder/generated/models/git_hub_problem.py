from enum import StrEnum


class GitHubProblem(StrEnum):
    GITHUB_ERROR = "github_error"
    GITHUB_FORBIDDEN = "github_forbidden"
    GITHUB_KEY_IN_USE = "github_key_in_use"
    GITHUB_NOT_FOUND = "github_not_found"
    GITHUB_OFFLINE = "github_offline"
    GITHUB_RATE_LIMITED = "github_rate_limited"
    GITHUB_SIGN_IN_REQUIRED = "github_sign_in_required"
    KEYRING_UNAVAILABLE = "keyring_unavailable"

    def __str__(self) -> str:
        return str(self.value)
