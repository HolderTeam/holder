"""Generate the live daemon's MCP tool definitions from the compiled contract."""

from __future__ import annotations

import json
from dataclasses import dataclass, field, replace
from typing import Any

from compiler.ir import ContractView

from ..clang_format import clang_format
from ..common import Unsupported, header_lines
from ..core.types import CoreTypes, Slot, camel
from ..daemon.contract_json import cpp_base, enum_lines, field_decoder
from ..daemon.openapi import document

PATH = "daemon/src/api/generated/McpTools.json"
BINDINGS_PATH = "daemon/src/api/generated/McpBindings.h"
@dataclass(frozen=True)
class ToolPolicy:
    method: str = "GET"
    destructive: bool = False
    idempotent: bool = False
    receipt_fields: tuple[str, ...] = ()
    page_limit: int | None = None
    page_default: int | None = None
    fixed: dict[str, str | bool] = field(default_factory=dict)
    local_links_only: bool = False
    access: str | None = None
    full_arguments: tuple[str, ...] = ()

    @property
    def writes(self) -> bool:
        return self.access != "read" if self.access is not None else self.method != "GET"


# Exposure choices for operations that have yet to declare an MCP policy.
LEGACY_TOOLS = {
    "add_card_link": ToolPolicy("POST", destructive=True, idempotent=True),
    "add_card_tag": ToolPolicy("PUT", idempotent=True),
    "attach_card_resource": ToolPolicy("PUT", idempotent=True),
    "compare_card_history": ToolPolicy(),
    "create_resource": ToolPolicy("POST", receipt_fields=("resource_id",)),
    "detach_card_resource": ToolPolicy("DELETE", destructive=True, idempotent=True),
    "get_calendar": ToolPolicy(),
    "get_card": ToolPolicy(),
    "get_card_breadcrumbs": ToolPolicy(),
    "get_card_history_snapshot": ToolPolicy(),
    "get_resource": ToolPolicy(),
    "list_card_backlinks": ToolPolicy(fixed={"include_deleted": False, "scope": "local"}, local_links_only=True),
    "list_card_history": ToolPolicy(page_limit=50, page_default=20),
    "list_card_links": ToolPolicy(fixed={"include_deleted": False}, local_links_only=True),
    "list_card_milestones": ToolPolicy(),
    "list_card_resources": ToolPolicy(),
    "list_cards": ToolPolicy(page_limit=100, page_default=50, fixed={"include_content": False}),
    "list_project_history": ToolPolicy(page_limit=50, page_default=20),
    "list_project_tags": ToolPolicy(),
    "list_resource_backlinks": ToolPolicy(fixed={"include_deleted": False}, local_links_only=True),
    "list_resources": ToolPolicy(),
    "move_card": ToolPolicy("POST"),
    "remove_card_link": ToolPolicy("DELETE", destructive=True, idempotent=True, local_links_only=True),
    "remove_card_milestone": ToolPolicy("DELETE", destructive=True, idempotent=True),
    "remove_card_tag": ToolPolicy("DELETE", destructive=True, idempotent=True),
    "search_cards": ToolPolicy(page_limit=100),
    "update_card": ToolPolicy("PATCH", destructive=True),
    "update_card_milestone": ToolPolicy("PATCH", destructive=True),
    "update_resource": ToolPolicy("PATCH", destructive=True),
}
COMPONENT_REF = "#/components/schemas/"


def tool_policies(contract: ContractView) -> dict[str, ToolPolicy]:
    policies = dict(LEGACY_TOOLS)
    for operation in contract.operations:
        if operation.mcp is None and operation.authority is None:
            continue
        if operation.name in policies:
            raise Unsupported(f"{operation.name}: MCP exposure must be declared only once")
        bindings = [binding for binding in contract.http if binding.operation == operation.name]
        if len(bindings) != 1:
            raise Unsupported(f"{operation.name}: an MCP declaration needs one HTTP binding")
        authority = operation.authority
        if authority is not None and authority.project_argument != "project_id":
            raise Unsupported(f"{operation.name}: MCP needs a project_id argument")
        choices = operation.mcp.model_dump() if operation.mcp is not None else {}
        policies[operation.name] = ToolPolicy(
            bindings[0].method.upper(),
            access=authority.access if authority is not None else None,
            full_arguments=authority.full_arguments if authority is not None else (),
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
                or (not policy.writes and binding.body) or binding.headers):
            raise ValueError(f"MCP tool {name} needs an envelope with the expected method and body")

        route = schemas["paths"][binding.path][policy.method.lower()]
        parameters = {parameter["name"]: parameter for parameter in route.get("parameters", [])}
        if binding.body:
            body = route["requestBody"]["content"]["application/json"]["schema"]
            if name == "create_resource":
                record = components[body["$ref"].removeprefix(COMPONENT_REF)]
                body = {**record, "properties": {key: value for key, value in record["properties"].items()
                                                  if key != "resource_id"}}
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
        description = "\n\n".join(dict.fromkeys(filter(None, (operation.summary, operation.description))))
        fixed = policy.fixed
        properties = {
            key: dict(parameter["schema"]) for key, parameter in parameters.items()
            if key not in fixed
        }
        properties["project_id"]["description"] = "Omit to use the project granted to this MCP token."
        if policy.page_limit is not None:
            limit = properties["limit"]
            maximum = policy.page_limit
            limit["maximum"] = min(maximum, limit.get("maximum", maximum))
        if policy.page_default is not None:
            properties["limit"]["default"] = policy.page_default
        if "include_content" in fixed:
            description += "\n\nThis tool lists metadata. Use get_card to read one card body."
        if policy.local_links_only:
            description += "\n\nBoth ends must belong to the authorized project. Entries in Trash are excluded."
        if name == "list_trash":
            description = "List trashed cards in the authorized project."
        if name == "create_resource":
            description = "Create a resource in the authorized project. Holder assigns the resource ID."
        if name == "trash_card":
            description += "\n\nOmit children to promote live children into the card's place."
        if name == "add_card_link":
            description += "\n\nOmit the target project to link within the authorized project."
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
    return json.dumps({"tools": tools}, ensure_ascii=False, indent=2) + "\n"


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
        "inline nlohmann::json invoke_tool(holder_context& context, std::string_view name,",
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
        if (operation.daemon_only or operation.context != "required"
                or not any(slot.name == "project_id" and slot.type.kind == "string" for slot in slots)):
            raise Unsupported(f"{operation.name}: MCP requires a project-scoped Core operation")
        lines.append(f'  if (name == "{operation.name}") {{')
        if policy.access == "full":
            lines.append('    if (!full_project_access) throw std::invalid_argument("Full MCP project access is required");')
        if policy.writes:
            lines.append('    if (!allow_writes) throw std::invalid_argument("MCP write access was not granted");')
        for argument in policy.full_arguments:
            lines.append(f'    if (!full_project_access && arguments.contains("{argument}")) '
                         'throw std::invalid_argument("Full MCP project access is required for this argument");')
        unknown = " && ".join(f'it.key() != "{slot.name}"' for slot in slots if slot.name not in fixed)
        lines.extend([
            "    for (auto it = arguments.begin(); it != arguments.end(); ++it) {",
            f'      if ({unknown}) throw std::invalid_argument("unknown tool argument");',
            "    }",
        ])
        args = []
        for slot in slots:
            if slot.type.kind == "union":
                lines.extend(optional_string_choice(types, operation.name, slot))
                args.append(f"std::move({slot.name})")
                continue
            if slot.type.kind not in {"string", "int32", "bool", "literal", "named"} or any(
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
            decode = field_decoder(types, slot, arg, source)
            lines.append(f"    auto {arg} = {decode};")
        lines.append("    authorize_project(project_id);")
        if operation.name == "create_resource":
            lines.extend([
                "    if (resource.resource_id)",
                '      throw std::invalid_argument("Holder assigns the resource ID for this MCP tool");',
            ])
        target_project = {"add_card_link": "link.target_project_id", "remove_card_link": "target_project_id"}.get(
            operation.name)
        if target_project:
            lines.extend([
                f"    if ({target_project} && *{target_project} != project_id)",
                '      throw std::invalid_argument("MCP links must stay inside the authorized project");',
            ])
        args = ", ".join(args)
        call = f"holder::contract::{operation.name}(context, {args})"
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
