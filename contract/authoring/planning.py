"""Declarative discovery of planning fact records within a contract package."""

import re
import sys
from functools import reduce
from operator import or_
from typing import Annotated, Literal, get_args, get_origin

from pydantic import Field

from .vocabulary import Record


def planning_fact(cls):
    """Register a domain-owned Record with one stable kind and one value."""
    kind = getattr(cls, "model_fields", {}).get("kind")
    if (not issubclass(cls, Record) or set(cls.model_fields) != {"kind", "value"}
            or kind is None or get_origin(kind.annotation) is not Literal
            or len(get_args(kind.annotation)) != 1
            or not isinstance(kind.default, str) or get_args(kind.annotation) != (kind.default,)
            or not re.fullmatch(r"[a-z][a-z0-9_]*(?:\.[a-z][a-z0-9_]*)+", kind.default)
            or not cls.model_fields["value"].is_required()):
        raise TypeError("a planning fact requires a namespaced string Literal kind with that default and a required value")
    package = sys.modules[cls.__module__.split(".")[0]]
    registry = vars(package).setdefault("__planning_facts__", {})
    if kind.default in registry:
        raise ValueError(f"duplicate planning fact kind {kind.default!r}")
    registry[kind.default] = cls
    cls.__planning_fact__ = True
    return cls


class PlanningFacts:
    """Expand an annotated Record or string to this package's fact union or kind choices."""

    def __init__(self, package: str):
        self.package = package.split(".")[0]

    def expand(self, source):
        registry = vars(sys.modules[self.package]).get("__planning_facts__", {})
        if not registry:
            raise ValueError("declare planning fact modules before consuming their union")
        if source is str:
            return Literal[tuple(registry)]
        if source is not Record:
            raise TypeError("PlanningFacts annotates Record or str")
        records = tuple(registry.values())
        return Annotated[reduce(or_, records), Field(discriminator="kind")] if len(records) > 1 else records[0]

    def __get_pydantic_core_schema__(self, source, handler):
        return handler.generate_schema(self.expand(source))
