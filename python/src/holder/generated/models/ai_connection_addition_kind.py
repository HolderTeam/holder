from enum import StrEnum


class AiConnectionAdditionKind(StrEnum):
    LINK = "link"
    TAG = "tag"

    def __str__(self) -> str:
        return str(self.value)
