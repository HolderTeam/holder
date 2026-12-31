from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.project_recovery_token_export_result_response import (
    ProjectRecoveryTokenExportResultResponse,
)
from ...models.recovery_token_export_request import RecoveryTokenExportRequest
from ...types import Response


def _get_kwargs(
    project_id: str,
    *,
    body: RecoveryTokenExportRequest,
) -> dict[str, Any]:
    headers: dict[str, Any] = {}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/recovery-token/export".format(
            project_id=quote(str(project_id), safe=""),
        ),
    }

    _kwargs["json"] = body.to_dict()

    headers["Content-Type"] = "application/json"

    _kwargs["headers"] = headers
    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | ProjectRecoveryTokenExportResultResponse | None:
    if response.status_code == 200:
        response_200 = ProjectRecoveryTokenExportResultResponse.from_dict(
            response.json()
        )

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
) -> Response[ErrorResponse | ProjectRecoveryTokenExportResultResponse]:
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
    body: RecoveryTokenExportRequest,
) -> Response[ErrorResponse | ProjectRecoveryTokenExportResultResponse]:
    """Wrap an encrypted project's key in a portable token protected by a password. An http(s) remote
    travels
    without any user or password in it.

     A plain project's token holds no key and needs no password: it names the project and its Git remote,
    so another
    device with access to that remote can add the project. A plain project without a remote is
    InvalidArgument, as
    is an encrypted project with a password under 12 characters. A Home can only be exported to
    recover it: otherwise it is a Conflict.

    Args:
        project_id (str):
        body (RecoveryTokenExportRequest): Password for the file, and who the file is for.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ProjectRecoveryTokenExportResultResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        body=body,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: RecoveryTokenExportRequest,
) -> ErrorResponse | ProjectRecoveryTokenExportResultResponse | None:
    """Wrap an encrypted project's key in a portable token protected by a password. An http(s) remote
    travels
    without any user or password in it.

     A plain project's token holds no key and needs no password: it names the project and its Git remote,
    so another
    device with access to that remote can add the project. A plain project without a remote is
    InvalidArgument, as
    is an encrypted project with a password under 12 characters. A Home can only be exported to
    recover it: otherwise it is a Conflict.

    Args:
        project_id (str):
        body (RecoveryTokenExportRequest): Password for the file, and who the file is for.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ProjectRecoveryTokenExportResultResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
        body=body,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: RecoveryTokenExportRequest,
) -> Response[ErrorResponse | ProjectRecoveryTokenExportResultResponse]:
    """Wrap an encrypted project's key in a portable token protected by a password. An http(s) remote
    travels
    without any user or password in it.

     A plain project's token holds no key and needs no password: it names the project and its Git remote,
    so another
    device with access to that remote can add the project. A plain project without a remote is
    InvalidArgument, as
    is an encrypted project with a password under 12 characters. A Home can only be exported to
    recover it: otherwise it is a Conflict.

    Args:
        project_id (str):
        body (RecoveryTokenExportRequest): Password for the file, and who the file is for.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ProjectRecoveryTokenExportResultResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        body=body,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    body: RecoveryTokenExportRequest,
) -> ErrorResponse | ProjectRecoveryTokenExportResultResponse | None:
    """Wrap an encrypted project's key in a portable token protected by a password. An http(s) remote
    travels
    without any user or password in it.

     A plain project's token holds no key and needs no password: it names the project and its Git remote,
    so another
    device with access to that remote can add the project. A plain project without a remote is
    InvalidArgument, as
    is an encrypted project with a password under 12 characters. A Home can only be exported to
    recover it: otherwise it is a Conflict.

    Args:
        project_id (str):
        body (RecoveryTokenExportRequest): Password for the file, and who the file is for.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ProjectRecoveryTokenExportResultResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            body=body,
        )
    ).parsed
