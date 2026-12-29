from enum import StrEnum


class RemoteTestResultStatus(StrEnum):
    AUTH_FAILED = "auth_failed"
    INVALID_REMOTE_URL = "invalid_remote_url"
    NETWORK_ERROR = "network_error"
    NOT_FOUND = "not_found"
    REACHABLE = "reachable"
    REMOTE_UNSET = "remote_unset"
    SERVER_CHANGED = "server_changed"
    UNKNOWN_ERROR = "unknown_error"
    UNKNOWN_SERVER = "unknown_server"

    def __str__(self) -> str:
        return str(self.value)
