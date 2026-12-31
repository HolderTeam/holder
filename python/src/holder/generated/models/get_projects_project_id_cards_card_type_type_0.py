from enum import StrEnum


class GetProjectsProjectIdCardsCardTypeType0(StrEnum):
    AI = "ai"
    ANY = "any"
    THREAD = "thread"

    def __str__(self) -> str:
        return str(self.value)
