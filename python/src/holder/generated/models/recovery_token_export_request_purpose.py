from enum import StrEnum


class RecoveryTokenExportRequestPurpose(StrEnum):
    RECOVER = "recover"
    SHARE = "share"

    def __str__(self) -> str:
        return str(self.value)
