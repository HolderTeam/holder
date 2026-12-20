"""C callback tables and ownership adapters for contract host interfaces."""

from __future__ import annotations

from compiler.ir import LiteralType, NullableType

from ..common import contract_sources, header_lines
from .abi import literal_member, snake
from .render import c_signature
from .types import CoreTypes, camel


def generate_host_glue(types: CoreTypes) -> str:
    out = [*header_lines(contract_sources(types.contract),
                         "The C callback adapters for host-implemented contract interfaces.", "cpp"),
           '#include "Contract.h"', '#include "holder/holder_api.h"', "", "#include <cstdint>",
           "#include <cstdlib>", "#include <memory>", "#include <new>", "#include <optional>",
           "#include <stdexcept>", "#include <string>", "#include <vector>", ""]
    if types.host_results:
        # Defined in ContractCApi.cpp, with the conversions an operation's arguments use.
        out += ["namespace holder::contract::detail {", ""]
        for instance, listed in types.host_results:
            cpp = f"holder::contract::{instance.cpp_name}"
            out.append(f"std::vector<{cpp}> host_result(const {instance.c_name}_list& value);" if listed else
                       f"{cpp} host_result(const {instance.c_name}& value);")
        out += ["", "}  // namespace holder::contract::detail", ""]
    out += ["namespace {", ""]
    for op in types.host_operations:
        interface = types.contract.interface(op.host)
        callbacks = f"holder_{snake(interface.name)}_callbacks"
        adapter = f"C{interface.name}Callbacks"
        out += [f"class {adapter} final : public holder::contract::{interface.name} {{", " public:",
                f"  {adapter}({callbacks} callbacks, void* user_data, holder_destroy_fn destroy)",
                "      : callbacks_(callbacks), user_data_(user_data), destroy_(destroy) {}",
                f"  ~{adapter}() override {{ if (destroy_) destroy_(user_data_); }}", ""]
        for method in interface.methods:
            result = types.resolve(method.returns).type
            record = types.host_record_result(method.returns)
            nullable = isinstance(result, NullableType)
            value_kind = "record" if record else types.resolve(result.value).type.kind if nullable else result.kind
            returns = (f"std::vector<holder::contract::{record[0].cpp_name}>" if record and record[1] else
                       f"holder::contract::{record[0].cpp_name}" if record else
                       f"std::optional<{'long long' if value_kind == 'int64' else 'std::string'}>"
                       if nullable else "std::vector<unsigned char>" if value_kind == "bytes" else
                       "std::string" if value_kind == "string" else "bool" if value_kind == "bool" else "void")
            params = []
            call_args = ["user_data_"]
            for parameter in method.parameters:
                ref = types.resolve(parameter.type).type
                optional = isinstance(ref, NullableType)
                kind = types.resolve(ref.value).type.kind if optional else ref.kind
                value_type = "const std::optional<std::string>&" if optional else \
                    "const std::vector<unsigned char>&" if kind == "bytes" else \
                    "const std::string&" if kind == "string" else "long long" if kind == "int64" else "int"
                params.append(f"{value_type} {parameter.name}")
                if kind == "bytes":
                    call_args.extend([f"{parameter.name}.data()", f"{parameter.name}.size()"])
                else:
                    call_args.append(f"{parameter.name} ? {parameter.name}->c_str() : nullptr" if optional else
                                     f"{parameter.name}.c_str()" if kind == "string" else parameter.name)
            out += [f"  {returns} {method.name}({', '.join(params)}) override {{"]
            if record:
                # Qualified, so a parameter of the same name cannot hide them.
                out += ["    std::unique_ptr<::holder_arena, decltype(&::holder_arena_free)> arena_(::holder_arena_new(),",
                        "                                                                    &::holder_arena_free);",
                        "    if (!arena_) throw std::bad_alloc();",
                        f"    ::{record[0].c_name}{'_list' if record[1] else ''} value_{{}};"]
                call_args += ["arena_.get()", "&value_"]
            elif nullable and value_kind == "int64":
                out += ["    int64_t value_ = 0;", "    int present_ = 0;"]
                call_args += ["&value_", "&present_"]
            elif value_kind == "string":
                out.append("    char* value_ = nullptr;")
                call_args.append("&value_")
            elif value_kind == "bytes":
                out += ["    unsigned char* value_ = nullptr;", "    size_t value_len_ = 0;"]
                call_args += ["&value_", "&value_len_"]
            elif value_kind == "bool":
                out.append("    int value_ = 0;")
                call_args.append("&value_")
            if interface.error_codes:
                out.append("    int error_code_ = 0;")
                call_args.append("&error_code_")
            out += ["    char* error_ = nullptr;",
                    f"    const int status_ = callbacks_.{method.name}({', '.join([*call_args, '&error_'])});",
                    "    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);"]
            if value_kind == "string":
                out.append("    std::unique_ptr<char, decltype(&std::free)> value_owner_(value_, &std::free);")
            elif value_kind == "bytes":
                out.append("    std::unique_ptr<unsigned char, decltype(&std::free)> value_owner_(value_, &std::free);")
            fallback = f"{snake(interface.name.removesuffix('Provider'))} {method.name} failed"
            if interface.error_codes:
                out += [f'    if (status_ != 0) throw holder::contract::{interface.name}Failure(',
                        f'        error_code_ >= 0 && error_code_ < {len(interface.error_codes)} ? error_code_ : 0,',
                        f'        error_ ? error_ : "{fallback}");']
            else:
                out += [f'    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "{fallback}");']
            if record:
                out += ["    try {", "      return ::holder::contract::detail::host_result(value_);",
                        "    } catch (const std::bad_alloc&) {", "      throw;",
                        "    } catch (const std::exception& bad_result_) {",
                        f'      throw std::runtime_error(std::string("{interface.name}.{method.name}: ") + bad_result_.what());',
                        "    }"]
            elif nullable and value_kind == "int64":
                out += [f'    if (present_ != 0 && present_ != 1) throw std::runtime_error("{interface.name}.{method.name}: invalid presence flag");',
                        "    return present_ ? std::optional<long long>(value_) : std::nullopt;"]
            elif nullable:
                out.append("    return value_ ? std::optional<std::string>(value_) : std::nullopt;")
            elif value_kind == "string":
                out += [f'    if (!value_) throw std::runtime_error("{interface.name}.{method.name}: null string result");',
                        "    return std::string(value_);"]
            elif value_kind == "bytes":
                out += [f'    if (!value_ && value_len_ != 0) throw std::runtime_error("{interface.name}.{method.name}: null byte result");',
                        "    return value_len_ ? std::vector<unsigned char>(value_, value_ + value_len_) : std::vector<unsigned char>{};"]
            elif value_kind == "bool":
                out += [f'    if (value_ != 0 && value_ != 1) throw std::runtime_error("{interface.name}.{method.name}: invalid boolean result");',
                        "    return value_ == 1;"]
            out += ["  }", ""]
        out += [" private:", f"  {callbacks} callbacks_;", "  void* user_data_;",
                "  holder_destroy_fn destroy_;", "};", ""]
    out += ["} // namespace", ""]
    for op in types.host_operations:
        interface = types.contract.interface(op.host)
        callbacks = f"holder_{snake(interface.name)}_callbacks"
        adapter = f"C{interface.name}Callbacks"
        missing = " || ".join(f"callbacks->{method.name} == nullptr" for method in interface.methods)
        out += [f'extern "C" {c_signature(types, op)} {{',
                "  if (out_error) *out_error = nullptr;",
                f"  std::shared_ptr<{adapter}> provider;", "  try {",
                f"    provider = std::make_shared<{adapter}>(callbacks ? *callbacks : {callbacks}{{}},",
                "                                           user_data, destroy_user_data);",
                "  } catch (const std::bad_alloc&) {",
                "    if (destroy_user_data) destroy_user_data(user_data);",
                '    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");',
                "  }",
                f"  if (!callbacks || {missing})",
                f'    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, "{interface.name} callbacks are required");',
                ]
        if op.context == "required":
            out += ["  if (!context)",
                    '    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, "context is required");']
        call_args = ["context"] if op.context == "required" else []
        for parameter in op.parameters:
            resolved = types.resolve(parameter.type).type
            if isinstance(resolved, LiteralType):
                # A choice of literals is a C enum; zero and unlisted values are rejected.
                prefix, type_name = f"holder_{op.name}_{parameter.name}".upper(), camel(op.name) + camel(parameter.name)
                out += [f"  holder::contract::{type_name} {parameter.name}_value;", f"  switch ({parameter.name}) {{"]
                out += [f"  case {prefix}_{literal_member(value)}: {parameter.name}_value = "
                        f"holder::contract::{type_name}::{camel(str(value))}; break;" for value in resolved.values]
                out += ["  default:",
                        f'    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, "{parameter.name} is not a {prefix.lower()} value");',
                        "  }"]
                call_args.append(f"{parameter.name}_value")
                continue
            kind = resolved.kind
            out += [f"  if (!{parameter.name}" + (f" || {parameter.name}[0] == '\\0'" if kind == "string"
                                             else f" || {parameter.name}_len == 0") + ")",
                    f'    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, "{parameter.name} is required");']
            call_args.append(f"std::string({parameter.name})" if kind == "string" else
                             f"std::vector<unsigned char>({parameter.name}, {parameter.name} + {parameter.name}_len)")
        call_args.append("provider")
        # Registration stores callbacks rather than invoking them. Validation is above;
        # bad_alloc and real mutex system_errors remain measured. These narrow fallbacks
        # defend future adapters (and unrepresentably large SSH string/vector arguments).
        # Excluded as blocks rather than with same-line markers, because clang-format may split
        # the statements; the SSH signer's runtime handler is excluded as well.
        start = "    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit."
        stop = "  // LCOV_EXCL_STOP"
        runtime_handler = ["  } catch (const std::exception& error) {",
                           "    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, error.what());"]
        out += ["  try {", f"    holder::contract::{op.name}({', '.join(call_args)});", "    return HOLDER_OK;",
                "  } catch (const std::bad_alloc&) {",
                '    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");',
                "  } catch (const std::invalid_argument& error) {", start,
                "    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, error.what());"]
        if op.name == "register_ssh_signer":
            out += runtime_handler + ["  } catch (...) {"]
        else:
            out += [stop.replace("  //", "    //"), *runtime_handler, "  } catch (...) {", start]
        out += ['    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, "unknown holder error");',
                "  }", stop, "}", ""]

    return "\n".join(out)
