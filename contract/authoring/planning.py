"""Declarative discovery of planning fact records within a contract package."""

import inspect
import re
import sys
from functools import reduce
from operator import or_
from typing import Annotated, Literal, get_args, get_origin

from pydantic import Field

from .vocabulary import Record


class PlanningFact(Record):
    """A domain-owned planning fact with a stable identity."""

    kind: str
    value: object

    @classmethod
    def __pydantic_init_subclass__(cls, **kwargs):
        super().__pydantic_init_subclass__(**kwargs)
        if set(inspect.get_annotations(cls)) != {"kind", "value"} or set(cls.model_fields) != {"kind", "value"}:
            raise TypeError(f"{cls.__name__} must declare exactly two planning fact fields, kind and value")
        kind = cls.model_fields["kind"]
        if (get_origin(kind.annotation) is not Literal
                or not isinstance(kind.default, str) or get_args(kind.annotation) != (kind.default,)
                or not re.fullmatch(r"[a-z][a-z0-9_]*(?:\.[a-z][a-z0-9_]*)+", kind.default)
                or not cls.model_fields["value"].is_required()):
            raise TypeError(
                f"{cls.__name__} requires a namespaced string Literal kind with that default and a required value"
            )
        package = sys.modules[cls.__module__.split(".")[0]]
        registry = vars(package).setdefault("__planning_facts__", {})
        if kind.default in registry:
            raise ValueError(f"duplicate planning fact kind {kind.default!r}")
        registry[kind.default] = cls


class PlanningFacts:
    """Expand an annotated PlanningFact or string to this package's fact union or kind choices."""

    def __init__(self, package: str):
        self.package = package.split(".")[0]

    def expand(self, source):
        registry = vars(sys.modules[self.package]).get("__planning_facts__", {})
        if not registry:
            raise ValueError("declare planning fact modules before consuming their union")
        if source is str:
            return Literal[tuple(registry)]
        if source is not PlanningFact:
            raise TypeError("PlanningFacts annotates PlanningFact or str")
        records = tuple(registry.values())
        return Annotated[reduce(or_, records), Field(discriminator="kind")] if len(records) > 1 else records[0]

    def __get_pydantic_core_schema__(self, source, handler):
        return handler.generate_schema(self.expand(source))
