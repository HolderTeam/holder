"""Core's generated C API, called through cffi, for the conformance tests.

Operations take and return values as test_support.values describes them, converted to and from C
by the conventions in C_API.md, using the generator's own reading of the IR. The generated runtime and create_project operation set up the test directory and project.
"""

from __future__ import annotations

import re
from pathlib import Path
from typing import Any

import cffi

from compiler.ir import ContractView, ScalarType
from generators.core.abi import SCALARS_C, literal_member, snake
from generators.core.render import c_out, c_param
from generators.core.types import CoreTypes, Instance, map_c_name
from test_support.contract import generate

CONTRACT = Path(__file__).resolve().parents[2]
SCHEMA = CONTRACT.parent / "core" / "schema" / "schema.sql"
# The status codes from holder_api.h that are not error kinds.
STATUS = {4000: "InvalidArgument", 5000: "Runtime", 5001: "Allocation"}
# An enum value outside every enum, which the glue must reject.
BAD_ENUM = 1000



class OperationError(Exception):
    def __init__(self, kind: str, message: str):
        super().__init__(f"{kind}: {message}")
        self.kind = kind
        self.message = message


class Unrepresentable(Exception):
    """A value C cannot pass, such as null for a number passed by value."""


def declarations(header: str) -> str:
    """The generated header as cffi reads it: no preprocessor lines apart from integer constants."""
    out, skipping = [], False
    for line in header.splitlines():
        if line.startswith("#ifdef __cplusplus"):
            skipping = True
        elif skipping and line.startswith("#endif"):
            skipping = False
        elif not skipping and (not line.startswith("#") or re.match(r"#define \w+ \d+$", line)):
            out.append(line)
    return "\n".join(out)


class Core:
    """One context on a data directory, opened from the shared library at library_path."""

    def __init__(self, ir: dict[str, Any], library_path: str, data_dir: Path):
        self.model = CoreTypes(ContractView.model_validate(ir))
        self.ffi = cffi.FFI()
        self.ffi.cdef(declarations(generate(ir)["holder_api.h"]))
        self.lib = self.ffi.dlopen(library_path)
        self.kinds = {**STATUS, **{code: name for name, code in self.model.codes.items()}}
        context = self.ffi.new("holder_context**")
        self.check(self.lib.holder_context_open(str(data_dir).encode(), SCHEMA.read_bytes(), context,
                                                self.error_slot()))
        self.context = context[0]

    def close(self) -> None:
        self.lib.holder_context_destroy(self.context)

    def error_slot(self):
        self.error = self.ffi.new("holder_error**")
        return self.error

    def check(self, status: int) -> None:
        if status == 0:
            return
        message = self.ffi.string(self.lib.holder_error_message(self.error[0])).decode("utf-8", "replace")
        self.lib.holder_error_destroy(self.error[0])
        raise OperationError(self.kinds.get(status, f"status {status}"), message)

    def create_project(self, name: str) -> str:
        return self.call("create_project", project={"name": name, "privacy_mode": "plain"})["project_id"]

    # ---- contract operations ------------------------------------------------------------------

    def serves(self, operation: str) -> bool:
        """Whether core's C API has the operation: every operation but the daemon's own."""
        return not self.model.contract.operation(operation).daemon_only

    def call(self, operation: str, **arguments: Any) -> Any:
        """Call an operation; raises OperationError with the error kind's name when it fails."""
        op = next(o for o in self.model.operations if o.name == operation)
        keep: list[Any] = []  # cffi frees what it allocated when the last reference goes
        c_arguments = [self.context] if op.context == "required" else []
        for parameter in op.parameters:
            param = c_param(self.model, op, parameter)
            c_arguments.append(self.argument(op, param, arguments.get(parameter.name, ...), keep))
        arena = self.lib.holder_arena_new()
        try:
            out = c_out(self.model, op)
            result = self.ffi.new(f"const {out[0]}**") if out else None
            # An operation with no result takes no arena either (generators/core/render.py).
            status = getattr(self.lib, f"holder_{operation}")(*c_arguments, *([arena, result] if out else []),
                                                              self.error_slot())
            self.check(status)
            if not out:
                return None
            returns = self.model.resolve(op.returns).type
            if returns.kind == "list":
                return self.from_c_list(returns.items, result[0][0])
            return self.from_c(self.model.instance(returns, {}), result[0][0])
        finally:
            self.lib.holder_arena_free(arena)

    def text(self, value: Any, keep: list[Any]):
        """A C string; bytes pass as they are, so that a test can send text that is not UTF-8."""
        if value is ... or value is None:
            return self.ffi.NULL
        keep.append(self.ffi.new("char[]", value if isinstance(value, bytes) else value.encode()))
        return keep[-1]

    def argument(self, op, param, value, keep):
        slot, t = param.slot, param.slot.type
        upper = f"holder_{op.name}_{slot.name}".upper()
        kind = t.kind
        if kind == "string":
            return self.text(value, keep)
        if kind in SCALARS_C:
            if "*" in param.c_decl:
                if value is ... or value is None:
                    return self.ffi.NULL
                keep.append(self.ffi.new(f"{SCALARS_C[kind]}*", value))
                return keep[-1]
            if value is ...:
                return slot.default if slot.has_default else 0
            if value is None:
                raise Unrepresentable(f"null for {slot.name}")
            return value
        if kind == "literal":
            if slot.nullable and value in (..., None):
                return getattr(self.lib, f"{upper}_NONE")
            if value is ...:
                return getattr(self.lib, f"{upper}_DEFAULT")
            if value in t.values:
                return getattr(self.lib, f"{upper}_{literal_member(value)}")
            if value is None:
                raise Unrepresentable(f"null for {slot.name}")
            return BAD_ENUM
        if kind == "union":
            choice = self.ffi.new(f"holder_{op.name}_{slot.name}*")
            literals = [v for a in t.alternatives if a.kind == "literal" for v in a.values]
            other = next(self.model.resolve(a) for a in t.alternatives if a.kind != "literal")
            member = snake(other.alias or "value")
            if value is ... or value is None:
                choice.kind = getattr(self.lib, f"{upper}_NONE")
            elif value in literals:
                choice.kind = getattr(self.lib, f"{upper}_{literal_member(value)}")
            else:
                choice.kind = getattr(self.lib, f"{upper}_{member.upper()}")
                setattr(choice, member, self.text(value, keep))
            keep.append(choice)
            return choice[0]
        if kind == "named":
            if value is ... or value is None:
                return self.ffi.NULL
            return self.record(self.model.instance(t, {}), value, keep)
        raise Unrepresentable(f"{slot.name}: {kind}")

    def record(self, instance: Instance, value: dict[str, Any], keep, into=None):
        """A record's C struct, filled in place when into is given."""
        record = into if into is not None else self.ffi.new(f"{instance.c_name}*")
        for field in self.model.slots(instance):
            setattr(record, field.name, self.field(field, value.get(field.name, ...), keep))
        if into is None:
            keep.append(record)
        return record

    def field(self, slot, value, keep):
        kind = slot.type.kind
        if kind == "named" or slot.alias in self.model.tagged:
            if value is ... or value is None:
                if slot.optional or slot.nullable:
                    return self.ffi.NULL
                raise Unrepresentable(f"no value for {slot.name}")
            if kind == "named":
                result = self.record(self.model.instance(slot.type, {}), value, keep)
            else:
                result = self.ffi.new(f"holder_{snake(slot.alias)}*")
                keep.append(result)
                discriminator = slot.type.discriminator
                for index, variant in enumerate(self.model.tagged[slot.alias], 1):
                    tag = self.model.records[variant.record].field(discriminator).type.values[0]
                    if value.get(discriminator) == tag:
                        result.tag = index
                        setattr(result.value, snake(variant.record), self.record(variant, value, keep))
                        break
                else:
                    result.tag = BAD_ENUM
            return result if slot.optional or slot.nullable else result[0]
        if slot.change:
            change = self.ffi.new("holder_string_change*")
            if value is ...:
                change.change = self.lib.HOLDER_KEEP
            elif value is None:
                change.change = self.lib.HOLDER_CLEAR
            else:
                change.change = self.lib.HOLDER_SET
                change.value = self.text(value, keep)
            keep.append(change)
            return change[0]
        if kind == "string":
            return self.text(value, keep)
        if kind == "literal":
            if value is ... and slot.has_default:
                return getattr(self.lib, f"holder_{snake(slot.enum)}_DEFAULT".upper())
            if value is ... or value is None:
                raise Unrepresentable(f"no value for {slot.name}")
            if value not in slot.type.values:
                return BAD_ENUM
            return getattr(self.lib, f"holder_{snake(slot.enum)}_{literal_member(value)}".upper())
        if kind in SCALARS_C and (slot.nullable or slot.optional):
            if value is ... or value is None:
                return self.ffi.NULL
            keep.append(self.ffi.new(f"{SCALARS_C[kind]}*", value))
            return keep[-1]
        if kind in SCALARS_C:
            if value is ... or value is None:
                raise Unrepresentable(f"no value for {slot.name}")
            return value
        if kind == "map":
            if value is ... or value is None:
                if slot.optional and value is ...:
                    return self.ffi.NULL
                raise Unrepresentable(f"no value for {slot.name}")
            name = map_c_name(slot.alias)
            entries = self.ffi.new(f"{name}_entry[]", max(len(value), 1))
            string_values = self.model.kind(slot.type.values) == "string"
            for i, (key, values) in enumerate(value.items()):
                entries[i].key = self.text(key, keep)
                if string_values:
                    entries[i].values = self.text(values, keep)
                else:
                    strings = self.ffi.new("const char*[]", max(len(values), 1))
                    for k, text in enumerate(values):
                        strings[k] = self.text(text, keep)
                    entries[i].values = {"items": strings, "count": len(values)}
                    keep.append(strings)
            mapped = self.ffi.new(f"{name}*", {"items": entries, "count": len(value)})
            keep += [entries, mapped]
            return mapped if slot.optional else mapped[0]
        if kind == "list" and self.model.kind(slot.type.items) == "string":
            if value is ... or value is None:
                raise Unrepresentable(f"no value for {slot.name}")
            strings = self.ffi.new("const char*[]", max(len(value), 1))
            for i, text in enumerate(value):
                strings[i] = self.text(text, keep)
            keep.append(strings)
            return {"items": strings, "count": len(value)}
        if kind == "list" and self.model.kind(slot.type.items) == "named":
            if value is ... or value is None:
                if slot.optional and value is ...:
                    return self.ffi.NULL
                raise Unrepresentable(f"no value for {slot.name}")
            item = self.model.instance(self.model.resolve(slot.type.items).type, {})
            items = self.ffi.new(f"{item.c_name}[]", max(len(value), 1))
            for i, element in enumerate(value):
                self.record(item, element, keep, into=items[i])
            listed = self.ffi.new(f"{item.c_name}_list*", {"items": items, "count": len(value)})
            keep += [items, listed]
            return listed if slot.optional else listed[0]
        raise Unrepresentable(f"{slot.name}: {kind} in an input record")

    def from_c(self, instance: Instance, struct) -> dict[str, Any]:
        out = {}
        for slot in self.model.slots(instance):
            value = getattr(struct, slot.name)
            kind = slot.type.kind
            if (kind in {"list", "map", "named"} or slot.alias in self.model.tagged) and (
                    slot.optional or slot.nullable) and value == self.ffi.NULL:
                if slot.nullable:
                    out[slot.name] = None
                continue
            if kind == "string" or (kind in SCALARS_C and (slot.nullable or slot.optional)):
                if value == self.ffi.NULL:
                    if slot.nullable:
                        out[slot.name] = None
                    continue
                value = self.ffi.string(value).decode() if kind == "string" else value[0]
            elif kind == "literal":
                # C's members count from 1, in the contract's order.
                value = slot.type.values[value - 1]
            elif kind == "list":
                value = self.from_c_list(slot.type.items, value)
            elif kind == "map":
                string_values = self.model.kind(slot.type.values) == "string"
                value = {self.ffi.string(value.items[i].key).decode():
                         (self.ffi.string(value.items[i].values).decode() if string_values
                          else self.from_c_list(ScalarType(kind="string"), value.items[i].values))
                         for i in range(value.count)}
            elif kind == "named":
                value = self.from_c(self.model.instance(slot.type, {}), value)
            elif slot.alias in self.model.tagged:
                variants = self.model.tagged[slot.alias]
                assert 1 <= value.tag <= len(variants)
                variant = variants[value.tag - 1]
                value = self.from_c(variant, getattr(value.value, snake(variant.record)))
            out[slot.name] = bool(value) if kind == "bool" else value
        return out

    def from_c_list(self, items, value) -> list[Any]:
        items = self.model.resolve(items).type
        if items.kind == "string":
            return [self.ffi.string(value.items[i]).decode() for i in range(value.count)]
        if items.kind in SCALARS_C:
            return [value.items[i] for i in range(value.count)]
        item = self.model.instance(items, {})
        return [self.from_c(item, value.items[i]) for i in range(value.count)]
