from enum import StrEnum


class TranslationPackStatus(StrEnum):
    AVAILABLE = "available"
    FAILED = "failed"
    INSTALLED = "installed"
    INSTALLING = "installing"

    def __str__(self) -> str:
        return str(self.value)
