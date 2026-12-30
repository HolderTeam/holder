from enum import StrEnum


class AiPlanDecisionAction(StrEnum):
    APPLY = "apply"
    UNDO = "undo"

    def __str__(self) -> str:
        return str(self.value)
