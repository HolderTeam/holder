from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="CardPrompt")


@_attrs_define
class CardPrompt:
    """What an AI card was asked, what answered, and how that ended. The answer is the card's content.

    Attributes:
        prompt (str): What was asked.
        provider (None | str): The service that answered, or null when it isn't known.
        model (None | str): The model that answered, or null when it isn't known.
        outcome (None | str): How the run ended: answered; length, filtered or other when the service stopped before the
            reply was
            finished; declined when the reply is the model's explanation for not answering; or failed. Null while it runs,
            or if Holder stopped before it ended.
        failure (None | str): Why a failed run failed, in Holder's words.
        proposal (None | str): Holder's details, as JSON, of the changes the reply proposes for a person to review; null
            when it proposes
            none.
    """

    prompt: str
    provider: None | str
    model: None | str
    outcome: None | str
    failure: None | str
    proposal: None | str

    def to_dict(self) -> dict[str, Any]:
        prompt = self.prompt

        provider: None | str
        provider = self.provider

        model: None | str
        model = self.model

        outcome: None | str
        outcome = self.outcome

        failure: None | str
        failure = self.failure

        proposal: None | str
        proposal = self.proposal

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "prompt": prompt,
                "provider": provider,
                "model": model,
                "outcome": outcome,
                "failure": failure,
                "proposal": proposal,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        prompt = d.pop("prompt")

        def _parse_provider(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        provider = _parse_provider(d.pop("provider"))

        def _parse_model(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        model = _parse_model(d.pop("model"))

        def _parse_outcome(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        outcome = _parse_outcome(d.pop("outcome"))

        def _parse_failure(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        failure = _parse_failure(d.pop("failure"))

        def _parse_proposal(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        proposal = _parse_proposal(d.pop("proposal"))

        card_prompt = cls(
            prompt=prompt,
            provider=provider,
            model=model,
            outcome=outcome,
            failure=failure,
            proposal=proposal,
        )

        return card_prompt
