"""Read durable extraction results."""

from typing import Annotated

from fastapi import Path, Query

from authoring import Contract, ProjectAuthority

from ..errors import NotFound
from ..projects.ids import ProjectId
from .models import Extraction


def register(contract: Contract) -> None:
    @contract.route("GET", "/projects/{project_id}/extractions",
                    authority=ProjectAuthority("read"), errors=[NotFound])
    def list_asset_extractions(
        project_id: Annotated[ProjectId, Path()],
        asset_id: Annotated[str, Query(min_length=1)],
    ) -> list[Extraction]:
        """Read saved extractions for an asset, latest first.

        Uses the project's saved documents, so the asset bytes need not be available on this device.
        An asset with no saved results returns an empty list. A project that does not exist is not found.
        """
