from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.home_invitation_number import HomeInvitationNumber
from ...models.home_invitation_response import HomeInvitationResponse
from ...types import Response


def _get_kwargs(
    invitation_id: str,
    *,
    body: HomeInvitationNumber,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/home/invitations/{invitation_id}/number".format(
            invitation_id=quote(str(invitation_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | HomeInvitationResponse | None:
    if response.status_code == 200:
        response_200 = HomeInvitationResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | HomeInvitationResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    invitation_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: HomeInvitationNumber,
) -> Response[ErrorResponse | HomeInvitationResponse]:
    """Give the number that the new device shows

     Read the attempt for the result. The right one lists the device in Home and sends it what opens
    Home. A few
    wrong ones end the attempt.

    Args:
        invitation_id (str):
        body (HomeInvitationNumber): The number the new device shows.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | HomeInvitationResponse]
    """

    kwargs = _get_kwargs(
        invitation_id=invitation_id,
        body=body,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    invitation_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: HomeInvitationNumber,
) -> ErrorResponse | HomeInvitationResponse | None:
    """Give the number that the new device shows

     Read the attempt for the result. The right one lists the device in Home and sends it what opens
    Home. A few
    wrong ones end the attempt.

    Args:
        invitation_id (str):
        body (HomeInvitationNumber): The number the new device shows.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | HomeInvitationResponse
    """

    return sync_detailed(
        invitation_id=invitation_id,
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    invitation_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: HomeInvitationNumber,
) -> Response[ErrorResponse | HomeInvitationResponse]:
    """Give the number that the new device shows

     Read the attempt for the result. The right one lists the device in Home and sends it what opens
    Home. A few
    wrong ones end the attempt.

    Args:
        invitation_id (str):
        body (HomeInvitationNumber): The number the new device shows.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | HomeInvitationResponse]
    """

    kwargs = _get_kwargs(
        invitation_id=invitation_id,
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    invitation_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: HomeInvitationNumber,
) -> ErrorResponse | HomeInvitationResponse | None:
    """Give the number that the new device shows

     Read the attempt for the result. The right one lists the device in Home and sends it what opens
    Home. A few
    wrong ones end the attempt.

    Args:
        invitation_id (str):
        body (HomeInvitationNumber): The number the new device shows.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | HomeInvitationResponse
    """

    return (
        await asyncio_detailed(
            invitation_id=invitation_id,
            client=client,
            body=body,
        )
    ).parsed
