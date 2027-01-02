"""Complete daemon boundaries use the compiler result and reject unsupported shapes."""

import shutil
import subprocess
from copy import deepcopy
from pathlib import Path

import pytest
from pydantic import ValidationError

from compiler.ir import ContractView
from compiler.pipeline import Compiler, ContractSource
from generators.common import Unsupported
from generators.core import render_core
from generators.core.types import CoreTypes
from generators.daemon.boundary import BoundaryBinding, BoundaryPlan, bindings
from generators.daemon.contract_json import generate_codec
from generators.daemon.contract_routes import generate_routes
from generators.daemon.daemon_json import generate_json, generate_types
from generators.daemon.daemon_routes import generate_routes as generate_boundary_routes
from generators.daemon.inventory import generate_inventory

ROOT = Path(__file__).resolve().parents[2]
FIXTURES = Path(__file__).parent / "daemon_boundary"


def contract():
    return Compiler().compile(ContractSource(ROOT / "contract", "interface"))


def test_bindings_are_validated_and_cannot_disappear():
    result = contract()
    with pytest.raises(Unsupported, match="missing=.*put_location_binding"):
        BoundaryPlan(result, {})
    runtime = bindings(result)
    raw = runtime["put_location_binding"].model_dump()
    raw["services"] = ["unknown"]
    with pytest.raises(ValidationError):
        BoundaryBinding.model_validate(raw)
    raw["services"] = ["db", "db"]
    with pytest.raises(Unsupported, match="duplicate runtime service"):
        BoundaryPlan(result, {**runtime, "put_location_binding": BoundaryBinding.model_validate(raw)})
    raw["services"] = ["db", "secret_store"]
    raw["arguments"] = ["request"]
    with pytest.raises(Unsupported, match="argument inventory"):
        BoundaryPlan(result, {**runtime, "put_location_binding": BoundaryBinding.model_validate(raw)})
    raw["arguments"] = ["location_id", "request"]
    raw["exceptions"]["holder::api::Unexpected"] = 409
    with pytest.raises(Unsupported, match="status 409 is not declared"):
        BoundaryPlan(result, {**runtime, "put_location_binding": BoundaryBinding.model_validate(raw)})


def test_storage_list_binding_follows_the_standard_role():
    raw = contract().model_dump(exclude_unset=True)
    operation = next(op for op in raw["operations"] if op["name"] == "get_locations")
    binding = next(item for item in raw["http"] if item["operation"] == "get_locations")
    operation["name"] = binding["operation"] = "list_device_locations"
    plan = BoundaryPlan(ContractView.model_validate(raw))
    route = next(route for route in plan.routes if route.operation.name == "list_device_locations")
    assert route.runtime.handler == "holder::api::get_locations"
    del operation["resource_operation"]
    with pytest.raises(Unsupported, match="exactly one standard storage location list"):
        BoundaryPlan(ContractView.model_validate(raw))


@pytest.mark.parametrize(
    "mutation, message",
    [
        (
            lambda raw: raw["operations"].remove(
                next(op for op in raw["operations"] if op["name"] == "put_location_binding")
            ),
            "requires one daemon-only HTTP operation",
        ),
        (
            lambda raw: next(b for b in raw["http"] if b["operation"] == "put_location_binding").update(
                response_mode="envelope"
            ),
            "requires a raw application/json response",
        ),
        (
            lambda raw: next(b for b in raw["http"] if b["operation"] == "put_location_binding").update(
                query=["extra"]
            ),
            "every parameter must be in the path, query, headers, or body",
        ),
        (
            lambda raw: next(b for b in raw["http"] if b["operation"] == "put_location_binding").update(raw_schema={}),
            "unsupported daemon boundary HTTP metadata",
        ),
        (
            lambda raw: next(r for r in raw["records"] if r["name"] == "LocationBindingRequest").update(open=True),
            "open daemon request records",
        ),
        (
            lambda raw: next(r for r in raw["records"] if r["name"] == "LocationBindingRequest")["fields"][0].update(
                type={"kind": "map", "values": {"kind": "int32"}}
            ),
            "maps require string or JSON values",
        ),
        (
            lambda raw: next(r for r in raw["records"] if r["name"] == "LocationBindingRequest")["fields"][1].update(
                type={"kind": "list", "items": {"kind": "int32"}}
            ),
            "unsupported daemon boundary list item type",
        ),
        (
            lambda raw: next(r for r in raw["records"] if r["name"] == "LocationBindingRequest")["fields"][1].update(
                type={"kind": "string", "pattern": "^safe$"}
            ),
            "unsupported daemon boundary constraints",
        ),
        (
            lambda raw: raw["openapi"]["paths"]["/locations/{location_id}/binding"]["put"]["responses"]["200"][
                "content"
            ]["application/json"].update(schema={"type": "string"}),
            "success schema differs",
        ),
        (
            lambda raw: raw["openapi"]["paths"]["/locations/{location_id}/binding"]["put"]["responses"].update(
                {"409": {"description": "new failure"}}
            ),
            "status 409 has no runtime binding",
        ),
        (
            lambda raw: raw["openapi"]["paths"]["/resources/{resource_id}/assets/{asset_id}/content"]["get"][
                "responses"
            ]["200"]["headers"].pop("Content-Disposition"),
            "download response headers differ from the runtime binding",
        ),
        (
            lambda raw: raw["openapi"]["paths"]["/ai/runner/pull/{job_id}/events"]["get"][
                "responses"
            ].pop("204"),
            "stream completion needs a declared empty 204 response",
        ),
    ],
)
def test_unsupported_shapes_fail_generation(mutation, message):
    raw = contract().model_dump(exclude_unset=True)
    mutation(raw)
    with pytest.raises(Unsupported, match=message):
        BoundaryPlan(ContractView.model_validate(raw))


def test_named_event_constructors_require_a_cpp_identifier():
    raw = contract().model_dump(exclude_unset=True)
    run = next(binding for binding in raw["http"] if binding["operation"] == "post_ai_runs")
    run["sse_events"]["run.started"] = run["sse_events"].pop("run_started")
    with pytest.raises(Unsupported, match=r"cannot name a C\+\+ event constructor"):
        generate_json(BoundaryPlan(ContractView.model_validate(raw)))


def test_inventory_requires_a_disposition_for_every_daemon_operation():
    result = contract()
    inventory = generate_inventory(result)
    assert "| `download_recovery_snapshot` | `GET /projects/{project_id}/recovery-snapshot` |" in inventory
    for operation in result.operations:
        if operation.daemon_only:
            assert sum(line.startswith(f"| `{operation.name}` |") for line in inventory.splitlines()) == 1
    raw = result.model_dump(exclude_unset=True)
    added = deepcopy(next(op for op in raw["operations"] if op["name"] == "get_alive"))
    added["name"] = "new_daemon_operation"
    raw["operations"].append(added)
    with pytest.raises(Unsupported, match="missing=.*new_daemon_operation"):
        generate_inventory(ContractView.model_validate(raw))
    raw["operations"] = [op for op in raw["operations"] if op["name"] != "get_openapi_yaml"]
    with pytest.raises(Unsupported, match="stale=.*get_openapi_yaml"):
        generate_inventory(ContractView.model_validate(raw))


@pytest.mark.skipif(
    not shutil.which("g++") or not Path("/usr/include/nlohmann/json.hpp").exists(), reason="needs g++ and nlohmann/json"
)
def test_generated_boundary_compiles_and_carries_new_fields_without_handwritten_codecs(tmp_path):
    raw = contract().model_dump(exclude_unset=True)
    request = next(record for record in raw["records"] if record["name"] == "LocationBindingRequest")
    request["fields"].append(
        {"name": "proof", "type": {"kind": "nullable", "value": {"kind": "bool"}}, "default": True}
    )
    response = next(record for record in raw["records"] if record["name"] == "LocationAction")
    response["fields"].append({"name": "proof", "type": {"kind": "bool"}, "omittable": True})
    result = ContractView.model_validate(raw)
    plan = BoundaryPlan(result)
    generated = tmp_path / "api/generated"
    generated.mkdir(parents=True)
    (tmp_path / "api/Contract.h").write_text(render_core(result)["Contract.h"])
    for name, text in {
        "ContractJson.h": generate_codec(CoreTypes(result), "api/Contract.h"),
        "ContractRoutes.h": generate_routes(result, "api/generated/ContractJson.h"),
        "DaemonTypes.h": generate_types(plan),
        "DaemonJson.h": generate_json(plan),
        "DaemonRoutes.h": generate_boundary_routes(plan),
    }.items():
        (generated / name).write_text(text)
    for name in ("LocationRead.h", "LocationWrite.h", "HttpError.h", "AssetContent.h", "AiMessageRead.h"):
        shutil.copyfile(FIXTURES / name, tmp_path / "api" / name)
    for name in (
        "AssetImportRead.h", "AssetImportWrite.h", "EventCursor.h", "AiRuntimeTypes.h", "ExtractionPreview.h",
        "TranslationPreviewRoutes.h", "OcrPacks.h",
        "Alive.h", "Bye.h", "Health.h", "Ping.h", "GoogleDriveOAuth.h", "StaticFiles.h", "AiLocalModelConfig.h", "ProviderCredentials.h", "ProviderSignIn.h", "GitHubSharing.h", "HomeInvitations.h", "ScriptPythonRoutes.h", "ScriptRoutes.h", "AiProviderCatalog.h", "AiNudges.h", "RunnerPull.h", "AiRunnerRead.h", "AiRunnerWrite.h", "AiThreadRead.h", "AiThreadWrite.h", "AiMessageWrite.h", "AiRuns.h",
    ):
        shutil.copyfile(ROOT / "daemon/src/api" / name, tmp_path / "api" / name)
    (tmp_path / "model").mkdir()
    for name in ("ConflictError.h", "GitLockedError.h"):
        shutil.copyfile(ROOT / "core/src/model" / name, tmp_path / "model" / name)
    privacy_error = tmp_path / "privacy/PrivacyError.h"
    privacy_error.parent.mkdir()
    shutil.copyfile(ROOT / "core/src/privacy/PrivacyError.h", privacy_error)
    python_errors = tmp_path / "scripts/PythonErrors.h"
    python_errors.parent.mkdir()
    shutil.copyfile(ROOT / "daemon/src/scripts/PythonErrors.h", python_errors)
    shutil.copyfile(ROOT / "daemon/src/scripts/ScriptErrors.h", python_errors.parent / "ScriptErrors.h")
    storage_errors = tmp_path / "api/support/StorageErrors.h"
    storage_errors.parent.mkdir()
    shutil.copyfile(ROOT / "daemon/src/api/support/StorageErrors.h", storage_errors)
    shutil.copyfile(ROOT / "daemon/src/api/support/UrlQuery.h", storage_errors.parent / "UrlQuery.h")
    subprocess.run(
        [
            "g++",
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Wpedantic",
            "-Werror",
            "-I",
            str(tmp_path),
            str(FIXTURES / "exercise.cpp"),
            "-o",
            str(tmp_path / "exercise"),
        ],
        check=True,
        capture_output=True,
    )
    subprocess.run([str(tmp_path / "exercise")], check=True, capture_output=True)
