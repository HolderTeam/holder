from enum import StrEnum


class ResourceRole(StrEnum):
    CREATOR = "creator"
    DEPICTED_PERSON = "depicted_person"
    RECIPIENT = "recipient"
    SENDER = "sender"

    def __str__(self) -> str:
        return str(self.value)
