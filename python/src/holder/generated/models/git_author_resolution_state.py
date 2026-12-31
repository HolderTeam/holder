from enum import StrEnum


class GitAuthorResolutionState(StrEnum):
    AMBIGUOUS = "ambiguous"
    RESOLVED = "resolved"
    UNKNOWN = "unknown"

    def __str__(self) -> str:
        return str(self.value)
