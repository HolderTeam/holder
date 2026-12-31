from enum import StrEnum


class GitAuthorResolutionReason(StrEnum):
    COMPETING_IDENTITIES = "competing_identities"
    EXACT_AUTHOR = "exact_author"
    HOLDER_FALLBACK = "holder_fallback"
    INVALID_AUTHOR = "invalid_author"
    NO_MATCHING_CLAIM = "no_matching_claim"

    def __str__(self) -> str:
        return str(self.value)
