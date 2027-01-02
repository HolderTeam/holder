"""Resource authoring expands to the same declarations, IR and public outputs."""

import sys
import textwrap
from pathlib import Path

import pytest
from pydantic import ValidationError

from compiler.errors import ContractError
from compiler.pipeline import Compiler, ContractSource
from generators.core import render_core
from generators.core.types import CoreTypes
from generators.daemon.contract_json import generate_codec
from generators.daemon.contract_routes import generate_routes
from generators.daemon.openapi import document

CONTRACT = Path(__file__).resolve().parents[1]
IMPORTS = '''
from typing import Annotated
from authoring import MISSING, Field, Input, Record, Resource, ResourceField, Timestamp

type ThingId = Annotated[str, Field(min_length=1)]
"""The identity."""

type ProjectId = Annotated[str, Field(min_length=1)]
"""The owning project."""
'''
RESOURCE_MODELS = IMPORTS + '''
class Thing(Resource, collection="/projects/{project_id}/things", identity="thing_id"):
    """A thing."""

    thing_id: ThingId
    """Its identity."""
    project_id: ProjectId
    """Its project."""
    title: Annotated[str, ResourceField(input_type=Annotated[str, Field(min_length=1)],
                                      create=Input(), update=Input(doc="Replacement title."))]
    """Its title."""
    note: Annotated[str | None, ResourceField(create=Input(default=None), update=Input())]
    """Its note; null clears it."""
    created_at: Annotated[Timestamp, ResourceField(create=Input(default=MISSING, doc="Imported creation time."))]
    """When it was created."""
    computed: bool
    """Computed by the implementation."""

NewThing = Thing.create_record("NewThing", doc="A thing to create.")
ThingUpdate = Thing.update_record("ThingUpdate", doc="Changes to a thing.")
ThingKey = Thing.identity_record("ThingKey", doc="A deleted thing.", field_doc="The deleted identity.")
ThingList = Thing.list_record("ThingList", doc="Things and a cursor.", items="data", items_doc="The things.",
                             extra={"cursor": (str | None, Field(description="The next cursor."))})
'''
MANUAL_MODELS = IMPORTS + '''
class Thing(Record):
    """A thing."""

    thing_id: ThingId
    """Its identity."""
    project_id: ProjectId
    """Its project."""
    title: str
    """Its title."""
    note: str | None
    """Its note; null clears it."""
    created_at: Timestamp
    """When it was created."""
    computed: bool
    """Computed by the implementation."""

class NewThing(Record):
    """A thing to create."""

    title: Annotated[str, Field(min_length=1)]
    """Its title."""
    note: str | None = None
    """Its note; null clears it."""
    created_at: Timestamp | MISSING = MISSING
    """Imported creation time."""

class ThingUpdate(Record):
    """Changes to a thing."""

    title: Annotated[str, Field(min_length=1)] | MISSING = MISSING
    """Replacement title."""
    note: str | None | MISSING = MISSING
    """Its note; null clears it."""

class ThingKey(Record):
    """A deleted thing."""

    thing_id: ThingId
    """The deleted identity."""

class ThingList(Record):
    """Things and a cursor."""

    data: list[Thing]
    """The things."""
    cursor: str | None
    """The next cursor."""
'''
OPERATION_IMPORTS = '''
from typing import Annotated
from fastapi import Body, Path, Query
from authoring import Contract, Int32, Parameter
from .models import Thing, ThingId, ProjectId, NewThing, ThingUpdate, ThingKey, ThingList

def register(contract: Contract) -> None:
'''
RESOURCE_OPERATIONS = OPERATION_IMPORTS + '''
    contract.resource(Thing, "read", name="get_thing", doc="Get a thing.")
    contract.resource(Thing, "create", name="create_thing", doc="Create a thing.")
    contract.resource(Thing, "update", name="update_thing", doc="Update a thing.")
    contract.resource(Thing, "delete", name="delete_thing", doc="Delete a thing.", returns=ThingKey)
    contract.resource(Thing, "list", name="list_things", doc="List things.", returns=ThingList,
                      parameters=(Parameter("limit", Annotated[Int32, Query(ge=1)], default=3),))
    contract.resource(Thing, "list", name="list_things_local", doc="List locally.", core_only=True,
                      returns=ThingList)
    contract.resource(Thing, "read", name="get_thing_local", doc="Get locally.", core_only=True)
'''
MANUAL_OPERATIONS = OPERATION_IMPORTS + '''
    @contract.route("GET", "/projects/{project_id}/things/{thing_id}")
    def get_thing(project_id: Annotated[ProjectId, Path()], thing_id: Annotated[ThingId, Path()]) -> Thing:
        """Get a thing."""

    @contract.route("POST", "/projects/{project_id}/things", status=201)
    def create_thing(project_id: Annotated[ProjectId, Path()], request: Annotated[NewThing, Body()]) -> Thing:
        """Create a thing."""

    @contract.route("PATCH", "/projects/{project_id}/things/{thing_id}")
    def update_thing(project_id: Annotated[ProjectId, Path()], thing_id: Annotated[ThingId, Path()],
                     update: Annotated[ThingUpdate, Body()]) -> Thing:
        """Update a thing."""

    @contract.route("DELETE", "/projects/{project_id}/things/{thing_id}")
    def delete_thing(project_id: Annotated[ProjectId, Path()], thing_id: Annotated[ThingId, Path()]) -> ThingKey:
        """Delete a thing."""

    @contract.route("GET", "/projects/{project_id}/things")
    def list_things(project_id: Annotated[ProjectId, Path()], limit: Annotated[Int32, Query(ge=1)] = 3) -> ThingList:
        """List things."""

    @contract.core_operation()
    def list_things_local(project_id: ProjectId) -> ThingList:
        """List locally."""

    @contract.core_operation()
    def get_thing_local(project_id: ProjectId, thing_id: ThingId) -> Thing:
        """Get locally."""
'''


def compile_package(root, models=RESOURCE_MODELS, operations=RESOURCE_OPERATIONS):
    package = root / "resource_example"
    package.mkdir(parents=True)
    (package / "__init__.py").write_text("")
    (package / "models.py").write_text(textwrap.dedent(models))
    (package / "operations.py").write_text(textwrap.dedent(operations))
    (package / "app.py").write_text('''
from authoring import Contract
from .operations import register
contract = Contract()
register(contract)
''')
    return Compiler().compile(ContractSource(root, package.name))


def test_resource_sugar_adds_roles_and_preserves_generated_interfaces(tmp_path):
    before = compile_package(tmp_path / "before", MANUAL_MODELS, MANUAL_OPERATIONS)
    after = compile_package(tmp_path / "after")
    expanded = after.model_dump(exclude_unset=True)
    roles = {}
    for operation in expanded["operations"]:
        if (resource := operation.pop("resource_operation", None)) is not None:
            assert (resource["resource"], resource["identity"], resource["trait"]) == ("Thing", "thing_id", "standard")
            assert "parent" not in resource
            roles[operation["name"]] = resource["role"]
    assert roles == {
        "get_thing": "read", "create_thing": "create", "update_thing": "update", "delete_thing": "delete",
        "list_things": "list",
    }
    assert expanded == before.model_dump(exclude_unset=True)
    assert render_core(after) == render_core(before)
    assert generate_codec(CoreTypes(after), "Contract.h") == generate_codec(CoreTypes(before), "Contract.h")
    assert generate_routes(after, "ContractJson.h") == generate_routes(before, "ContractJson.h")
    assert document(after) == document(before)


@pytest.mark.parametrize("write_response", [None, "ThingList"])
def test_device_setting_expands_to_the_same_daemon_routes(tmp_path, write_response):
    manual = OPERATION_IMPORTS + f'''
    @contract.route("GET", "/settings", core=False, raw_media_type="application/json")
    def read_settings() -> Thing:
        """Read settings."""

    @contract.route("PUT", "/settings", core=False, raw_media_type="application/json")
    def write_settings(request: Annotated[NewThing, Body()]) -> {write_response or "Thing"}:
        """Write settings."""
'''
    override = f"        write_response={write_response},\n" if write_response else ""
    pair = OPERATION_IMPORTS + f'''
    contract.device_setting(
        "/settings",
        read_name="read_settings", read_response=Thing, read_doc="Read settings.",
        write_name="write_settings", write_request=NewThing, write_doc="Write settings.",
{override}    )
'''
    before = compile_package(tmp_path / "before", operations=manual)
    after = compile_package(tmp_path / "after", operations=pair)
    assert after.model_dump(exclude_unset=True) == before.model_dump(exclude_unset=True)


def test_standard_project_authority_defaults_and_overrides(tmp_path):
    models = RESOURCE_MODELS.replace('identity="thing_id"', 'identity="thing_id", project_authority=True')
    operations = RESOURCE_OPERATIONS.replace(
        'contract.resource(Thing, "update",', 'contract.resource(Thing, "update", authority=ProjectAuthority("full"),',
    ).replace("from authoring import ", "from authoring import ProjectAuthority, ", 1)
    result = compile_package(tmp_path, models=models, operations=operations)

    assert result.operation("get_thing").authority.access == "read"
    assert result.operation("list_things").authority.access == "read"
    assert result.operation("create_thing").authority.access == "write"
    assert result.operation("update_thing").authority.access == "full"
    assert result.operation("delete_thing").authority is None
    assert result.operation("get_thing_local").authority is None


def test_standard_project_authority_requires_a_project_scope(tmp_path):
    models = RESOURCE_MODELS.replace(
        'collection="/projects/{project_id}/things", identity="thing_id"',
        'collection="/things", identity="thing_id", project_authority=True',
    )
    with pytest.raises(ContractError, match="project authority requires a project_id collection scope"):
        compile_package(tmp_path, models=models)


CHILD_RESOURCE = '''
class Child(Resource, parent=Thing, collection="children", identity="child_id"):
    """A child of a thing."""

    child_id: str
    """The child's identity."""
    thing_id: ThingId
    """The parent thing."""
    project_id: ProjectId
    """The project that owns the parent."""
'''


def test_child_resource_derives_its_path_and_scopes_from_parent(tmp_path):
    operations = RESOURCE_OPERATIONS.replace("from .models import ", "from .models import Child, ", 1)
    operations += '    contract.resource(Child, "list", name="list_children", doc="List children.")\n'
    result = compile_package(tmp_path, models=RESOURCE_MODELS + CHILD_RESOURCE, operations=operations)
    binding = next(binding for binding in result.http if binding.operation == "list_children")
    assert binding.path == "/projects/{project_id}/things/{thing_id}/children"
    assert binding.path_parameters == ["project_id", "thing_id"]
    parent = result.operation("list_children").resource_operation.parent
    assert (parent.resource, parent.identity, parent.collection_parameters) == ("Thing", "thing_id", ("project_id",))


def test_nested_parent_keeps_ancestor_parameters_in_route_order(tmp_path):
    models = RESOURCE_MODELS + CHILD_RESOURCE + '''
class Grandchild(Child, parent=Child, collection="details", identity="detail_id"):
    """A detail owned by a child."""

    detail_id: str
    """The detail's identity."""
'''
    operations = RESOURCE_OPERATIONS.replace("from .models import ", "from .models import Grandchild, ", 1)
    operations += '    contract.resource(Grandchild, "list", name="list_details", doc="List details.")\n'
    result = compile_package(tmp_path, models=models, operations=operations)
    parent = result.operation("list_details").resource_operation.parent
    assert (parent.resource, parent.identity) == ("Child", "child_id")
    assert parent.collection_parameters == ("project_id", "thing_id")
    binding = next(binding for binding in result.http if binding.operation == "list_details")
    assert binding.path_parameters == ["project_id", "thing_id", "child_id"]


@pytest.mark.parametrize(("old", "new", "message"), [
    ("parent=Thing", "parent=Record", "parent must be a Resource with a collection and identity"),
    ('collection="children"', 'collection="/children"', "a child collection must be a single path segment"),
    ("thing_id: ThingId", "other_id: ThingId", "collection scopes must name non-identity resource fields"),
])
def test_child_resource_requires_parent_placement_and_scope_fields(tmp_path, old, new, message):
    with pytest.raises(ContractError, match=message):
        compile_package(tmp_path, models=RESOURCE_MODELS + CHILD_RESOURCE.replace(old, new))


def test_input_constraints_defaults_and_omit_versus_null(tmp_path):
    compile_package(tmp_path)
    module = sys.modules["resource_example.models"]
    assert module.NewThing(title="New").model_dump() == {"title": "New", "note": None}
    assert module.ThingUpdate().model_dump() == {}
    assert module.ThingUpdate(note=None).model_dump() == {"note": None}
    assert module.ThingUpdate(title="Changed").model_dump() == {"title": "Changed"}
    assert module.NewThing(title="New", created_at=0).created_at == 0
    for model, values in [(module.NewThing, {}), (module.NewThing, {"title": ""}),
                          (module.ThingUpdate, {"title": None}), (module.ThingUpdate, {"title": ""}),
                          (module.ThingUpdate, {"computed": True}), (module.ThingUpdate, {"created_at": 0})]:
        with pytest.raises(ValidationError):
            model(**values)


def test_real_card_and_location_inputs_preserve_existing_semantics():
    Compiler().compile(ContractSource(CONTRACT, "interface"))
    cards = sys.modules["interface.cards.models"]
    locations = sys.modules["interface.locations.models"]
    assert cards.CardUpdate().model_dump() == {"overwrite": False}
    assert cards.CardUpdate(parent_card_id=None).model_dump() == {"parent_card_id": None, "overwrite": False}
    assert cards.NewCard(title="Card").model_dump() == {
        "title": "Card", "content": "", "parent_card_id": None, "written_by_ai": False,
        "card_type": "plain",
    }
    assert locations.NewStorageLocation(project_id="p", name="Assets", provider="local_directory",
                                        location_id="").location_id == ""
    assert locations.StorageLocationUpdate(configuration={}).model_dump() == {"configuration": {}}
    for model, values in [(cards.CardUpdate, {"content": None}), (cards.NewCard, {"title": ""}),
                          (cards.CardUpdate, {"tags": []}), (locations.StorageLocationUpdate, {"name": None}),
                          (locations.StorageLocationUpdate, {"configuration": None}),
                          (locations.StorageLocationUpdate, {"provider": "local_directory"}),
                          (locations.StorageLocationUpdate, {"bound": True})]:
        with pytest.raises(ValidationError):
            model(**values)


@pytest.mark.parametrize("old, new, message", [
    ('identity="thing_id"', 'identity="missing"', "identity must name a resource field"),
    ('/projects/{project_id}/things', '/projects/{missing}/things', "collection scopes must name"),
    ('/projects/{project_id}/things', 'things', "collection must be an absolute route path"),
    ('create=Input()', 'create=True', "Thing.title: create must be an Input"),
    ('update=Input()', 'update=Input(default=None)', "updates omit to keep"),
    ('ResourceField(create=Input(default=None), update=Input())',
     'ResourceField(create=Input()), ResourceField(update=Input())', "only one ResourceField"),
    ('doc="A thing to create.")', 'doc="A thing to create.", fields=("title",))', "each selected field exactly once"),
    ('"NewThing", doc=', '"WrongName", doc=', "must declare its exported name"),
    ('items="data"', 'items="cursor"', "list metadata duplicates"),
    ('update=Input(doc="Replacement title.")', 'update=Input(doc="")', "ThingUpdate.title has no documentation"),
])
def test_resource_declaration_diagnostics(tmp_path, old, new, message):
    assert old in RESOURCE_MODELS
    with pytest.raises(ContractError, match=message) as caught:
        compile_package(tmp_path, RESOURCE_MODELS.replace(old, new))
    assert "resource_example/models.py:" in str(caught.value)


@pytest.mark.parametrize("old, new, message", [
    ('Thing, "read"', 'Thing, "explode"', "unknown standard operation"),
    ('Thing, "delete"', 'Thing, "trash"', "trash requires a Trashable resource"),
    ('Thing, "read"', 'Thing, "restore"', "restore requires a Trashable resource"),
    ('Thing, "read"', 'Thing, "breadcrumbs"', "breadcrumbs requires a Tree resource"),
    ('Thing, "read"', 'Thing, "move"', "move requires a Tree resource"),
    ('Thing, "read"', 'Thing, "read", body="body"', "read has no input body"),
    ('Thing, "read"', 'Thing, "read", parameters=(Parameter("project_id", str),)', "duplicate operation parameter"),
    ('Thing, "read"', 'NewThing, "read"', "requires a Resource record"),
    ('name="get_thing"', 'name="class"', "standard operation name must be a Python identifier"),
    ('Thing, "read"', 'Thing, "read", parameters=("project_id",)', "must be Parameter declarations"),
])
def test_standard_operation_diagnostics(tmp_path, old, new, message):
    with pytest.raises(ContractError, match=message) as caught:
        compile_package(tmp_path, operations=RESOURCE_OPERATIONS.replace(old, new))
    assert "resource_example/app.py:" in str(caught.value)


TYPED_MODELS = RESOURCE_MODELS.replace("Resource, collection", "Resource, Editable, Listed, Trashable, collection").replace(
    "from authoring import ", "from authoring import Editable, Listed, Trashable, ", 1)
TYPE_IMPORTS = OPERATION_IMPORTS.replace(
    "from authoring import ", "from authoring import Editable, Listed, Tree, Trashable, ", 1)
TYPES = '''
    contract.resource_type(Thing, None, doc="An ordinary thing.", traits=(Editable, Listed), without={})
    contract.resource_type(Thing, "found", doc="A thing that was found.", traits=(Listed,),
                           without={Editable: "It is as it was found."})
'''


def test_resource_types_name_every_trait(tmp_path):
    result = compile_package(tmp_path, TYPED_MODELS, TYPE_IMPORTS + TYPES)
    assert [(view.name, view.traits, view.without) for view in result.resource_types] == [
        (None, ("Trashable", "Editable", "Listed"), {}),
        ("found", ("Trashable", "Listed"), {"Editable": "It is as it was found."}),
    ]


@pytest.mark.parametrize("old, new, message", [
    ("without={}", "without={Tree: 'No.'}", "every type is Tree"),
    ("traits=(Editable, Listed)", "traits=(Editable,)", "must say whether it is Listed"),
    ("traits=(Editable, Listed)", "traits=(Editable, Listed, Listed)", "a trait is named twice"),
    ("traits=(Listed,)", "traits=(Listed, Editable)", "a trait is named twice"),
    ('"It is as it was found."', '" "', "say why it is not Editable"),
    ('"found"', "None", "is already declared"),
    ('"found"', '"Found thing"', "lower-case letters"),
    ('doc="An ordinary thing."', 'doc=""', "has no documentation"),
    ("(Thing, None", "(ProjectId, None", "requires a Resource record"),
])
def test_resource_type_diagnostics(tmp_path, old, new, message):
    with pytest.raises(ContractError, match=message):
        compile_package(tmp_path, TYPED_MODELS, TYPE_IMPORTS + TYPES.replace(old, new))


def test_a_type_only_names_its_resources_traits(tmp_path):
    models = TYPED_MODELS.replace("Resource, Editable, Listed,", "Resource, Editable,")
    with pytest.raises(ContractError, match="Listed is not a trait of Thing"):
        compile_package(tmp_path, models, TYPE_IMPORTS + TYPES)
