from enum import StrEnum


class AiCardEditDecisionAction(StrEnum):
    APPLY = "apply"
    UNDO = "undo"

    def __str__(self) -> str:
        return str(self.value)
