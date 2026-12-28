"""The same project people and evidence through the C API and daemon HTTP."""

import json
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


def test_name_whitespace(call):
    person = call("create_identity")
    spelling = "\u00a0Alice  Jones\t"
    saved = call("add_claim", claim=name(person, spelling))
    assert call("get_claim", claim_id=saved["claim_id"])["value"]["text"] == spelling
    assert call("list_identities", name="Alice  Jones")["items"] == [person]
    assert call("list_identities", name="  ALICE  JONES\u2003")["items"] == [person]
    assert call("list_identities", name="Alice Jones")["items"] == []
    for blank in ("  ", "\t\n", "\u2003\u00a0"):
        refused("InvalidArgument", call, "add_claim", claim=name(person, blank))
        refused("InvalidArgument", call, "list_identities", name=blank)
    assert call("list_claims", **ref(person)) == {"items": [saved], "next_cursor": None}


def test_claim_pages_are_scoped_to_the_query(transport, call):
    alice, bob = call("create_identity"), call("create_identity")
    statement = {"subject": ref(alice), "property": "worked_with", "value": {"kind": "reference", "target": ref(bob)}}
    claims = [call("add_claim", claim=statement) for _ in range(3)]
    claims[1] = call("withdraw_claim", claim_id=claims[1]["claim_id"])
    expected = sorted(claims, key=lambda claim: claim["claim_id"])
    for endpoint, scope in ((alice, "about"), (bob, "incoming"), (alice, "relationships"), (bob, "relationships")):
        first = call("list_claims", **ref(endpoint), scope=scope, limit=2)
        assert first["items"] == expected[:2]
        cursor = first["next_cursor"]
        assert cursor
        last = call("list_claims", **ref(endpoint), scope=scope, cursor=cursor, limit=1)
        assert last == {"items": expected[2:], "next_cursor": None}

    incoming = call("list_claims", **ref(bob), scope="incoming", limit=1)["next_cursor"]
    refused("InvalidArgument", call, "list_claims", **ref(bob), cursor=incoming)
    refused("InvalidArgument", call, "list_claims", **ref(alice), scope="incoming", cursor=incoming)
    refused("InvalidArgument", call, "list_claims", object_type="card", object_id=bob["identity_id"],
            scope="incoming", cursor=incoming)
    refused("InvalidArgument", transport.call, "list_claims", project_id=transport.create_project("Other"),
            **ref(bob), scope="incoming", cursor=incoming)
    refused("InvalidArgument", call, "list_claims", **ref(bob), cursor="bad")
    for limit in (0, 1001):
        refused("InvalidArgument", call, "list_claims", **ref(bob), limit=limit)


def test_damaged_claim_is_not_an_argument_error(call):
    person = call("create_identity")
    saved = call("add_claim", claim=name(person, "Alice"))
    cid = saved["claim_id"]
    path = Path(call("get_project")["root_path"]) / "claims" / cid[:2] / cid[2:4] / f"{cid}.json"
    original = path.read_bytes()
    try:
        for damage in (original[:10], json.dumps({**json.loads(original), "version": 999}).encode()):
            path.write_bytes(damage)
            refused("DataCorrupted", call, "withdraw_claim", claim_id=cid)
            assert path.read_bytes() == damage
            assert call("get_claim", claim_id=cid) == saved
    finally:
        path.write_bytes(original)
    assert call("withdraw_claim", claim_id=cid)["withdrawn"]


def test_damaged_record_during_first_index(call):
    cid = "abcd0251-d601-49e8-809e-e3ff5a1df101"
    path = Path(call("get_project")["root_path"]) / "claims" / "ab" / "cd" / f"{cid}.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"{")
    try:
        refused("DataCorrupted", call, "list_identities")
        assert path.read_bytes() == b"{"
    finally:
        path.unlink()
    assert call("list_identities")["items"] == []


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
    assert call("list_claims", **ref(alice))["items"] == expected
    assert call("list_claims", **ref(bob), scope="incoming")["items"] == expected
    assert call("list_claims", **ref(bob), scope="relationships")["items"] == expected
    assert call("list_claims", **ref(alice), scope="relationships")["items"] == expected
    assert call("list_claims", **ref(bob))["items"] == []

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


def test_card_roles_follow_people_through_renames_and_trash(call):
    alice, bob = call("create_identity"), call("create_identity")
    words = "Alice Jones promised to send Bob the Birmingham catalogue."
    card = call("create_card", card={"title": "Letter", "content": words})
    source = {"card_id": card["card_id"]}

    def backlinks(person, **query):
        return call("list_identity_backlinks", identity_id=person["identity_id"], **query)

    def target(person, role):
        return {"target_type": "identity", "target_id": person["identity_id"], "kind": role}

    def add(person, role, **options):
        return call("add_card_link", **source, link={**target(person, role), **options})

    old = call("add_claim", claim=name(alice, "Alice Jones"))
    call("set_preferred_name", identity_id=alice["identity_id"],
         choice={"expected_claim_id": None, "claim_id": old["claim_id"]})
    about = add(alice, "about", created_at=10, label="First reading")
    assert about["source_type"] == "card" and about["source_id"] == card["card_id"]
    assert about["target_project_id"] == about["source_project_id"] == card["project_id"]
    assert add(alice, "about", label="Ignore", if_absent=True) == about
    revised = add(alice, "about", label="Confirmed", created_at=20)
    assert revised == {**about, "label": "Confirmed"}
    mentioned = add(bob, "mentions", created_at=30)
    wrong = add(bob, "authored_by", created_at=40)
    assert backlinks(bob) == [wrong, mentioned]
    assert backlinks(alice) == [revised]

    new = call("add_claim", claim=name(alice, "Alice Smith"))
    call("set_preferred_name", identity_id=alice["identity_id"],
         choice={"expected_claim_id": old["claim_id"], "claim_id": new["claim_id"]})
    assert call("list_card_links", **source) == [wrong, mentioned, revised]
    author = add(alice, "authored_by", created_at=50)
    remaining = call("remove_card_link", **source, **target(bob, "authored_by"))
    assert remaining == [author, mentioned, revised]
    assert call("remove_card_link", **source, **target(bob, "authored_by")) == remaining
    assert backlinks(alice) == [author, revised]
    assert backlinks(bob) == [mentioned]
    assert call("get_card", card_id=author["source_id"])["content"] == words

    call("trash_card", **source)
    assert backlinks(alice) == []
    assert backlinks(alice, include_deleted=True) == [author, revised]
    refused("NotFound", call, "list_card_links", **source)
    call("restore_card", **source)
    assert backlinks(alice) == [author, revised]
    assert call("list_card_links", **source) == remaining
    call("trash_card", **source)
    call("delete_project_trash_item", type="card", id=card["card_id"])
    assert backlinks(alice, include_deleted=True) == backlinks(bob, include_deleted=True) == []


def test_card_links_stay_in_the_project(transport, call):
    other = transport.create_project("Other")
    foreign = transport.call("create_identity", project_id=other)
    local = call("create_identity")
    source = {"card_id": call("create_card", card={"title": "Local"})["card_id"]}
    target = {"target_type": "identity", "target_id": foreign["identity_id"]}
    refused("NotFound", call, "add_card_link", **source, link=target)
    refused("NotFound", call, "list_identity_backlinks", identity_id=foreign["identity_id"])
    outside = {**target, "target_project_id": other}
    refused("InvalidArgument", call, "add_card_link", **source, link=outside)
    refused("InvalidArgument", call, "remove_card_link", **source, **outside)
    assert call("list_card_links", **source) == []
    assert transport.call("list_identity_backlinks", project_id=other, identity_id=foreign["identity_id"]) == []
    made = call("add_card_link", **source, link={**target, "target_id": local["identity_id"],
                                                "target_project_id": local["project_id"]})
    assert call("list_identity_backlinks", identity_id=local["identity_id"]) == [made]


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
    assert call("list_claims", **ref(local))["items"] == []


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
        assert call("list_claims", **book_ref)["items"] == []
    finally:
        lock.unlink()
    saved = call("add_claim", claim=statement)
    assert call("list_claims", **book_ref)["items"] == [saved]
    assert call("list_claims", **ref(alice), scope="incoming")["items"] == [saved]
    refused("InvalidArgument", call, "add_claim", claim=name(alice, "A", corrects=saved["claim_id"]))
    refused("InvalidArgument", call, "add_claim", claim={**statement, "property": "known_as"})
    both = call("add_claim", claim={**statement, "subject": ref(alice), "property": "cites", "source": book_ref})
    assert call("list_claims", **ref(alice), scope="relationships")["items"] == sorted(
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
                           ("list_identity_backlinks", {"identity_id": alice["identity_id"]}),
                           ("get_claim", {"claim_id": saved["claim_id"]}), ("list_claims", ref(alice)),
                           ("create_identity", {}), ("add_claim", {"claim": name(alice, "A")}),
                           ("set_preferred_name", {"identity_id": alice["identity_id"],
                                                   "choice": {"expected_claim_id": None, "claim_id": saved["claim_id"]}}),
                           ("withdraw_claim", {"claim_id": saved["claim_id"]})):
            refused("KeyMissing", transport.call, op, project_id=pid, **fields)
    finally:
        key.with_suffix(".away").rename(key)
    assert transport.call("get_claim", project_id=pid, claim_id=saved["claim_id"]) == saved
