from enum import StrEnum


class GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole(StrEnum):
    ANY = "any"
    PARTICIPANT = "participant"
    PROMISED_TO = "promised_to"
    RESPONSIBLE = "responsible"

    def __str__(self) -> str:
        return str(self.value)
