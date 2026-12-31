from enum import StrEnum


class GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome(StrEnum):
    ANY = "any"
    CANCELLED = "cancelled"
    COMPLETED = "completed"
    OUTSTANDING = "outstanding"
    SKIPPED = "skipped"

    def __str__(self) -> str:
        return str(self.value)
