from enum import StrEnum


class ScriptSummaryPermission(StrEnum):
    ALLOWED = "allowed"
    CHANGED = "changed"
    NONE = "none"

    def __str__(self) -> str:
        return str(self.value)
