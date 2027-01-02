"""C++ types and codecs for the complete daemon-only boundaries."""

from __future__ import annotations

import json
import re

from compiler.ir import FieldView, ListType, LiteralType, MapType, NamedType, NullableType, RecordView, TypeRef

from ..common import Unsupported, contract_sources, header_lines
from .boundary import CORE_RECORDS, SERVICE_TYPES, BoundaryPlan, BoundaryRoute
from .json_support import SUPPORT


def cpp_type(plan: BoundaryPlan, ref: TypeRef) -> str:
    ref = plan.resolve(ref)
    if isinstance(ref, NullableType):
        return f"std::optional<{cpp_type(plan, ref.value)}>"
    if isinstance(ref, NamedType):
        namespace = "contract" if ref.name in CORE_RECORDS else "api"
        return f"holder::{namespace}::{ref.name}"
    if isinstance(ref, ListType):
        return f"std::vector<{cpp_type(plan, ref.items)}>"
    if isinstance(ref, MapType):
        if plan.resolve(ref.values).kind == "json":
            return "nlohmann::json"
        return f"std::map<std::string, {cpp_type(plan, ref.values)}>"
    if ref.kind in {"string", "literal"}:
        return "std::string"
    if ref.kind == "json":
        return "nlohmann::json"
    if ref.kind == "int32":
        return "std::int32_t"
    if ref.kind == "int64":
        return "long long"
    if ref.kind == "float64":
        return "double"
    if ref.kind == "bool":
        return "bool"
    raise Unsupported(f"{ref.kind}: unsupported daemon boundary C++ type")


def cpp_default(field: FieldView) -> str:
    if "default" not in field.model_fields_set or field.default is None:
        return ""
    if type(field.default) is bool:
        return "true" if field.default else "false"
    # Fixed-width octal escapes cannot swallow a following hexadecimal digit.
    return (
        '"'
        + "".join(
            ("\\" + char)
            if char in {'"', "\\"}
            else (f"\\{ord(char):03o}" if ord(char) < 32 or ord(char) == 127 else char)
            for char in field.default
        )
        + '"'
    )


def argument_type(plan: BoundaryPlan, route: BoundaryRoute, name: str) -> str:
    ref = route.operation.parameter(name).type
    if name in route.http.query and isinstance(plan.resolve(ref), LiteralType):
        return "std::optional<int>"
    return cpp_type(plan, ref)


def generate_types(plan: BoundaryPlan) -> str:
    lines = [
        *header_lines(
            contract_sources(plan.contract), "Complete daemon boundary records and handler signatures.", "cpp"
        ),
        "#pragma once",
        '#include "api/Contract.h"',
        '#include "api/AiRuntimeTypes.h"',
        "#include <nlohmann/json.hpp>",
        "#include <chrono>",
        "#include <cstdint>",
        "#include <functional>",
        "#include <map>",
        "#include <optional>",
        "#include <string>",
        "#include <vector>",
        "",
        "namespace holder::ai { class NudgeWording; }",
        "namespace holder::git { class GitOps; }",
        "namespace holder::index { class FtsIndexer; }",
        "namespace holder::llm { class RunnerRegistry; }",
        "namespace holder::platform { class Db; }",
        "namespace holder::privacy { class SecretStore; }",
        "namespace holder::auth::chadjeopardy { class SessionManager; }",
        "namespace holder::github { struct GitHubSharing; }",
        "namespace holder::home { class DeviceInvitations; }",
        "namespace holder::scripts { class PythonInstall; }",
        "",
        "namespace holder::api::support { class EventService; struct RequestSocket; }",
        "",
        "namespace holder::api {",
        "class TranslationPreviewJobs;",
        "class TagAssignments;",
        "class McpConnections;",
    ]
    for record in plan.records:
        base = f" : {record.base}" if record.base else ""
        lines.append(f"struct {record.name}{base} {{")
        for field in record.fields:
            type_name = cpp_type(plan, field.type)
            if field.omittable:
                type_name = f"std::optional<{type_name}>"
            lines.append(f"    {type_name} {field.name}{{{cpp_default(field)}}};")
        lines += ["};", ""]
    for route in plan.routes:
        if not route.runtime.handler.startswith("holder::api::"):
            raise Unsupported("complete daemon handlers must be in holder::api")
        arguments = [f"{SERVICE_TYPES[service]} {service}" for service in route.runtime.services]
        arguments += [
            f"{argument_type(plan, route, name)} {name}" for name in route.runtime.arguments
        ]
        returns = "api_runtime::host_value" if route.http.response_media_type in {"text/event-stream", "text/html", "application/octet-stream", "*/*"} else cpp_type(plan, route.operation.returns)
        lines += [
            f"{returns} {route.runtime.handler.removeprefix('holder::api::')}",
            f"    ({', '.join(arguments)});",
            "",
        ]
    lines += ["} // namespace holder::api", ""]
    return "\n".join(lines)


MAP_SUPPORT = r"""
template <> struct codec<json> {
    static json encode(const json& value) { return value; }
    static json decode(const json& value) { return value; }
};

inline json decode_json_object(const json& value, const char* name) {
    if (!value.is_object()) throw std::invalid_argument(std::string(name) + " must be an object");
    return value;
}

template <typename T>
struct codec<std::optional<T>> {
    static json encode(const std::optional<T>& value) {
        return value ? codec<T>::encode(*value) : json(nullptr);
    }
};

template <typename T = std::string>
std::map<std::string, T> decode_text_map(
    const json& value, const char* name, const char* value_error, std::size_t minimum, std::size_t maximum) {
    if (!value.is_object()) throw std::invalid_argument(std::string(name) + " must be an object");
    std::map<std::string, T> result;
    for (auto it = value.begin(); it != value.end(); ++it) {

        const auto key_name = std::string(name) + " key";
        const auto key = check_text(it.key(), key_name.c_str(), 0, std::numeric_limits<std::size_t>::max());
        if constexpr (std::is_same_v<T, std::optional<std::string>>) {
            if (it.value().is_null()) {
                result.emplace(key, std::nullopt);
                continue;
            }
        }
        if (!it.value().is_string()) throw std::invalid_argument(value_error);
        result.emplace(key, check_text(it.value().get_ref<const std::string&>(), name, minimum, maximum));
    }
    return result;
}
"""


def decode_expression(
    plan: BoundaryPlan, ref: TypeRef, expression: str, label: str, map_error: str, *, open_record: bool
) -> str:
    ref = plan.resolve(ref)
    decoded = f"decode_field<{cpp_type(plan, ref)}>({expression}, {json.dumps(label)})"
    if isinstance(ref, LiteralType):
        values = ", ".join(map(json.dumps, ref.values))
        error = f", {json.dumps('invalid ' + label)}" if open_record else ""
        return f"check_literal({decoded}, {json.dumps(label)}, {{{values}}}{error})"
    if ref.kind == "string":
        if open_record and ref.min_length is None and ref.max_length is None:
            return decoded
        low = 0 if ref.min_length is None else ref.min_length
        high = "std::numeric_limits<std::size_t>::max()" if ref.max_length is None else ref.max_length
        return f"check_text({decoded}, {json.dumps(label)}, {low}, {high})"
    if isinstance(ref, MapType):
        values = plan.resolve(ref.values)
        if values.kind == "json":
            return f"decode_json_object({expression}, {json.dumps(label)})"
        nullable = isinstance(values, NullableType)
        if nullable:
            values = plan.resolve(values.value)
        low = 0 if values.min_length is None else values.min_length
        high = "std::numeric_limits<std::size_t>::max()" if values.max_length is None else values.max_length
        template = "<std::optional<std::string>>" if nullable else ""
        return f"decode_text_map{template}({expression}, {json.dumps(label)}, {json.dumps(map_error)}, {low}, {high})"
    return decoded


def record_codec(plan: BoundaryPlan, record: RecordView, map_error: str) -> list[str]:
    qualified = f"holder::api::{record.name}"
    lines = [
        f"inline json codec<{qualified}>::encode(const {qualified}& value) {{",
        "    json result = json::object();",
    ]
    if not plan.fields(record):
        lines.append("    (void)value;")
    for field in plan.fields(record):
        key = json.dumps(field.name)
        expression = f"value.{field.name}"
        ref = plan.resolve(field.type)
        nullable = isinstance(ref, NullableType)
        if field.omittable:
            lines.append(f"    if ({expression}) {{")
            expression = f"*{expression}"
        if nullable:
            encoded = f"{expression} ? codec<{cpp_type(plan, ref.value)}>::encode(*{expression}) : json(nullptr)"
        else:
            encoded = f"codec<{cpp_type(plan, ref)}>::encode({expression})"
        if (record.name, field.name) in plan.error_constants:
            constant = json.dumps(plan.error_constants[(record.name, field.name)])
            lines += [f'    if ({expression} != {constant}) throw std::logic_error("invalid error response constant");']
        lines.append(f"    {'    ' if field.omittable else ''}result[{key}] = {encoded};")
        if field.omittable:
            lines.append("    }")
    lines += [
        "    return result;",
        "}",
        f"inline {qualified} codec<{qualified}>::decode(const json& value) {{",
        '    if (!value.is_object()) throw std::invalid_argument("the request body must be an object");',
    ]
    if not record.open:
        known = " && ".join(f"it.key() != {json.dumps(field.name)}" for field in plan.fields(record)) or "true"
        lines += [
            "    for (auto it = value.begin(); it != value.end(); ++it)",
            f'        if ({known}) throw std::invalid_argument("there is no field " + it.key());',
        ]
    lines.append(f"    {qualified} result{{}};")
    for field in plan.fields(record):
        key = json.dumps(field.name)
        ref = plan.resolve(field.type)
        nullable = isinstance(ref, NullableType)
        inner = ref.value if nullable else ref
        error = map_error.format(field=field.name)
        expression = decode_expression(
            plan, inner, f"value.at({key})", field.name, error, open_record=record.open,
        )
        if not field.omittable and "default" not in field.model_fields_set:
            kind = (
                "an object"
                if isinstance(inner, MapType | NamedType)
                else "an array" if isinstance(inner, ListType)
                else "an integer" if inner.kind in {"int32", "int64"}
                else "a number" if inner.kind == "float64"
                else ("a string" if inner.kind in {"string", "literal"} else "a boolean")
            )
            message = f"missing {field.name}" if record.open else f"{field.name} must be {kind}"
            lines += [
                f"    if (!value.contains({key})) throw std::invalid_argument({json.dumps(message)});"
            ]
        lines.append(f"    if (value.contains({key})) {{")
        if nullable:
            lines += [f"        if (value.at({key}).is_null()) {{"]
            if field.omittable:
                lines.append(f"            result.{field.name}.emplace();")
            else:
                lines.append(f"            result.{field.name}.reset();")
            lines += ["        } else {", f"            result.{field.name} = {expression};", "        }"]
        else:
            lines.append(f"        result.{field.name} = {expression};")
        lines.append("    }")
    lines += ["    return result;", "}", ""]
    return lines


def generate_json(plan: BoundaryPlan) -> str:
    lines = [
        *header_lines(contract_sources(plan.contract), "Complete daemon boundary JSON codecs.", "cpp"),
        "#pragma once",
        '#include "api/generated/ContractJson.h"',
        '#include "api/generated/DaemonTypes.h"',
        '#include "api/HttpError.h"',
        "#include <nlohmann/json.hpp>",
        "#include <algorithm>",
        "#include <cmath>",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <initializer_list>",
        "#include <limits>",
        "#include <map>",
        "#include <optional>",
        "#include <stdexcept>",
        "#include <string>",
        "#include <string_view>",
        "#include <type_traits>",
        "#include <vector>",
        SUPPORT.replace("contract_json", "daemon_json").rstrip(),
        MAP_SUPPORT.rstrip(),
        "",
        "inline std::string check_literal(std::string value, const char* name,",
        "                                 std::initializer_list<std::string_view> allowed, const char* error = nullptr) {",
        "    if (std::find(allowed.begin(), allowed.end(), value) == allowed.end())",
        '        throw std::invalid_argument(error ? error : std::string(name) + " has an unknown value");',
        "    return value;",
        "}",
        "",
    ]
    for name in sorted(CORE_RECORDS):
        qualified = f"holder::contract::{name}"
        lines += [f"template <> struct codec<{qualified}> : contract_json::codec<{qualified}> {{}};", ""]
    records = [*plan.errors, *plan.records]
    for record in records:
        qualified = f"holder::api::{record.name}"
        lines += [
            f"template <> struct codec<{qualified}> {{",
            f"    static json encode(const {qualified}& value);",
            f"    static {qualified} decode(const json& value);",
            "};",
        ]
    map_errors = {
        plan.resolve(route.operation.parameter(route.http.body).type).name: route.runtime.map_value_error
        for route in plan.routes if route.http.body is not None
    }
    for record in records:
        lines += record_codec(plan, record, map_errors.get(record.name, "{field} values must be strings"))
    event_names: dict[str, list[str]] = {}
    constructors = set()
    for route in plan.routes:
        for name, record in route.http.sse_events.items():
            event_names.setdefault(record.name, []).append(name)
            if route.runtime.named_event_constructors:
                if not re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*", name):
                    raise Unsupported(f"{name!r} cannot name a C++ event constructor")
                constructors.add((record.name, name))
    for record_name, names in event_names.items():
        allowed = " && ".join(f"name != {json.dumps(name)}" for name in sorted(set(names)))
        lines += [
            f"inline api_runtime::event<json> encode_event(std::string name, const holder::api::{record_name}& data) {{",
            f'    if ({allowed}) throw std::logic_error("unknown daemon event: " + name);',
            f"    return {{std::move(name), codec<holder::api::{record_name}>::encode(data)}};",
            "}",
            "",
        ]
    lines += [
        "template <typename T> json encode(const T& value) { return codec<T>::encode(value); }",
        "template <typename T> T decode(const json& value) { return codec<T>::decode(value); }",
        "} // namespace daemon_json",
        "",
    ]
    lines += ["namespace daemon_events {"]
    for record_name, name in sorted(constructors):
        lines += [
            f"inline auto make_{name}(const holder::api::{record_name}& data) {{",
            f"    return daemon_json::encode_event({json.dumps(name)}, data);",
            "}",
        ]
    lines += ["} // namespace daemon_events", ""]
    return "\n".join(lines)
