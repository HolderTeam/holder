"""The inventory stays aligned with the compiler and reports actual test outcomes."""

from pathlib import Path

import pytest

from compiler.ir import ContractView
from compiler.pipeline import Compiler, ContractSource
from test_support.coverage_report import Evidence, inventory, read_results, render

ROOT = Path(__file__).resolve().parents[2]


@pytest.fixture(scope="module")
def contract():
    return Compiler().compile(ContractSource(ROOT / "contract", "interface"))


def test_every_public_transport_has_separate_schema_and_behavior_dispositions(contract):
    rows = {(row.operation, row.transport): row for row in inventory(contract)}
    assert set(rows) == ({(op.name, "C") for op in contract.operations if not op.daemon_only}
                         | {(binding.operation, "HTTP") for binding in contract.http})
    for row in rows.values():
        assert row.schema or row.schema_gap
        assert row.behavior or row.behavior_gap
        for item in (*row.schema, *row.behavior):
            assert (ROOT / item.source).is_file()
    assert ("register_ssh_signer", "HTTP") not in rows
    assert ("put_location_binding", "C") not in rows
    assert not rows["stream_changes", "HTTP"].schema
    assert "stays open" in rows["stream_changes", "HTTP"].schema_gap
    assert rows["stream_changes", "HTTP"].behavior
    assert "cursor must have been issued" in rows["list_cards", "HTTP"].schema_gap
    assert "pages must match the pinned extraction" in rows["create_translation", "HTTP"].schema_gap


def test_stale_and_new_operations_require_review(contract):
    raw = contract.model_dump(exclude_unset=True)
    raw["operations"][0]["name"] = "new_operation"
    with pytest.raises(ValueError, match=r"missing=\['new_operation'\], stale=\['version'\]"):
        inventory(ContractView.model_validate(raw))


def test_report_distinguishes_live_pass_skip_and_unobserved_checks(contract, tmp_path):
    junit = tmp_path / "report.xml"
    junit.write_text("""<testsuites><testsuite>
      <testcase classname="tests.conformance.test_cards.TestCardsThroughTheCApi" name="runTest">
        <properties><property name="contract-check" value="model-result:create_card"/></properties>
      </testcase>
      <testcase classname="tests.conformance.test_cards.TestCardsOverHttp" name="runTest"><skipped/></testcase>
      <testcase classname="tests.conformance.test_schemathesis" name="test_the_daemon_answers_as_its_document_says">
        <properties><property name="contract-case"
          value="test_the_daemon_answers_as_its_document_says[PUT /locations/{location_id}/binding]"/></properties>
        <failure/>
      </testcase>
    </testsuite></testsuites>""")
    results = read_results([junit])
    rows = {(row.operation, row.transport): row for row in inventory(contract)}
    assert "1 passed, check observed" in rows["create_card", "C"].schema[0].display(results, "")
    assert "check not observed" in rows["get_card", "C"].schema[0].display(results, "")
    assert "(1 skipped)" in rows["create_card", "HTTP"].behavior[0].display(results, "")
    assert "(1 failure)" in rows["put_location_binding", "HTTP"].schema[0].display(results, "")
    assert "execution unreported" in rows["stream_changes", "HTTP"].behavior[0].display(results, "")
    assert "(unreported)" in Evidence("test.py", "evidence", "absent", "test_case").display(results, "")
    assert "1 failure, 1 passed, 1 skipped" in render(list(rows.values()), results, "../")


def test_trait_scenarios_supplement_existing_evidence_only_on_their_transports(contract):
    rows = {(row.operation, row.transport): row for row in inventory(contract)}
    for operation in ("search_cards", "search_ai_messages", "search_resources", "search_pdf_pages", "get_ai_message_backlinks",
                      "delete_ai_messages_message_id", "post_ai_messages_message_id_restore"):
        assert rows[operation, "HTTP"].behavior
        assert not rows[operation, "HTTP"].behavior_gap
    for operation in ("search_cards", "search_ai_messages", "search_resources"):
        assert not rows[operation, "C"].behavior
        assert rows[operation, "C"].behavior_gap
    for operation, suite in (("get_card_breadcrumbs", "test_tree"), ("move_card", "test_tree"),
                             ("add_card_tag", "test_taggable"), ("remove_card_tag", "test_taggable"),
                             ("list_project_tags", "test_taggable")):
        for transport in ("C", "HTTP"):
            assert any(item.suite == suite and item.test.endswith(f"[{transport}]")
                       for item in rows[operation, transport].behavior)
    assert any(item.suite == "TestCardsOverHttp" for item in rows["move_card", "HTTP"].behavior)
    assert any(item.suite == "TestCardsThroughTheCApi" for item in rows["remove_card_tag", "C"].behavior)
    for operation in ("trash_card", "restore_card", "list_trash", "delete_project_trash_item"):
        for transport in ("C", "HTTP"):
            row = rows[operation, transport]
            assert not row.behavior_gap
            assert any(item.test == f"test_trashable_lifecycle[Card-{transport}]" for item in row.behavior)
    for transport in ("C", "HTTP"):
        row = rows["get_card_breadcrumbs", transport]
        assert not row.behavior_gap
        for test in ("test_tree_breadcrumbs_follow_trash_and_restore",
                     "test_tree_breadcrumbs_reject_trashed_ancestors"):
            assert any(item.test == f"{test}[{transport}]" for item in row.behavior)
    # Purging one project item exercises neither the global endpoint nor bulk purge.
    for operation in ("delete_trash_item", "empty_trash"):
        assert not rows[operation, "HTTP"].behavior
        assert rows[operation, "HTTP"].behavior_gap
    # Behavioral checks alone do not establish systematic native schema coverage.
    assert rows["get_card_breadcrumbs", "C"].schema_gap


@pytest.mark.parametrize(("operation", "transport", "message"), [
    ("unknown_operation", "HTTP", "stale scenario evidence"),
    ("get_ai_message_backlinks", "C", "unavailable transport"),
    ("context_destroy", "HTTP", "unavailable transport"),
    ("search_cards", "other", "unavailable transport"),
])
def test_scenario_evidence_requires_an_existing_operation_and_transport(
    contract, monkeypatch, operation, transport, message
):
    monkeypatch.setattr("test_support.coverage_report.SCENARIOS", (
        ("test_searchable", "test_case", "Scenario", (transport,), (operation,)),
    ))
    with pytest.raises(ValueError, match=message):
        inventory(contract)


def test_trait_results_keep_resource_and_transport_outcomes_separate(contract, tmp_path):
    junit = tmp_path / "traits.xml"
    junit.write_text("""<testsuites><testsuite>
      <testcase classname="tests.conformance.test_backlinks"
        name="test_linkable_backlinks_filter_trashed_sources[list_card_backlinks]"/>
      <testcase classname="tests.conformance.test_backlinks"
        name="test_linkable_backlinks_filter_trashed_sources[get_ai_message_backlinks]"><skipped/></testcase>
      <testcase classname="tests.conformance.test_trashable" name="test_trashable_lifecycle[Card-C]"/>
      <testcase classname="tests.conformance.test_trashable" name="test_trashable_lifecycle[Card-HTTP]"><skipped/></testcase>
      <testcase classname="tests.conformance.test_trashable" name="test_trashable_lifecycle[AiMessage-HTTP]"/>
      <testcase classname="tests.conformance.test_searchable"
        name="test_searchable_project_scope_pagination_and_lifecycle[search_cards]"><failure/></testcase>
      <testcase classname="tests.conformance.test_searchable"
        name="test_searchable_project_scope_pagination_and_lifecycle[search_resources]"/>
      <testcase classname="tests.conformance.test_tree" name="test_tree_move_updates_descendant_breadcrumbs[C]"/>
      <testcase classname="tests.conformance.test_tree"
        name="test_tree_move_updates_descendant_breadcrumbs[HTTP]"><error/></testcase>
      <testcase classname="tests.conformance.test_tree"
        name="test_tree_breadcrumbs_follow_trash_and_restore[C]"/>
      <testcase classname="tests.conformance.test_tree"
        name="test_tree_breadcrumbs_follow_trash_and_restore[HTTP]"><skipped/></testcase>
      <testcase classname="tests.conformance.test_tree"
        name="test_tree_breadcrumbs_reject_trashed_ancestors[C]"><skipped/></testcase>
      <testcase classname="tests.conformance.test_tree"
        name="test_tree_breadcrumbs_reject_trashed_ancestors[HTTP]"><failure/></testcase>
      <testcase classname="tests.conformance.test_taggable"
        name="test_taggable_edits_and_project_counts[C]"><skipped/></testcase>
      <testcase classname="tests.conformance.test_taggable" name="test_taggable_edits_and_project_counts[HTTP]"/>
    </testsuite></testsuites>""")
    results = read_results([junit])
    rows = {(row.operation, row.transport): row for row in inventory(contract)}
    for operation, transport, suite, status in (
        ("list_card_backlinks", "HTTP", "test_backlinks", "1 passed"),
        ("list_resource_backlinks", "HTTP", "test_backlinks", "unreported"),
        ("get_ai_message_backlinks", "HTTP", "test_backlinks", "1 skipped"),
        ("trash_card", "HTTP", "test_trashable", "1 skipped"),
        ("trash_card", "C", "test_trashable", "1 passed"),
        ("delete_project_trash_item", "C", "test_trashable", "1 passed"),
        ("post_ai_messages_message_id_restore", "HTTP", "test_trashable", "1 passed"),
        ("search_cards", "HTTP", "test_searchable", "1 failure"),
        ("search_resources", "HTTP", "test_searchable", "1 passed"),
        ("search_ai_messages", "HTTP", "test_searchable", "unreported"),
        ("get_card_breadcrumbs", "C", "test_tree", "1 passed"),
        ("get_card_breadcrumbs", "HTTP", "test_tree", "1 error"),
        ("remove_card_tag", "C", "test_taggable", "1 skipped"),
        ("remove_card_tag", "HTTP", "test_taggable", "1 passed"),
    ):
        evidence = next(item for item in rows[operation, transport].behavior if item.suite == suite)
        assert evidence.display(results, "").endswith(f"({status})")
    purge = rows["delete_project_trash_item", "HTTP"].behavior
    assert [item.display(results, "").rsplit(" (", 1)[-1] for item in purge] == ["1 skipped)", "1 passed)"]
    for test, transport, status in (
        ("test_tree_breadcrumbs_follow_trash_and_restore", "C", "1 passed"),
        ("test_tree_breadcrumbs_follow_trash_and_restore", "HTTP", "1 skipped"),
        ("test_tree_breadcrumbs_reject_trashed_ancestors", "C", "1 skipped"),
        ("test_tree_breadcrumbs_reject_trashed_ancestors", "HTTP", "1 failure"),
    ):
        evidence = next(item for item in rows["get_card_breadcrumbs", transport].behavior
                        if item.test == f"{test}[{transport}]")
        assert evidence.display(results, "").endswith(f"({status})")
