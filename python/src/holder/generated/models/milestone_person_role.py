from enum import StrEnum


class MilestonePersonRole(StrEnum):
    PARTICIPANT = "participant"
    PROMISED_TO = "promised_to"
    RESPONSIBLE = "responsible"

    def __str__(self) -> str:
        return str(self.value)
