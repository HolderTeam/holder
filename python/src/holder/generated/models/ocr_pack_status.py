from enum import StrEnum


class OcrPackStatus(StrEnum):
    AVAILABLE = "available"
    INSTALLED = "installed"

    def __str__(self) -> str:
        return str(self.value)
