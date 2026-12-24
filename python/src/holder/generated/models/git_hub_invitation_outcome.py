from enum import StrEnum


class GitHubInvitationOutcome(StrEnum):
    ALREADY_CONTRIBUTOR = "already_contributor"
    ALREADY_INVITED = "already_invited"
    GRANTED_PUSH = "granted_push"
    INVITED = "invited"
    NO_SUCH_ACCOUNT = "no_such_account"

    def __str__(self) -> str:
        return str(self.value)
