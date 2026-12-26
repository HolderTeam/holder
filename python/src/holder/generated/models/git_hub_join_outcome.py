from enum import StrEnum


class GitHubJoinOutcome(StrEnum):
    ALREADY_IN = "already_in"
    INVITATION_EXPIRED = "invitation_expired"
    JOINED = "joined"
    NOT_INVITED = "not_invited"
    READ_ONLY = "read_only"

    def __str__(self) -> str:
        return str(self.value)
