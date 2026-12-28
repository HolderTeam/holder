"""Links operations."""

from typing import Annotated

from fastapi import Body, Path, Query

from authoring import Contract, McpTool, ProjectAuthority
from authoring.routes import ResourceOperation

from ..cards.models import Card, CardId
from ..errors import DataCorrupted, KeyMissing, KeyringUnavailable, NotFound, RepositoryLocked
from ..projects.ids import ProjectId
from .models import Link, LinkKind, LinkKindLabels, LinkTargetId, LinkTargetType, NewLink


def register(contract: Contract) -> None:
    @contract.route("GET", "/link-kinds")
    def list_link_kinds() -> list[LinkKindLabels]:
        """List the link kinds Holder knows, with their labels.

        The list is the same for every project and device. A link may have any other kind.
        """

    contract.resource(
        Card,
        "links",
        link=Link,
        not_found=NotFound,
        deleted_description=(
            "Include links to targets in the trash. A link to a card in another project is listed whether "
            "or not that card can be found here."
        ),
        doc="""List a card's links.

        The links the card makes, newest first. A link to a missing Identity stays listed by ID so it can be
        corrected or removed. A card in the trash or in another project is not found.
        """,
    )

    contract.resource(
        Card,
        "backlinks",
        link=Link,
        not_found=NotFound,
        cross_project=True,
        doc="""List the links to a card.

        Links from cards and AI messages, newest first. External links come only from projects on this device, so
        they are never all there may be. A card in the trash or in another project is not found.
        """,
    )


    @contract.route("POST", "/projects/{project_id}/cards/{card_id}/links",
                    authority=ProjectAuthority("write"),
                    resource_operation=ResourceOperation("Card", "card_id", "linkable", "add_link"),
                    mcp=McpTool(
                        destructive=True,
                        idempotent=True,
                        local_link_target=("link", "target_project_id"),
                        description_note="Omit the target project to link within the authorized project.",
                    ),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def add_card_link(
        project_id: Annotated[ProjectId, Path()],
        card_id: Annotated[CardId, Path()],
        link: Annotated[NewLink, Body()],
    ) -> Link:
        """Link a card to something.

        Use target_type identity with a person in this project and a kind such as about, mentions or authored_by.
        A link is one target, of one type in one project, with one kind. Making a link that already exists sets its
        label and keeps when it was made, unless if_absent asks to leave it as it is. A target in the card's project must exist and not be in the trash; a card in
        another project may be one this device does not have. A card in the trash or in another project is not found,
        and neither is a target that does not exist or is in the trash.
        """


    @contract.route("DELETE", "/projects/{project_id}/cards/{card_id}/links",
                    authority=ProjectAuthority("write"),
                    resource_operation=ResourceOperation("Card", "card_id", "linkable", "remove_link"),
                    mcp=McpTool(
                        destructive=True, idempotent=True,
                        local_link_target=("target_project_id",),
                    ),
                    errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def remove_card_link(
        project_id: Annotated[ProjectId, Path()],
        card_id: Annotated[CardId, Path()],
        target_type: Annotated[LinkTargetType, Query()],
        target_id: Annotated[LinkTargetId, Query()],
        kind: Annotated[LinkKind, Query()] = "ref",
        target_project_id: Annotated[ProjectId | None, Query(description="Omit for the card's own project.")] = None,
    ) -> list[Link]:
        """Remove a link from a card.

        Removes the one link to that target, of that type in that project, with that kind, and returns the card's
        remaining links as list_card_links lists them by default. A card without that link is left as it is. A card in
        the trash or in another project is not found.
        """
