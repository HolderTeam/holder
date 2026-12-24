from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.git_hub_device_removal_response import GitHubDeviceRemovalResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    project_id: str,
    deploy_key_id: str,
    *,
    only_if_left_over: bool | Unset = False,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["only_if_left_over"] = only_if_left_over

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "delete",
        "url": "/projects/{project_id}/github/devices/{deploy_key_id}".format(
            project_id=quote(str(project_id), safe=""),
            deploy_key_id=quote(str(deploy_key_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | GitHubDeviceRemovalResponse | None:
    if response.status_code == 200:
        response_200 = GitHubDeviceRemovalResponse.from_dict(response.json())

        return response_200

    if response.status_code == 400:
        response_400 = ErrorResponse.from_dict(response.json())

        return response_400

    if response.status_code == 401:
        response_401 = ErrorResponse.from_dict(response.json())

        return response_401

    if response.status_code == 403:
        response_403 = ErrorResponse.from_dict(response.json())

        return response_403

    if response.status_code == 404:
        response_404 = ErrorResponse.from_dict(response.json())

        return response_404

    if response.status_code == 409:
        response_409 = ErrorResponse.from_dict(response.json())

        return response_409

    if response.status_code == 500:
        response_500 = ErrorResponse.from_dict(response.json())

        return response_500

    if response.status_code == 502:
        response_502 = ErrorResponse.from_dict(response.json())

        return response_502

    if response.status_code == 503:
        response_503 = ErrorResponse.from_dict(response.json())

        return response_503

    if client.raise_on_unexpected_status:
        raise errors.UnexpectedStatus(response.status_code, response.content)
    else:
        return None


def _build_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> Response[ErrorResponse | GitHubDeviceRemovalResponse]:
    return Response(
        status_code=HTTPStatus(response.status_code),
        content=response.content,
        headers=response.headers,
        parsed=_parse_response(client=client, response=response),
    )


def sync_detailed(
    project_id: str,
    deploy_key_id: str,
    *,
    client: AuthenticatedClient | Client,
    only_if_left_over: bool | Unset = False,
) -> Response[ErrorResponse | GitHubDeviceRemovalResponse]:
    """Remove a device's access to a project's repository, and its record in the project

     Remove a device's access to a project's repository, and its record in the project

    Args:
        project_id (str):
        deploy_key_id (str):
        only_if_left_over (bool | Unset): Keep it if its person can push now, as for a device
            listed as still syncing. Default: False.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitHubDeviceRemovalResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        deploy_key_id=deploy_key_id,
        only_if_left_over=only_if_left_over,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    deploy_key_id: str,
    *,
    client: AuthenticatedClient | Client,
    only_if_left_over: bool | Unset = False,
) -> ErrorResponse | GitHubDeviceRemovalResponse | None:
    """Remove a device's access to a project's repository, and its record in the project

     Remove a device's access to a project's repository, and its record in the project

    Args:
        project_id (str):
        deploy_key_id (str):
        only_if_left_over (bool | Unset): Keep it if its person can push now, as for a device
            listed as still syncing. Default: False.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitHubDeviceRemovalResponse
    """

    return sync_detailed(
        project_id=project_id,
        deploy_key_id=deploy_key_id,
        client=client,
        only_if_left_over=only_if_left_over,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    deploy_key_id: str,
    *,
    client: AuthenticatedClient | Client,
    only_if_left_over: bool | Unset = False,
) -> Response[ErrorResponse | GitHubDeviceRemovalResponse]:
    """Remove a device's access to a project's repository, and its record in the project

     Remove a device's access to a project's repository, and its record in the project

    Args:
        project_id (str):
        deploy_key_id (str):
        only_if_left_over (bool | Unset): Keep it if its person can push now, as for a device
            listed as still syncing. Default: False.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitHubDeviceRemovalResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        deploy_key_id=deploy_key_id,
        only_if_left_over=only_if_left_over,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    deploy_key_id: str,
    *,
    client: AuthenticatedClient | Client,
    only_if_left_over: bool | Unset = False,
) -> ErrorResponse | GitHubDeviceRemovalResponse | None:
    """Remove a device's access to a project's repository, and its record in the project

     Remove a device's access to a project's repository, and its record in the project

    Args:
        project_id (str):
        deploy_key_id (str):
        only_if_left_over (bool | Unset): Keep it if its person can push now, as for a device
            listed as still syncing. Default: False.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitHubDeviceRemovalResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            deploy_key_id=deploy_key_id,
            client=client,
            only_if_left_over=only_if_left_over,
        )
    ).parsed
