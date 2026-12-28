"""Generators consume a serialized compilation result without the declaration package."""

import json
import subprocess
import sys
import textwrap
from pathlib import Path

import pytest

from compiler.errors import ContractError
from compiler.ir import ContractView, ListType, McpToolView, NamedType
from compiler.pipeline import Compiler, ContractSource
from generators.android.client import generate_android_client
from generators.common import Unsupported
from generators.core import render_core
from generators.daemon import render_daemon
from generators.daemon.openapi import document
from generators.mcp import generate_mcp_bindings, generate_mcp_tools, tool_policies
from generators.python import generate_python_adapter_spec

CONTRACT = Path(__file__).resolve().parents[1]


def compile_example(tmp_path, routes):
    package = tmp_path / "boundary_example"
    package.mkdir()
    (package / "__init__.py").write_text("")
    (package / "models.py").write_text(textwrap.dedent('''
        from authoring import Record

        class Notice(Record):
            """An event payload reachable only through its named event."""

            message: str
            """The event text."""
    '''))
    (package / "app.py").write_text(textwrap.dedent('''
        from typing import Annotated
        from fastapi import Body, Query
        from authoring import Bytes, Contract, ProjectAuthority, Stream
        from .models import Notice

        contract = Contract()
    ''') + textwrap.dedent(routes))
    return Compiler().compile(ContractSource(tmp_path, package.name))


@pytest.mark.parametrize("path", ["request.missing", "request.message.extra", "request", "limit"])
def test_project_authority_requires_a_required_string(tmp_path, path):
    with pytest.raises(ContractError, match="project authority path .* must identify a required string"):
        compile_example(tmp_path, f'''
            @contract.route("POST", "/resolve", authority=ProjectAuthority("read", project_argument={path!r}))
            def resolve(request: Annotated[Notice, Body()], limit: Annotated[str, Query()] = "default") -> Notice:
                """Resolve a notice."""
        ''')


def test_project_authority_accepts_a_required_request_field(tmp_path):
    result = compile_example(tmp_path, '''
        @contract.route("POST", "/resolve", authority=ProjectAuthority("read", project_argument="request.message"))
        def resolve(request: Annotated[Notice, Body()]) -> Notice:
            """Resolve a notice."""
    ''')
    assert result.operation("resolve").authority.project_argument == "request.message"


@pytest.mark.parametrize("path", [("project_id",), ("link", "missing")])
def test_mcp_local_link_target_rejects_invalid_paths(path):
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    operation = result.operation("add_card_link")
    policy = operation.mcp.model_copy(update={"local_link_target": path})
    changed = operation.model_copy(update={"mcp": policy})
    result = result.model_copy(update={
        "operations": [changed if candidate.name == operation.name else candidate for candidate in result.operations],
    })
    with pytest.raises(Unsupported, match="MCP local link target must name an optional project string"):
        generate_mcp_bindings(result)


@pytest.mark.parametrize(("name", "fixed"), [
    ("list_card_backlinks", {"scope": "local", "include_deleted": False}),
    ("list_resource_backlinks", {"include_deleted": False}),
])
def test_mcp_link_reads_get_local_policy_from_the_role(name, fixed):
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    operation = result.operation(name)
    renamed = "references_in"
    result = result.model_copy(update={
        "operations": [
            candidate.model_copy(update={"name": renamed}) if candidate is operation else candidate
            for candidate in result.operations
        ],
        "http": [
            binding.model_copy(update={"operation": renamed}) if binding.operation == operation.name else binding
            for binding in result.http
        ],
    })
    policy = tool_policies(result)[renamed]
    assert policy.local_links_only
    assert policy.fixed == fixed


@pytest.mark.parametrize("fixed", [{"include_deleted": True}, {"scope": "external"}])
def test_mcp_link_reads_reject_fixed_values_that_widen_scope(fixed):
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    operation = result.operation("list_card_backlinks")
    changed = operation.model_copy(update={"mcp": McpToolView(fixed=fixed)})
    result = result.model_copy(update={
        "operations": [changed if candidate is operation else candidate for candidate in result.operations],
    })
    with pytest.raises(Unsupported, match="must stay local and exclude Trash"):
        generate_mcp_tools(result)


@pytest.mark.parametrize("generate", [generate_mcp_tools, generate_mcp_bindings])
@pytest.mark.parametrize("field", ["label", "missing"])
def test_mcp_server_assigned_id_requires_an_optional_request_field(generate, field):
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    operation = result.operation("create_resource")
    policy = operation.mcp.model_copy(update={"server_assigned_id": field})
    changed = operation.model_copy(update={"mcp": policy})
    result = result.model_copy(update={
        "operations": [changed if candidate.name == operation.name else candidate for candidate in result.operations],
    })
    with pytest.raises(Unsupported, match="MCP server-assigned ID must name an optional string field"):
        generate(result)


@pytest.mark.parametrize("update", [{"project_argument": "request.reference"}, {"access": "write"}])
def test_mcp_project_in_request_body_requires_a_scoped_read(update):
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    operation = result.operation("resolve_card_reference")
    authority = operation.authority.model_copy(update=update)
    changed = operation.model_copy(update={"authority": authority})
    result = result.model_copy(update={
        "operations": [changed if candidate.name == operation.name else candidate for candidate in result.operations],
    })
    with pytest.raises(Unsupported, match="MCP needs a project_id argument or a read project_id in the request body"):
        generate_mcp_bindings(result)


def test_mcp_attachment_job_reuses_the_contract_schema():
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    catalog = {tool["name"]: tool for tool in json.loads(generate_mcp_tools(result))["attachmentTools"]}
    schema = catalog["get_attachment_import"]["outputSchema"]
    assert schema["required"] == ["data"]
    job = document(result)["components"]["schemas"]["AssetImportJob"]
    assert schema["properties"]["data"] == job
    queued = catalog["import_attachment"]["outputSchema"]["properties"]["data"]
    assert queued["required"] == ["job_id", "status"]
    assert queued["properties"] == {
        "job_id": {**job["properties"]["job_id"], "minLength": 1},
        "status": {**job["properties"]["status"], "const": "queued"},
    }


def test_mcp_attachment_download_reuses_resource_asset_fields():
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    catalog = {tool["name"]: tool for tool in json.loads(generate_mcp_tools(result))["attachmentTools"]}
    download = catalog["download_attachment"]["outputSchema"]["properties"]["data"]
    asset = document(result)["components"]["schemas"]["ResourceAsset"]["properties"]
    assert set(download["required"]) == {"filename", "media_type", "byte_size", "content_base64"}
    assert download["properties"] == {
        "filename": asset["original_filename"],
        "media_type": asset["media_type"],
        "byte_size": {**asset["byte_size"], "minimum": 0, "maximum": 128 * 1024},
        "content_base64": {"type": "string", "maxLength": 4 * ((128 * 1024 + 2) // 3)},
    }


def test_mcp_attachment_inputs_reuse_contract_ids_and_hide_source_paths():
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    tools = json.loads(generate_mcp_tools(result))["attachmentTools"]
    inputs = {tool["name"]: tool["inputSchema"] for tool in tools}
    components = document(result)["components"]["schemas"]
    upload = inputs["import_attachment"]
    assert set(upload["required"]) == {"card_id", "location_id", "filename", "content_base64"}
    assert upload["properties"].keys() == set(upload["required"])
    for key in ("card_id", "location_id"):
        assert upload["properties"][key] == {**components["AssetImportRequest"]["properties"][key], "minLength": 1}
    assert inputs["get_attachment_import"]["required"] == ["job_id"]
    download = inputs["download_attachment"]
    assert download["required"] == ["resource_id", "asset_id"]
    assert download["properties"]["placement_id"] == components["AssetPlacement"]["properties"]["placement_id"]


def test_python_ai_message_backlinks_reject_a_different_row_type():
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    response = result.record("CardLinkListResponse")
    data = response.field("data")
    changed_data = data.model_copy(update={"type": ListType(kind="list", items=NamedType(name="Link"))})
    changed = response.model_copy(update={
        "fields": [changed_data if field is data else field for field in response.fields],
    })
    result = result.model_copy(update={
        "records": [changed if record is response else record for record in result.records],
    })
    with pytest.raises(Unsupported, match=r"Python Linkable AiMessage backlinks needs a response with data: list\[CardLink\]"):
        generate_python_adapter_spec(result)


def test_every_target_generates_in_a_fresh_process_without_authoring_imports(tmp_path):
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    assert result.operation("create_card").mcp.receipt_fields == ("card_id",)
    assert result.operation("add_card_milestone").mcp.receipt_fields == ("card_id", "milestone_id")
    assert result.operation("trash_card").authority.full_arguments == ("children",)
    assert result.operation("restore_card").authority.access == "write"
    history_restore = result.operation("restore_card_history_snapshot")
    assert history_restore.authority.access == "full"
    assert history_restore.mcp.destructive
    assert result.operation("delete_project_trash_item").authority.access == "full"
    assert {
        operation.name: (
            operation.resource_operation.resource,
            operation.resource_operation.identity,
            operation.resource_operation.trait,
            operation.resource_operation.role,
        )
        for operation in result.operations
        if operation.resource_operation is not None
    } == {
        "get_card": ("Card", "card_id", "standard", "read"),
        "list_cards": ("Card", "card_id", "standard", "list"),
        "create_card": ("Card", "card_id", "standard", "create"),
        "update_card": ("Card", "card_id", "standard", "update"),
        "get_resource": ("Resource", "resource_id", "standard", "read"),
        "list_resources": ("Resource", "resource_id", "standard", "list"),
        "create_resource": ("Resource", "resource_id", "standard", "create"),
        "update_resource": ("Resource", "resource_id", "standard", "update"),
        "delete_resource": ("Resource", "resource_id", "standard", "delete"),
        "get_locations": ("ProjectStorageLocation", "location_id", "standard", "list"),
        "get_storage_location": ("ProjectStorageLocation", "location_id", "standard", "read"),
        "create_storage_location": ("ProjectStorageLocation", "location_id", "standard", "create"),
        "update_storage_location": ("ProjectStorageLocation", "location_id", "standard", "update"),
        "delete_storage_location": ("ProjectStorageLocation", "location_id", "standard", "delete"),
        "list_project_history": ("Project", "project_id", "versioned", "list"),
        "list_card_history": ("Card", "card_id", "versioned", "list"),
        "get_card_history_snapshot": ("Card", "card_id", "versioned", "snapshot"),
        "compare_card_history": ("Card", "card_id", "versioned", "compare"),
        "restore_card_history_snapshot": ("Card", "card_id", "versioned", "restore"),
        "list_resource_history": ("Resource", "resource_id", "versioned", "list"),
        "get_resource_history_snapshot": ("Resource", "resource_id", "versioned", "snapshot"),
        "restore_resource_history_snapshot": ("Resource", "resource_id", "versioned", "restore"),
        "list_card_resources": ("Card", "card_id", "linkable", "attachments"),
        "attach_card_resource": ("Card", "card_id", "linkable", "attach"),
        "detach_card_resource": ("Card", "card_id", "linkable", "detach"),
        "list_card_links": ("Card", "card_id", "linkable", "links"),
        "add_card_link": ("Card", "card_id", "linkable", "add_link"),
        "remove_card_link": ("Card", "card_id", "linkable", "remove_link"),
        "list_card_backlinks": ("Card", "card_id", "linkable", "backlinks"),
        "list_resource_backlinks": ("Resource", "resource_id", "linkable", "backlinks"),
        "list_identity_backlinks": ("Identity", "identity_id", "linkable", "backlinks"),
        "get_ai_message_backlinks": ("AiMessage", "message_id", "linkable", "backlinks"),
        "get_card_breadcrumbs": ("Card", "card_id", "tree", "breadcrumbs"),
        "move_card": ("Card", "card_id", "tree", "move"),
        "search_cards": ("Card", "card_id", "searchable", "search"),
        "search_ai_messages": ("AiMessage", "message_id", "searchable", "search"),
        "search_resources": ("Resource", "resource_id", "searchable", "search"),
        "trash_card": ("Card", "card_id", "trashable", "trash"),
        "restore_card": ("Card", "card_id", "trashable", "restore"),
        "delete_ai_messages_message_id": ("AiMessage", "message_id", "trashable", "trash"),
        "post_ai_messages_message_id_restore": ("AiMessage", "message_id", "trashable", "restore"),
        "list_project_tags": ("Project", "project_id", "taggable", "tag_counts"),
        "add_card_tag": ("Card", "card_id", "taggable", "add_tag"),
        "remove_card_tag": ("Card", "card_id", "taggable", "remove_tag"),
        "list_card_milestones": ("Milestone", "milestone_id", "nested", "list"),
        "add_card_milestone": ("Milestone", "milestone_id", "nested", "create"),
        "update_card_milestone": ("Milestone", "milestone_id", "nested", "update"),
        "remove_card_milestone": ("Milestone", "milestone_id", "nested", "delete"),
    }
    serialized = tmp_path / "result.json"
    serialized.write_text(result.model_dump_json(exclude_unset=True))
    expected = {"core": render_core(result), "daemon": render_daemon(result),
                "android": generate_android_client(result), "mcp": generate_mcp_tools(result),
                "mcp_bindings": generate_mcp_bindings(result),
                "python_adapter_spec": generate_python_adapter_spec(result)}
    script = '''
import importlib.abc
import json
import sys

class NoDeclarations(importlib.abc.MetaPathFinder):
    def find_spec(self, fullname, path=None, target=None):
        if fullname.split(".")[0] in {"interface", "authoring"} or fullname in {
            "compiler.source", "compiler.builder", "compiler.pipeline"
        }:
            raise AssertionError(f"backend imported declaration machinery: {fullname}")

sys.meta_path.insert(0, NoDeclarations())
from compiler.ir import ContractView
from generators.android.client import generate_android_client
from generators.core import render_core
from generators.daemon import render_daemon
from generators.mcp import generate_mcp_bindings, generate_mcp_tools
from generators.python import generate_python_adapter_spec

with open(sys.argv[1]) as stream:
    result = ContractView.model_validate_json(stream.read())
print(json.dumps({"core": render_core(result), "daemon": render_daemon(result),
                  "android": generate_android_client(result), "mcp": generate_mcp_tools(result),
                  "mcp_bindings": generate_mcp_bindings(result),
                  "python_adapter_spec": generate_python_adapter_spec(result)}))
'''
    generated = subprocess.run([sys.executable, "-c", script, str(serialized)], cwd=CONTRACT,
                               capture_output=True, text=True, check=True)
    assert json.loads(generated.stdout) == expected


def test_python_snapshot_adapter_requires_the_resource_role():
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    snapshot = result.operation("get_card_history_snapshot")
    result = result.model_copy(update={
        "operations": [
            snapshot.model_copy(update={"resource_operation": None}) if op is snapshot else op
            for op in result.operations
        ],
    })
    with pytest.raises(Unsupported, match="exactly one Versioned Card snapshot operation"):
        generate_python_adapter_spec(result)


@pytest.mark.parametrize(("parent_identity", "message"), [
    (None, "Python Nested Milestone update needs a declared parent"),
    ("other_id", "Unsupported Python Nested Milestone update binding"),
])
def test_python_nested_adapter_validates_the_compiled_parent_scope(parent_identity, message):
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    operation = result.operation("update_card_milestone")
    role = operation.resource_operation
    assert (role.parent.resource, role.parent.identity, role.parent.collection_parameters) == (
        "Card", "card_id", ("project_id",),
    )
    assert json.loads(generate_python_adapter_spec(result))["card_milestone_update"]["path_parameters"] == [
        "project_id", "card_id", "milestone_id",
    ]
    parent = role.parent.model_copy(update={"identity": parent_identity}) if parent_identity else None
    changed = operation.model_copy(update={"resource_operation": role.model_copy(update={"parent": parent})})
    result = result.model_copy(update={"operations": [changed if op is operation else op for op in result.operations]})
    with pytest.raises(Unsupported, match=message):
        generate_python_adapter_spec(result)


def test_additional_responses_raw_bytes_and_event_only_models_survive_serialization(tmp_path):
    compiled = compile_example(tmp_path, '''
        @contract.route("GET", "/events", core=False, status=201, operation_id="watch",
                        sse_events={"notice": Notice}, responses={
                            204: {"description": "Finished."},
                            409: {"model": Notice, "description": "Retry.",
                                  "headers": {"Retry-After": {"schema": {"type": "integer"}}}}
                        })
        def get_ai_runs_run_id_events() -> Stream[str]:
            """Watch notices."""

        @contract.route("GET", "/bytes", core=False, raw_media_type="image/png",
                        raw_schema={"type": "string", "contentEncoding": "base64"})
        def read_bytes() -> Bytes:
            """Read bytes."""

        @contract.route("GET", "/binary", core=False)
        def read_binary() -> Bytes:
            """Read untyped binary content."""
    ''')
    result = ContractView.model_validate_json(compiled.model_dump_json(exclude_unset=True))
    event_binding, raw_binding, binary_binding = result.http
    assert event_binding.sse_events["notice"].name == "Notice"
    assert event_binding.response_mode == "stream"
    assert raw_binding.response_mode == binary_binding.response_mode == "raw"
    assert raw_binding.response_media_type == "image/png"
    assert binary_binding.response_media_type == "application/octet-stream"
    paths = document(result)["paths"]
    events = paths["/events"]["get"]
    assert events["operationId"] == "watch"
    assert events["responses"]["204"] == {"description": "Finished."}
    retry = events["responses"]["409"]
    assert retry["description"] == "Retry."
    assert retry["headers"]["Retry-After"]["schema"] == {"type": "integer"}
    assert retry["content"]["text/event-stream"]["schema"] == {"$ref": "#/components/schemas/Notice"}
    event = events["responses"]["201"]["content"]["text/event-stream"]["itemSchema"]["oneOf"][0]
    assert event["properties"]["event"] == {"const": "notice"}
    assert event["properties"]["data"]["contentSchema"] == {"$ref": "#/components/schemas/Notice"}
    assert paths["/bytes"]["get"]["responses"]["200"]["content"]["image/png"]["schema"] == raw_binding.raw_schema
    assert paths["/binary"]["get"]["responses"]["200"]["content"]["application/octet-stream"] == {}
    # Normalization must not mutate the compiler's artifact or affect later runs.
    assert result.model_dump_json(exclude_unset=True) == compiled.model_dump_json(exclude_unset=True)


@pytest.mark.parametrize("options, returns, message", [
    ('sse_events={"notice": Notice}', "Notice", "named SSE events require a Stream"),
    ('sse_events={"notice": str}', "Stream[str]", "must name a declared, non-generic Record"),
    ('sse_events={"bad\\nname": Notice}', "Stream[str]", "nonempty single-line strings"),
    ('raw_schema={}', "str", "raw_schema requires a raw response"),
    ('raw_media_type="text/plain", raw_schema={"example": object()}', "str", "invalid HTTP response metadata"),
    ('sse_events={"notice": Notice}, raw_media_type="text/plain"', "Stream[str]",
     "named SSE events cannot use raw_media_type"),
    ('responses={204: {"model": Notice}}', "str", "cannot be imported"),
])
def test_unsupported_response_shapes_are_compiler_errors(tmp_path, options, returns, message):
    with pytest.raises(ContractError, match=message):
        compile_example(tmp_path, f'''
            @contract.route("GET", "/watch", core=False, {options})
            def watch() -> {returns}:
                """Watch events."""
        ''')


def test_binary_response_can_override_schema_without_an_explicit_media_type(tmp_path):
    result = compile_example(tmp_path, '''
        @contract.route("GET", "/bytes", core=False, raw_schema={})
        def read_bytes() -> Bytes:
            """Read binary content."""
    ''')
    response = document(result)["paths"]["/bytes"]["get"]["responses"]["200"]
    assert response["content"]["application/octet-stream"] == {"schema": {}}


def test_mcp_context_free_tools_take_no_project():
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    tokenize = next(tool for tool in json.loads(generate_mcp_tools(result))["tools"] if tool["name"] == "tokenize")
    assert tokenize["inputSchema"]["required"] == ["request"]
    assert "project_id" not in tokenize["inputSchema"]["properties"]
    assert tokenize["annotations"]["readOnlyHint"] is True
    binding = generate_mcp_bindings(result).split('if (tool_name == "tokenize")')[1].split("if (tool_name ==")[0]
    assert "authorize_project" not in binding


@pytest.mark.parametrize("update", [{"idempotent": True}, {"page_limit": 10}, {"fixed": {"scheme": "index"}}])
@pytest.mark.parametrize("generate", [generate_mcp_tools, generate_mcp_bindings])
def test_mcp_context_free_tools_take_only_a_description(generate, update):
    result = Compiler().compile(ContractSource(CONTRACT, "interface"))
    operation = result.operation("tokenize")
    changed = operation.model_copy(update={"mcp": operation.mcp.model_copy(update=update)})
    result = result.model_copy(update={
        "operations": [changed if candidate.name == operation.name else candidate for candidate in result.operations],
    })
    with pytest.raises(Unsupported, match="MCP options require project authority or a context-free"):
        generate(result)


def test_mcp_context_free_tools_may_take_no_arguments(tmp_path):
    result = compile_example(tmp_path, '''
        from authoring import McpTool

        @contract.route("GET", "/notice", context="none", mcp=McpTool())
        def notice() -> Notice:
            """Give a notice."""
    ''')
    tool = json.loads(generate_mcp_tools(result))["tools"][0]
    assert tool["inputSchema"]["properties"] == {}
    binding = generate_mcp_bindings(result).split('if (tool_name == "notice")')[1]
    assert "if ()" not in binding
    assert 'if (!arguments.empty()) throw std::invalid_argument("unknown tool argument");' in binding


@pytest.mark.parametrize("generate", [generate_mcp_tools, generate_mcp_bindings])
def test_mcp_context_free_tools_cannot_take_a_project(tmp_path, generate):
    result = compile_example(tmp_path, '''
        from authoring import McpTool

        @contract.route("GET", "/notice", context="none", mcp=McpTool())
        def notice(project_id: Annotated[str, Query()]) -> Notice:
            """Give a notice."""
    ''')
    with pytest.raises(Unsupported, match="a context-free MCP tool cannot take a project_id"):
        generate(result)
