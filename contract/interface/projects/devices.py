"""The devices a project's devices added to its Git repository, recorded in the project so that any of them
can find and remove the access they gave."""

from typing import Annotated

from authoring import Field, Int32, Int64, Record, Timestamp


class ProjectDevice(Record):
    """A device given access to a project's Git repository, such as a collaborator's phone added as a deploy key.

    Kept in the project, one file per device, so every device of the project sees it after a sync.
    """

    deploy_key_id: Annotated[Int64, Field(ge=1)]
    """The access key's ID on the Git host."""
    key_fingerprint: Annotated[str, Field(min_length=1)]
    """The fingerprint of the device's public key, such as SHA256:..."""
    repository: str | None
    """The repository the key was added to, such as owner/repo on the Git host, since a project's remote can change;
    null when unknown, so taken as the project's remote."""
    device_name: str | None
    """The device's name as its request gave it; null when it gave none."""
    host_user_id: Int64 | None
    """The numeric ID of the account on the Git host that asked for the device, which never changes; null when the
    request came without one, such as a key pasted by hand."""
    host_login: str | None
    """That account's login when the device was added; null with host_user_id."""
    request_number: Int32 | None
    """The number of the request on the Git host, such as an issue's; null when there was none."""
    added_at: Timestamp
    """When the device was added."""
    added_by: str | None
    """The login of the account that added it; null when unknown."""
