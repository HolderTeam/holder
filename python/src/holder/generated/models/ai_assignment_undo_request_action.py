from enum import StrEnum


class AiAssignmentUndoRequestAction(StrEnum):
    PREVIEW = "preview"
    UNDO = "undo"

    def __str__(self) -> str:
        return str(self.value)
