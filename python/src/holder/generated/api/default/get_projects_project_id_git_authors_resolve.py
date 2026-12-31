from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.git_author_resolution_response import GitAuthorResolutionResponse
from ...types import UNSET, Response


def _get_kwargs(
    project_id: str,
    *,
    name: str,
    email: str,
    authored_at: int,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["name"] = name

    params["email"] = email

    params["authored_at"] = authored_at

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "get",
        "url": "/projects/{project_id}/git-authors/resolve".format(
            project_id=quote(str(project_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | GitAuthorResolutionResponse | None:
    if response.status_code == 200:
        response_200 = GitAuthorResolutionResponse.from_dict(response.json())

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
) -> Response[ErrorResponse | GitAuthorResolutionResponse]:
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
    name: str,
    email: str,
    authored_at: int,
) -> Response[ErrorResponse | GitAuthorResolutionResponse]:
    """Resolve the exact author pair at the commit's author time using only explicit project claims.

     Competing people remain ambiguous. The fallback holder@localhost always stays unknown.
    Contact details, host logins, the current remote and same-person links never assign commits.

    Args:
        project_id (str):
        name (str): Exact Git author name.
        email (str): Exact Git author email.
        authored_at (int): Author time in Unix seconds.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitAuthorResolutionResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        name=name,
        email=email,
        authored_at=authored_at,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    name: str,
    email: str,
    authored_at: int,
) -> ErrorResponse | GitAuthorResolutionResponse | None:
    """Resolve the exact author pair at the commit's author time using only explicit project claims.

     Competing people remain ambiguous. The fallback holder@localhost always stays unknown.
    Contact details, host logins, the current remote and same-person links never assign commits.

    Args:
        project_id (str):
        name (str): Exact Git author name.
        email (str): Exact Git author email.
        authored_at (int): Author time in Unix seconds.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitAuthorResolutionResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
        name=name,
        email=email,
        authored_at=authored_at,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    name: str,
    email: str,
    authored_at: int,
) -> Response[ErrorResponse | GitAuthorResolutionResponse]:
    """Resolve the exact author pair at the commit's author time using only explicit project claims.

     Competing people remain ambiguous. The fallback holder@localhost always stays unknown.
    Contact details, host logins, the current remote and same-person links never assign commits.

    Args:
        project_id (str):
        name (str): Exact Git author name.
        email (str): Exact Git author email.
        authored_at (int): Author time in Unix seconds.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | GitAuthorResolutionResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        name=name,
        email=email,
        authored_at=authored_at,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    name: str,
    email: str,
    authored_at: int,
) -> ErrorResponse | GitAuthorResolutionResponse | None:
    """Resolve the exact author pair at the commit's author time using only explicit project claims.

     Competing people remain ambiguous. The fallback holder@localhost always stays unknown.
    Contact details, host logins, the current remote and same-person links never assign commits.

    Args:
        project_id (str):
        name (str): Exact Git author name.
        email (str): Exact Git author email.
        authored_at (int): Author time in Unix seconds.

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | GitAuthorResolutionResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            name=name,
            email=email,
            authored_at=authored_at,
        )
    ).parsed
