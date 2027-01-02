from enum import StrEnum


class ScriptPythonStatus(StrEnum):
    AVAILABLE = "available"
    FAILED = "failed"
    INSTALLED = "installed"
    INSTALLING = "installing"
    UNSUPPORTED = "unsupported"

    def __str__(self) -> str:
        return str(self.value)
