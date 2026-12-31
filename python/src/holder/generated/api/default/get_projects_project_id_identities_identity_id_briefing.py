from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.identity_briefing_response import IdentityBriefingResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    project_id: str,
    identity_id: str,
    *,
    since: str,
    as_of: str,
    until: str,
    viewer_id: None | str | Unset = UNSET,
    limit: int | Unset = 5,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["since"] = since

    params["as_of"] = as_of

    params["until"] = until

    json_viewer_id: None | str | Unset
    if isinstance(viewer_id, Unset):
        json_viewer_id = UNSET
    else:
        json_viewer_id = viewer_id
    params["viewer_id"] = json_viewer_id

    params["limit"] = limit

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/projects/{project_id}/identities/{identity_id}/briefing".format(
            project_id=quote(str(project_id), safe=""),
            identity_id=quote(str(identity_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | IdentityBriefingResponse | None:
    if response.status_code == 200:
        response_200 = IdentityBriefingResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | IdentityBriefingResponse]:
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
    since: str,
    as_of: str,
    until: str,
    viewer_id: None | str | Unset = UNSET,
    limit: int | Unset = 5,
) -> Response[ErrorResponse | IdentityBriefingResponse]:
    """Catch up on one person from explicit project records.

     Give ordered RFC 3339 seconds with offsets. Calendar days use the written dates of the bounds.
    Recent card links and Resource claims use source updates. Meeting participants need kind meeting
    and a matching occurred or start date. Neither participation nor a scheduled start proves
    attendance.
    For outstanding meetings without any occurred date, starts from since up to but excluding as_of
    are unconfirmed. Starts from as_of through until are upcoming. A start today without a time
    stays upcoming all day. Check both recorded_days and recorded_instants for the latest recorded
    meeting.
    Compare matching dates in the caller's time zone. A calendar day has no time of day.
    Open responsibilities and promises include overdue and undated work outside the window.
    Milestone ties use ascending milestone ID. The more list identifies truncated sections.

    Supply viewer_id to narrow meetings and promises to two people. Without it, never assume the
    caller is the other party. Open the returned cards, Resources and claims to check the evidence.

    Args:
        project_id (str):
        identity_id (str):
        since (str):
        as_of (str):
        until (str):
        viewer_id (None | str | Unset): Require this co-participant or opposite promise role.
        limit (int | Unset): Maximum items in each section. Default: 5.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | IdentityBriefingResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        identity_id=identity_id,
        since=since,
        as_of=as_of,
        until=until,
        viewer_id=viewer_id,
        limit=limit,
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
    since: str,
    as_of: str,
    until: str,
    viewer_id: None | str | Unset = UNSET,
    limit: int | Unset = 5,
) -> ErrorResponse | IdentityBriefingResponse | None:
    """Catch up on one person from explicit project records.

     Give ordered RFC 3339 seconds with offsets. Calendar days use the written dates of the bounds.
    Recent card links and Resource claims use source updates. Meeting participants need kind meeting
    and a matching occurred or start date. Neither participation nor a scheduled start proves
    attendance.
    For outstanding meetings without any occurred date, starts from since up to but excluding as_of
    are unconfirmed. Starts from as_of through until are upcoming. A start today without a time
    stays upcoming all day. Check both recorded_days and recorded_instants for the latest recorded
    meeting.
    Compare matching dates in the caller's time zone. A calendar day has no time of day.
    Open responsibilities and promises include overdue and undated work outside the window.
    Milestone ties use ascending milestone ID. The more list identifies truncated sections.

    Supply viewer_id to narrow meetings and promises to two people. Without it, never assume the
    caller is the other party. Open the returned cards, Resources and claims to check the evidence.

    Args:
        project_id (str):
        identity_id (str):
        since (str):
        as_of (str):
        until (str):
        viewer_id (None | str | Unset): Require this co-participant or opposite promise role.
        limit (int | Unset): Maximum items in each section. Default: 5.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | IdentityBriefingResponse
    """

    return sync_detailed(
        project_id=project_id,
        identity_id=identity_id,
        client=client,
        since=since,
        as_of=as_of,
        until=until,
        viewer_id=viewer_id,
        limit=limit,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    identity_id: str,
    *,
    client: AuthenticatedClient | Client,
    since: str,
    as_of: str,
    until: str,
    viewer_id: None | str | Unset = UNSET,
    limit: int | Unset = 5,
) -> Response[ErrorResponse | IdentityBriefingResponse]:
    """Catch up on one person from explicit project records.

     Give ordered RFC 3339 seconds with offsets. Calendar days use the written dates of the bounds.
    Recent card links and Resource claims use source updates. Meeting participants need kind meeting
    and a matching occurred or start date. Neither participation nor a scheduled start proves
    attendance.
    For outstanding meetings without any occurred date, starts from since up to but excluding as_of
    are unconfirmed. Starts from as_of through until are upcoming. A start today without a time
    stays upcoming all day. Check both recorded_days and recorded_instants for the latest recorded
    meeting.
    Compare matching dates in the caller's time zone. A calendar day has no time of day.
    Open responsibilities and promises include overdue and undated work outside the window.
    Milestone ties use ascending milestone ID. The more list identifies truncated sections.

    Supply viewer_id to narrow meetings and promises to two people. Without it, never assume the
    caller is the other party. Open the returned cards, Resources and claims to check the evidence.

    Args:
        project_id (str):
        identity_id (str):
        since (str):
        as_of (str):
        until (str):
        viewer_id (None | str | Unset): Require this co-participant or opposite promise role.
        limit (int | Unset): Maximum items in each section. Default: 5.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | IdentityBriefingResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        identity_id=identity_id,
        since=since,
        as_of=as_of,
        until=until,
        viewer_id=viewer_id,
        limit=limit,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    identity_id: str,
    *,
    client: AuthenticatedClient | Client,
    since: str,
    as_of: str,
    until: str,
    viewer_id: None | str | Unset = UNSET,
    limit: int | Unset = 5,
) -> ErrorResponse | IdentityBriefingResponse | None:
    """Catch up on one person from explicit project records.

     Give ordered RFC 3339 seconds with offsets. Calendar days use the written dates of the bounds.
    Recent card links and Resource claims use source updates. Meeting participants need kind meeting
    and a matching occurred or start date. Neither participation nor a scheduled start proves
    attendance.
    For outstanding meetings without any occurred date, starts from since up to but excluding as_of
    are unconfirmed. Starts from as_of through until are upcoming. A start today without a time
    stays upcoming all day. Check both recorded_days and recorded_instants for the latest recorded
    meeting.
    Compare matching dates in the caller's time zone. A calendar day has no time of day.
    Open responsibilities and promises include overdue and undated work outside the window.
    Milestone ties use ascending milestone ID. The more list identifies truncated sections.

    Supply viewer_id to narrow meetings and promises to two people. Without it, never assume the
    caller is the other party. Open the returned cards, Resources and claims to check the evidence.

    Args:
        project_id (str):
        identity_id (str):
        since (str):
        as_of (str):
        until (str):
        viewer_id (None | str | Unset): Require this co-participant or opposite promise role.
        limit (int | Unset): Maximum items in each section. Default: 5.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | IdentityBriefingResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            identity_id=identity_id,
            client=client,
            since=since,
            as_of=as_of,
            until=until,
            viewer_id=viewer_id,
            limit=limit,
        )
    ).parsed
