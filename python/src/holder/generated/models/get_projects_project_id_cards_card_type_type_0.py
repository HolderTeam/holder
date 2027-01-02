from enum import StrEnum


class GetProjectsProjectIdCardsCardTypeType0(StrEnum):
    AI = "ai"
    ANY = "any"
    SCRIPT = "script"
    THREAD = "thread"

    def __str__(self) -> str:
        return str(self.value)
