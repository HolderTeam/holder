from enum import StrEnum


class MissingProjectReason(StrEnum):
    CANNOT_OPEN = "cannot_open"
    NEVER_SYNCED = "never_synced"
    NOT_FETCHED = "not_fetched"
    REMOVED_HERE = "removed_here"

    def __str__(self) -> str:
        return str(self.value)
