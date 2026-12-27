from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.identity_response import IdentityResponse
from ...types import Response


def _get_kwargs(
    project_id: str,
    identity_id: str,
) -> dict[str, Any]:

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/projects/{project_id}/identities/{identity_id}".format(
            project_id=quote(str(project_id), safe=""),
            identity_id=quote(str(identity_id), safe=""),
        ),
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | IdentityResponse | None:
    if response.status_code == 200:
        response_200 = IdentityResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | IdentityResponse]:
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
) -> Response[ErrorResponse | IdentityResponse]:
    """Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.

     Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.

    Args:
        project_id (str):
        identity_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | IdentityResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        identity_id=identity_id,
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
) -> ErrorResponse | IdentityResponse | None:
    """Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.

     Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.

    Args:
        project_id (str):
        identity_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | IdentityResponse
    """

    return sync_detailed(
        project_id=project_id,
        identity_id=identity_id,
        client=client,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    identity_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> Response[ErrorResponse | IdentityResponse]:
    """Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.

     Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.

    Args:
        project_id (str):
        identity_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | IdentityResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        identity_id=identity_id,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    identity_id: str,
    *,
    client: AuthenticatedClient | Client,
) -> ErrorResponse | IdentityResponse | None:
    """Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.

     Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.

    Args:
        project_id (str):
        identity_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | IdentityResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            identity_id=identity_id,
            client=client,
        )
    ).parsed
