"""Generation checks compare the pinned tools, client and workspace adapters."""

import subprocess
import sys
from pathlib import Path

import pytest

from scripts import generate

ROOT = Path(__file__).resolve().parents[1]


def test_check_rejects_generator_version_drift_without_writing(monkeypatch, capsys):
    provenance = ROOT / "openapi/provenance.json"
    before = provenance.read_bytes()
    monkeypatch.setitem(generate.VERSIONS, "ruff", "0.0.0")
    monkeypatch.setattr(sys, "argv", ["generate.py", "--check"])

    with pytest.raises(SystemExit) as error:
        generate.main()

    assert error.value.code == 2
    assert "generator versions changed" in capsys.readouterr().err
    assert provenance.read_bytes() == before


def test_check_accepts_a_schema_comment(tmp_path, monkeypatch):
    schema = tmp_path / "openapi.yaml"
    schema.write_bytes(generate.SCHEMA.read_bytes() + b"\n# Comment only\n")
    monkeypatch.setattr(generate, "SCHEMA", schema)
    monkeypatch.setattr(sys, "argv", ["generate.py", "--check"])

    assert generate.main() == 0


def test_check_reports_stale_client_without_writing(tmp_path, monkeypatch, capsys):
    from ruamel.yaml import YAML

    yaml = YAML(typ="safe")
    contract = yaml.load(generate.SCHEMA)
    contract["components"]["schemas"]["Identity"]["properties"]["extra_field"] = {"type": "string"}
    schema = tmp_path / "openapi.yaml"
    yaml.dump(contract, schema)
    monkeypatch.setattr(generate, "SCHEMA", schema)
    monkeypatch.setattr(sys, "argv", ["generate.py", "--check"])
    model = generate.TARGET / "models" / "identity.py"
    before = model.read_bytes()

    assert generate.main() == 1
    assert "identity.py" in capsys.readouterr().err
    assert model.read_bytes() == before


def test_check_resolves_owning_contract_from_script_location(tmp_path):
    (tmp_path / "pyproject.toml").write_text("[tool.ruff]\nline-length = 120\n")
    result = subprocess.run(
        [sys.executable, str(ROOT / "scripts/generate.py"), "--check"],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        check=False,
    )

    assert result.returncode == 0, result.stderr
    assert "Generated client is up to date." in result.stdout


def test_workspace_adapter_uses_renamed_http_exports(tmp_path):
    from ruamel.yaml import YAML

    yaml = YAML(typ="safe")
    spec = yaml.load(generate.SCHEMA)
    config = yaml.load(ROOT / "openapi/generator.yaml")
    route = "/projects/{project_id}/history/cards/{card_id}/snapshot"
    spec["paths"][route]["get"]["operationId"] = "read_saved_card"
    backlinks = "/ai/messages/{message_id}/backlinks"
    spec["paths"][backlinks]["get"]["operationId"] = "read_message_references"
    tags = "/projects/{project_id}/cards/{card_id}/tags/{tag}"
    spec["paths"][tags]["put"]["operationId"] = "retag_card"
    calendar = "/projects/{project_id}/calendar"
    spec["paths"][calendar]["get"]["operationId"] = "read_project_calendar"
    config["class_overrides"] = {
        "CardHistorySnapshot": {"class_name": "SavedCard"},
        "CardHistorySnapshotResponse": {"class_name": "SavedCardResponse"},
        "CardHistoryRestoreResultResponse": {"class_name": "RestoredCardResponse"},
        "GetProjectsProjectIdHistoryCardsCardIdCompareMode": {
            "class_name": "CompareSavedMode", "module_name": "saved_mode",
        },
        "LinkListResponse": {"class_name": "SavedLinksResponse"},
        "NewLink": {"class_name": "MakeLink"},
        "LinkTargetType": {"class_name": "LinkTargetChoice"},
        "CardBreadcrumbListResponse": {"class_name": "CardPathResponse"},
        "CardMove": {"class_name": "MoveRequest"},
        "CardResponse": {"class_name": "CardDetailResponse"},
        "CardListItemPageResponse": {"class_name": "CardsPageEnvelope"},
        "GetProjectsProjectIdCardsOrder": {"class_name": "CardsOrder"},
        "NewCard": {"class_name": "CreateCardRequest"},
        "CardUpdate": {"class_name": "EditCardRequest"},
        "SearchCardListResponse": {"class_name": "CardMatchesResponse"},
        "DeleteProjectsProjectIdCardsCardIdChildren": {"class_name": "TrashPolicy"},
        "MilestoneUpdate": {"class_name": "MilestoneEdit"},
        "MilestoneListResponse": {"class_name": "MilestoneRowsResponse"},
        "NewResource": {"class_name": "CreateResourceRequest"},
        "ResourceListResponse": {"class_name": "ResourceRowsResponse"},
        "NewStorageLocation": {"class_name": "CreateLocationRequest"},
        "StorageLocationListResponse": {"class_name": "StorageRowsWithPreference"},
        "GetProjectsProjectIdCardsCardIdBacklinksScope": {"class_name": "BacklinkScope"},
    }
    schema = tmp_path / "openapi.yaml"
    config_path = tmp_path / "generator.yaml"
    yaml.dump(spec, schema)
    yaml.dump(config, config_path)
    output = tmp_path / "generated"
    subprocess.run(
        [
            sys.executable, "-m", "openapi_python_client", "generate", "--path",
            str(schema), "--config", str(config_path), "--meta", "none",
            "--output-path", str(output), "--fail-on-warning",
        ],
        check=True,
        capture_output=True,
    )
    adapter = generate.workspace_adapter_source(schema, config_path, output)
    assert "import read_saved_card as card_snapshot_route" in adapter
    assert "import retag_card as card_tag_add_route" in adapter
    assert "import SavedCard\n" in adapter
    assert "import SavedCardResponse\n" in adapter
    assert "CARD_HISTORY_RESTORE_NATIVE = (CARD_HISTORY_RESTORE_OPERATION, RestoredCardResponse)" in adapter
    assert "from .generated.models.saved_mode import CompareSavedMode as HttpCompareMode" in adapter
    assert "import BacklinkScope as CardBacklinkScope" in adapter
    assert "import read_message_references as ai_message_backlinks_route" in adapter
    assert "import ReadMessageReferencesIncludeDeleted as MessageBacklinkIncludeDeleted" in adapter
    assert "AI_MESSAGE_BACKLINKS_NATIVE" not in adapter
    assert "CARD_LINKS_NATIVE = (CARD_LINKS_OPERATION, SavedLinksResponse)" in adapter
    assert "import MakeLink as CardLinkBody" in adapter
    assert "import LinkTargetChoice as CardLinkTarget" in adapter
    assert "import LinkTargetChoice as CardLinkQueryTarget" in adapter
    assert "CARD_LINK_REMOVE_NATIVE = (CARD_LINK_REMOVE_OPERATION, SavedLinksResponse)" in adapter
    assert "CARD_BACKLINKS_NATIVE = (CARD_BACKLINKS_OPERATION, SavedLinksResponse)" in adapter
    assert "RESOURCE_BACKLINKS_NATIVE = (RESOURCE_BACKLINKS_OPERATION, SavedLinksResponse)" in adapter
    assert "CARD_BREADCRUMBS_NATIVE = (CARD_BREADCRUMBS_OPERATION, CardPathResponse)" in adapter
    assert "import MoveRequest as CardMoveBody" in adapter
    assert "import MoveRequestIntent as CardMoveIntent" in adapter
    assert "import CreateCardRequest as CardCreateBody" in adapter
    assert "import EditCardRequest as CardUpdateBody" in adapter
    assert "CARD_NATIVE = (CARD_OPERATION, CardDetailResponse)" in adapter
    assert "CARD_TAG_REMOVE_NATIVE = (CARD_TAG_REMOVE_OPERATION, CardDetailResponse)" in adapter
    assert "CARD_PAGE_NATIVE = (CARD_PAGE_OPERATION, CardsPageEnvelope)" in adapter
    assert "import CardsOrder as CardPageOrder" in adapter
    assert "CARD_SEARCH_NATIVE = (CARD_SEARCH_OPERATION, CardMatchesResponse)" in adapter
    assert "import TrashPolicy as CardTrashChildren" in adapter
    assert "import MilestoneEdit as MilestoneUpdateBody" in adapter
    assert "CARD_MILESTONES_NATIVE = (CARD_MILESTONES_OPERATION, MilestoneRowsResponse)" in adapter
    assert "MILESTONES_BY_DAY_NATIVE = (MILESTONES_BY_DAY_OPERATION, MilestoneRowsResponse)" in adapter
    assert "import read_project_calendar as calendar_route" in adapter
    assert "import CreateResourceRequest as ResourceCreateBody" in adapter
    assert "RESOURCES_NATIVE = (RESOURCES_OPERATION, ResourceRowsResponse)" in adapter
    assert "import CreateLocationRequest as StorageLocationCreateBody" in adapter
    assert "STORAGE_LOCATIONS_NATIVE = (STORAGE_LOCATIONS_OPERATION, StorageRowsWithPreference)" in adapter
