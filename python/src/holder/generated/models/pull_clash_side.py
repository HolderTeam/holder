from enum import StrEnum


class PullClashSide(StrEnum):
    ANOTHER_DEVICE = "another_device"
    THIS_DEVICE = "this_device"

    def __str__(self) -> str:
        return str(self.value)
