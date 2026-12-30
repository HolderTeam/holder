from enum import StrEnum


class AiPlanChangeKind(StrEnum):
    CREATE = "create"
    EDIT = "edit"
    LINK = "link"
    TAG = "tag"

    def __str__(self) -> str:
        return str(self.value)
