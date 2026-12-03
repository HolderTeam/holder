from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.translation_preview_job_status import TranslationPreviewJobStatus

if TYPE_CHECKING:
    from ..models.new_translation import NewTranslation


T = TypeVar("T", bound="TranslationPreviewJob")


@_attrs_define
class TranslationPreviewJob:
    """An on-demand translation job held in daemon memory.

    Attributes:
        job_id (str): The ID used to poll the job in its project.
        status (TranslationPreviewJobStatus): The current job state.
        result (NewTranslation | None): The completed preview, which can be reviewed and submitted to
            create_translation.
        error (None | str): The failure message, when the job failed.
    """

    job_id: str
    status: TranslationPreviewJobStatus
    result: NewTranslation | None
    error: None | str

    def to_dict(self) -> dict[str, Any]:
        from ..models.new_translation import NewTranslation

        job_id = self.job_id

        status = self.status.value

        result: dict[str, Any] | None
        if isinstance(self.result, NewTranslation):
            result = self.result.to_dict()
        else:
            result = self.result

        error: None | str
        error = self.error

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "job_id": job_id,
                "status": status,
                "result": result,
                "error": error,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.new_translation import NewTranslation

        d = dict(src_dict)
        job_id = d.pop("job_id")

        status = TranslationPreviewJobStatus(d.pop("status"))

        def _parse_result(data: object) -> NewTranslation | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                result_type_0 = NewTranslation.from_dict(data)

                return result_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(NewTranslation | None, data)

        result = _parse_result(d.pop("result"))

        def _parse_error(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        error = _parse_error(d.pop("error"))

        translation_preview_job = cls(
            job_id=job_id,
            status=status,
            result=result,
            error=error,
        )

        return translation_preview_job
