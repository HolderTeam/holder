from enum import StrEnum


class HolderMessageType(StrEnum):
    DEVICE_REQUEST = "device.request"
    RECOVERY_KEY = "recovery.key"

    def __str__(self) -> str:
        return str(self.value)
