from enum import StrEnum


class GitContributorState(StrEnum):
    AMBIGUOUS = "ambiguous"
    FALLBACK = "fallback"
    INVALID = "invalid"
    RESOLVED = "resolved"
    UNKNOWN = "unknown"

    def __str__(self) -> str:
        return str(self.value)
