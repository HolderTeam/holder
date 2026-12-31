"""Regenerate the low-level package from the checked-in daemon contract."""

import argparse
import importlib.metadata
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCHEMA = ROOT.parent / "api/openapi.yaml"
TARGET = ROOT / "src/holder/generated"
ADAPTER_SPEC = ROOT / "openapi/workspace-adapters.json"
ADAPTER_TARGET = TARGET.with_name("_workspace_adapters.py")
VERSIONS = {"ruff": "0.16.10"}
# A fork of openapi-python-client that reads OpenAPI 3.2 and streams event-stream and binary
# responses, pinned by commit in requirements-generator.txt until the changes are accepted upstream.
GENERATOR_REPOSITORY = "https://github.com/zeth/openapi-python-client"
GENERATOR_COMMIT = "e0abac2ad9c0df67197ef7401504cb21aab7c1af"


def files(directory: Path) -> dict[str, bytes]:
    return {
        str(path.relative_to(directory)): path.read_bytes()
        for path in directory.rglob("*")
        if path.is_file() and "__pycache__" not in path.parts
    }


def installed_generator_commit() -> str | None:
    """The commit of the installed openapi-python-client, if it was installed from Git"""
    try:
        direct_url = importlib.metadata.distribution("openapi-python-client").read_text(
            "direct_url.json"
        )
    except importlib.metadata.PackageNotFoundError:
        return None
    if not direct_url:
        return None
    return json.loads(direct_url).get("vcs_info", {}).get("commit_id")


def preserve_translation_preview_positional_order(output: Path) -> None:
    """Keep the existing positional language order when the source becomes optional."""
    path = output / "models" / "translation_preview_request.py"
    source = path.read_text(encoding="utf-8")
    decorator = "@_attrs_define\nclass TranslationPreviewRequest:"
    fields = "    target_language: str\n    source_language: None | str | Unset = UNSET\n"
    anchor = fields + "\n    def to_dict("
    if source.count(decorator) != 1 or source.count(anchor) != 1:
        raise ValueError("Unexpected generated TranslationPreviewRequest layout")
    compatibility = '''
    __match_args__ = ("extraction_id", "source_language", "target_language")

    def __init__(
        self,
        extraction_id: str,
        source_language: None | str | Unset = UNSET,
        target_language: str | Unset = UNSET,
    ) -> None:
        if isinstance(target_language, Unset):
            raise TypeError("TranslationPreviewRequest requires target_language")
        self.__attrs_init__(
            extraction_id=extraction_id,
            target_language=target_language,
            source_language=source_language,
        )
'''
    source = source.replace(
        decorator, "@_attrs_define(init=False, match_args=False)\nclass TranslationPreviewRequest:"
    )
    path.write_text(
        source.replace(anchor, fields + compatibility + "\n    def to_dict("),
        encoding="utf-8",
    )


def workspace_adapter_source(schema: Path, config_path: Path, output: Path) -> str:
    """Use the HTTP generator's parsed names and verify they match its output."""
    from openapi_python_client.config import Config, ConfigFile, MetaType
    from openapi_python_client.parser import GeneratorData
    from openapi_python_client.parser.bodies import BodyType
    from openapi_python_client.parser.errors import GeneratorError
    from openapi_python_client.parser.properties import (
        EnumProperty,
        ListProperty,
        ModelProperty,
        UnionProperty,
    )
    from openapi_python_client.strings import PythonIdentifier
    from ruamel.yaml import YAML

    config = Config.from_sources(
        ConfigFile.load_from_path(config_path), MetaType.NONE, schema, "utf-8", False, output
    )
    parsed = GeneratorData.from_dict(YAML(typ="safe").load(schema), config=config)
    if isinstance(parsed, GeneratorError):
        raise TypeError(f"Cannot read Python HTTP bindings: {parsed}")

    def model_import(model, alias):
        name = model.name if model.name == alias else f"{model.name} as {alias}"
        return f"from .generated.models.{model.module_name} import {name}"

    def enum_import(properties, operation, parameter, values, alias):
        prop = next(
            (item for item in properties if item.name.get_untrusted_value() == parameter),
            None,
        )
        if isinstance(prop, UnionProperty):
            (prop,) = (member for member in prop.inner_properties if isinstance(member, EnumProperty))
        if not isinstance(prop, EnumProperty) or set(prop.values.values()) != set(values):
            raise TypeError(f"{operation}: expected the generated {parameter} enum")
        model = prop.class_info
        if not (output / "models" / f"{model.module_name}.py").is_file():
            raise ValueError(f"{operation}: generated {parameter} enum is missing")
        return model_import(model, alias)

    def request_model(endpoint, operation):
        bodies = [body.prop for body in endpoint.bodies if body.body_type == BodyType.JSON]
        if len(bodies) != 1 or not isinstance(bodies[0], ModelProperty):
            raise TypeError(f"{operation}: expected a generated JSON request model")
        (body,) = bodies
        if not (output / "models" / f"{body.class_info.module_name}.py").is_file():
            raise ValueError(f"{operation}: generated request model is missing")
        return body

    imports = []
    adapters = []
    body_aliases = {
        "card_create": "CardCreateBody",
        "card_update": "CardUpdateBody",
        "card_milestone_create": "MilestoneCreateBody",
        "card_milestone_update": "MilestoneUpdateBody",
        "resource_create": "ResourceCreateBody",
        "resource_update": "ResourceUpdateBody",
        "storage_location_create": "StorageLocationCreateBody",
        "storage_location_update": "StorageLocationUpdateBody",
    }
    for role, spec in json.loads(ADAPTER_SPEC.read_text()).items():
        operation = spec["operation"]
        matches = [
            (tag, endpoint)
            for tag, collection in parsed.endpoint_collections_by_tag.items()
            for endpoint in collection.endpoints
            if endpoint.method == spec["method"].lower()
            and endpoint.path.get_untrusted_value() == spec["path"]
        ]
        if len(matches) != 1:
            raise ValueError(f"{operation}: expected one generated HTTP endpoint")
        [(tag, endpoint)] = matches
        status = spec["status"]
        response = next(
            (item.prop for item in endpoint.responses if item.status_code.range == (status, status)),
            None,
        )
        if not isinstance(response, ModelProperty):
            raise TypeError(f"{operation}: expected a generated response model")
        data = next(
            (prop for prop in response.required_properties or () if prop.python_name == "data"),
            None,
        )
        returns_list = spec.get("returns_list", False)
        return_envelope = spec.get("return_envelope", False)
        native_binding = not spec.get("daemon_only", False)
        native_response = native_binding and spec.get("native_response", True)
        if returns_list:
            if not isinstance(data, ListProperty):
                raise TypeError(f"{operation}: expected a generated response data list")
            data = data.inner_property
        if not isinstance(data, ModelProperty):
            raise TypeError(f"{operation}: expected a generated response data model")

        module = PythonIdentifier(endpoint.name, config.field_prefix)
        result, envelope = data.class_info, response.class_info
        paths = (
            output / "api" / tag / f"{module}.py",
            output / "models" / f"{result.module_name}.py",
            output / "models" / f"{envelope.module_name}.py",
        )
        if not all(path.is_file() for path in paths):
            raise ValueError(f"{operation}: expected HTTP generator output is missing")
        history_role = role in {"snapshot", "list", "compare"}
        prefix = f"CARD_{role.upper()}" if history_role else role.upper()
        route = f"{prefix.lower()}_route"
        write = spec["method"] != "GET"
        action = "write" if write else "read"
        function = f"{action}_card_history_{role}" if history_role else f"{action}_{role}"
        result_type = f"list[{result.name}]" if returns_list else result.name
        if return_envelope:
            result_type = envelope.name
        path_parameters = spec.get("path_parameters", ["project_id", spec["identity"]])
        target_parameters = ", ".join(f"{parameter}: str" for parameter in path_parameters)
        target_arguments = ", ".join(path_parameters)
        imports.append(f"from .generated.api.{tag} import {module} as {route}")
        if native_response or return_envelope:
            imports.append(f"from .generated.models.{envelope.module_name} import {envelope.name}")
        if not return_envelope:
            imports.append(f"from .generated.models.{result.module_name} import {result.name}")
        if role in {"snapshot", "card_history_restore", "resource_history_snapshot", "resource_history_restore"}:
            parameters, arguments = "oid: str", "oid=oid"
        elif role in {"list", "resource_history_list"}:
            parameters = f'*, limit: int = {spec["limit"]}, cursor: str | None = None'
            arguments = "limit=limit, cursor=cursor"
        elif role == "project_history":
            imports.extend((
                "from ._workspace_contract import HistoryObjectKind",
                enum_import(endpoint.query_parameters, operation, "kind", spec["kinds"], "HttpHistoryObjectKind"),
            ))
            adapters.append(f'PROJECT_HISTORY_LIMIT = {spec["limit"]}\n')
            parameters = "*, limit: int = PROJECT_HISTORY_LIMIT, cursor: str | None = None, kind: HistoryObjectKind | None = None"
            arguments = "limit=limit, cursor=cursor, kind=None if kind is None else HttpHistoryObjectKind(kind)"
        elif "query_parameters" in spec:
            query = spec["query_parameters"]
            names = [item["name"] for item in query]
            if {prop.python_name for prop in endpoint.query_parameters} != set(names):
                raise TypeError(f"{operation}: generated HTTP query parameters differ from the contract")
            parameters = "*, " + ", ".join(
                f'{item["name"]}: {item["type"]}'
                + (f' = {item["default"]!r}' if "default" in item else "")
                for item in query
            )
            arguments = ", ".join(f"{name}={name}" for name in names)
        elif role == "compare":
            imports.append(
                enum_import(endpoint.query_parameters, operation, "mode", spec["modes"], "HttpCompareMode")
            )
            modes = ", ".join(json.dumps(value) for value in spec["modes"])
            parameters = (
                "to_oid: str, *, from_oid: str | None = None, "
                f'mode: Literal[{modes}] = {json.dumps(spec["mode_default"])}'
            )
            arguments = "to_oid=to_oid, from_oid=from_oid, mode=HttpCompareMode(mode)"
        elif role in {"card_links", "card_backlinks", "resource_backlinks", "ai_message_backlinks"}:
            parameters = "*, include_deleted: bool = False"
            arguments = "include_deleted=include_deleted"
            if "scopes" in spec:
                imports.append(
                    enum_import(endpoint.query_parameters, operation, "scope", spec["scopes"], "CardBacklinkScope")
                )
                parameters = f'*, scope: str = {json.dumps(spec["scope_default"])}, include_deleted: bool = False'
                arguments = f"scope=CardBacklinkScope(scope), {arguments}"
            if "include_deleted_values" in spec:
                imports.append(enum_import(
                    endpoint.query_parameters, operation, "include_deleted",
                    spec["include_deleted_values"], "MessageBacklinkIncludeDeleted",
                ))
                arguments = "include_deleted=MessageBacklinkIncludeDeleted(int(include_deleted))"
        elif role == "card_link_add":
            body = request_model(endpoint, operation)
            imports.extend((
                "from ._workspace_contract import NewLink as NewLinkRecord",
                model_import(body.class_info, "CardLinkBody"),
                enum_import(body.required_properties or (), operation, "target_type", spec["target_types"], "CardLinkTarget"),
            ))
            adapters.append('''
def build_card_link_body(link: NewLinkRecord) -> CardLinkBody:
    return CardLinkBody(**{**link, "target_type": CardLinkTarget(link["target_type"])})
''')
            parameters = "body: CardLinkBody"
            arguments = "body=body"
        elif role == "card_link_remove":
            imports.append(
                enum_import(endpoint.query_parameters, operation, "target_type", spec["target_types"], "CardLinkQueryTarget")
            )
            parameters = 'target_type: str, target_id: str, *, kind: str = "ref", target_project_id: str | None = None'
            arguments = (
                "target_type=CardLinkQueryTarget(target_type), target_id=target_id, "
                "kind=kind, target_project_id=target_project_id"
            )
        elif role in {
            "card", "card_breadcrumbs", "card_restore", "card_milestones", "card_milestone_delete",
            "resource", "resources", "resource_delete",
            "storage_location", "storage_location_delete",
            "project_tags", "card_tag_add", "card_tag_remove", "card_attachments", "card_attach", "card_detach",
        }:
            parameters = arguments = ""
        elif role == "card_move":
            body = request_model(endpoint, operation)
            imports.extend((
                "from ._workspace_contract import CardMove as CardMoveRecord",
                model_import(body.class_info, "CardMoveBody"),
                enum_import(body.required_properties or (), operation, "intent", spec["intents"], "CardMoveIntent"),
            ))
            adapters.append('''
def build_card_move_body(move: CardMoveRecord) -> CardMoveBody:
    return CardMoveBody(**{**move, "intent": CardMoveIntent(move["intent"])})
''')
            parameters = "body: CardMoveBody"
            arguments = "body=body"
        elif role in {"card_search", "resource_search"}:
            target_parameters = "project_id: str, q: str"
            target_arguments = "project_id=project_id, q=q"
            parameters = f'*, limit: int = {spec["limit"]}, offset: int = {spec["offset"]}'
            arguments = "limit=limit, offset=offset"
        elif role == "card_page":
            imports.append(
                enum_import(endpoint.query_parameters, operation, "order", spec["order_values"], "CardPageOrder")
            )
            imports.append(
                enum_import(
                    endpoint.query_parameters, operation, "card_type", spec["card_type_values"], "CardPageType"
                )
            )
            parameters = (
                "*, parent: str | None = None, tag: str | None = None, "
                f'order: str = {json.dumps(spec["order_default"])}, limit: int = {spec["limit"]}, '
                "cursor: str | None = None, include_content: bool = False, include_child_count: bool = False, "
                "card_type: str | None = None"
            )
            arguments = (
                "parent=parent, tag=tag, order=CardPageOrder(order), limit=limit, cursor=cursor, "
                "include_content=include_content, include_child_count=include_child_count, "
                "card_type=None if card_type is None else CardPageType(card_type)"
            )
        elif role == "card_trash":
            imports.append(
                enum_import(endpoint.query_parameters, operation, "children", spec["policies"], "CardTrashChildren")
            )
            parameters = f'*, children: str = {json.dumps(spec["policy_default"])}'
            arguments = "children=CardTrashChildren(children)"
        elif role in body_aliases:
            body = request_model(endpoint, operation)
            alias = body_aliases[role]
            imports.append(model_import(body.class_info, alias))
            parameters = f"body: {alias}"
            arguments = "body=body"
        elif role == "storage_locations":
            target_parameters = "project_id: str"
            target_arguments = "project_id=project_id, return_envelope=True"
            parameters = arguments = ""
        else:
            raise ValueError(f"{operation}: unsupported workspace adapter role {role!r}")
        if write:
            arguments = ", ".join(filter(None, (arguments, "write=True")))
        signature = ", ".join(filter(None, ("call: Callable[..., Any]", target_parameters, parameters)))
        call_arguments = ", ".join(filter(None, (route, target_arguments, arguments)))
        if native_binding:
            constants = [f'{prefix}_OPERATION = "{operation}"']
            if native_response:
                constants.append(f"{prefix}_NATIVE = ({prefix}_OPERATION, {envelope.name})")
            adapters.append("\n" + "\n".join(constants) + "\n")
        adapters.append(f'''
def {function}(
    {signature}
) -> {result_type}:
    return call({call_arguments})
''')

    return "\n".join([
        '"""Generated by python/scripts/generate.py. Do not edit."""',
        "",
        "from collections.abc import Callable",
        "from typing import Any, Literal",
        "",
        *dict.fromkeys(imports),
        *adapters,
    ])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check", action="store_true", help="Compare without writing files"
    )
    args = parser.parse_args()
    if not SCHEMA.is_file():
        parser.error(
            f"Owning contract not found at {SCHEMA}; run from a Holder repository checkout"
        )

    provenance_path = ROOT / "openapi/provenance.json"
    provenance = {
        "source": "api/openapi.yaml",
        "generator": {
            "openapi-python-client": f"{GENERATOR_REPOSITORY}@{GENERATOR_COMMIT}",
            **VERSIONS,
        },
    }
    if args.check and (
        not provenance_path.exists()
        or json.loads(provenance_path.read_text()) != provenance
    ):
        parser.error(
            "The OpenAPI source path or generator versions changed; "
            "regenerate the Python client"
        )

    for package, version in VERSIONS.items():
        if importlib.metadata.version(package) != version:
            parser.error(f"Install {package}=={version} before regenerating")
    if installed_generator_commit() != GENERATOR_COMMIT:
        parser.error(
            "Install the pinned generator with "
            "`python -m pip install -r requirements-generator.txt` before regenerating"
        )

    # Use the generator and Ruff installed beside this Python, independent of shell activation.
    env = os.environ.copy()
    env["PATH"] = str(Path(sys.executable).parent) + os.pathsep + env.get("PATH", "")
    with tempfile.TemporaryDirectory(prefix="holder-python-generate-") as temporary:
        output = Path(temporary) / "generated"
        config = ROOT / "openapi/generator.yaml"
        subprocess.run(
            [
                sys.executable,
                "-m",
                "openapi_python_client",
                "generate",
                "--path",
                str(SCHEMA),
                "--config",
                str(config),
                "--meta",
                "none",
                "--output-path",
                str(output),
                "--fail-on-warning",
            ],
            env=env,
            check=True,
            cwd=temporary,
        )
        try:
            preserve_translation_preview_positional_order(output)
        except (OSError, ValueError) as error:
            parser.error(str(error))
        # Generator's metadata-free output still includes a Ruff cache.
        generated = {
            name: content
            for name, content in files(output).items()
            if Path(name).suffix == ".py" or name == "py.typed"
        }
        adapter = Path(temporary) / ADAPTER_TARGET.name
        try:
            adapter.write_text(workspace_adapter_source(SCHEMA, config, output), encoding="utf-8")
        except (OSError, TypeError, ValueError) as error:
            parser.error(str(error))
        for command in (["check", "--select", "I", "--fix"], ["format"]):
            subprocess.run(
                [
                    sys.executable, "-m", "ruff", *command,
                    "--config", str(ROOT / "pyproject.toml"), str(adapter),
                ],
                env=env,
                check=True,
                stdout=subprocess.DEVNULL,
            )
        adapter_content = adapter.read_bytes()
        if args.check:
            existing = files(TARGET)
            changed = sorted(
                name
                for name in existing.keys() | generated.keys()
                if existing.get(name) != generated.get(name)
            )
            if not ADAPTER_TARGET.exists() or ADAPTER_TARGET.read_bytes() != adapter_content:
                changed.append(ADAPTER_TARGET.name)
            if changed:
                print(
                    "Generated client differs:\n" + "\n".join(changed), file=sys.stderr
                )
                return 1
            print("Generated client is up to date.")
            return 0

        # Only replace the dedicated generated directory after successful generation.
        if TARGET.exists():
            shutil.rmtree(TARGET)
        for name, content in generated.items():
            path = TARGET / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
        provenance_path.write_text(json.dumps(provenance, indent=2) + "\n")
        ADAPTER_TARGET.write_bytes(adapter_content)
        print(f"Generated {len(generated)} files in {TARGET.relative_to(ROOT)}.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
