from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.ai_assignment_page import AiAssignmentPage
from ...models.error_response import ErrorResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    *,
    project_id: str,
    cursor: None | str | Unset = UNSET,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["project_id"] = project_id

    json_cursor: None | str | Unset
    if isinstance(cursor, Unset):
        json_cursor = UNSET
    else:
        json_cursor = cursor
    params["cursor"] = json_cursor

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/ai/assignments",
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> AiAssignmentPage | ErrorResponse | None:
    if response.status_code == 200:
        response_200 = AiAssignmentPage.from_dict(response.json())

        return response_200

    if response.status_code == 400:
        response_400 = ErrorResponse.from_dict(response.json())

        return response_400

    if response.status_code == 401:
        response_401 = ErrorResponse.from_dict(response.json())

        return response_401

    if response.status_code == 500:
        response_500 = ErrorResponse.from_dict(response.json())

        return response_500

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[AiAssignmentPage | ErrorResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    cursor: None | str | Unset = UNSET,
) -> Response[AiAssignmentPage | ErrorResponse]:
    """List reviewed plans recorded on this device for one project.

     Read each available save with compare_card_history in change mode. A missing or
    inaccessible save must not be replaced by the latest version. No provider request
    is made. This operation is not offered to assistants or external MCP clients.

    Args:
        project_id (str):
        cursor (None | str | Unset): A next_cursor from this project's previous page.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiAssignmentPage | ErrorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        cursor=cursor,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    cursor: None | str | Unset = UNSET,
) -> AiAssignmentPage | ErrorResponse | None:
    """List reviewed plans recorded on this device for one project.

     Read each available save with compare_card_history in change mode. A missing or
    inaccessible save must not be replaced by the latest version. No provider request
    is made. This operation is not offered to assistants or external MCP clients.

    Args:
        project_id (str):
        cursor (None | str | Unset): A next_cursor from this project's previous page.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiAssignmentPage | ErrorResponse
    """

    return sync_detailed(
        client=client,
        project_id=project_id,
        cursor=cursor,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    cursor: None | str | Unset = UNSET,
) -> Response[AiAssignmentPage | ErrorResponse]:
    """List reviewed plans recorded on this device for one project.

     Read each available save with compare_card_history in change mode. A missing or
    inaccessible save must not be replaced by the latest version. No provider request
    is made. This operation is not offered to assistants or external MCP clients.

    Args:
        project_id (str):
        cursor (None | str | Unset): A next_cursor from this project's previous page.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[AiAssignmentPage | ErrorResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        cursor=cursor,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    project_id: str,
    cursor: None | str | Unset = UNSET,
) -> AiAssignmentPage | ErrorResponse | None:
    """List reviewed plans recorded on this device for one project.

     Read each available save with compare_card_history in change mode. A missing or
    inaccessible save must not be replaced by the latest version. No provider request
    is made. This operation is not offered to assistants or external MCP clients.

    Args:
        project_id (str):
        cursor (None | str | Unset): A next_cursor from this project's previous page.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        AiAssignmentPage | ErrorResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            project_id=project_id,
            cursor=cursor,
        )
    ).parsed
