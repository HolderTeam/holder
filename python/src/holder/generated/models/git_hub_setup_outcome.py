from enum import StrEnum


class GitHubSetupOutcome(StrEnum):
    APP_NEEDED = "app_needed"
    PERMISSIONS_NEEDED = "permissions_needed"
    READY = "ready"
    REPOSITORY_PUBLIC = "repository_public"

    def __str__(self) -> str:
        return str(self.value)
