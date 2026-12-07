from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.extraction_list_response import ExtractionListResponse
from ...types import UNSET, Response


def _get_kwargs(
    project_id: str,
    *,
    asset_id: str,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["asset_id"] = asset_id

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/projects/{project_id}/extractions".format(
            project_id=quote(str(project_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | ExtractionListResponse | None:
    if response.status_code == 200:
        response_200 = ExtractionListResponse.from_dict(response.json())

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

    if response.status_code == 500:
        response_500 = ErrorResponse.from_dict(response.json())

        return response_500

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[ErrorResponse | ExtractionListResponse]:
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
    asset_id: str,
) -> Response[ErrorResponse | ExtractionListResponse]:
    """Read saved extractions for an asset, most recently updated first.

     Uses the project's saved documents, so the asset bytes need not be available on this device.
    An asset with no saved results returns an empty list. A project that does not exist is not found.

    Args:
        project_id (str):
        asset_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ExtractionListResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        asset_id=asset_id,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    asset_id: str,
) -> ErrorResponse | ExtractionListResponse | None:
    """Read saved extractions for an asset, most recently updated first.

     Uses the project's saved documents, so the asset bytes need not be available on this device.
    An asset with no saved results returns an empty list. A project that does not exist is not found.

    Args:
        project_id (str):
        asset_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ExtractionListResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
        asset_id=asset_id,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    asset_id: str,
) -> Response[ErrorResponse | ExtractionListResponse]:
    """Read saved extractions for an asset, most recently updated first.

     Uses the project's saved documents, so the asset bytes need not be available on this device.
    An asset with no saved results returns an empty list. A project that does not exist is not found.

    Args:
        project_id (str):
        asset_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ExtractionListResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        asset_id=asset_id,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    asset_id: str,
) -> ErrorResponse | ExtractionListResponse | None:
    """Read saved extractions for an asset, most recently updated first.

     Uses the project's saved documents, so the asset bytes need not be available on this device.
    An asset with no saved results returns an empty list. A project that does not exist is not found.

    Args:
        project_id (str):
        asset_id (str):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ExtractionListResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            asset_id=asset_id,
        )
    ).parsed
