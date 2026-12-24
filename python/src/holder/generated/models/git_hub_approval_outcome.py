from enum import StrEnum


class GitHubApprovalOutcome(StrEnum):
    ADDED = "added"
    ADDED_NOT_CLOSED = "added_not_closed"
    ADDED_NOT_RECORDED = "added_not_recorded"
    KEY_CONFLICT = "key_conflict"
    NOT_ADDED = "not_added"

    def __str__(self) -> str:
        return str(self.value)
