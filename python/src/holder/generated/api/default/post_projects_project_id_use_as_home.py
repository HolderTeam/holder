from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.project_response import ProjectResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
) -> dict[str, Any]:

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/use-as-home".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | ProjectResponse | None:
    if response.status_code == 200:
        response_200 = ProjectResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | ProjectResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> Response[ErrorResponse | ProjectResponse]:
    """Make the Home a person already has, from another device, this device's Home too.

     Open its recovery file and let its cards arrive first. Only for someone who says it is theirs: this
    Home is then
    given every project on this device, with its key. The person's other projects follow from its list.

    The Home this device made when it first started goes. Anything the person put in it moves into the
    other first,
    and keeps its IDs. If that Home has files Holder doesn't know, that is a Conflict and nothing
    changes. So is a
    Home that hasn't been fetched yet. A project that isn't a Home is InvalidArgument.

    If the Home this device made syncs, the person's other devices have it too. Both Homes sync first,
    which uses
    the network. If they can't, it fails without being a Conflict, and can be tried again. The other
    devices then
    follow at their next sync, and bring what they hadn't sent. That Home's repository stays on its
    server.

    If the key of the Home this device made is gone, what this device's database can still tell moves:
    cards,
    conversations, people, and what is known about attachments. The attachments themselves stay locked,
    and cards in
    the Trash stay behind. All but the people get new IDs if that Home synced, as other devices may
    still have it.
    Its folder stays, in case the key turns up. A keyring that is locked or can't be reached may still
    have the key,
    so that is KeyringUnavailable and nothing changes.

    Doing it again changes nothing.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ProjectResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> ErrorResponse | ProjectResponse | None:
    """Make the Home a person already has, from another device, this device's Home too.

     Open its recovery file and let its cards arrive first. Only for someone who says it is theirs: this
    Home is then
    given every project on this device, with its key. The person's other projects follow from its list.

    The Home this device made when it first started goes. Anything the person put in it moves into the
    other first,
    and keeps its IDs. If that Home has files Holder doesn't know, that is a Conflict and nothing
    changes. So is a
    Home that hasn't been fetched yet. A project that isn't a Home is InvalidArgument.

    If the Home this device made syncs, the person's other devices have it too. Both Homes sync first,
    which uses
    the network. If they can't, it fails without being a Conflict, and can be tried again. The other
    devices then
    follow at their next sync, and bring what they hadn't sent. That Home's repository stays on its
    server.

    If the key of the Home this device made is gone, what this device's database can still tell moves:
    cards,
    conversations, people, and what is known about attachments. The attachments themselves stay locked,
    and cards in
    the Trash stay behind. All but the people get new IDs if that Home synced, as other devices may
    still have it.
    Its folder stays, in case the key turns up. A keyring that is locked or can't be reached may still
    have the key,
    so that is KeyringUnavailable and nothing changes.

    Doing it again changes nothing.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ProjectResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> Response[ErrorResponse | ProjectResponse]:
    """Make the Home a person already has, from another device, this device's Home too.

     Open its recovery file and let its cards arrive first. Only for someone who says it is theirs: this
    Home is then
    given every project on this device, with its key. The person's other projects follow from its list.

    The Home this device made when it first started goes. Anything the person put in it moves into the
    other first,
    and keeps its IDs. If that Home has files Holder doesn't know, that is a Conflict and nothing
    changes. So is a
    Home that hasn't been fetched yet. A project that isn't a Home is InvalidArgument.

    If the Home this device made syncs, the person's other devices have it too. Both Homes sync first,
    which uses
    the network. If they can't, it fails without being a Conflict, and can be tried again. The other
    devices then
    follow at their next sync, and bring what they hadn't sent. That Home's repository stays on its
    server.

    If the key of the Home this device made is gone, what this device's database can still tell moves:
    cards,
    conversations, people, and what is known about attachments. The attachments themselves stay locked,
    and cards in
    the Trash stay behind. All but the people get new IDs if that Home synced, as other devices may
    still have it.
    Its folder stays, in case the key turns up. A keyring that is locked or can't be reached may still
    have the key,
    so that is KeyringUnavailable and nothing changes.

    Doing it again changes nothing.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ProjectResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> ErrorResponse | ProjectResponse | None:
    """Make the Home a person already has, from another device, this device's Home too.

     Open its recovery file and let its cards arrive first. Only for someone who says it is theirs: this
    Home is then
    given every project on this device, with its key. The person's other projects follow from its list.

    The Home this device made when it first started goes. Anything the person put in it moves into the
    other first,
    and keeps its IDs. If that Home has files Holder doesn't know, that is a Conflict and nothing
    changes. So is a
    Home that hasn't been fetched yet. A project that isn't a Home is InvalidArgument.

    If the Home this device made syncs, the person's other devices have it too. Both Homes sync first,
    which uses
    the network. If they can't, it fails without being a Conflict, and can be tried again. The other
    devices then
    follow at their next sync, and bring what they hadn't sent. That Home's repository stays on its
    server.

    If the key of the Home this device made is gone, what this device's database can still tell moves:
    cards,
    conversations, people, and what is known about attachments. The attachments themselves stay locked,
    and cards in
    the Trash stay behind. All but the people get new IDs if that Home synced, as other devices may
    still have it.
    Its folder stays, in case the key turns up. A keyring that is locked or can't be reached may still
    have the key,
    so that is KeyringUnavailable and nothing changes.

    Doing it again changes nothing.

    Args:
        project_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ProjectResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
        )
    ).parsed
