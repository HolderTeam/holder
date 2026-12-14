from http import HTTPStatus
from typing import Any
from urllib.parse import quote

import httpx

from ... import errors
from ...client import AuthenticatedClient, Client
from ...models.error_response import ErrorResponse
from ...models.extraction_preview_response import ExtractionPreviewResponse
from ...types import UNSET, Response, Unset


def _get_kwargs(
    project_id: str,
    *,
    resource_id: str,
    asset_id: str,
    extraction_id: None | str | Unset = UNSET,
    ocr_language: None | str | Unset = UNSET,
) -> dict[str, Any]:

    params: dict[str, Any] = {}

    params["resource_id"] = resource_id

    params["asset_id"] = asset_id

    json_extraction_id: None | str | Unset
    if isinstance(extraction_id, Unset):
        json_extraction_id = UNSET
    else:
        json_extraction_id = extraction_id
    params["extraction_id"] = json_extraction_id

    json_ocr_language: None | str | Unset
    if isinstance(ocr_language, Unset):
        json_ocr_language = UNSET
    else:
        json_ocr_language = ocr_language
    params["ocr_language"] = json_ocr_language

    params = {k: v for k, v in params.items() if v is not UNSET and v is not None}

    _kwargs: dict[str, Any] = {
        "method": "post",
        "url": "/projects/{project_id}/extractions/preview".format(
            project_id=quote(str(project_id), safe=""),
        ),
        "params": params,
    }

    return _kwargs


def _parse_response(
    *, client: AuthenticatedClient | Client, response: httpx.Response
) -> ErrorResponse | ExtractionPreviewResponse | None:
    if response.status_code == 200:
        response_200 = ExtractionPreviewResponse.from_dict(response.json())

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

    if response.status_code == 422:
        response_422 = ErrorResponse.from_dict(response.json())

        return response_422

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
) -> Response[ErrorResponse | ExtractionPreviewResponse]:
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
    resource_id: str,
    asset_id: str,
    extraction_id: None | str | Unset = UNSET,
    ocr_language: None | str | Unset = UNSET,
) -> Response[ErrorResponse | ExtractionPreviewResponse]:
    """Rerun extraction for a PDF, PNG or JPEG and return the text for review.

     Supply an extraction ID to review a replacement. This daemon holds the preview for
    up to ten minutes. Restarting the daemon discards its previews.

    Select one installed OCR language code, such as deu, or use auto to infer a language
    from local samples. Omitting the language uses the device default. If OCR is needed
    and the requested language is unavailable or auto is inconclusive, the preview fails.

    Args:
        project_id (str):
        resource_id (str):
        asset_id (str):
        extraction_id (None | str | Unset):
        ocr_language (None | str | Unset):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ExtractionPreviewResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        resource_id=resource_id,
        asset_id=asset_id,
        extraction_id=extraction_id,
        ocr_language=ocr_language,
    )

    response = client.get_httpx_client().request(
        **kwargs,
    )

    return _build_response(client=client, response=response)


def sync(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    resource_id: str,
    asset_id: str,
    extraction_id: None | str | Unset = UNSET,
    ocr_language: None | str | Unset = UNSET,
) -> ErrorResponse | ExtractionPreviewResponse | None:
    """Rerun extraction for a PDF, PNG or JPEG and return the text for review.

     Supply an extraction ID to review a replacement. This daemon holds the preview for
    up to ten minutes. Restarting the daemon discards its previews.

    Select one installed OCR language code, such as deu, or use auto to infer a language
    from local samples. Omitting the language uses the device default. If OCR is needed
    and the requested language is unavailable or auto is inconclusive, the preview fails.

    Args:
        project_id (str):
        resource_id (str):
        asset_id (str):
        extraction_id (None | str | Unset):
        ocr_language (None | str | Unset):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ExtractionPreviewResponse
    """

    return sync_detailed(
        project_id=project_id,
        client=client,
        resource_id=resource_id,
        asset_id=asset_id,
        extraction_id=extraction_id,
        ocr_language=ocr_language,
    ).parsed


async def asyncio_detailed(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    resource_id: str,
    asset_id: str,
    extraction_id: None | str | Unset = UNSET,
    ocr_language: None | str | Unset = UNSET,
) -> Response[ErrorResponse | ExtractionPreviewResponse]:
    """Rerun extraction for a PDF, PNG or JPEG and return the text for review.

     Supply an extraction ID to review a replacement. This daemon holds the preview for
    up to ten minutes. Restarting the daemon discards its previews.

    Select one installed OCR language code, such as deu, or use auto to infer a language
    from local samples. Omitting the language uses the device default. If OCR is needed
    and the requested language is unavailable or auto is inconclusive, the preview fails.

    Args:
        project_id (str):
        resource_id (str):
        asset_id (str):
        extraction_id (None | str | Unset):
        ocr_language (None | str | Unset):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        Response[ErrorResponse | ExtractionPreviewResponse]
    """

    kwargs = _get_kwargs(
        project_id=project_id,
        resource_id=resource_id,
        asset_id=asset_id,
        extraction_id=extraction_id,
        ocr_language=ocr_language,
    )

    response = await client.get_async_httpx_client().request(**kwargs)

    return _build_response(client=client, response=response)


async def asyncio(
    project_id: str,
    *,
    client: AuthenticatedClient | Client,
    resource_id: str,
    asset_id: str,
    extraction_id: None | str | Unset = UNSET,
    ocr_language: None | str | Unset = UNSET,
) -> ErrorResponse | ExtractionPreviewResponse | None:
    """Rerun extraction for a PDF, PNG or JPEG and return the text for review.

     Supply an extraction ID to review a replacement. This daemon holds the preview for
    up to ten minutes. Restarting the daemon discards its previews.

    Select one installed OCR language code, such as deu, or use auto to infer a language
    from local samples. Omitting the language uses the device default. If OCR is needed
    and the requested language is unavailable or auto is inconclusive, the preview fails.

    Args:
        project_id (str):
        resource_id (str):
        asset_id (str):
        extraction_id (None | str | Unset):
        ocr_language (None | str | Unset):

    Raises:
        errors.UnexpectedStatus: If the server returns an undocumented status code and Client.raise_on_unexpected_status is True.
        httpx.TimeoutException: If the request takes longer than Client.timeout.

    Returns:
        ErrorResponse | ExtractionPreviewResponse
    """

    return (
        await asyncio_detailed(
            project_id=project_id,
            client=client,
            resource_id=resource_id,
            asset_id=asset_id,
            extraction_id=extraction_id,
            ocr_language=ocr_language,
        )
    ).parsed
