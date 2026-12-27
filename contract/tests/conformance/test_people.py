"""The same project people and evidence through the C API and daemon HTTP."""

import os
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path, monkeypatch):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP identity conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C identity conformance")
        monkeypatch.setenv("HOLDER_TEST_KEYSTORE_DIR", str(tmp_path / "keystore"))
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def ref(person):
    return {"object_type": "identity", "object_id": person["identity_id"]}


def name(person, spelling, **options):
    return {"subject": ref(person), "property": "known_as", "value": {"kind": "text", "text": spelling}, **options}


def refused(kind, call, operation, **args):
    with pytest.raises(OperationError) as error:
        call(operation, **args)
    assert error.value.kind == kind, error.value


@pytest.fixture
def call(transport):
    project = transport.create_project("People")
    return lambda operation, **args: transport.call(operation, project_id=project, **args)


def test_names_and_paging(call):
    alice = call("create_identity")
    who = {"identity_id": alice["identity_id"]}
    assert alice["preferred_name_claim_id"] is None
    assert call("get_identity", **who) == alice
    assert call("list_identities") == {"items": [alice], "next_cursor": None}

    old = call("add_claim", claim=name(alice, "Amélie", validity={"kind": "until", "valid_until": -100}))
    new = call("add_claim", claim=name(alice, "Alice"))
    initial = {"expected_claim_id": None, "claim_id": old["claim_id"]}
    call("set_preferred_name", **who, choice=initial)
    selected = call("set_preferred_name", **who, choice={"expected_claim_id": old["claim_id"], "claim_id": new["claim_id"]})
    assert selected["preferred_name_claim_id"] == new["claim_id"]
    refused("Conflict", call, "set_preferred_name", **who, choice=initial)
    assert call("get_identity", **who) == selected
    assert call("list_identities", name="AME\u0301LIE")["items"] == [selected]
    assert call("get_claim", claim_id=old["claim_id"]) == old

    other = call("create_identity")
    second = call("add_claim", claim=name(other, "Alice"))
    call("add_claim", claim=name(other, "ALICE"))
    refused("InvalidArgument", call, "set_preferred_name", **who,
            choice={"expected_claim_id": new["claim_id"], "claim_id": second["claim_id"]})
    first = call("list_identities", name="Alice", limit=1)
    cursor = first["next_cursor"]
    assert cursor
    last = call("list_identities", name="Alice", cursor=cursor, limit=1)
    assert first["items"] + last["items"] == sorted([selected, other], key=lambda person: person["identity_id"])
    assert last["next_cursor"] is None
    refused("InvalidArgument", call, "list_identities", cursor=cursor)
    refused("InvalidArgument", call, "list_identities", cursor="broken")
    call("withdraw_claim", claim_id=new["claim_id"])
    assert call("get_identity", **who) == selected
    assert call("list_identities", name="Alice")["items"] == [other]
    refused("InvalidArgument", call, "set_preferred_name", **who,
            choice={"expected_claim_id": new["claim_id"], "claim_id": new["claim_id"]})
    cleared = call("set_preferred_name", **who, choice={"expected_claim_id": new["claim_id"], "claim_id": None})
    assert cleared == alice
    refused("InvalidArgument", call, "set_preferred_name", **who,
            choice={"expected_claim_id": None, "claim_id": new["claim_id"]})


def test_independent_claims_and_corrections(call):
    alice, bob = call("create_identity"), call("create_identity")
    card = call("create_card", card={"title": "Conference", "content": "Birmingham"})
    source = {"object_type": "card", "object_id": card["card_id"]}
    statement = {"subject": ref(alice), "property": "worked_with", "value": {"kind": "reference", "target": ref(bob)},
                 "asserted_by": bob["identity_id"], "source": source,
                 "validity": {"kind": "from", "valid_from": -200, "duration_seconds": 100}}
    one = call("add_claim", claim=statement)
    two = call("add_claim", claim={**statement, "asserted_by": None})
    assert one["claim_id"] != two["claim_id"]
    assert statement.items() <= one.items()
    assert call("get_claim", claim_id=one["claim_id"]) == one
    expected = sorted([one, two], key=lambda claim: claim["claim_id"])
    assert call("list_claims", **ref(alice)) == expected
    assert call("list_claims", **ref(bob), scope="incoming") == expected
    assert call("list_claims", **ref(bob), scope="relationships") == expected
    assert call("list_claims", **ref(alice), scope="relationships") == expected
    assert call("list_claims", **ref(bob)) == []

    corrected = call("add_claim", claim={**statement, "corrects": one["claim_id"], "validity": None})
    assert corrected["corrects"] == one["claim_id"]
    assert call("get_claim", claim_id=one["claim_id"]) == one
    withdrawn = call("withdraw_claim", claim_id=one["claim_id"])
    assert withdrawn == {**one, "withdrawn": True}
    assert call("withdraw_claim", claim_id=one["claim_id"]) == withdrawn
    assert call("get_claim", claim_id=two["claim_id"]) == two
    assert call("get_claim", claim_id=one["claim_id"]) == withdrawn
    call("trash_card", card_id=card["card_id"])
    assert call("get_claim", claim_id=corrected["claim_id"])["source"] == source
    refused("NotFound", call, "add_claim", claim=statement)
    account = {"kind": "account", "service": "gitlab", "host": "git.example.org",
               "identifier_type": "login", "identifier": "alice"}
    saved = call("add_claim", claim={"subject": ref(alice), "property": "account", "value": account,
                                     "source": {"object_type": "claim", "object_id": one["claim_id"]}})
    assert saved["value"] == account
    assert call("get_claim", claim_id=saved["claim_id"]) == saved


def test_project_scope_and_invalid_edits(transport, call):
    other = transport.create_project("Other")
    foreign = transport.call("create_identity", project_id=other)
    outside = transport.call("add_claim", project_id=other, claim=name(foreign, "Alice"))
    local = call("create_identity")
    refused("NotFound", call, "get_identity", identity_id=foreign["identity_id"])
    refused("NotFound", call, "get_claim", claim_id=outside["claim_id"])
    refused("NotFound", call, "withdraw_claim", claim_id=outside["claim_id"])
    refused("NotFound", call, "set_preferred_name", identity_id=local["identity_id"],
            choice={"expected_claim_id": None, "claim_id": outside["claim_id"]})
    refused("NotFound", call, "add_claim", claim=name(foreign, "Alice"))
    for details in ({"asserted_by": foreign["identity_id"]}, {"source": ref(foreign)},
                    {"corrects": outside["claim_id"]}, {"source": {"object_type": "resource", "object_id": "absent"}}):
        refused("NotFound", call, "add_claim", claim=name(local, "A", **details))
    refused("NotFound", call, "add_claim", claim={"subject": ref(local), "property": "worked_with",
                                                 "value": {"kind": "reference", "target": ref(foreign)}})
    refused("InvalidArgument", call, "add_claim", claim=name(local, "A", validity={
        "kind": "from", "valid_from": 2**63 - 1, "duration_seconds": 1}))
    assert call("list_claims", **ref(local)) == []


def test_cited_objects_and_git_lock(call):
    alice = call("create_identity")
    book = call("create_resource", resource={"resource_id": "first-edition", "type": "book",
                                             "label": "First edition", "metadata": {}})
    book_ref = {"object_type": "resource", "object_id": book["resource_id"]}
    statement = {"subject": book_ref, "property": "attributed_to", "value": {"kind": "reference", "target": ref(alice)}}
    lock = Path(call("get_project")["root_path"]) / ".git" / "index.lock"
    lock.touch()
    try:
        refused("RepositoryLocked", call, "add_claim", claim=statement)
        assert call("list_claims", **book_ref) == []
    finally:
        lock.unlink()
    saved = call("add_claim", claim=statement)
    assert call("list_claims", **book_ref) == [saved]
    assert call("list_claims", **ref(alice), scope="incoming") == [saved]
    refused("InvalidArgument", call, "add_claim", claim=name(alice, "A", corrects=saved["claim_id"]))
    refused("InvalidArgument", call, "add_claim", claim={**statement, "property": "known_as"})
    both = call("add_claim", claim={**statement, "subject": ref(alice), "property": "cites", "source": book_ref})
    assert call("list_claims", **ref(alice), scope="relationships") == sorted(
        [saved, both], key=lambda claim: claim["claim_id"])


def test_missing_key_blocks_cached_reads_and_writes(transport, tmp_path):
    keys = (transport.daemon.directory if isinstance(transport, Http) else tmp_path) / "keystore"
    project = transport.call("create_project", project={"name": "Private people", "privacy_mode": "encrypted_git"})
    pid = project["project_id"]
    alice = transport.call("create_identity", project_id=pid)
    saved = transport.call("add_claim", project_id=pid, claim=name(alice, "Alice"))
    key = keys / (project["project_key_id"] + ".key")
    key.rename(key.with_suffix(".away"))
    try:
        for op, fields in (("get_identity", {"identity_id": alice["identity_id"]}), ("list_identities", {}),
                           ("get_claim", {"claim_id": saved["claim_id"]}), ("list_claims", ref(alice)),
                           ("create_identity", {}), ("add_claim", {"claim": name(alice, "A")}),
                           ("set_preferred_name", {"identity_id": alice["identity_id"],
                                                   "choice": {"expected_claim_id": None, "claim_id": saved["claim_id"]}}),
                           ("withdraw_claim", {"claim_id": saved["claim_id"]})):
            refused("KeyMissing", transport.call, op, project_id=pid, **fields)
    finally:
        key.with_suffix(".away").rename(key)
    assert transport.call("get_claim", project_id=pid, claim_id=saved["claim_id"]) == saved
