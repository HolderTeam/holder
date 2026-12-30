from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.get_projects_project_id_identities_identity_id_milestones_outcome import (
    GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome,
)
from ...models.get_projects_project_id_identities_identity_id_milestones_role import (
    GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole,
)
from ...models.milestone_page_response import MilestonePageResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    project_id: str,
    identity_id: str,
    *,
    role: GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole.ANY,
    counterpart_id: None | str | Unset = UNSET,
    outcome: GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome.ANY,
    kind: None | str | Unset = UNSET,
    date_role: None | str | Unset = UNSET,
    first_day: None | str | Unset = UNSET,
    last_day: None | str | Unset = UNSET,
    first_instant: int | None | Unset = UNSET,
    last_instant: int | None | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    json_role: str | Unset = UNSET
    if not isinstance(role, Unset):
        json_role = role.value

    params["role"] = json_role

    json_counterpart_id: None | str | Unset
    if isinstance(counterpart_id, Unset):
        json_counterpart_id = UNSET
    else:
        json_counterpart_id = counterpart_id
    params["counterpart_id"] = json_counterpart_id

    json_outcome: str | Unset = UNSET
    if not isinstance(outcome, Unset):
        json_outcome = outcome.value

    params["outcome"] = json_outcome

    json_kind: None | str | Unset
    if isinstance(kind, Unset):
        json_kind = UNSET
    else:
        json_kind = kind
    params["kind"] = json_kind

    json_date_role: None | str | Unset
    if isinstance(date_role, Unset):
        json_date_role = UNSET
    else:
        json_date_role = date_role
    params["date_role"] = json_date_role

    json_first_day: None | str | Unset
    if isinstance(first_day, Unset):
        json_first_day = UNSET
    else:
        json_first_day = first_day
    params["first_day"] = json_first_day

    json_last_day: None | str | Unset
    if isinstance(last_day, Unset):
        json_last_day = UNSET
    else:
        json_last_day = last_day
    params["last_day"] = json_last_day

    json_first_instant: int | None | Unset
    if isinstance(first_instant, Unset):
        json_first_instant = UNSET
    else:
        json_first_instant = first_instant
    params["first_instant"] = json_first_instant

    json_last_instant: int | None | Unset
    if isinstance(last_instant, Unset):
        json_last_instant = UNSET
    else:
        json_last_instant = last_instant
    params["last_instant"] = json_last_instant

    params["limit"] = limit

    json_cursor: None | str | Unset
    if isinstance(cursor, Unset):
        json_cursor = UNSET
    else:
        json_cursor = cursor
    params["cursor"] = json_cursor

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/projects/{project_id}/identities/{identity_id}/milestones".format(
            project_id=quote(str(project_id), safe=""),
            identity_id=quote(str(identity_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | MilestonePageResponse | None:
    if response.status_code == 200:
        response_200 = MilestonePageResponse.from_dict(response.json())

        return response_200

    if response.status_code == 400:
        response_400 = ErrorResponse.from_dict(response.json())

        return response_400

    if response.status_code == 401:
        response_401 = ErrorResponse.from_dict(response.json())

        return response_401

    if response.status_code == 404:
        response_404 = ErrorResponse.from_dict(response.json())

        return response_404

    if response.status_code == 409:
        response_409 = ErrorResponse.from_dict(response.json())

        return response_409

    if response.status_code == 500:
        response_500 = ErrorResponse.from_dict(response.json())

        return response_500

    if response.status_code == 503:
        response_503 = ErrorResponse.from_dict(response.json())

        return response_503

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[ErrorResponse | MilestonePageResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    project_id: str,
    identity_id: str,
    *,
    client: AuthenticatedClient | Client,
    role: GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole.ANY,
    counterpart_id: None | str | Unset = UNSET,
    outcome: GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome.ANY,
    kind: None | str | Unset = UNSET,
    date_role: None | str | Unset = UNSET,
    first_day: None | str | Unset = UNSET,
    last_day: None | str | Unset = UNSET,
    first_instant: int | None | Unset = UNSET,
    last_instant: int | None | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> Response[ErrorResponse | MilestonePageResponse]:
    """List a person's milestones on live cards in this project, including undated commitments.

     Use responsible for what this person owes and promised_to for what they are waiting for.
    A counterpart must have the opposite role, or also be a participant for a participant search.
    Participation alone implies no promise. Both people must exist in the project.

    A date filter requires a matching date. Use day or instant bounds, never both. Either end may be
    open. A search by day leaves out dates with a time, and a search by instant leaves out dates without
    one.
    To find the latest of all, such as when two people last met, do both searches and compare.
    With bounds, order by the latest matching value first, otherwise by newest creation first.
    Break ties by milestone ID ascending. Each milestone appears once with all dates, roles and source
    IDs.
    Use occurred for recorded events. Neither a planned date nor a resolution proves an event happened.

    Args:
        project_id (str):
        identity_id (str):
        role (GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole | Unset): This person's role
            on the milestone. Default: GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole.ANY.
        counterpart_id (None | str | Unset): Another person on the same milestone. Requires a
            specific role.
        outcome (GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome | Unset): The recorded
            outcome, independent of dates. Default:
            GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome.ANY.
        kind (None | str | Unset): Exact milestone kind.
        date_role (None | str | Unset): Require this date role, such as due or occurred.
        first_day (None | str | Unset): Earliest calendar day, inclusive.
        last_day (None | str | Unset): Latest calendar day, inclusive.
        first_instant (int | None | Unset): Earliest Unix second, inclusive.
        last_instant (int | None | Unset): Latest Unix second, inclusive.
        limit (int | Unset):  Default: 100.
        cursor (None | str | Unset): Continue with the same people and filters.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MilestonePageResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        identity_id=identity_id,
        role=role,
        counterpart_id=counterpart_id,
        outcome=outcome,
        kind=kind,
        date_role=date_role,
        first_day=first_day,
        last_day=last_day,
        first_instant=first_instant,
        last_instant=last_instant,
        limit=limit,
        cursor=cursor,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    identity_id: str,
    *,
    client: AuthenticatedClient | Client,
    role: GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole.ANY,
    counterpart_id: None | str | Unset = UNSET,
    outcome: GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome.ANY,
    kind: None | str | Unset = UNSET,
    date_role: None | str | Unset = UNSET,
    first_day: None | str | Unset = UNSET,
    last_day: None | str | Unset = UNSET,
    first_instant: int | None | Unset = UNSET,
    last_instant: int | None | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> ErrorResponse | MilestonePageResponse | None:
    """List a person's milestones on live cards in this project, including undated commitments.

     Use responsible for what this person owes and promised_to for what they are waiting for.
    A counterpart must have the opposite role, or also be a participant for a participant search.
    Participation alone implies no promise. Both people must exist in the project.

    A date filter requires a matching date. Use day or instant bounds, never both. Either end may be
    open. A search by day leaves out dates with a time, and a search by instant leaves out dates without
    one.
    To find the latest of all, such as when two people last met, do both searches and compare.
    With bounds, order by the latest matching value first, otherwise by newest creation first.
    Break ties by milestone ID ascending. Each milestone appears once with all dates, roles and source
    IDs.
    Use occurred for recorded events. Neither a planned date nor a resolution proves an event happened.

    Args:
        project_id (str):
        identity_id (str):
        role (GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole | Unset): This person's role
            on the milestone. Default: GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole.ANY.
        counterpart_id (None | str | Unset): Another person on the same milestone. Requires a
            specific role.
        outcome (GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome | Unset): The recorded
            outcome, independent of dates. Default:
            GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome.ANY.
        kind (None | str | Unset): Exact milestone kind.
        date_role (None | str | Unset): Require this date role, such as due or occurred.
        first_day (None | str | Unset): Earliest calendar day, inclusive.
        last_day (None | str | Unset): Latest calendar day, inclusive.
        first_instant (int | None | Unset): Earliest Unix second, inclusive.
        last_instant (int | None | Unset): Latest Unix second, inclusive.
        limit (int | Unset):  Default: 100.
        cursor (None | str | Unset): Continue with the same people and filters.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MilestonePageResponse
    """

    return sync_detailed(
        project_id=project_id,
        identity_id=identity_id,
        client=client,
        role=role,
        counterpart_id=counterpart_id,
        outcome=outcome,
        kind=kind,
        date_role=date_role,
        first_day=first_day,
        last_day=last_day,
        first_instant=first_instant,
        last_instant=last_instant,
        limit=limit,
        cursor=cursor,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    identity_id: str,
    *,
    client: AuthenticatedClient | Client,
    role: GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole.ANY,
    counterpart_id: None | str | Unset = UNSET,
    outcome: GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome.ANY,
    kind: None | str | Unset = UNSET,
    date_role: None | str | Unset = UNSET,
    first_day: None | str | Unset = UNSET,
    last_day: None | str | Unset = UNSET,
    first_instant: int | None | Unset = UNSET,
    last_instant: int | None | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> Response[ErrorResponse | MilestonePageResponse]:
    """List a person's milestones on live cards in this project, including undated commitments.

     Use responsible for what this person owes and promised_to for what they are waiting for.
    A counterpart must have the opposite role, or also be a participant for a participant search.
    Participation alone implies no promise. Both people must exist in the project.

    A date filter requires a matching date. Use day or instant bounds, never both. Either end may be
    open. A search by day leaves out dates with a time, and a search by instant leaves out dates without
    one.
    To find the latest of all, such as when two people last met, do both searches and compare.
    With bounds, order by the latest matching value first, otherwise by newest creation first.
    Break ties by milestone ID ascending. Each milestone appears once with all dates, roles and source
    IDs.
    Use occurred for recorded events. Neither a planned date nor a resolution proves an event happened.

    Args:
        project_id (str):
        identity_id (str):
        role (GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole | Unset): This person's role
            on the milestone. Default: GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole.ANY.
        counterpart_id (None | str | Unset): Another person on the same milestone. Requires a
            specific role.
        outcome (GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome | Unset): The recorded
            outcome, independent of dates. Default:
            GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome.ANY.
        kind (None | str | Unset): Exact milestone kind.
        date_role (None | str | Unset): Require this date role, such as due or occurred.
        first_day (None | str | Unset): Earliest calendar day, inclusive.
        last_day (None | str | Unset): Latest calendar day, inclusive.
        first_instant (int | None | Unset): Earliest Unix second, inclusive.
        last_instant (int | None | Unset): Latest Unix second, inclusive.
        limit (int | Unset):  Default: 100.
        cursor (None | str | Unset): Continue with the same people and filters.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | MilestonePageResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        identity_id=identity_id,
        role=role,
        counterpart_id=counterpart_id,
        outcome=outcome,
        kind=kind,
        date_role=date_role,
        first_day=first_day,
        last_day=last_day,
        first_instant=first_instant,
        last_instant=last_instant,
        limit=limit,
        cursor=cursor,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    identity_id: str,
    *,
    client: AuthenticatedClient | Client,
    role: GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole.ANY,
    counterpart_id: None | str | Unset = UNSET,
    outcome: GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome
    | Unset = GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome.ANY,
    kind: None | str | Unset = UNSET,
    date_role: None | str | Unset = UNSET,
    first_day: None | str | Unset = UNSET,
    last_day: None | str | Unset = UNSET,
    first_instant: int | None | Unset = UNSET,
    last_instant: int | None | Unset = UNSET,
    limit: int | Unset = 100,
    cursor: None | str | Unset = UNSET,
) -> ErrorResponse | MilestonePageResponse | None:
    """List a person's milestones on live cards in this project, including undated commitments.

     Use responsible for what this person owes and promised_to for what they are waiting for.
    A counterpart must have the opposite role, or also be a participant for a participant search.
    Participation alone implies no promise. Both people must exist in the project.

    A date filter requires a matching date. Use day or instant bounds, never both. Either end may be
    open. A search by day leaves out dates with a time, and a search by instant leaves out dates without
    one.
    To find the latest of all, such as when two people last met, do both searches and compare.
    With bounds, order by the latest matching value first, otherwise by newest creation first.
    Break ties by milestone ID ascending. Each milestone appears once with all dates, roles and source
    IDs.
    Use occurred for recorded events. Neither a planned date nor a resolution proves an event happened.

    Args:
        project_id (str):
        identity_id (str):
        role (GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole | Unset): This person's role
            on the milestone. Default: GetProjectsProjectIdIdentitiesIdentityIdMilestonesRole.ANY.
        counterpart_id (None | str | Unset): Another person on the same milestone. Requires a
            specific role.
        outcome (GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome | Unset): The recorded
            outcome, independent of dates. Default:
            GetProjectsProjectIdIdentitiesIdentityIdMilestonesOutcome.ANY.
        kind (None | str | Unset): Exact milestone kind.
        date_role (None | str | Unset): Require this date role, such as due or occurred.
        first_day (None | str | Unset): Earliest calendar day, inclusive.
        last_day (None | str | Unset): Latest calendar day, inclusive.
        first_instant (int | None | Unset): Earliest Unix second, inclusive.
        last_instant (int | None | Unset): Latest Unix second, inclusive.
        limit (int | Unset):  Default: 100.
        cursor (None | str | Unset): Continue with the same people and filters.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | MilestonePageResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            identity_id=identity_id,
            client=client,
            role=role,
            counterpart_id=counterpart_id,
            outcome=outcome,
            kind=kind,
            date_role=date_role,
            first_day=first_day,
            last_day=last_day,
            first_instant=first_instant,
            last_instant=last_instant,
            limit=limit,
            cursor=cursor,
        )
    ).parsed
