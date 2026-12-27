"""Generate the live daemon's MCP tool definitions from the compiled contract."""

from __future__ import annotations

import json
from dataclasses import dataclass, field, replace
from typing import Any

from compiler.ir import ContractView, HttpBindingView, ListType, LiteralType, NamedType, OperationView

from ..clang_format import clang_format
from ..common import Unsupported, header_lines
from ..core.types import CoreTypes, Slot, camel
from ..daemon.contract_json import cpp_base, enum_lines, field_decoder
from ..daemon.openapi import document

PATH = "daemon/src/api/generated/McpTools.json"
BINDINGS_PATH = "daemon/src/api/generated/McpBindings.h"
ASSET_POLICY_PATH = "daemon/src/api/generated/McpAssetPolicy.h"
COMPONENT_REF = "#/components/schemas/"
PROJECT_DESCRIPTION = "Omit to use the project granted to this MCP token."
UPLOAD_LIMIT = 32 * 1024
DOWNLOAD_LIMIT = 128 * 1024
FILENAME_LIMIT = 128


ATTACHMENT_TOOLS = {
    "import_attachment": (
        (
            f"Queue up to {UPLOAD_LIMIT // 1024} KiB of inline file bytes for import and attach the resulting "
            "resource to a card. Poll get_attachment_import with the returned job ID."
        ),
        "AssetImportQueued", True,
    ),
    "get_attachment_import": (
        "Check the status and result of an attachment import queued through MCP.",
        "AssetImportJob", False,
    ),
    "download_attachment": (
        f"Return up to {DOWNLOAD_LIMIT // 1024} KiB of verified attachment bytes as standard base64.",
        "AssetDownload", False,
    ),
}


@dataclass(frozen=True)
class ToolPolicy:
    method: str
    access: str
    body: str | None = None
    project_in_body: bool = False
    destructive: bool = False
    idempotent: bool = False
    receipt_fields: tuple[str, ...] = ()
    page_limit: int | None = None
    page_default: int | None = None
    fixed: dict[str, str | bool] = field(default_factory=dict)
    local_links_only: bool = False
    local_link_target: tuple[str, ...] = ()
    server_assigned_id: str | None = None
    description: str | None = None
    description_note: str | None = None
    full_arguments: tuple[str, ...] = ()
    context_free: bool = False

    @property
    def writes(self) -> bool:
        return self.access != "read"


def apply_linkable_policy(
    operation: OperationView, binding: HttpBindingView, choices: dict[str, Any], access: str
) -> None:
    resource = operation.resource_operation
    if resource is None or resource.trait != "linkable":
        return
    role = resource.role
    reads = role in {"links", "backlinks"}
    if not reads and role not in {"add_link", "remove_link"}:
        return

    if reads:
        if access != "read" or binding.method != "GET" or "include_deleted" not in binding.query:
            raise Unsupported(f"{operation.name}: MCP Linkable reads need read access and include_deleted")
        if operation.parameter("include_deleted").type.kind != "bool":
            raise Unsupported(f"{operation.name}: include_deleted must be a boolean")
        fixed: dict[str, str | bool] = {"include_deleted": False}
        if "scope" in binding.query:
            scope = operation.parameter("scope").type
            if not isinstance(scope, LiteralType) or "local" not in scope.values:
                raise Unsupported(f"{operation.name}: MCP backlinks need a local scope")
            fixed["scope"] = "local"
        declared = choices.get("fixed", {})
        if any(name in declared and declared[name] != value for name, value in fixed.items()):
            raise Unsupported(f"{operation.name}: MCP Linkable reads must stay local and exclude Trash")
        choices["fixed"] = {**declared, **fixed}
    else:
        if (role == "add_link" and (binding.method != "POST" or binding.body is None)
                or role == "remove_link" and (binding.method != "DELETE" or "target_project_id" not in binding.query)):
            raise Unsupported(f"{operation.name}: unsupported HTTP binding for MCP Linkable write")
        expected_target = (
            (binding.body, "target_project_id") if role == "add_link"
            else ("target_project_id",)
        )
        if access == "read" or choices.get("local_link_target") != expected_target:
            raise Unsupported(
                f"{operation.name}: MCP local link target must name an optional project string at "
                f"{'.'.join(expected_target)} on a write"
            )

    if reads or role == "remove_link":
        returns = operation.returns
        if not isinstance(returns, ListType) or not isinstance(returns.items, NamedType) or returns.items.name != "Link":
            raise Unsupported(f"{operation.name}: MCP local link results need a list of Link records")
        choices["local_links_only"] = True


def tool_policies(contract: ContractView) -> dict[str, ToolPolicy]:
    policies: dict[str, ToolPolicy] = {}
    for operation in contract.operations:
        authority = operation.authority
        if authority is None and operation.mcp is None:
            continue
        bindings = [binding for binding in contract.http if binding.operation == operation.name]
        if len(bindings) != 1:
            raise Unsupported(f"{operation.name}: an MCP declaration needs one HTTP binding")
        binding = bindings[0]
        if authority is None:
            # A context-free operation reads nothing of the user's, so any session may call it.
            choices = operation.mcp.model_dump(exclude_defaults=True)
            if operation.context != "none" or operation.daemon_only or choices.keys() - {"description", "description_note"}:
                raise Unsupported(f"{operation.name}: MCP options require project authority or a context-free Core "
                                  "operation, which takes only a description")
            if any(parameter.name == "project_id" for parameter in operation.parameters):
                # Tools treat project_id as the session's project; without authorisation it would pass unchecked.
                raise Unsupported(f"{operation.name}: a context-free MCP tool cannot take a project_id")
            policies[operation.name] = ToolPolicy(binding.method.upper(), access="read", body=binding.body,
                                                  context_free=True, **choices)
            continue
        project_in_body = authority.project_argument != "project_id"
        if project_in_body and (
            authority.access != "read" or binding.body is None
            or authority.project_argument != f"{binding.body}.project_id"
        ):
            raise Unsupported(f"{operation.name}: MCP needs a project_id argument or a read project_id in the request body")
        choices = operation.mcp.model_dump() if operation.mcp is not None else {}
        apply_linkable_policy(operation, binding, choices, authority.access)
        if project_in_body and choices.get("receipt_fields"):
            raise Unsupported(f"{operation.name}: request-body project access cannot use MCP creation receipts")
        policies[operation.name] = ToolPolicy(
            binding.method.upper(),
            access=authority.access,
            body=binding.body,
            project_in_body=project_in_body,
            full_arguments=authority.full_arguments,
            **choices,
        )
    return policies


def standalone_schema(schema: dict[str, Any], components: dict[str, Any]) -> dict[str, Any]:
    """Give a tool schema its own definitions, including transitive and recursive references."""
    definitions: dict[str, Any] = {}

    def rewrite(value: Any) -> Any:
        if isinstance(value, list):
            return [rewrite(item) for item in value]
        if not isinstance(value, dict):
            return value
        result = {}
        for key, item in value.items():
            if key == "$ref":
                if not item.startswith(COMPONENT_REF):
                    raise ValueError(f"Unsupported MCP schema reference: {item}")
                name = item.removeprefix(COMPONENT_REF)
                if name not in definitions:
                    definitions[name] = {}
                    definitions[name] = rewrite(components[name])
                result[key] = f"#/$defs/{name}"
            elif key == "discriminator":
                # OpenAPI's discriminator is a hint. The JSON Schema branches validate the tag.
                continue
            else:
                result[key] = rewrite(item)
        return result

    result = rewrite(schema)
    if definitions:
        result["$defs"] = definitions
    return result


def validate_receipt_fields(contract: ContractView, name: str, fields: tuple[str, ...]) -> None:
    result, nullable = contract.resolve_type(contract.operation(name).returns)
    if result.kind != "named" or nullable:
        raise Unsupported(f"{name}: an MCP receipt requires a record result")
    record = contract.record(result.name)
    available = {item.name: item for item in record.fields}
    while record.base:
        record = contract.record(record.base)
        for item in record.fields:
            available.setdefault(item.name, item)
    for key in fields:
        item = available.get(key)
        if item is not None:
            ref, nullable = contract.resolve_type(item.type)
            if ref.kind == "string" and not nullable and not item.omittable:
                continue
        raise Unsupported(f"{name}: MCP receipt field {key} must be a required string in the result")


def assigned_id_error(operation: str) -> Unsupported:
    return Unsupported(f"{operation}: MCP server-assigned ID must name an optional string field in the request body")


def encoded_size(byte_count: int) -> int:
    return 4 * ((byte_count + 2) // 3)


def attachment_outputs(components: dict[str, Any]) -> dict[str, Any]:
    job = components["AssetImportJob"]
    fields = job["properties"]
    if not {"job_id", "status"} <= set(job["required"]) or "queued" not in fields["status"].get("enum", ()):
        raise Unsupported("AssetImportJob must describe a job ID and queued status for MCP uploads")
    queued = {
        "type": "object",
        "properties": {
            "job_id": {**fields["job_id"], "minLength": 1},
            "status": {**fields["status"], "const": "queued"},
        },
        "required": ["job_id", "status"],
        "additionalProperties": False,
    }
    asset = components.get("ResourceAsset", {})
    if not {"original_filename", "media_type", "byte_size"} <= set(asset.get("required", ())):
        raise Unsupported("ResourceAsset must describe filename, media type and byte size for MCP downloads")
    asset_fields = asset["properties"]
    download = {
        "type": "object",
        "properties": {
            "filename": asset_fields["original_filename"],
            "media_type": asset_fields["media_type"],
            "byte_size": {**asset_fields["byte_size"], "minimum": 0, "maximum": DOWNLOAD_LIMIT},
            "content_base64": {"type": "string", "maxLength": encoded_size(DOWNLOAD_LIMIT)},
        },
        "required": ["filename", "media_type", "byte_size", "content_base64"],
        "additionalProperties": False,
    }
    return {
        name: standalone_schema({
            "type": "object",
            "properties": {"data": result},
            "required": ["data"],
            "additionalProperties": False,
        }, components)
        for name, result in (("AssetImportJob", job), ("AssetImportQueued", queued), ("AssetDownload", download))
    }


def attachment_inputs(schemas: dict[str, Any]) -> dict[str, Any]:
    components = schemas["components"]["schemas"]
    imports = components["AssetImportRequest"]["properties"]
    job = components["AssetImportJob"]["properties"]
    content = schemas["paths"]["/resources/{resource_id}/assets/{asset_id}/content"]["get"]
    ids = {parameter["name"]: parameter["schema"] for parameter in content["parameters"]}

    def nonempty(schema: dict[str, Any]) -> dict[str, Any]:
        if schema.get("type") != "string":
            raise Unsupported("MCP attachment IDs must be strings")
        return {**schema, "minLength": max(1, schema.get("minLength", 0))}

    fields = {
        "import_attachment": {
            "card_id": nonempty(imports["card_id"]),
            "location_id": nonempty(imports["location_id"]),
            "filename": {
                "type": "string",
                "minLength": 1,
                "maxLength": FILENAME_LIMIT,
                "description": "One ASCII filename with letters, digits, spaces, dots, hyphens or underscores.",
            },
            "content_base64": {"type": "string", "maxLength": encoded_size(UPLOAD_LIMIT)},
        },
        "get_attachment_import": {"job_id": nonempty(job["job_id"])},
        "download_attachment": {
            "resource_id": nonempty(ids["resource_id"]),
            "asset_id": nonempty(ids["asset_id"]),
            "placement_id": nonempty(components["AssetPlacement"]["properties"]["placement_id"]),
        },
    }
    return {
        name: {
            "type": "object",
            "properties": properties,
            "required": [key for key in properties if key != "placement_id"],
            "additionalProperties": False,
        }
        for name, properties in fields.items()
    }


def attachment_tools(schemas: dict[str, Any]) -> list[dict[str, Any]]:
    inputs = attachment_inputs(schemas)
    outputs = attachment_outputs(schemas["components"]["schemas"])
    return [
        {
            "name": name,
            "description": description,
            "annotations": {"readOnlyHint": not writes, "destructiveHint": False,
                            "idempotentHint": not writes, "openWorldHint": False},
            "inputSchema": inputs[name],
            "outputSchema": outputs[output],
        }
        for name, (description, output, writes) in ATTACHMENT_TOOLS.items()
    ]


def generate_mcp_tools(contract: ContractView) -> str:
    """Use the compiler's schema projection for the selected operations' JSON types."""
    schemas = document(contract)
    components = schemas["components"]["schemas"]
    tools = []
    policies = tool_policies(contract)
    for name in sorted(policies):
        operation = contract.operation(name)
        bindings = [binding for binding in contract.http if binding.operation == name]
        if len(bindings) != 1:
            raise ValueError(f"MCP tool {name} requires one daemon binding")
        binding = bindings[0]
        policy = policies[name]
        if (binding.method.upper() != policy.method or binding.response_mode != "envelope"
                or (not policy.writes and binding.body and not policy.project_in_body and not policy.context_free)
                or binding.headers):
            raise ValueError(f"MCP tool {name} needs an envelope with the expected method and body")

        route = schemas["paths"][binding.path][policy.method.lower()]
        parameters = {parameter["name"]: parameter for parameter in route.get("parameters", [])}
        if policy.server_assigned_id is not None and not binding.body:
            raise assigned_id_error(name)
        if binding.body:
            body = route["requestBody"]["content"]["application/json"]["schema"]
            if policy.server_assigned_id is not None:
                record = components.get(body.get("$ref", "").removeprefix(COMPONENT_REF), {})
                fields = record.get("properties", {})
                if policy.server_assigned_id not in fields or policy.server_assigned_id in record.get("required", ()):
                    raise assigned_id_error(name)
                body = {**record, "properties": {key: value for key, value in fields.items()
                                                  if key != policy.server_assigned_id}}
            if policy.project_in_body:
                record = components.get(body.get("$ref", "").removeprefix(COMPONENT_REF), {})
                fields = record.get("properties", {})
                if "project_id" not in record.get("required", ()):
                    raise Unsupported(f"{name}: MCP needs a required project_id in the request body")
                body = {
                    **record,
                    "properties": {**fields, "project_id": {**fields["project_id"], "description": PROJECT_DESCRIPTION}},
                    "required": [field for field in record["required"] if field != "project_id"],
                }
            parameters[binding.body] = {
                "schema": body,
                # Keep the tool's typed record explicit. {} is valid when Core allows an empty update.
                "required": True,
            }
        if parameters.keys() != {parameter.name for parameter in operation.parameters}:
            raise ValueError(f"MCP tool {name} does not describe every operation argument")
        for argument in policy.full_arguments:
            if argument not in parameters or parameters[argument]["required"] or argument in policy.fixed:
                raise Unsupported(f"{name}: full access can restrict only optional tool arguments")
        response = route["responses"][str(binding.status)]["content"]["application/json"]["schema"]
        envelope = components[response["$ref"].removeprefix(COMPONENT_REF)]
        description = policy.description
        if description is None:
            description = "\n\n".join(dict.fromkeys(filter(None, (operation.summary, operation.description))))
        fixed = policy.fixed
        properties = {
            key: dict(parameter["schema"]) for key, parameter in parameters.items()
            if key not in fixed
        }
        if not policy.project_in_body and not policy.context_free:
            properties["project_id"]["description"] = PROJECT_DESCRIPTION
        if policy.page_limit is not None:
            limit = properties["limit"]
            maximum = policy.page_limit
            limit["maximum"] = min(maximum, limit.get("maximum", maximum))
        if policy.page_default is not None:
            properties["limit"]["default"] = policy.page_default
        if policy.local_links_only:
            description += "\n\nBoth ends must belong to the authorized project. Entries in Trash are excluded."
        if policy.description_note:
            description += f"\n\n{policy.description_note}"
        output = {
            "type": "object",
            "properties": {"data": envelope["properties"]["data"]},
            "required": ["data"],
            "additionalProperties": False,
        }
        if policy.receipt_fields:
            properties["idempotency_key"] = {
                "type": "string", "minLength": 1, "maxLength": 128, "pattern": "^[A-Za-z0-9_.-]+$",
                "description": "Reuse the same key and arguments to retry this creation without duplicating it.",
            }
            ids = policy.receipt_fields
            validate_receipt_fields(contract, name, ids)
            output["properties"]["receipt"] = {
                "type": "object", "properties": {key: {"type": "string"} for key in ids},
                "required": list(ids), "additionalProperties": False,
                "description": "The original object IDs when the full result is no longer cached.",
            }
            del output["required"]
            output["oneOf"] = [{"required": ["data"]}, {"required": ["receipt"]}]
        tools.append({
            "name": name,
            "description": description,
            "annotations": {"readOnlyHint": not policy.writes, "destructiveHint": policy.destructive,
                            "idempotentHint": not policy.writes or policy.idempotent, "openWorldHint": False},
            "inputSchema": standalone_schema({
                "type": "object",
                "properties": properties,
                "required": [key for key, parameter in parameters.items()
                             if key in properties and key != "project_id" and parameter["required"]],
                "additionalProperties": False,
            }, components),
            "outputSchema": standalone_schema(output, components),
        })
    catalog = {"tools": tools}
    if "AssetImportJob" in components:
        if duplicate := policies.keys() & ATTACHMENT_TOOLS.keys():
            raise Unsupported(f"Duplicate MCP attachment tools: {', '.join(sorted(duplicate))}")
        catalog["attachmentTools"] = attachment_tools(schemas)
    return json.dumps(catalog, ensure_ascii=False, indent=2) + "\n"


def optional_string_choice(types: CoreTypes, operation: str, slot: Slot) -> list[str]:
    """Decode a nullable string-or-literal parameter such as the card parent filter."""
    name = slot.name
    choices = [types.resolve(alternative).type for alternative in slot.type.alternatives]
    literals = [literal for item in choices if item.kind == "literal" for literal in item.values]
    strings = [item for item in choices if item.kind == "string"]
    if (not slot.nullable or not slot.has_default or slot.default is not None
            or len(strings) != 1 or not literals
            or any(item.kind not in {"literal", "string"} for item in choices)
            or any(not isinstance(literal, str) for literal in literals)):
        raise Unsupported(f"{operation}.{name}: unsupported MCP union")
    variant = "holder::contract::" + camel(operation) + camel(name)
    decoded = field_decoder(types, replace(slot, type=strings[0]), name, "*value")
    lines = [
        f"    std::optional<{variant}> {name};",
        f'    if (const auto value = arguments.find("{name}"); value != arguments.end() && !value->is_null()) {{',
        f'      auto text = decode_field<std::string>(*value, "{name}");',
    ]
    for index, literal in enumerate(literals):
        condition = "if" if index == 0 else "else if"
        lines.append(f"      {condition} (text == {json.dumps(literal)}) {name} = {variant}{{{variant}{camel(literal)}{{}}}};")
    lines += [f"      else {name} = {variant}{{{decoded}}};", "    }"]
    return lines


def optional_string_path(
    types: CoreTypes, slots: list[Slot], path: tuple[str, ...], fixed: dict[str, str | bool], error: Unsupported,
) -> str:
    """Resolve a decoded optional string before emitting a C++ check on it."""
    if path[0] in fixed:
        raise error
    for index, name in enumerate(path):
        slot = next((candidate for candidate in slots if candidate.name == name), None)
        if slot is None:
            raise error
        if index == len(path) - 1:
            optional_string = slot.nullable or (index > 0 and slot.optional and not slot.has_default)
            if slot.type.kind != "string" or not optional_string or slot.change:
                raise error
        else:
            if not isinstance(slot.type, NamedType) or slot.nullable or slot.optional:
                raise error
            slots = types.slots(types.instance(slot.type, {}))
    return ".".join(path)


def validate_project_scope(types: CoreTypes, slots: list[Slot], name: str, policy: ToolPolicy) -> None:
    project_slots = slots
    if policy.project_in_body:
        body = next((slot for slot in slots if slot.name == policy.body), None)
        if (body is None or not isinstance(body.type, NamedType) or body.nullable or body.optional
                or body.name in policy.fixed or any(slot.name == "project_id" for slot in slots)):
            raise Unsupported(f"{name}: MCP needs a project_id in a required request record")
        project_slots = types.slots(types.instance(body.type, {}))
    if not any(slot.name == "project_id" and slot.type.kind == "string"
               and not slot.nullable and not slot.optional for slot in project_slots):
        raise Unsupported(f"{name}: MCP needs a required project_id string")


def generate_mcp_asset_policy() -> str:
    """Generate the constants used by the daemon to enforce the advertised attachment caps."""
    lines = header_lines(("generators/mcp/__init__.py",), "MCP inline attachment limits.", "cpp")
    lines += [
        "#pragma once",
        "#include <cstddef>",
        "namespace holder::api::mcp {",
        f"inline constexpr std::size_t upload_limit = {UPLOAD_LIMIT};",
        f"inline constexpr std::size_t download_limit = {DOWNLOAD_LIMIT};",
        f"inline constexpr std::size_t filename_limit = {FILENAME_LIMIT};",
        "} // namespace holder::api::mcp",
        "",
    ]
    return clang_format("\n".join(lines), ASSET_POLICY_PATH)


def generate_mcp_bindings(contract: ContractView) -> str:
    """Bind each allowed tool to its typed core operation and use the daemon JSON codec."""
    policies = tool_policies(contract)
    operations = [contract.operation(name) for name in sorted(policies)]
    lines = header_lines((op.source for op in operations if op.source),
                         "Live MCP tool bindings.", "cpp")
    lines += [
        "#pragma once",
        '#include "api/generated/ContractJson.h"',
        "#include <functional>",
        "#include <span>",
        "#include <vector>",
        "#include <string_view>",
        "#include <utility>",
    ]
    types = CoreTypes(contract)
    slots_by_operation = {}
    lines.append("namespace contract_json {")
    for operation in operations:
        slots = [types.parameter_slot(parameter) for parameter in operation.parameters]
        for slot in slots:
            if slot.type.kind == "literal":
                slot.enum = camel(operation.name) + camel(slot.name)
                if slot.name not in policies[operation.name].fixed:
                    lines.extend(enum_lines(slot))
        slots_by_operation[operation.name] = slots
    lines += [
        "} // namespace contract_json",
        "namespace holder::api::mcp {",
    ]
    attachment_names = ATTACHMENT_TOOLS if any(record.name == "AssetImportJob" for record in contract.records) else {}
    for function, names in (
        ("is_asset_tool", attachment_names),
        ("asset_tool_requires_write", [name for name, (_, _, writes) in attachment_names.items() if writes]),
    ):
        lines += [
            f"inline bool {function}(std::string_view name) {{",
            "  (void)name;",
            "  return " + (" || ".join(f"name == {json.dumps(name)}" for name in names) or "false") + ";",
            "}",
        ]
    lines += [
        "inline std::span<const std::string_view> creation_receipt_fields(std::string_view name) {",
    ]
    for name, policy in sorted(policies.items()):
        if policy.receipt_fields:
            fields = ", ".join(json.dumps(field) for field in policy.receipt_fields)
            lines += [
                f'  if (name == "{name}") {{',
                f"    static constexpr std::string_view fields[] = {{{fields}}};",
                "    return fields;",
                "  }",
            ]
    lines += [
        "  return {};",
        "}",
        "inline bool is_write_tool(std::string_view name) {",
        "  return " + " || ".join(f'name == "{name}"' for name, policy in sorted(policies.items()) if policy.writes) + ";",
        "}",
        "inline bool requires_full_project_access(std::string_view name) {",
        "  (void)name;",
        "  return " + (" || ".join(f'name == "{name}"' for name, policy in sorted(policies.items())
                                  if policy.access == "full") or "false") + ";",
        "}",
        "inline std::span<const std::string_view> full_project_arguments(std::string_view name) {",
        "  (void)name;",
    ]
    for name, policy in sorted(policies.items()):
        if policy.full_arguments:
            fields = ", ".join(json.dumps(argument) for argument in policy.full_arguments)
            lines += [f'  if (name == "{name}") {{',
                      f"    static constexpr std::string_view fields[] = {{{fields}}};",
                      "    return fields;", "  }"]
    lines += [
        "  return {};",
        "}",
        "// Authorization must throw on denial. Domain errors propagate to the protocol adapter.",
        "inline nlohmann::json invoke_tool(holder_context& context, std::string_view tool_name,",
        "    const nlohmann::json& arguments,",
        "    std::string_view default_project,",
        "    const std::function<void(std::string_view)>& authorize_project,",
        "    bool allow_writes = false, bool full_project_access = false) {",
        "  using namespace contract_json;",
        '  if (!arguments.is_object()) throw std::invalid_argument("tool arguments must be an object");',
    ]
    for operation in operations:
        slots = slots_by_operation[operation.name]
        policy = policies[operation.name]
        fixed = policy.fixed
        if operation.daemon_only or operation.context != ("none" if policy.context_free else "required"):
            raise Unsupported(f"{operation.name}: MCP requires a project-scoped or context-free Core operation")
        if not policy.context_free:
            validate_project_scope(types, slots, operation.name, policy)
        lines.append(f'  if (tool_name == "{operation.name}") {{')
        if policy.access == "full":
            lines.append('    if (!full_project_access) throw std::invalid_argument("Full MCP project access is required");')
        if policy.writes:
            lines.append('    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");')
        for argument in policy.full_arguments:
            lines.append(f'    if (!full_project_access && arguments.contains("{argument}")) '
                         'throw std::invalid_argument("Full MCP project access is required for this argument");')
        unknown = " && ".join(f'it.key() != "{slot.name}"' for slot in slots if slot.name not in fixed)
        if unknown:
            lines.extend([
                "    for (auto it = arguments.begin(); it != arguments.end(); ++it) {",
                f'      if ({unknown}) throw std::invalid_argument("unknown tool argument");',
                "    }",
            ])
        else:
            lines.append('    if (!arguments.empty()) throw std::invalid_argument("unknown tool argument");')
        args = []
        for slot in slots:
            if slot.type.kind == "union":
                lines.extend(optional_string_choice(types, operation.name, slot))
                args.append(f"std::move({slot.name})")
                continue
            if slot.type.kind not in {"string", "int32", "int64", "bool", "literal", "named"} or any(
                getattr(slot.type, key) is not None for key in ("pattern", "gt", "lt")
            ):
                raise Unsupported(f"{operation.name}.{slot.name}: unsupported MCP argument")
            if slot.name in fixed:
                value = fixed[slot.name]
                if slot.type.kind == "literal":
                    if value not in slot.type.values:
                        raise Unsupported(f"{operation.name}.{slot.name}: unknown fixed MCP value")
                    args.append(f"holder::contract::{slot.enum}::{camel(value)}")
                else:
                    args.append(json.dumps(value))
                continue
            arg = slot.name
            keep_project = arg == "project_id" and policy.local_links_only
            args.append(f"std::move({arg})" if slot.type.kind == "string" and not keep_project else arg)
            if arg == "limit" and policy.page_limit is not None:
                cap = policy.page_limit
                maximum = cap if slot.type.le is None else min(cap, slot.type.le)
                slot = replace(slot, type=slot.type.model_copy(update={"le": maximum}))
            if slot.nullable:
                if not slot.has_default or slot.default is not None:
                    raise Unsupported(f"{operation.name}.{arg}: MCP needs a null default")
                base = cpp_base(types, slot.type, slot.enum)
                decoded = field_decoder(types, slot, arg, "*value")
                lines += [
                    f"    std::optional<{base}> {arg};",
                    f'    if (const auto value = arguments.find("{arg}"); value != arguments.end() && !value->is_null())',
                    f"      {arg} = {decoded};",
                ]
                continue
            if arg == "project_id":
                source = 'arguments.value("project_id", json(default_project))'
            elif slot.has_default:
                default = policy.page_default if arg == "limit" and policy.page_default is not None else slot.default
                if type(default) not in {int, str, bool}:
                    raise Unsupported(f"{operation.name}.{arg}: unsupported MCP default")
                source = f'arguments.value("{arg}", json({json.dumps(default)}))'
            else:
                lines.append(f'    if (!arguments.contains("{arg}")) '
                             f'throw std::invalid_argument("{arg} is required");')
                source = f'arguments.at("{arg}")'
            if policy.project_in_body and arg == policy.body:
                lines.extend([
                    f"    auto scoped_body = {source};",
                    '    if (scoped_body.is_object() && !scoped_body.contains("project_id"))',
                    '      scoped_body["project_id"] = default_project;',
                ])
                source = "scoped_body"
            decode = field_decoder(types, slot, arg, source)
            lines.append(f"    auto {arg} = {decode};")
        if policy.project_in_body:
            lines.append(f"    const auto& project_id = {policy.body}.project_id;")
        if not policy.context_free:
            lines.append("    authorize_project(project_id);")
        if policy.server_assigned_id is not None:
            error = assigned_id_error(operation.name)
            if not policy.body:
                raise error
            assigned_id = optional_string_path(types, slots, (policy.body, policy.server_assigned_id), fixed, error)
            label = policy.server_assigned_id.removesuffix("_id").replace("_", " ")
            message = json.dumps(f"Holder assigns the {label} ID for this MCP tool")
            lines.extend([
                f"    if ({assigned_id})",
                f"      throw std::invalid_argument({message});",
            ])
        if policy.local_link_target:
            error = Unsupported(f"{operation.name}: MCP local link target must name an optional project string argument or field")
            target_project = optional_string_path(types, slots, policy.local_link_target, fixed, error)
            lines.extend([
                f"    if ({target_project} && *{target_project} != project_id)",
                '      throw std::invalid_argument("MCP links must stay inside the authorized project");',
            ])
        args = ", ".join(args)
        call = (f"holder::contract::{operation.name}({args})" if policy.context_free
                else f"holder::contract::{operation.name}(context, {args})")
        if policy.local_links_only:
            lines += [
                f"    auto links = {call};",
                "    std::erase_if(links, [&project_id](const auto& link) {",
                "      return link.source_project_id != project_id || link.target_project_id != project_id;",
                "    });",
            ]
            call = "links"
        lines.append(f'    return json{{{{"data", encode({call})}}}};')
        lines.append("  }")
    lines += ['  throw std::invalid_argument("unknown MCP tool");', "}", "} // namespace holder::api::mcp", ""]
    return clang_format("\n".join(lines), BINDINGS_PATH)
