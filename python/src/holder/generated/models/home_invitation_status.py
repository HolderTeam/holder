from enum import StrEnum


class HomeInvitationStatus(StrEnum):
    CANCELLED = "cancelled"
    EXPIRED = "expired"
    FAILED = "failed"
    SENDING = "sending"
    SENT = "sent"
    STARTING = "starting"
    TWO_DEVICES = "two_devices"
    WAITING_FOR_DEVICE = "waiting_for_device"
    WAITING_FOR_NUMBER = "waiting_for_number"
    WRONG_NUMBERS = "wrong_numbers"

    def __str__(self) -> str:
        return str(self.value)
