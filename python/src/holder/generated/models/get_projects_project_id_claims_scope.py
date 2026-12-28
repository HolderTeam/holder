from enum import StrEnum


class GetProjectsProjectIdClaimsScope(StrEnum):
    ABOUT = "about"
    INCOMING = "incoming"
    RELATIONSHIPS = "relationships"

    def __str__(self) -> str:
        return str(self.value)
