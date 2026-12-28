from enum import StrEnum


class AiCardDecisionAction(StrEnum):
    CREATE = "create"
    UNDO = "undo"

    def __str__(self) -> str:
        return str(self.value)
