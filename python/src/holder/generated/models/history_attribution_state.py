from enum import StrEnum


class HistoryAttributionState(StrEnum):
    AMBIGUOUS = "ambiguous"
    MIXED = "mixed"
    RESOLVED = "resolved"
    UNKNOWN = "unknown"

    def __str__(self) -> str:
        return str(self.value)
