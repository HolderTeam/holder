from enum import StrEnum


class ExtractionDecisionMode(StrEnum):
    ALTERNATIVE = "alternative"
    CREATE = "create"
    REPLACE = "replace"

    def __str__(self) -> str:
        return str(self.value)
