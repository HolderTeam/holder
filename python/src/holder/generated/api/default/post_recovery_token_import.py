from http import HTTPStatus
from typing import Any

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.recovery_token_global_import_result_response import (
    RecoveryTokenGlobalImportResultResponse,
)
from ...models.recovery_token_import_request import RecoveryTokenImportRequest
from ...types import Response


def _get_kwargs(
    *,
    body: RecoveryTokenImportRequest,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/recovery-token/import",
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | RecoveryTokenGlobalImportResultResponse | None:
    if response.status_code == 200:
        response_200 = RecoveryTokenGlobalImportResultResponse.from_dict(
            response.json()
        )

        return response_200

    if response.status_code == 201:
        response_201 = RecoveryTokenGlobalImportResultResponse.from_dict(
            response.json()
        )

        return response_201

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
) -> Response[ErrorResponse | RecoveryTokenGlobalImportResultResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: RecoveryTokenImportRequest,
) -> Response[ErrorResponse | RecoveryTokenGlobalImportResultResponse]:
    """Restore a token, finding its project here or making one from the token's metadata.

     A file from another version of Holder is RecoveryTokenInvalid, and the message says which kind.
    If the token names a Git remote, configure it and attempt a pull. A project this device already has
    keeps its
    own remote: the token's only fills in a missing one. Remote and pull failures
    are reported in the result. Returns 201 when the project was created, otherwise 200. A plain
    project's token
    needs no password; one for a project this device holds in the other privacy mode is
    RecoveryTokenInvalid. A project
    removed from this device while the import waited is NotFound.

    Args:
        body (RecoveryTokenImportRequest): Password and recovery key message to restore.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | RecoveryTokenGlobalImportResultResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    *,
    client: AuthenticatedClient | Client,
    body: RecoveryTokenImportRequest,
) -> ErrorResponse | RecoveryTokenGlobalImportResultResponse | None:
    """Restore a token, finding its project here or making one from the token's metadata.

     A file from another version of Holder is RecoveryTokenInvalid, and the message says which kind.
    If the token names a Git remote, configure it and attempt a pull. A project this device already has
    keeps its
    own remote: the token's only fills in a missing one. Remote and pull failures
    are reported in the result. Returns 201 when the project was created, otherwise 200. A plain
    project's token
    needs no password; one for a project this device holds in the other privacy mode is
    RecoveryTokenInvalid. A project
    removed from this device while the import waited is NotFound.

    Args:
        body (RecoveryTokenImportRequest): Password and recovery key message to restore.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | RecoveryTokenGlobalImportResultResponse
    """

    return sync_detailed(
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    *,
    client: AuthenticatedClient | Client,
    body: RecoveryTokenImportRequest,
) -> Response[ErrorResponse | RecoveryTokenGlobalImportResultResponse]:
    """Restore a token, finding its project here or making one from the token's metadata.

     A file from another version of Holder is RecoveryTokenInvalid, and the message says which kind.
    If the token names a Git remote, configure it and attempt a pull. A project this device already has
    keeps its
    own remote: the token's only fills in a missing one. Remote and pull failures
    are reported in the result. Returns 201 when the project was created, otherwise 200. A plain
    project's token
    needs no password; one for a project this device holds in the other privacy mode is
    RecoveryTokenInvalid. A project
    removed from this device while the import waited is NotFound.

    Args:
        body (RecoveryTokenImportRequest): Password and recovery key message to restore.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | RecoveryTokenGlobalImportResultResponse]
    """

    kwargs = _get_kwargs(
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    *,
    client: AuthenticatedClient | Client,
    body: RecoveryTokenImportRequest,
) -> ErrorResponse | RecoveryTokenGlobalImportResultResponse | None:
    """Restore a token, finding its project here or making one from the token's metadata.

     A file from another version of Holder is RecoveryTokenInvalid, and the message says which kind.
    If the token names a Git remote, configure it and attempt a pull. A project this device already has
    keeps its
    own remote: the token's only fills in a missing one. Remote and pull failures
    are reported in the result. Returns 201 when the project was created, otherwise 200. A plain
    project's token
    needs no password; one for a project this device holds in the other privacy mode is
    RecoveryTokenInvalid. A project
    removed from this device while the import waited is NotFound.

    Args:
        body (RecoveryTokenImportRequest): Password and recovery key message to restore.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | RecoveryTokenGlobalImportResultResponse
    """

    return (
        await asyncio_detailed(
            client=client,
            body=body,
        )
    ).parsed
