from enum import StrEnum


class ScriptRunStatus(StrEnum):
    FAILED = "failed"
    FINISHED = "finished"
    INTERRUPTED = "interrupted"
    RUNNING = "running"
    STOPPED = "stopped"

    def __str__(self) -> str:
        return str(self.value)
