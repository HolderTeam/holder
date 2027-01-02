"""Declare the types of a resource, each a named set of the resource's traits."""

from __future__ import annotations

import re
from dataclasses import dataclass

from .linking import Linkable
from .resources import Resource, Trashable, Tree
from .searching import Searchable
from .versioning import Versioned


class Editable:
    """Apps open it in the editor, and the Assistant can propose changes to it. Others are read-only by habit:
    the ordinary update still works on them."""


class Listed:
    """It shows in the main views of its kind: whole-project lists, counts and recent changes. Others are found through
    what they belong to, a tag or date someone gave them, or by searching."""


class Taggable:
    """Tags written in its text count as its own."""


class Prompted:
    """It keeps the prompt that produced it, what answered, and how that ended."""


class Runnable:
    """The code in its text is a program a person can run, once they have allowed it on their computer."""


OPERATION_TRAITS = (Versioned, Searchable, Linkable, Trashable, Tree)
"""Traits that give the resource operations. Every type shares the routes, so every type has them."""
TYPE_TRAITS = (Editable, Listed, Taggable, Prompted, Runnable)
"""Traits a type can have or leave out."""


@dataclass(frozen=True)
class ResourceType:
    """One type of a resource. A None name is the ordinary one, which its file doesn't mark."""

    resource: str
    name: str | None
    doc: str
    traits: tuple[str, ...]
    without: tuple[tuple[str, str], ...]
    """The traits it leaves out, each with the reason."""


def register_resource_type(
    contract, resource: type[Resource], name: str | None, *, doc: str, traits: tuple[type, ...],
    without: dict[type, str],
) -> None:
    """Every type has the traits that give the resource its operations. It names each of the others, as one it has or
    one it leaves out, so a new trait can't be forgotten for a type."""
    if not isinstance(resource, type) or not issubclass(resource, Resource):
        raise TypeError("a resource type requires a Resource record")
    label = f"{resource.__name__} type {name or '(ordinary)'}"
    if name is not None and not re.fullmatch(r"[a-z][a-z0-9_]*", name):
        raise ValueError(f"{label}: a type name is lower-case letters, digits and _")
    if any(existing.resource == resource.__name__ and existing.name == name for existing in contract.resource_types):
        raise ValueError(f"{label} is already declared")
    if not doc.strip():
        raise ValueError(f"{label} has no documentation")
    declared = [trait for trait in TYPE_TRAITS if issubclass(resource, trait)]
    chosen = [*traits, *without]
    if len(chosen) != len(set(chosen)):
        raise ValueError(f"{label}: a trait is named twice")
    for trait in chosen:
        if trait in OPERATION_TRAITS:
            raise ValueError(f"{label}: every type is {trait.__name__}, as they share its operations")
        if trait not in declared:
            raise ValueError(f"{label}: {trait.__name__} is not a trait of {resource.__name__}")
    for trait in declared:
        if trait not in chosen:
            raise ValueError(f"{label} must say whether it is {trait.__name__}")
    for trait, reason in without.items():
        if not reason.strip():
            raise ValueError(f"{label}: say why it is not {trait.__name__}")
    contract.resource_types.append(ResourceType(
        resource=resource.__name__, name=name, doc=" ".join(doc.split()),
        traits=tuple(trait.__name__ for trait in (*OPERATION_TRAITS, *declared)
                     if trait in traits or (trait in OPERATION_TRAITS and issubclass(resource, trait))),
        without=tuple((trait.__name__, without[trait]) for trait in declared if trait in without),
    ))
