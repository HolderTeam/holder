"""Dispatch complete daemon boundaries through explicit runtime service bindings."""

from __future__ import annotations

import json

from compiler.ir import LiteralType, NullableType

from ..common import contract_sources, header_lines
from .boundary import BoundaryPlan
from .daemon_json import cpp_type
from .json_support import NEGATIVE_INTEGER_TOKENS
from .paths import route_pattern, validate_routes


def generate_routes(plan: BoundaryPlan) -> str:
    validate_routes(plan.contract.http)
    lines = [
        *header_lines(contract_sources(plan.contract), "Complete daemon request/response boundaries.", "cpp"),
        "#pragma once",
        '#include "api/generated/DaemonJson.h"',
        '#include "api/generated/ContractRoutes.h"',
        '#include "model/GitLockedError.h"',
        '#include "privacy/PrivacyError.h"',
        *[f'#include "{header}"' for header in sorted({route.runtime.header for route in plan.routes if route.runtime.header is not None})],
        "#include <charconv>",
        "#include <optional>",
        "#include <regex>",
        "#include <string>",
        "#include <string_view>",
        "#include <type_traits>",
        "#include <utility>",
        "",
        "namespace daemon_http {",
        "struct text_body { const char* media_type; std::string value; };",
        "struct response { int status; nlohmann::json body; std::any hosted{}; std::optional<text_body> text{}; };",
        NEGATIVE_INTEGER_TOKENS.rstrip(),
        "",
        "template <typename T> T decode_required_ai_body(const std::string& body) {",
        "    check_negative_integer_tokens(body);",
        "    return daemon_json::decode<T>(contract_http::decode_body(body));",
        "}",
        "using header_lookup = std::function<std::optional<std::string>(std::string_view)>;",
        "",
        "inline response failure(int status, const std::exception& error, bool rewrite_error_codes = true, const char* declared_code = nullptr) {",
        "    const auto type = std::type_identity<holder::api::ErrorResponse>{};",
        "    if (const auto* privacy = dynamic_cast<const holder::privacy::PrivacyError*>(&error))",
        "        return {status, daemon_json::encode(holder::api::api_error_body(type, status, *privacy))};",
        "    if (const auto* coded = dynamic_cast<const holder::api::CodedError*>(&error))",
        "        return {status, daemon_json::encode(holder::api::api_error_body(type, status, *coded))};",
        # Preserve the existing resource-boundary diagnostic codes for generic failures.
        "    auto result = holder::api::api_error_body(type, status, error);",
        '    if (status == 400 && rewrite_error_codes) result.error.code = "invalid_argument";',
        '    if (status == 500 && rewrite_error_codes) result.error.code = "internal_error";',
        "    if (declared_code != nullptr) result.error.code = declared_code;",
        "    return {status, daemon_json::encode(result)};",
        "}",
        "",
        "template <typename Context>",
        "std::optional<response> dispatch(",
        "    // Match the method/path/body signature shared by the generated dispatchers.",
        "    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)",
        "    const std::string& method, const std::string& path,",
        "                                 const std::string& body, Context& context, const header_lookup& header = {}) {",
        "    const auto split = path.find('?');",
        "    const auto route_path = path.substr(0, split);",
        "    const auto query = split == std::string::npos ? std::string_view{} : std::string_view(path).substr(split + 1);",
        "    std::smatch match;",
    ]
    for route in plan.routes:
        pattern, captures = route_pattern(route.http.path)
        query_names = ", ".join(map(json.dumps, route.http.query))
        lines += [
            # Not numbered: a number would change with every route added before it, and clash when merging.
            f"    if (static const std::regex route({json.dumps(pattern)});",
            f"        method == {json.dumps(route.http.method)} && std::regex_match(route_path, match, route)) {{",
            "        try {",
        ]
        if route.http.query:
            lines += [
                "            const auto values = contract_http::decode_query(query);",
                f"            contract_http::check_query_names(values, {{{query_names}}});",
            ]
        else:
            lines.append("            contract_http::check_query_names(contract_http::decode_query(query), {});")
        stream = route.http.response_mode == "stream"
        for parameter in route.operation.parameters:
            if parameter.name in route.http.headers:
                endpoint = plan.contract.openapi["paths"][route.http.path][route.http.method.lower()]
                wire_name = next(item["name"] for item in endpoint["parameters"] if item["in"] == "header")
                lines.append(f"            auto arg_{parameter.name} = header ? header({json.dumps(wire_name)}) : std::nullopt;")
                continue
            if parameter.name == route.http.body:
                record = plan.contract.record(plan.resolve(parameter.type).name)
                cpp = cpp_type(plan, parameter.type)
                if route.runtime.preserve_ai_request_body:
                    decoded = f"decode_required_ai_body<{cpp}>(body)"
                    if "default" in parameter.model_fields_set:
                        decoded = f"body.empty() ? {cpp}{{}} : {decoded}"
                    lines.append(f"            auto arg_{parameter.name} = {decoded};")
                else:
                    optional = all(
                        field.omittable or "default" in field.model_fields_set for field in plan.fields(record)
                    )
                    lines += [
                        f"            auto arg_{parameter.name} = daemon_json::decode<{cpp}>",
                        f"                (contract_http::decode_body(body{', true' if optional else ''}));",
                    ]
            else:
                ref = plan.resolve(parameter.type)
                if isinstance(ref, LiteralType):
                    name = json.dumps(parameter.name)
                    valid = " && ".join(f"decoded != {value}" for value in ref.values)
                    lines += [
                        f"            std::optional<int> arg_{parameter.name};",
                        f"            if (const auto found = values.find({name}); found != values.end()) {{",
                        f"                const auto decoded = contract_http::decode_integer<int>(found->second, {name});",
                        f'                if ({valid}) throw std::invalid_argument("invalid {parameter.name}");',
                        f"                arg_{parameter.name} = decoded;",
                        "            }",
                    ]
                    continue
                if ref.kind == "bool":
                    name = json.dumps(parameter.name)
                    default = "true" if parameter.default else "false"
                    lines += [
                        f"            const auto found_{parameter.name} = values.find({name});",
                        f"            const bool arg_{parameter.name} = found_{parameter.name} == values.end()",
                        f"                ? {default} : contract_http::decode_bool(found_{parameter.name}->second, {name});",
                    ]
                    continue
                nullable = isinstance(ref, NullableType)
                outer = ref
                if nullable:
                    ref = plan.resolve(ref.value)
                low = max(outer.min_length or 0, ref.min_length or 0)
                high = min((bound for bound in (outer.max_length, ref.max_length) if bound is not None),
                           default="std::numeric_limits<std::size_t>::max()")
                name = json.dumps(parameter.name)
                if parameter.name in route.http.query:
                    if nullable:
                        if parameter.name == route.runtime.opaque_query:
                            lines += [
                                f"            std::optional<std::string> arg_{parameter.name};",
                                f"            if (const auto found = values.find({name}); found != values.end()) {{",
                            ]
                            if low:
                                lines.append(
                                    f'                if (found->second.empty()) throw std::invalid_argument("{parameter.name} must not be empty");'
                                )
                            lines += [f"                arg_{parameter.name} = found->second;", "            }"]
                            continue
                        lines += [
                            f"            std::optional<std::string> arg_{parameter.name};",
                            f"            if (const auto found = values.find({name}); found != values.end())",
                            f"                arg_{parameter.name} = daemon_json::check_text(found->second, {name}, {low}, {high});",
                        ]
                        if ref.pattern is not None:
                            lines += [
                                f"            static const std::regex pattern_{parameter.name}({json.dumps(ref.pattern)});",
                                f"            if (arg_{parameter.name} && !std::regex_match(*arg_{parameter.name}, pattern_{parameter.name}))",
                                f'                throw std::invalid_argument("invalid {parameter.name}");',
                            ]
                        continue
                    lines += [
                        f"            const auto found_{parameter.name} = values.find({name});",
                        f"            if (found_{parameter.name} == values.end())",
                        "                throw std::invalid_argument(" + json.dumps(
                            route.runtime.missing_query_message or f"missing query parameter: {parameter.name}"
                        ) + ");",
                    ]
                    value = f"found_{parameter.name}->second"
                else:
                    value = f"contract_http::decode_uri_component(match[{captures[parameter.name]}].str(), false)"
                lines.append(
                    f"            auto arg_{parameter.name} = daemon_json::check_text({value}, {name}, {low}, {high});"
                )
        arguments = [f"context.{service}" for service in route.runtime.services]
        arguments += [f"std::move(arg_{name})" for name in route.runtime.arguments]
        encoded = "daemon_json::encode(result)"
        if route.http.response_mode == "envelope":
            encoded = f'nlohmann::json{{{{"ok", true}}, {{"data", {encoded}}}}}'
        lines.append(f"            auto result = {route.runtime.handler}({', '.join(arguments)});")
        if stream or route.http.response_media_type in {"text/html", "application/octet-stream", "*/*"}:
            lines.append("            return response{result.status, {}, std::move(result.value)};")
        elif route.http.response_media_type == "text/plain":
            result = plan.resolve(route.operation.returns)
            allowed = ", ".join(map(json.dumps, result.values))
            lines += [
                f'            result = daemon_json::check_literal(std::move(result), "response", {{{allowed}}});',
                f'            return response{{{route.http.status}, {{}}, {{}}, text_body{{"text/plain", std::move(result)}}}};',
            ]
        elif route.http.raw_schema == {}:
            if route.http.response_media_type == "application/yaml":
                lines.append(
                    f'            return response{{{route.http.status}, {{}}, {{}}, '
                    'text_body{"application/yaml", std::move(result)}};'
                )
            else:
                lines.append(f"            return response{{{route.http.status}, std::move(result)}};")
        else:
            lines.append(f"            return response{{{route.http.status}, {encoded}}};")
        preserve_code = ", false" if route.runtime.preserve_status_error_codes else ""
        for exception, status in route.runtime.exceptions.items():
            code_flag = ", false" if exception == "std::runtime_error" and status == 400 else preserve_code
            if code := route.runtime.exception_codes.get(exception):
                code_flag = f", true, {json.dumps(code)}"
            lines += [
                f"        }} catch (const {exception}& error) {{",
                f"            return failure({status}, error{code_flag});",
            ]
        fallback = route.runtime.fallback_error_status
        code_flag = ", false" if fallback == 400 else preserve_code
        out_of_range_status = fallback if route.runtime.preserve_status_error_codes else 400
        lines += [
            "        } catch (const std::invalid_argument& error) {",
            f"            return failure(400, error{preserve_code});",
            "        } catch (const std::out_of_range& error) {",
            f"            return failure({out_of_range_status}, error{code_flag});",
            "        } catch (const std::exception& error) {",
            f"            return failure({fallback}, error{code_flag});",
            "        }",
            "    }",
        ]
    lines += ["    return std::nullopt;", "}", "} // namespace daemon_http", ""]
    return "\n".join(lines)
