from enum import StrEnum


class CardReferenceCandidatesRequestMatchKind(StrEnum):
    EXACT_TITLE = "exact_title"
    ID_PREFIX = "id_prefix"
    TITLE_IGNORING_CASE = "title_ignoring_case"

    def __str__(self) -> str:
        return str(self.value)
