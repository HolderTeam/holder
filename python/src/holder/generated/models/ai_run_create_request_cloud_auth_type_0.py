from enum import StrEnum


class AiRunCreateRequestCloudAuthType0(StrEnum):
    API_KEY = "api_key"
    PLAN = "plan"

    def __str__(self) -> str:
        return str(self.value)
