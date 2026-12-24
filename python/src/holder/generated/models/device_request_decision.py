from enum import StrEnum


class DeviceRequestDecision(StrEnum):
    APPROVE = "approve"
    CHANGED = "changed"
    EDITED = "edited"
    NOT_ALLOWED = "not_allowed"
    UNCONFIRMED = "unconfirmed"
    UNREADABLE = "unreadable"

    def __str__(self) -> str:
        return str(self.value)
