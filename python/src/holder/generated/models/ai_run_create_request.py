from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from attrs import field as _attrs_field
from typing_extensions import Self

from ..models.ai_run_create_request_cloud_auth_type_0 import (
    AiRunCreateRequestCloudAuthType0,
)
from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.ai_run_create_request_context_type_0 import (
        AiRunCreateRequestContextType0,
    )


T = TypeVar("T", bound="AiRunCreateRequest")


@_attrs_define
class AiRunCreateRequest:
    """AI RunCreateRequest.

    Attributes:
        prompt (str): The prompt.
        mode (None | str | Unset): auto or model
        model (None | str | Unset): Optional explicit model id; interpreted for local or cloud selected provider.
        provider (None | str | Unset): The cloud provider to use. Without it only a local runner is used: the daemon
            never chooses a cloud provider itself.
        cloud_auth (AiRunCreateRequestCloudAuthType0 | None | Unset): Use an API key by default. Plan usage requires
            explicitly selecting a supported cloud provider.
        project_id (None | str | Unset): With an explicit cloud provider, the assistant may search and read relevant
            cards in this project and send results to that provider. Blocking cloud AI for the project prevents the entire
            cloud run.
        thread_id (None | str | Unset): The thread id.
        context (AiRunCreateRequestContextType0 | None | Unset): The context.
        runner_id (None | str | Unset): The local runner to use; defaults to the automatic local runner.
        draft_cards (bool | Unset): Explicitly ask for editable card drafts using up to eight recent messages from this
            thread. A cloud run shares these messages with the chosen provider. This never creates a card.
        edit_revision (str | Unset): Request a proposed replacement body for context.card_id at this revision. Shares
            the saved title and body (up to 8 KiB of body text) with the selected assistant. Cannot be combined with
            draft_cards. Never applies an edit.
        connections_revision (str | Unset): Suggest tags and outgoing links for the saved context.card_id at this
            revision. Shares its title, body and tags and a bounded set of relevant tag names and card titles with the
            chosen assistant. Read-only and exclusive of draft_cards and edit_revision.
        plan_revision (str | Unset): Request a mixed proposal for the saved context.card_id at this revision. Shares the
            same limited context as connections_revision unless plan_lookups is enabled. Exclusive of other proposal modes.
            The run never writes cards or starts an assignment.
        plan_lookups (bool | Unset): With plan_revision, let the selected assistant investigate using the same bounded,
            read-only project lookups as a question. A cloud provider may receive relevant results. Omit to keep the
            original plan context.
    """

    prompt: str
    mode: None | str | Unset = UNSET
    model: None | str | Unset = UNSET
    provider: None | str | Unset = UNSET
    cloud_auth: AiRunCreateRequestCloudAuthType0 | None | Unset = UNSET
    project_id: None | str | Unset = UNSET
    thread_id: None | str | Unset = UNSET
    context: AiRunCreateRequestContextType0 | None | Unset = UNSET
    runner_id: None | str | Unset = UNSET
    draft_cards: bool | Unset = UNSET
    edit_revision: str | Unset = UNSET
    connections_revision: str | Unset = UNSET
    plan_revision: str | Unset = UNSET
    plan_lookups: bool | Unset = UNSET
    additional_properties: dict[str, Any] = _attrs_field(init=False, factory=dict)

    def to_dict(self) -> dict[str, Any]:
        from ..models.ai_run_create_request_context_type_0 import (
            AiRunCreateRequestContextType0,
        )

        prompt = self.prompt

        mode: None | str | Unset
        if isinstance(self.mode, Unset):
            mode = UNSET
        else:
            mode = self.mode

        model: None | str | Unset
        if isinstance(self.model, Unset):
            model = UNSET
        else:
            model = self.model

        provider: None | str | Unset
        if isinstance(self.provider, Unset):
            provider = UNSET
        else:
            provider = self.provider

        cloud_auth: None | str | Unset
        if isinstance(self.cloud_auth, Unset):
            cloud_auth = UNSET
        elif isinstance(self.cloud_auth, AiRunCreateRequestCloudAuthType0):
            cloud_auth = self.cloud_auth.value
        else:
            cloud_auth = self.cloud_auth

        project_id: None | str | Unset
        if isinstance(self.project_id, Unset):
            project_id = UNSET
        else:
            project_id = self.project_id

        thread_id: None | str | Unset
        if isinstance(self.thread_id, Unset):
            thread_id = UNSET
        else:
            thread_id = self.thread_id

        context: dict[str, Any] | None | Unset
        if isinstance(self.context, Unset):
            context = UNSET
        elif isinstance(self.context, AiRunCreateRequestContextType0):
            context = self.context.to_dict()
        else:
            context = self.context

        runner_id: None | str | Unset
        if isinstance(self.runner_id, Unset):
            runner_id = UNSET
        else:
            runner_id = self.runner_id

        draft_cards = self.draft_cards

        edit_revision = self.edit_revision

        connections_revision = self.connections_revision

        plan_revision = self.plan_revision

        plan_lookups = self.plan_lookups

        field_dict: dict[str, Any] = {}
        field_dict.update(self.additional_properties)
        field_dict.update(
            {
                "prompt": prompt,
            }
        )
        if mode is not UNSET:
            field_dict["mode"] = mode
        if model is not UNSET:
            field_dict["model"] = model
        if provider is not UNSET:
            field_dict["provider"] = provider
        if cloud_auth is not UNSET:
            field_dict["cloud_auth"] = cloud_auth
        if project_id is not UNSET:
            field_dict["project_id"] = project_id
        if thread_id is not UNSET:
            field_dict["thread_id"] = thread_id
        if context is not UNSET:
            field_dict["context"] = context
        if runner_id is not UNSET:
            field_dict["runner_id"] = runner_id
        if draft_cards is not UNSET:
            field_dict["draft_cards"] = draft_cards
        if edit_revision is not UNSET:
            field_dict["edit_revision"] = edit_revision
        if connections_revision is not UNSET:
            field_dict["connections_revision"] = connections_revision
        if plan_revision is not UNSET:
            field_dict["plan_revision"] = plan_revision
        if plan_lookups is not UNSET:
            field_dict["plan_lookups"] = plan_lookups

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.ai_run_create_request_context_type_0 import (
            AiRunCreateRequestContextType0,
        )

        d = dict(src_dict)
        prompt = d.pop("prompt")

        def _parse_mode(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        mode = _parse_mode(d.pop("mode", UNSET))

        def _parse_model(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        model = _parse_model(d.pop("model", UNSET))

        def _parse_provider(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        provider = _parse_provider(d.pop("provider", UNSET))

        def _parse_cloud_auth(
            data: object,
        ) -> AiRunCreateRequestCloudAuthType0 | None | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            try:
                if not isinstance(data, str):
                    raise TypeError()
                cloud_auth_type_0 = AiRunCreateRequestCloudAuthType0(data)

                return cloud_auth_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(AiRunCreateRequestCloudAuthType0 | None | Unset, data)

        cloud_auth = _parse_cloud_auth(d.pop("cloud_auth", UNSET))

        def _parse_project_id(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        project_id = _parse_project_id(d.pop("project_id", UNSET))

        def _parse_thread_id(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        thread_id = _parse_thread_id(d.pop("thread_id", UNSET))

        def _parse_context(
            data: object,
        ) -> AiRunCreateRequestContextType0 | None | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                context_type_0 = AiRunCreateRequestContextType0.from_dict(data)

                return context_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(AiRunCreateRequestContextType0 | None | Unset, data)

        context = _parse_context(d.pop("context", UNSET))

        def _parse_runner_id(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        runner_id = _parse_runner_id(d.pop("runner_id", UNSET))

        draft_cards = d.pop("draft_cards", UNSET)

        edit_revision = d.pop("edit_revision", UNSET)

        connections_revision = d.pop("connections_revision", UNSET)

        plan_revision = d.pop("plan_revision", UNSET)

        plan_lookups = d.pop("plan_lookups", UNSET)

        ai_run_create_request = cls(
            prompt=prompt,
            mode=mode,
            model=model,
            provider=provider,
            cloud_auth=cloud_auth,
            project_id=project_id,
            thread_id=thread_id,
            context=context,
            runner_id=runner_id,
            draft_cards=draft_cards,
            edit_revision=edit_revision,
            connections_revision=connections_revision,
            plan_revision=plan_revision,
            plan_lookups=plan_lookups,
        )

        ai_run_create_request.additional_properties = d
        return ai_run_create_request

    @property
    def additional_keys(self) -> list[str]:
        return list(self.additional_properties.keys())

    def __getitem__(self, key: str) -> Any:
        return self.additional_properties[key]

    def __setitem__(self, key: str, value: Any) -> None:
        self.additional_properties[key] = value

    def __delitem__(self, key: str) -> None:
        del self.additional_properties[key]

    def __contains__(self, key: str) -> bool:
        return key in self.additional_properties
