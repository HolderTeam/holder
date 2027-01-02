import sqlite3
from contextlib import closing
from importlib import import_module
from importlib.resources import files
from importlib.util import find_spec

import pytest

from holder import open_workspace


@pytest.fixture
def native():
    name = "holder._embedded._native"
    if find_spec(name) is None:
        pytest.skip("Requires an embedded Holder build")
    return import_module(name)


def test_native_context_releases_workspace_on_close_and_destruction(native, tmp_path):
    workspace = tmp_path / "workspace"
    schema = files("holder._embedded").joinpath("_schema.sql").read_text(encoding="utf-8")
    context = native.Context(str(workspace), schema)
    context.close()
    context.close()

    context = native.Context(str(workspace), schema)
    del context

    with open_workspace(workspace) as session:
        assert session.create_plain_project(name="Reopened")["name"] == "Reopened"


def test_failed_native_context_initialization_releases_workspace(native, tmp_path):
    workspace = tmp_path / "workspace"
    with pytest.raises(native.HolderError):
        native.Context(str(workspace), "invalid SQL;")

    # Remove the database created with the bad schema before reopening.
    (workspace / "server" / "holder.db").unlink(missing_ok=True)
    with open_workspace(workspace) as session:
        assert session.create_plain_project(name="Recovered")["name"] == "Recovered"


def test_workspace_keeps_assistant_credit_until_a_text_edit(native, tmp_path):
    with open_workspace(tmp_path / "workspace") as session:
        project = session.create_plain_project(name="Baking")["project_id"]
        cards = session.card_operations
        created = cards.create_card(project, {"title": "Bread", "content": "Let rise.", "written_by_ai": True})
        assert created["written_by_ai"] is True
        assert cards.get_card(project, created["card_id"])["written_by_ai"] is True
        saved = cards.update_card(project, created["card_id"], {"content": "Rest for an hour.", "overwrite": True})
        assert saved["written_by_ai"] is False


def test_cards_carry_their_type_and_prompt(native, tmp_path):
    workspace = tmp_path / "workspace"
    with open_workspace(workspace) as session:
        project_id = session.create_plain_project(name="Baking")["project_id"]
        cards = session.projects.get(project_id).cards
        plain = cards.create(title="Plain", content="Text").id
        asked = cards.create(title="Asked", content="Because.").id

    # Nothing makes AI cards yet, so write one as a newer Holder would have.
    (path,) = workspace.rglob(f"{asked}.md")
    text = path.read_text(encoding="utf-8")
    prompt = "card_type: ai\nprompted:\n  prompt: Pourquoi é?\n  model: gpt\n"
    path.write_text(text.replace("---\n", f"---\n{prompt}", 1), encoding="utf-8")
    with closing(sqlite3.connect(workspace / "server" / "holder.db")) as db, db:
        db.execute("UPDATE cards SET card_type = 'ai' WHERE card_id = ?", (asked,))

    schema = files("holder._embedded").joinpath("_schema.sql").read_text(encoding="utf-8")
    context = native.Context(str(workspace), schema)
    try:
        record = context.get_live_card(project_id, plain)
        assert record["card_type"] is None and record["prompted"] is None
        assert record["written_by_ai"] is False
        record = context.get_live_card(project_id, asked)
        assert record["card_type"] == "ai"
        assert record["prompted"] == {
            "prompt": "Pourquoi é?",
            "provider": None,
            "model": "gpt",
            "outcome": None,
            "failure": None,
            "proposal": None,
        }
        (listed,) = context.list_cards_page(project_id, card_type="ai", include_content=True)["cards"]
        assert listed["prompted"] == record["prompted"]
        (listed,) = context.list_cards_page(project_id, include_content=True)["cards"]
        assert "prompted" not in listed
    finally:
        context.close()

    with open_workspace(workspace) as session:
        cards = session.projects.get(project_id).cards
        assert cards.get(asked).content == "Because."
        assert {card.title for card in cards} == {"Plain"}

        listed = session.card_operations.list_cards
        for card_type, expected in ((None, {plain}), ("any", {plain, asked}), ("ai", {asked}), ("thread", set())):
            page = listed(project_id, card_type=card_type)
            assert {card["card_id"] for card in page["items"]} == expected
        with pytest.raises(ValueError):
            listed(project_id, card_type="hologram")
        (found,) = session.card_operations.search_cards(project_id, "Because")
        assert found["card_type"] == "ai"
        exported = session.export_project_records(project_id)
        assert {card["card_id"] for card in exported["cards"]} == {plain, asked}


def test_workspace_makes_and_lists_scripts(native, tmp_path):
    with open_workspace(tmp_path / "workspace") as session:
        project = session.create_plain_project(name="Garden")["project_id"]
        cards = session.card_operations
        cards.create_card(project, {"title": "Soil"})
        cards.create_card(project, {"title": "Water", "card_type": "script"})
        assert [card["title"] for card in cards.list_cards(project)["items"]] == ["Soil"]
        assert [card["title"] for card in cards.list_cards(project, card_type="script")["items"]] == ["Water"]
        with pytest.raises(ValueError):
            cards.create_card(project, {"title": "Odd", "card_type": "ai"})
