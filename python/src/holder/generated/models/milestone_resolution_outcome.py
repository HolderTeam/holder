from enum import StrEnum


class MilestoneResolutionOutcome(StrEnum):
    CANCELLED = "cancelled"
    COMPLETED = "completed"
    OUTSTANDING = "outstanding"
    SKIPPED = "skipped"

    def __str__(self) -> str:
        return str(self.value)
