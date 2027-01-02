"""Pydantic and FastAPI vocabulary for declaring Holder's contract."""

try:
    from pydantic import MISSING, Field, JsonValue, SecretStr
except ImportError:
    from pydantic import Field, JsonValue, SecretStr
    from pydantic_core import MISSING

from .linking import Linkable
from .planning import PlanningFact, PlanningFacts
from .resources import Input, Parameter, Resource, ResourceField, Trashable, Tree
from .routes import Contract, McpTool, ProjectAuthority
from .searching import Searchable
from .types import Editable, Listed, Prompted, Runnable, Taggable
from .versioning import Versioned
from .vocabulary import (
    Bytes,
    Float64,
    HolderError,
    Int32,
    Int64,
    OpenRecord,
    Record,
    Stream,
    Timestamp,
    host_interface,
)

__all__ = [
    "MISSING",
    "Bytes",
    "Contract",
    "Editable",
    "Field",
    "Float64",
    "HolderError",
    "Input",
    "Int32",
    "Int64",
    "JsonValue",
    "Linkable",
    "Listed",
    "McpTool",
    "OpenRecord",
    "Parameter",
    "PlanningFact",
    "PlanningFacts",
    "ProjectAuthority",
    "Prompted",
    "Runnable",
    "Record",
    "Resource",
    "ResourceField",
    "Searchable",
    "SecretStr",
    "Stream",
    "Taggable",
    "Timestamp",
    "Trashable",
    "Tree",
    "Versioned",
    "host_interface",
]
