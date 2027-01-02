"""The same project people and evidence through the C API and daemon HTTP."""

import json
import os
import subprocess
import sys
import time
from datetime import UTC, datetime, timedelta
from pathlib import Path

import pytest

from compiler.ir import ContractView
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


def refused(expected_kind, call, operation, **args):
    with pytest.raises(OperationError) as error:
        call(operation, **args)
    assert error.value.kind == expected_kind, error.value


@pytest.fixture
def call(transport):
    project = transport.create_project("People")
    return lambda operation, **args: transport.call(operation, project_id=project, **args)


def test_my_identity_is_private_to_the_owner():
    contract = ContractView.model_validate(IR)
    for name in ("get_my_identity", "set_my_identity", "get_my_commit_author", "set_my_commit_author"):
        operation = contract.operation(name)
        assert operation.authority is None
        assert operation.mcp is None


def test_my_identity(call, transport):
    alice = call("create_identity")
    another = call("create_identity")
    for person in (alice, another):
        assert call("add_claim", claim=name(person, "Alice"))["asserted_by"] is None
    unset = {"project_id": alice["project_id"], "identity_id": None, "available": False}
    assert call("get_my_identity") == unset
    other_project = transport.create_project("Other")
    foreign = transport.call("create_identity", project_id=other_project)
    refused("NotFound", call, "set_my_identity",
            choice={"expected_identity_id": None, "identity_id": foreign["identity_id"]})
    refused("NotFound", transport.call, "get_my_identity", project_id="unknown")
    first = {"expected_identity_id": None, "identity_id": alice["identity_id"]}
    selected = call("set_my_identity", choice=first)
    assert selected == {**unset, "identity_id": alice["identity_id"], "available": True}
    assert call("get_my_identity") == selected
    assert transport.call("get_my_identity", project_id=other_project)["identity_id"] is None
    # The client opts in only when recording the owner's own statement.
    claim = call("add_claim", claim=name(another, "Ally", asserted_by=selected["identity_id"]))
    assert claim["asserted_by"] == alice["identity_id"]
    assert call("add_claim", claim=name(another, "A."))["asserted_by"] is None
    second = {"expected_identity_id": alice["identity_id"], "identity_id": another["identity_id"]}
    assert call("set_my_identity", choice=second)["identity_id"] == another["identity_id"]
    refused("Conflict", call, "set_my_identity", choice=first)
    assert call("get_my_identity")["identity_id"] == another["identity_id"]
    clear = {"expected_identity_id": another["identity_id"], "identity_id": None}
    assert call("set_my_identity", choice=clear) == unset
    assert call("get_my_identity") == unset
    assert call("get_claim", claim_id=claim["claim_id"]) == claim
    assert call("get_identity", identity_id=alice["identity_id"]) == alice


def test_my_commit_author(call, transport):
    project = call("get_project")
    other = transport.create_project("Separate checkout")

    def git(*args):
        return subprocess.check_output(["git", "-C", project["root_path"], *args], text=True).strip()

    def choose(preview):
        return call("set_my_commit_author", choice={
            "expected_revision": preview["revision"], "mode": preview["mode"],
            "name": preview["name"], "email": preview["email"],
        })

    # No setup is needed for the first save. Private "me" is independent.
    initial = call("get_my_commit_author")
    assert initial["mode"] == "automatic" and initial["revision"] is None
    alice = call("create_identity")["identity_id"]
    me = call("set_my_identity", choice={"expected_identity_id": None, "identity_id": alice})
    assert call("get_my_commit_author") == initial
    before = call("list_git_authors")["items"]
    assert before[0]["email"] == initial["email"]
    head = git("rev-parse", "HEAD")
    proposal = call("get_my_commit_author", preview="pseudonym")
    assert proposal["email"].endswith("@holder.invalid")
    assert call("get_my_commit_author") == initial
    alias = choose(proposal)
    assert alias["revision"] and alias == {**proposal, "revision": alias["revision"]}
    assert call("get_my_commit_author") == alias
    assert transport.call("get_my_commit_author", project_id=other)["revision"] is None
    assert transport.call("get_my_commit_author", project_id=other, preview="pseudonym")["email"] != alias["email"]
    assert git("rev-parse", "HEAD") == head
    assert not call("list_git_author_claims")["items"]
    refused("Conflict", call, "set_my_commit_author", choice={
        "expected_revision": None, "mode": "anonymous", "name": "Holder", "email": "holder@localhost",
    })
    for bad_name, bad_email in (("Alice", "HOLDER@localhost"), ("A<lice", "a@example.org"),
                                ("Alice", "x\ny@example.org"), (" ", "a@example.org"), ("Alice", "invalid")):
        refused("InvalidArgument", call, "set_my_commit_author", choice={
            "expected_revision": alias["revision"], "mode": "custom", "name": bad_name, "email": bad_email,
        })
    assert call("get_my_commit_author") == alias
    call("create_card", card={"title": "Before linking", "content": "One"})
    saved = git("rev-parse", "HEAD")
    assert git("show", "-s", "--format=%an <%ae> %cn <%ce>") == " ".join(
        [f"Contributor <{alias['email']}>"] * 2)
    assert call("list_git_contributors")["items"][0]["state"] == "unknown"
    call("confirm_git_author", confirmation={"identity_id": alice, "asserted_by": alice,
                                             "name": alias["name"], "email": alias["email"]})
    assert call("list_git_contributors")["items"][0]["identity_id"] == alice
    custom = choose({**alias, "mode": "custom", "name": "A. Author", "email": "a@example.org"})
    assert custom["source"] == "custom"
    call("create_card", card={"title": "New credit", "content": "Two"})
    assert git("show", "-s", "--format=%an <%ae>") == "A. Author <a@example.org>"
    assert call("get_my_commit_author", preview="pseudonym")["email"] == alias["email"]
    choose(call("get_my_commit_author", preview="anonymous"))
    call("create_card", card={"title": "Anonymous", "content": "Three"})
    assert call("list_git_contributors")["items"][0]["state"] == "fallback"
    assert git("show", "-s", "--format=%ae", saved) == alias["email"]
    assert call("list_git_authors")["items"][-len(before):] == before
    assert call("get_my_identity") == me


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
    card = call("create_card", card={"title": "Notes"})["card_id"]
    paper = call("create_resource", resource={"type": "book", "label": "Book"})["resource_id"]

    def history():
        return (
            call("list_project_history")["activities"][0],
            call("list_card_history", card_id=card)["entries"][0],
            call("list_resource_history", resource_id=paper)["revisions"][0],
        )

    before = history()
    cid = "abcd0251-d601-49e8-809e-e3ff5a1df101"
    path = Path(call("get_project")["root_path"]) / "claims" / "ab" / "cd" / f"{cid}.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"{")
    try:
        refused("DataCorrupted", call, "list_identities")
        # No partial matches, and the Git history needed to investigate is still readable.
        damaged = history()
        for row, previous in zip(damaged, before, strict=True):
            assert row["author"] == {k: v for k, v in previous["author"].items() if k != "attribution"}
        assert "attribution" not in damaged[1]["saves"][0]
        assert path.read_bytes() == b"{"
    finally:
        path.unlink()
    assert call("list_identities")["items"] == []
    assert history() == before


def test_history_when_people_refuses_a_symlink(call):
    root = Path(call("get_project")["root_path"])
    before = call("list_project_history")["activities"][0]
    link = root / "claims" / "link"
    link.parent.mkdir(parents=True, exist_ok=True)
    try:
        link.symlink_to(root / "missing.json")
    except OSError as error:
        if sys.platform == "win32":
            pytest.skip(f"Windows did not permit creating a symlink: {error}")
        raise
    try:
        row = call("list_project_history")["activities"][0]
        assert row["oid"] == before["oid"]
        assert "attribution" not in row["author"]
        assert link.is_symlink()
    finally:
        link.unlink()
    assert call("list_project_history")["activities"][0] == before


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


def named(call, spelling):
    person = call("create_identity")
    claim = call("add_claim", claim=name(person, spelling))
    return call("set_preferred_name", identity_id=person["identity_id"],
                choice={"expected_claim_id": None, "claim_id": claim["claim_id"]})


def person_link(person, kind="mentions"):
    return {"target_type": "identity", "target_id": person["identity_id"], "kind": kind}


def test_find_people_by_linked_card(transport, call):
    alice, namesake = named(call, "Alice"), named(call, "Alice")
    conference = call("create_card", card={"title": "Birmingham conference",
                                          "content": "We discussed digitising manuscripts."})["card_id"]
    promise = call("create_card", card={"title": "Follow up", "content": "I promised to send the catalogue."})["card_id"]
    call("create_card", card={"title": "Unlinked manuscripts"})
    call("add_card_link", card_id=conference, link=person_link(alice))
    call("add_card_link", card_id=promise, link=person_link(alice, "promised_to"))

    def search():
        hit, = call("search_identities", q="manuscripts")["items"]
        return hit

    hit = search()
    assert hit["identity_id"] == alice["identity_id"]
    assert hit["preferred_name"] == "Alice" and hit["matched_name"] is None
    assert hit["matching_card_count"] == 1
    assert hit["cards"] == [{"card_id": conference, "title": "Birmingham conference",
                             "excerpt": "We discussed digitising [manuscripts].", "roles": ["mentions"], "role_count": 1,
                             "phrase_match": True}]
    links = call("list_identity_backlinks", identity_id=hit["identity_id"])
    follow_up, = [link["source_id"] for link in links if link["kind"] == "promised_to"]
    assert call("get_card", card_id=follow_up)["content"] == "I promised to send the catalogue."

    new = call("add_claim", claim=name(alice, "Alice Smith"))
    call("set_preferred_name", identity_id=alice["identity_id"],
         choice={"expected_claim_id": alice["preferred_name_claim_id"], "claim_id": new["claim_id"]})
    assert search() == {**hit, "preferred_name": "Alice Smith"}
    call("remove_card_link", card_id=conference, **person_link(alice))
    assert call("search_identities", q="manuscripts")["items"] == []
    call("add_card_link", card_id=conference, link=person_link(namesake))
    corrected = {**hit, "identity_id": namesake["identity_id"]}
    assert search() == corrected
    transport.call("rebuild_project", request={"project_id": alice["project_id"]})
    assert search() == corrected
    call("trash_card", card_id=conference)
    assert call("search_identities", q="manuscripts")["items"] == []
    call("restore_card", card_id=conference)
    assert search() == corrected


def test_identity_search_ranking_and_paging(transport, call):
    exact, alias, prefix = named(call, "Alice"), named(call, "Amélie"), named(call, "Alice Smith")
    old = call("add_claim", claim=name(alias, "  aLiCe  "))
    call("add_claim", claim=name(alias, "Alice Jones"))
    assert call("search_identities", q=" AME\u0301L")["items"][0]["preferred_name"] == "Amélie"
    by_card = [call("create_identity") for _ in range(2)]
    evidence = []
    for _ in range(4):
        card_id = call("create_card", card={"title": "Alice in archives"})["card_id"]
        evidence.append(card_id)
        for person in (exact, *by_card):
            call("add_card_link", card_id=card_id, link=person_link(person))
        for kind in ("about", "cites", "revised_by"):
            call("add_card_link", card_id=card_id, link=person_link(exact, kind))

    other = transport.create_project("Elsewhere")
    outside = transport.call("create_identity", project_id=other)
    transport.call("add_claim", project_id=other, claim=name(outside, "Alice"))
    card = transport.call("create_card", project_id=other, card={"title": "Alice private"})
    transport.call("add_card_link", project_id=other, card_id=card["card_id"], link=person_link(outside))
    assert call("search_identities", q="private")["items"] == []

    def search(**args):
        return call("search_identities", q="Alice", **args)

    all_hits = search()["items"]
    ids = [hit["identity_id"] for hit in all_hits]
    assert ids == (sorted([exact["identity_id"], alias["identity_id"]]) + [prefix["identity_id"]]
                   + sorted(person["identity_id"] for person in by_card))
    first = search(limit=1)
    cursor = first["next_cursor"]
    assert cursor
    refused("InvalidArgument", call, "search_identities", q="other", cursor=cursor)
    refused("InvalidArgument", transport.call, "search_identities", project_id=other, q="Alice", cursor=cursor)
    refused("InvalidArgument", call, "search_identities", q="Alice", cursor="ff")
    for query in (" \u2003 ", "a" * 257):
        refused("InvalidArgument", call, "search_identities", q=query)
    for limit in (0, 101):
        refused("InvalidArgument", call, "search_identities", q="Alice", limit=limit)
    for expected in all_hits[1:]:
        page = search(limit=1, cursor=cursor)
        assert page["items"] == [expected]
        cursor = page["next_cursor"]
    assert cursor is None
    exact_hit = all_hits[ids.index(exact["identity_id"])]
    assert exact_hit["matched_name"]["preferred"]
    assert exact_hit["matching_card_count"] == 4
    assert [card["card_id"] for card in exact_hit["cards"]] == sorted(evidence)[:3]
    for card in exact_hit["cards"]:
        assert card["excerpt"] == "[Alice] in archives"
        assert card["roles"] == ["about", "cites", "mentions"] and card["role_count"] == 4
    assert all_hits[ids.index(alias["identity_id"])]["matched_name"] == {
        "name": "  aLiCe  ", "claim_id": old["claim_id"], "preferred": False, "spelling_variant": False}
    assert all_hits[-1]["preferred_name"] is None and all_hits[-1]["matched_name"] is None
    call("withdraw_claim", claim_id=old["claim_id"])
    assert next(h for h in search()["items"] if h["identity_id"] == alias["identity_id"])["matched_name"]["name"] == "Alice Jones"
    call("withdraw_claim", claim_id=exact["preferred_name_claim_id"])
    assert next(h for h in search()["items"] if h["identity_id"] == exact["identity_id"])["preferred_name"] is None


def test_search_by_any_name_word(transport, call):
    exact = named(call, "Smith")
    initial = named(call, "Smith Alice")
    alice = named(call, "Alice Louise Smith")
    other = named(call, "Alice Louise Smith")
    alias = named(call, "A. Jones")
    old = call("add_claim", claim=name(alias, "Jo Smith", validity={"kind": "until", "valid_until": -100}))
    # An earlier folded spelling at a later word must not displace the better match.
    call("add_claim", claim=name(initial, "A Smith"))
    call("add_claim", claim=name(exact, "Smith John"))
    named(call, "Alice Goldsmith")
    by_card = call("create_identity")
    source = call("create_card", card={"title": "Smith papers"})["card_id"]
    for person in (alice, by_card):
        call("add_card_link", card_id=source, link=person_link(person))
    outside = transport.create_project("Other people")
    foreign = transport.call("create_identity", project_id=outside)
    transport.call("add_claim", project_id=outside, claim=name(foreign, "John Smith"))

    def search(q, **options):
        return call("search_identities", q=q, **options)

    later = sorted(p["identity_id"] for p in (alice, other, alias))
    expected = [exact["identity_id"], initial["identity_id"], *later, by_card["identity_id"]]
    people = search("Smith")["items"]
    assert [hit["identity_id"] for hit in people] == expected
    assert [hit["matched_name"]["name"] for hit in people[:2]] == ["Smith", "Smith Alice"]
    assert people[expected.index(alice["identity_id"])]["cards"][0]["card_id"] == source
    match = people[expected.index(alias["identity_id"])]
    assert match["preferred_name"] == "A. Jones"
    assert match["matched_name"] == {"claim_id": old["claim_id"], "name": "Jo Smith", "preferred": False,
                                     "spelling_variant": False}
    assert people[-1]["matched_name"] is None
    page = search("Smith", limit=1)
    for index, hit in enumerate(people):
        assert page["items"] == [hit]
        if index + 1 < len(people):
            assert page["next_cursor"]
            page = search("Smith", limit=1, cursor=page["next_cursor"])
    assert page["next_cursor"] is None

    assert [h["identity_id"] for h in search(" Smi ")["items"]] == sorted(expected[:2]) + later
    for q in ("lou", "LOUISE sm"):
        assert {h["identity_id"] for h in search(q)["items"]} == {p["identity_id"] for p in (alice, other)}
    assert search("mith")["items"] == []
    assert call("list_identities", name="Smith")["items"] == [exact]

    call("withdraw_claim", claim_id=old["claim_id"])
    remaining = [h for h in people if h != match]
    assert search("Smith")["items"] == remaining
    transport.call("rebuild_project", request={"project_id": alice["project_id"]})
    assert search("Smith")["items"] == remaining


def test_name_word_boundaries(call):
    for spelling, query in (("Zoë de la Cruz", "de la cr"), ("Zoë de la Cruz", "Cruz"),
                            ("Renée\u2003Straße", "STRASSE"), ("Alice Marie-José", "JOSE\u0301"),
                            ("李 明", "明"), ("Maeve O’Neill", "o’ne"), ("Jean Jean Smith", "Jean Sm")):
        person = named(call, spelling)
        hit, = call("search_identities", q=query)["items"]
        assert hit["identity_id"] == person["identity_id"]
        assert hit["matched_name"]["name"] == spelling
        call("withdraw_claim", claim_id=person["preferred_name_claim_id"])
        assert call("search_identities", q=query)["items"] == []



def test_spelling_variants_rank_after_original_names(transport, call):
    exact = named(call, "Jose")
    prefix = named(call, "Josef")
    later = named(call, "María Jose")
    accent = named(call, "José")
    decomposed = named(call, "Jose\u0301")
    accent_prefix = named(call, "José Luis")
    alias = named(call, "Sam")
    old = call("add_claim", claim=name(alias, "María José"))
    # A closer alias should win over a whole name reached only by dropping accents.
    call("add_claim", claim=name(later, "José"))
    by_card = call("create_identity")
    source = call("create_card", card={"title": "Jose in Madrid"})["card_id"]
    for person in (by_card, accent):
        call("add_card_link", card_id=source, link=person_link(person))

    def search(q="Jose", **options):
        return call("search_identities", q=q, **options)

    tied = sorted([accent, decomposed], key=lambda p: p["identity_id"])
    expected = [exact, prefix, later, *tied, accent_prefix, alias, by_card]
    hits = search()["items"]
    assert [h["identity_id"] for h in hits] == [p["identity_id"] for p in expected]
    assert [h["matched_name"]["spelling_variant"] for h in hits[:-1]] == [False] * 3 + [True] * 4
    assert hits[2]["matched_name"]["name"] == "María Jose"
    assert {h["matched_name"]["name"] for h in hits[3:5]} == {"José", "Jose\u0301"}
    assert next(h for h in hits if h["identity_id"] == accent["identity_id"])["cards"][0]["card_id"] == source
    assert hits[-2]["matched_name"] == {"claim_id": old["claim_id"], "name": "María José",
                                        "preferred": False, "spelling_variant": True}
    assert hits[-1]["matched_name"] is None
    assert call("list_identities", name="JOSE")["items"] == [exact]
    assert call("list_identities", name="josé")["items"] == sorted([*tied, later], key=lambda p: p["identity_id"])
    reverse = search(" JOSE\u0301 ")["items"]
    assert all(not h["matched_name"]["spelling_variant"] for h in reverse[:3])
    assert next(h for h in reverse if h["identity_id"] == exact["identity_id"])["matched_name"]["spelling_variant"]

    cursor = None
    for hit in hits:
        page = search(limit=1, **({"cursor": cursor} if cursor else {}))
        assert page["items"] == [hit]
        cursor = page["next_cursor"]
    assert cursor is None
    call("withdraw_claim", claim_id=old["claim_id"])
    assert search()["items"] == hits[:-2] + hits[-1:]
    transport.call("rebuild_project", request={"project_id": exact["project_id"]})
    assert search()["items"] == hits[:-2] + hits[-1:]


def test_apostrophes_and_accents_in_name_words(call):
    person = named(call, "Seán O’Neill Müller")
    for q, variant in (("Sean", True), ("SEA\u0301N", False), ("Seán O'Ne", True),
                       ("O'Neill", True), ("O’Ne", False), ("O'Neill Mul", True),
                       ("O’Neill Müller", False), ("muller", True), ("MÜLLER", False)):
        hit, = call("search_identities", q=q)["items"]
        assert hit["identity_id"] == person["identity_id"]
        assert hit["matched_name"]["spelling_variant"] is variant
        assert hit["matched_name"]["name"] == "Seán O’Neill Müller"
    other = named(call, "Seán O'Neill Müller")
    for q, expected in (("O'Neill", other), ("O’Neill", person)):
        first, second = call("search_identities", q=q)["items"]
        assert first["identity_id"] == expected["identity_id"]
        assert not first["matched_name"]["spelling_variant"]
        assert second["matched_name"]["spelling_variant"]
    for spelling in ("Łukasz", "Йосип", "がく", "किरण"):
        named(call, spelling)
    for q in ("ONeill", "Neill", "Lukasz", "Иосип", "かく", "करण"):
        assert call("search_identities", q=q)["items"] == []



def test_identity_search_uses_best_card_relevance(call):
    # Put the stronger match last by ID so the test distinguishes relevance from ID order.
    weak, strong = sorted([call("create_identity") for _ in range(2)], key=lambda p: p["identity_id"])
    cards = []
    for text in ("telescope lens focal length", "telescope telescope telescope brass"):
        card = call("create_card", card={"title": "Instrument", "content": text})["card_id"]
        cards.append(card)
        call("add_card_link", card_id=card, link=person_link(strong))
    call("add_card_link", card_id=cards[0], link=person_link(weak))
    call("add_card_tag", card_id=cards[0], tag="optics")
    tagged = call("search_identities", q="optics")["items"]
    assert len(tagged) == 2
    assert all("[optics]" in hit["cards"][0]["excerpt"] for hit in tagged)
    first = call("search_identities", q="telescope", limit=1)
    best, = first["items"]
    assert best["identity_id"] == strong["identity_id"]
    assert [card["card_id"] for card in best["cards"]] == cards[::-1]
    assert first["next_cursor"]
    last = call("search_identities", q="telescope", cursor=first["next_cursor"])
    assert [hit["identity_id"] for hit in last["items"]] == [weak["identity_id"]]
    assert last["next_cursor"] is None



def test_linked_card_word_order(transport, call):
    phrase = "digitised manuscripts"
    alias, exact, reverse, split = [call("create_identity") for _ in range(4)]
    call("add_claim", claim=name(alias, phrase))
    named(call, "Manuscripts Digitised")

    def link(person, title):
        card = call("create_card", card={"title": title})["card_id"]
        call("add_card_link", card_id=card, link=person_link(person))
        return card

    direct = link(exact, "On digitised manuscripts")
    conference = link(reverse, "Manuscripts digitised in Birmingham")
    call("add_card_link", card_id=conference, link=person_link(reverse, "spoke_at"))
    link(split, "Digitised")
    link(split, "Manuscripts")

    def search(**options):
        return call("search_identities", q=phrase, **options)

    # A phrase anywhere in the eligible cards rules out looser matches, even on later pages.
    first = search(limit=1)
    assert first["items"][0]["identity_id"] == alias["identity_id"]
    assert first["next_cursor"]
    last = search(limit=1, cursor=first["next_cursor"])
    hit, = last["items"]
    assert last["next_cursor"] is None
    assert hit["identity_id"] == exact["identity_id"]
    card, = hit["cards"]
    assert card["phrase_match"] and card["excerpt"] == "On [digitised manuscripts]"

    # A name, an unlinked card, a trashed card and another project's note cannot block the fallback.
    call("trash_card", card_id=direct)
    call("create_card", card={"title": phrase})
    other = transport.create_project("Other conference")
    foreign = transport.call("create_identity", project_id=other)
    outside = transport.call("create_card", project_id=other, card={"title": phrase})
    transport.call("add_card_link", project_id=other, card_id=outside["card_id"], link=person_link(foreign))
    by_name, by_card = search()["items"]
    assert by_name == first["items"][0]
    assert by_card["identity_id"] == reverse["identity_id"]
    assert by_card["matched_name"] is None and by_card["matching_card_count"] == 1
    assert by_card["cards"] == [{"card_id": conference, "title": "Manuscripts digitised in Birmingham",
                                 "excerpt": "[Manuscripts] [digitised] in Birmingham", "phrase_match": False,
                                 "roles": ["mentions", "spoke_at"], "role_count": 2}]
    call("restore_card", card_id=direct)
    assert search()["items"] == [by_name, hit]


def test_all_words_on_one_card(transport, call):
    # All three words can be in different indexed fields. Tied people share the evidence.
    alias = named(call, "Café catalogue Birmingham")
    people = [alias, call("create_identity"), call("create_identity")]
    card = call("create_card", card={"title": "Café", "content": "Discussed the catalogue."})["card_id"]
    for person in people:
        call("add_card_link", card_id=card, link=person_link(person))

    def search(**options):
        return call("search_identities", q="cafe catalogue Birmingham", **options)

    before, = search()["items"]
    assert before["matched_name"]["spelling_variant"] and not before["cards"]
    call("add_card_tag", card_id=card, tag="Birmingham")
    hits = search()["items"]
    assert hits[0]["matched_name"] == before["matched_name"]
    assert [hit["identity_id"] for hit in hits] == [alias["identity_id"]] + sorted(p["identity_id"] for p in people[1:])
    cursor = None
    for hit in hits:
        evidence, = hit["cards"]
        assert evidence["card_id"] == card and not evidence["phrase_match"]
        page = search(limit=1, cursor=cursor)
        assert page["items"] == [hit]
        cursor = page["next_cursor"]
    assert cursor is None
    transport.call("rebuild_project", request={"project_id": people[0]["project_id"]})
    assert search()["items"] == hits


def test_identity_search_literal_phrases(call):
    person = named(call, 'A%_ "Ace"')
    named(call, "Another")
    assert [h["identity_id"] for h in call("search_identities", q="A%_")["items"]] == [person["identity_id"]]
    card = call("create_card", card={"title": "Research", "content": 'Alice said "tea OR coffee".'})
    call("add_card_link", card_id=card["card_id"], link=person_link(person))
    assert call("search_identities", q='"tea OR coffee"')["items"][0]["identity_id"] == person["identity_id"]
    for query in ('"', "*", "tea OR water", "coffee AND tea", "tea tea", "tea cof*"):
        assert call("search_identities", q=query)["items"] == []
    for query in ('"coffee OR tea"', 'said coffee', 'coffee "tea', "coffee,tea"):
        hit, = call("search_identities", q=query)["items"]
        assert hit["identity_id"] == person["identity_id"]
        assert not hit["cards"][0]["phrase_match"]


@pytest.mark.parametrize("answer", [None, "1", "new", ""])
def test_people_example(answer):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run the example")
    daemon = shared_daemon(binary)
    client = Http(IR, load_contract(CONTRACT, "interface"), daemon)
    project = client.create_project("Conference example")
    script = CONTRACT.parent / "api/examples/people.py"
    command = [sys.executable, script, project, "--server-file", daemon.directory / "data/holder/server/holder.json"]
    if answer is not None:
        command.append("--as-me")
    output = subprocess.check_output(command, input=(answer or "") + "\n", text=True, timeout=60)
    assert output.count("Name match Alice ") == 2
    assert "Follow up I promised to send her the catalogue." in output
    assert "Paper A survey of medieval bindings." in output
    assert "Promised to Alice Send the catalogue " in output
    assert "Paper now linked to the other Alice " in output
    notes = [line for line in output.splitlines() if "Birmingham conference" in line]
    assert len(notes) == 4 and all("[manuscripts] [digitised]" in line for line in notes)
    assert notes[1] == notes[0].replace("Alice ", "Alice Smith ")
    assert notes[2] == notes[3] == notes[1].replace("mentions", "spoke_at")
    me = client.call("get_my_identity", project_id=project)
    people = client.call("list_identities", project_id=project)["items"]
    assert len(people) == (3 if answer == "new" else 2)
    assert me["available"] == bool(answer)
    if answer == "1":
        assert me["identity_id"] == people[0]["identity_id"]
    claims = [c for person in people for c in client.call("list_claims", project_id=project, **ref(person))["items"]
              if c["property"] == "met_in"]
    assert len(claims) == 2
    assert all(c["asserted_by"] == me["identity_id"] for c in claims)
    if answer == "new":
        again = subprocess.check_output(command, input="", text=True, timeout=60)
        assert "Who are you?" not in again
        assert client.call("get_my_identity", project_id=project) == me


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


def test_git_author_history(call):
    root = call("get_project")["root_path"]
    early = {"name": "Bob Jones", "email": "2+bob@users.noreply.github.com"}
    later = {"name": "B. Jones", "email": "work@example.org"}
    fallback = {"name": "Holder", "email": "holder@localhost"}
    unknown = {"state": "unknown", "identity_id": None, "display_name": None}

    def git(*args):
        return subprocess.run(["git", "-C", root, *args], text=True, check=True, capture_output=True).stdout.strip()

    def configure(author):
        git("config", "user.name", author["name"])
        git("config", "user.email", author["email"])

    def date_fixture(when):
        # Reproduce imported saves whose author and committer times differ in this disposable project.
        git("commit", "--amend", "--no-edit", "--no-gpg-sign", "--date", f"{when} +0000")
        return git("rev-parse", "HEAD")

    configure(early)
    card = call("create_card", card={"title": "Notes"})["card_id"]
    c1 = date_fixture(1700000000)
    paper = call("create_resource", resource={"type": "book", "label": "First"})["resource_id"]
    r1 = date_fixture(1700000001)
    configure(later)
    call("update_card", card_id=card, update={"title": "Work", "overwrite": True})
    c2 = date_fixture(1700000002)
    call("update_resource", resource_id=paper, update={"label": "Work"})
    r2 = date_fixture(1700000003)
    configure(fallback)
    call("update_card", card_id=card, update={"title": "Last", "overwrite": True})
    c3 = git("rev-parse", "HEAD")
    call("update_resource", resource_id=paper, update={"label": "Last"})
    r3 = git("rev-parse", "HEAD")

    def history(first, second):
        head = git("rev-parse", "HEAD")
        project = {row["oid"]: row for row in call("list_project_history")["activities"]}
        cards = call("list_card_history", card_id=card)["entries"]
        works = call("list_resource_history", resource_id=paper)["revisions"]
        assert [row["last_oid"] for row in cards] == [c3, c2, c1]
        assert [row["oid"] for row in works] == [r3, r2, r1]
        for entry, work, raw, expected in zip(cards, works, (fallback, later, early), (unknown, second, first), strict=True):
            save, = entry["saves"]
            assert entry["author"] == project[save["oid"]]["author"] == work["author"] == project[work["oid"]]["author"]
            assert entry["author"]["name"] == raw["name"]
            assert entry["author"]["email"] == raw["email"]
            assert entry["author"]["attribution"] == save["attribution"] == expected
            assert work["authored_at"] == project[work["oid"]]["authored_at"]
        assert works[2]["authored_at"] == 1700000001
        assert works[2]["committed_at"] != works[2]["authored_at"]
        assert cards[2]["author"]["username"] == "bob"
        assert git("rev-parse", "HEAD") == head

    history(unknown, unknown)
    bob = named(call, "Robert Jones")
    person = bob["identity_id"]
    resolved = {"state": "resolved", "identity_id": person, "display_name": "Robert Jones"}
    period = {"kind": "until", "valid_until": 1700000002}
    old = call("confirm_git_author", confirmation={**early, "identity_id": person, "validity": period})
    call("confirm_git_author", confirmation={**later, "identity_id": person})
    history(resolved, resolved)
    other = call("create_identity")["identity_id"]
    disputed = call("confirm_git_author", confirmation={**later, "identity_id": other})
    history(resolved, {**unknown, "state": "ambiguous"})
    call("withdraw_claim", claim_id=disputed["claim_id"])
    replacement = call("add_claim", claim=name(bob, "Bob"))
    call("set_preferred_name", identity_id=person, choice={
        "expected_claim_id": bob["preferred_name_claim_id"], "claim_id": replacement["claim_id"]})
    renamed = {**resolved, "display_name": "Bob"}
    history(renamed, renamed)
    call("withdraw_claim", claim_id=old["claim_id"])
    history(unknown, renamed)
    call("withdraw_claim", claim_id=replacement["claim_id"])
    history(unknown, {**renamed, "display_name": None})


def test_git_author_autosave_handover(call):
    root = call("get_project")["root_path"]

    def git(*args):
        return subprocess.run(["git", "-C", root, *args], text=True, check=True, capture_output=True).stdout.strip()

    git("config", "user.name", "Editor")
    git("config", "user.email", "desk@example.org")
    card = call("create_card", card={"title": "Article"})["card_id"]
    oids = []
    for when, title in ((1700000000, "Draft"), (1700000001, "Final")):
        call("update_card", card_id=card, update={"title": title, "overwrite": True})
        git("commit", "--amend", "--no-edit", "--no-gpg-sign", "--date", f"{when} +0000")
        oids.append(git("rev-parse", "HEAD"))

    def page(**args):
        return call("list_card_history", card_id=card, limit=1, **args)

    before = page()
    grouped, = before["entries"]
    assert grouped["commit_count"] == 2
    assert [s["oid"] for s in grouped["saves"]] == oids
    assert before["next_cursor"]
    older = page(cursor=before["next_cursor"])["entries"][0]["last_oid"]
    authors = []
    for label, validity in (("Alice", {"kind": "until", "valid_until": 1700000001}),
                            ("Bob", {"kind": "from", "valid_from": 1700000001, "duration_seconds": None})):
        person = named(call, label)["identity_id"]
        call("confirm_git_author", confirmation={"name": "Editor", "email": "desk@example.org",
                                                 "identity_id": person, "validity": validity})
        authors.append({"state": "resolved", "identity_id": person, "display_name": label})
    after = page()
    entry, = after["entries"]
    assert entry["author"]["attribution"] == {"state": "mixed", "identity_id": None, "display_name": None}
    assert [s["attribution"] for s in entry["saves"]] == authors
    assert [s["oid"] for s in entry["saves"]] == oids
    assert entry["first_oid"] == oids[0] and entry["last_oid"] == oids[1] and entry["commit_count"] == 2
    assert page(cursor=before["next_cursor"])["entries"][0]["last_oid"] == older


def test_git_contributors(transport, call):
    root = call("get_project")["root_path"]
    other = transport.create_project("Another history")
    bob, namesake = (named(call, "Bob")["identity_id"] for _ in range(2))
    boundary = 1700000000
    shared = ("Editor", "desk@example.org")
    personal = ("B Jones", "2+bob@users.noreply.github.com")

    def git(*args, **env):
        return subprocess.run(["git", "-C", root, *args], env={**os.environ, **env},
                              text=True, check=True, capture_output=True).stdout.strip()

    def commit(pair, when):
        git("commit", "--allow-empty", "--no-gpg-sign", "-m", "Contribution",
            GIT_AUTHOR_NAME=pair[0], GIT_AUTHOR_EMAIL=pair[1], GIT_AUTHOR_DATE=f"{when} +0000",
            GIT_COMMITTER_NAME="Importer", GIT_COMMITTER_EMAIL="service@example.org")
        return git("rev-parse", "HEAD")

    def link(person, pair, validity=None):
        return call("confirm_git_author", confirmation={
            "identity_id": person, "name": pair[0], "email": pair[1], "validity": validity,
        })["claim_id"]

    mine = link(bob, personal)
    link(bob, shared, {"kind": "until", "valid_until": boundary})
    link(namesake, shared, {"kind": "from", "valid_from": boundary, "duration_seconds": None})
    dispute = link(bob, shared, {"kind": "from", "valid_from": boundary + 1, "duration_seconds": 1})
    commit(personal, boundary + 4)
    commit(("Holder", "holder@localhost"), boundary - 5)
    commit(("Visitor", "visitor@example.org"), boundary)
    commit(shared, boundary + 1)
    later = commit(shared, boundary)
    earlier = commit(shared, boundary - 1)
    head = commit(personal, boundary - 3)

    page = call("list_git_contributors", limit=7)
    assert page["head_oid"] == head and page["next_cursor"]
    first, second, ambiguous, visitor, anonymous = page["items"]
    assert first == {
        "state": "resolved", "identity_id": bob, "display_name": "Bob",
        "commit_count": 3, "first_authored_at": boundary - 3, "last_authored_at": boundary + 4,
        "authors": [
            {"name": personal[0], "email": personal[1], "commit_count": 2,
             "example_oid": head, "example_authored_at": boundary - 3},
            {"name": shared[0], "email": shared[1], "commit_count": 1,
             "example_oid": earlier, "example_authored_at": boundary - 1},
        ],
    }
    assert second["identity_id"] == namesake and second["display_name"] == "Bob"
    assert second["authors"][0]["example_oid"] == later
    assert [row["state"] for row in (ambiguous, visitor, anonymous)] == ["ambiguous", "unknown", "fallback"]
    assert all(row["identity_id"] is None for row in (ambiguous, visitor, anonymous))
    assert sum(row["commit_count"] for row in page["items"]) == 7

    cursor = None
    total = 0
    while True:
        part = call("list_git_contributors", limit=2, **({"cursor": cursor} if cursor else {}))
        assert part["head_oid"] == head
        total += sum(row["commit_count"] for row in part["items"])
        cursor = part["next_cursor"]
        if cursor is None:
            break
    assert total == int(git("rev-list", "--count", "HEAD"))
    assert git("rev-parse", "HEAD") == head
    cursor = page["next_cursor"]
    refused("InvalidArgument", transport.call, "list_git_contributors", project_id=other, cursor=cursor)
    refused("InvalidArgument", call, "list_git_contributors", cursor=call("list_git_authors", limit=1)["next_cursor"])
    refused("InvalidArgument", call, "list_git_contributors", cursor="broken")
    refused("InvalidArgument", call, "list_git_contributors", limit=201)
    call("withdraw_claim", claim_id=dispute)
    refused("InvalidArgument", call, "list_git_contributors", cursor=cursor)
    call("withdraw_claim", claim_id=mine)
    call("rebuild_project", request={"project_id": call("get_project")["project_id"]})
    rows = call("list_git_contributors")["items"]
    counts = {row["identity_id"]: row["commit_count"] for row in rows if row["identity_id"]}
    assert counts == {bob: 1, namesake: 2}
    assert all(row["state"] != "ambiguous" for row in rows)


def test_git_author_observations(transport, call):
    project = call("get_project")
    other = transport.create_project("Another history")

    def git(*args, **env):
        return subprocess.run(["git", "-C", project["root_path"], *args], env={**os.environ, **env},
                              text=True, check=True, capture_output=True).stdout.strip()

    observed = []
    for index, email in enumerate(("2+bob@users.noreply.github.com", "new@example.org", "new@example.org")):
        # Deliberately different commit and author details and non-monotonic author times.
        when = 1700000000 - index
        git("commit", "--allow-empty", "--no-gpg-sign", "-m", "Observation",
            GIT_AUTHOR_NAME="Bob Jones", GIT_AUTHOR_EMAIL=email, GIT_AUTHOR_DATE=f"{when} +0130",
            GIT_COMMITTER_NAME="Importer", GIT_COMMITTER_EMAIL="service@example.org")
        observed.insert(0, {"oid": git("rev-parse", "HEAD"), "name": "Bob Jones", "email": email, "authored_at": when})
    first = call("list_git_authors", limit=2)
    assert first["items"] == observed[:2] and first["next_cursor"]
    second = call("list_git_authors", limit=2, cursor=first["next_cursor"])
    assert second["items"][0] == observed[2]
    refused("InvalidArgument", transport.call, "list_git_authors", project_id=other, cursor=first["next_cursor"])
    refused("InvalidArgument", call, "list_git_authors", cursor="broken")
    refused("InvalidArgument", call, "list_git_authors", limit=0)
    refused("InvalidArgument", call, "list_git_authors", limit=201)
    assert git("rev-parse", "HEAD") == observed[0]["oid"]
    bob = call("create_identity")["identity_id"]
    for row in (observed[0], observed[2]):
        call("confirm_git_author", confirmation={"identity_id": bob, "name": row["name"], "email": row["email"]})
    for row in observed:
        assert call("resolve_git_author", name=row["name"], email=row["email"],
                    authored_at=row["authored_at"])["identity_id"] == bob
        assert git("show", "-s", "--format=%an <%ae>", row["oid"]) == f"{row['name']} <{row['email']}>"


def test_a_git_author_that_is_not_utf8(transport, call):
    root = call("get_project")["root_path"]

    def git(*args, data=None):
        return subprocess.run(["git", "-C", root, *args], input=data, check=True, capture_output=True).stdout.strip()

    parent = git("rev-parse", "HEAD")
    who = "Amélie <am@example.org> 1700000000 +0000".encode("latin-1")
    commit = (b"tree " + git("rev-parse", "HEAD^{tree}") + b"\nparent " + parent + b"\nauthor " + who +
              b"\ncommitter " + who + b"\nencoding ISO-8859-1\n\nMis \xe0 jour\n")
    oid = git("hash-object", "-t", "commit", "-w", "--stdin", data=commit)
    git("update-ref", "HEAD", oid.decode())
    first = call("list_git_authors", limit=1)
    assert first["items"] == [{"oid": oid.decode(), "name": "Amélie", "email": "am@example.org",
                               "authored_at": 1700000000}]
    # It doesn't hide the commits before it.
    assert call("list_git_authors", limit=1, cursor=first["next_cursor"])["items"][0]["oid"] == parent.decode()
    activity = call("list_project_history")["activities"][0]
    assert (activity["author"]["name"], activity["message"].strip()) == ("Amélie", "Mis à jour")
    person = named(call, "Amélie")["identity_id"]
    call("confirm_git_author", confirmation={"identity_id": person, "name": first["items"][0]["name"],
                                             "email": first["items"][0]["email"]})
    older = next(row for row in call("list_project_history")["activities"] if row["oid"] == oid.decode())
    assert older["author"]["attribution"] == {"state": "resolved", "identity_id": person, "display_name": "Amélie"}


def test_contributor_accounts(call, transport):
    bob, other = named(call, "Bob"), named(call, "Bob")
    github = {"kind": "account", "service": "github", "host": "github.com",
              "identifier_type": "id", "identifier": "2"}

    def claim(who, value, **fields):
        return call("add_claim", claim={"subject": ref(who), "property": "account", "value": value, **fields})

    one = claim(bob, github, validity={"kind": "from", "valid_from": 10, "duration_seconds": 10})
    two = claim(other, github, validity={"kind": "until", "valid_until": 20})
    login = claim(bob, {**github, "identifier_type": "login", "identifier": "bob"})
    elsewhere = claim(bob, {**github, "host": "git.example.org"})
    claim(bob, {"kind": "text", "text": "2"})
    call("add_claim", claim={"subject": ref(other), "property": "other", "value": github})
    foreign = transport.create_project("Separate account claims")
    person = transport.call("create_identity", project_id=foreign)
    transport.call("add_claim", project_id=foreign,
                   claim={"subject": ref(person), "property": "account", "value": github})
    page = call("list_contributor_accounts", as_of=10, limit=1)
    cursor = page["next_cursor"]
    assert cursor
    refused("InvalidArgument", call, "list_contributor_accounts", as_of=20, cursor=cursor)
    refused("InvalidArgument", transport.call, "list_contributor_accounts", project_id=foreign, as_of=10, cursor=cursor)
    rest = call("list_contributor_accounts", as_of=10, cursor=cursor)
    assert rest["next_cursor"] is None
    assert page["items"] + rest["items"] == sorted([one, two, login, elsewhere], key=lambda row: row["claim_id"])
    call("withdraw_claim", claim_id=login["claim_id"])
    transport.call("rebuild_project", request={"project_id": bob["project_id"]})
    assert call("list_contributor_accounts", as_of=20)["items"] == [elsewhere]
    assert call("list_contributor_accounts", as_of=9)["items"] == sorted([two, elsewhere], key=lambda row: row["claim_id"])


def test_git_author_associations(call, transport):
    bob, other = (named(call, "Bob") for _ in range(2))
    person, stranger = bob["identity_id"], other["identity_id"]
    project = bob["project_id"]
    elsewhere = transport.create_project("Another project")
    foreign = transport.call("create_identity", project_id=elsewhere)["identity_id"]
    first = {"name": "Bob Jones", "email": "2+bob@users.noreply.github.com"}
    later = {"name": "Bob", "email": "work@example.org"}
    saved = []
    for who, service, host, kind, identifier in (
        (bob, "github", "github.com", "id", "2"), (bob, "github", "github.com", "login", "bob"),
        (other, "gitlab", "git.example.org", "login", "bob"),
        (other, "gitlab", "elsewhere.example.org", "id", "2"),
    ):
        account = {"kind": "account", "service": service, "host": host,
                   "identifier_type": kind, "identifier": identifier}
        claim = call("add_claim", claim={"subject": ref(who), "property": "account", "value": account})
        assert claim["value"] == account
        saved.append(claim)
    call("add_claim", claim={**name(other, first["email"]), "property": "email"})
    call("add_claim", claim={**name(bob, later["email"]), "property": "email"})

    def resolve(author):
        return call("resolve_git_author", **author, authored_at=42)

    unknown = {"state": "unknown", "identity_id": None, "reason": "no_matching_claim", "claim_ids": []}
    assert resolve(first) == resolve(later) == unknown
    source = {"object_type": "claim", "object_id": saved[0]["claim_id"]}
    github = call("confirm_git_author", confirmation={
        **first, "identity_id": person, "source": source, "asserted_by": stranger})
    assert github["subject"] == ref(bob) and github["property"] == "git_author"
    assert github["source"] == source and github["asserted_by"] == stranger
    assert github["value"] == {"kind": "text", "text": "Bob Jones <2+bob@users.noreply.github.com>"}
    assert resolve(later) == unknown
    work = call("confirm_git_author", confirmation={**later, "identity_id": person})
    for author, claim in ((first, github), (later, work)):
        assert resolve(author) == {"state": "resolved", "identity_id": person, "reason": "exact_author",
                                   "claim_ids": [claim["claim_id"]]}
    assert resolve({**first, "name": "BOB JONES"}) == unknown
    assert resolve({**first, "email": first["email"].upper()}) == unknown
    assert resolve({**first, "email": "2-bob@users.noreply.gitlab.com"}) == unknown
    assert transport.call("resolve_git_author", project_id=elsewhere, **first, authored_at=42) == unknown
    for fields in ({"identity_id": foreign}, {"asserted_by": foreign},
                   {"source": {"object_type": "identity", "object_id": foreign}}):
        refused("NotFound", call, "confirm_git_author", confirmation={**first, "identity_id": person, **fields})
    page = call("list_git_author_claims", identity_id=person, limit=1)
    cursor = page["next_cursor"]
    assert cursor
    refused("InvalidArgument", call, "list_git_author_claims", cursor=cursor)
    refused("InvalidArgument", call, "list_git_author_claims", identity_id=stranger, cursor=cursor)
    refused("NotFound", call, "list_git_author_claims", identity_id=foreign)
    end = call("list_git_author_claims", identity_id=person, cursor=cursor, limit=1)
    assert end["next_cursor"] is None
    assert page["items"] + end["items"] == sorted([github, work], key=lambda row: row["claim_id"])
    call("withdraw_claim", claim_id=github["claim_id"])
    transport.call("rebuild_project", request={"project_id": project})
    assert resolve(first) == unknown
    assert resolve(later)["identity_id"] == person
    assert call("list_git_author_claims") == {"items": [work], "next_cursor": None}
    assert call("get_claim", claim_id=github["claim_id"]) == {**github, "withdrawn": True}
    for claim in saved:
        assert call("get_claim", claim_id=claim["claim_id"]) == claim


def test_git_author_review(call, transport):
    project = call("get_project")
    alice = named(call, "Alice")["identity_id"]
    carol = named(call, "Carol")["identity_id"]
    me = call("set_my_identity", choice={"expected_identity_id": None, "identity_id": alice})
    credit = call("get_my_commit_author")
    other = transport.create_project("Unrelated")
    stranger = transport.call("create_identity", project_id=other)["identity_id"]
    source = {"object_type": "card", "object_id": call("create_card", card={"title": "Evidence"})["card_id"]}
    pair = {"name": "Editor", "email": "desk@example.org"}
    later = {"name": "Robert", "email": "bob@example.org", "expected_claim_ids": []}

    def head():
        return call("list_git_contributors")["head_oid"]

    def action(kind, ids=(), **fields):
        return {"action": kind, "expected_head_oid": head(),
                "authors": [{**pair, "expected_claim_ids": list(ids)}], **fields}

    def apply(review):
        return call("apply_git_author_review", review=review)["changes"]

    def resolve(when):
        return call("resolve_git_author", **pair, authored_at=when)

    before = head()
    first = action("link", new_name="Bob", asserted_by=alice, source=source)
    first["authors"].append(later)
    for bad, kind in (({"identity_id": carol}, "InvalidArgument"), ({"new_name": " "}, "InvalidArgument"),
                      ({"asserted_by": stranger}, "NotFound"), ({"expected_head_oid": "stale"}, "Conflict"),
                      ({"authors": [later, later]}, "InvalidArgument"),
                      ({"authors": [later, {**later, "email": "HoLder@localhost"}]}, "InvalidArgument"),
                      ({"authors": [later, {**later, "name": " "}]}, "InvalidArgument")):
        refused(kind, call, "apply_git_author_review", review={**first, **bad})
        assert head() == before
    assert len(call("list_identities")["items"]) == 2
    name_claim, original, second = apply(first)
    bob = name_claim["subject"]["object_id"]
    assert original["subject"] == second["subject"] == name_claim["subject"]
    assert original["source"] == second["source"] == source
    assert name_claim["asserted_by"] == original["asserted_by"] == alice
    assert call("get_identity", identity_id=bob)["preferred_name_claim_id"] == name_claim["claim_id"]
    assert subprocess.check_output(["git", "-C", project["root_path"], "rev-parse", "HEAD^"], text=True).strip() == before
    refused("Conflict", call, "apply_git_author_review", review=first)
    old_id = original["claim_id"]
    # The current HEAD is insufficient when the reviewer omitted even an unrelated period.
    refused("Conflict", call, "apply_git_author_review", review=action("link", identity_id=carol))
    refused("Conflict", call, "apply_git_author_review",
            review=action("withdraw", [old_id], previous_claim_id=second["claim_id"]))
    overlap, = apply(action("link", [old_id], identity_id=carol,
                            validity={"kind": "from", "valid_from": 10, "duration_seconds": None}))
    assert resolve(9)["identity_id"] == bob
    assert resolve(10)["state"] == "ambiguous"
    ids = sorted([old_id, overlap["claim_id"]])
    replace = action("correct", ids, previous_claim_id=old_id, identity_id=bob,
                     validity={"kind": "until", "valid_until": 10})
    refused("NotFound", call, "apply_git_author_review", review={**replace, "identity_id": stranger})
    assert call("get_claim", claim_id=old_id) == original
    withdrawn, replacement = apply(replace)
    assert withdrawn == {**original, "withdrawn": True}
    assert call("get_claim", claim_id=replacement["corrects"]) == withdrawn
    assert resolve(9)["identity_id"] == bob and resolve(10)["identity_id"] == carol
    remaining = sorted([replacement["claim_id"], overlap["claim_id"]])
    gone, = apply(action("withdraw", remaining, previous_claim_id=overlap["claim_id"]))
    assert gone["withdrawn"] and resolve(10)["state"] == "unknown"
    assert call("get_my_identity") == me and call("get_my_commit_author") == credit
    assert transport.call("list_git_author_claims", project_id=other)["items"] == []


def test_git_author_periods_and_disputes(call):
    a, b = (call("create_identity")["identity_id"] for _ in range(2))
    pair = {"name": "Editor", "email": "team@example.org"}

    def confirm(identity, validity):
        saved = call("confirm_git_author", confirmation={**pair, "identity_id": identity, "validity": validity})
        assert saved["validity"] == validity
        return saved["claim_id"]

    def resolve(when):
        return call("resolve_git_author", **pair, authored_at=when)

    past = confirm(a, {"kind": "until", "valid_until": 10})
    current = confirm(b, {"kind": "from", "valid_from": 10, "duration_seconds": None})
    assert resolve(9)["identity_id"] == a
    assert resolve(10)["identity_id"] == b
    extra = confirm(a, {"kind": "from", "valid_from": 8, "duration_seconds": 4})
    assert resolve(7)["claim_ids"] == [past]
    assert resolve(8) == {"state": "resolved", "reason": "exact_author", "identity_id": a,
                          "claim_ids": sorted([past, extra])}
    assert resolve(10) == resolve(11) == {"state": "ambiguous", "reason": "competing_identities",
                                         "identity_id": None, "claim_ids": sorted([extra, current])}
    assert resolve(12)["claim_ids"] == [current]
    # A grouping decision cannot settle an authorship dispute.
    proposal = call("propose_identity_match", identity_id=a, proposal={"other_id": b})
    call("decide_identity_match", claim_id=proposal["claim_id"], review={"decision": "confirm"})
    assert call("get_identity_group", identity_id=a)["identity_ids"] == sorted([a, b])
    assert resolve(10)["state"] == "ambiguous"
    call("withdraw_claim", claim_id=extra)
    assert resolve(10)["identity_id"] == b
    assert resolve(9)["identity_id"] == a


def test_git_author_fallback_and_malformed_claims(call):
    bob = call("create_identity")
    for author, reason in (({"name": "Holder", "email": "holder@localhost"}, "holder_fallback"),
                           ({"name": "Bob", "email": "HOLDER@localhost"}, "holder_fallback"),
                           ({"name": " ", "email": "a@example.org"}, "invalid_author"),
                           ({"name": "A <B>", "email": "a@example.org"}, "invalid_author"),
                           ({"name": "A", "email": "bad\nemail"}, "invalid_author")):
        refused("InvalidArgument", call, "confirm_git_author", confirmation={**author, "identity_id": bob["identity_id"]})
        assert call("resolve_git_author", **author, authored_at=1) == {
            "state": "unknown", "reason": reason, "identity_id": None, "claim_ids": []}
    for text in ("Holder <holder@localhost>", "just@example.org", "Name <>"):
        refused("InvalidArgument", call, "add_claim", claim={**name(bob, text), "property": "git_author"})
    assert call("list_git_author_claims")["items"] == []


def test_identity_group_is_reversible(call, transport):
    first, second, third = (named(call, spelling) for spelling in ("Alice", "A. Smith", "Alice"))
    a, b, c = (person["identity_id"] for person in (first, second, third))
    project = first["project_id"]
    card = call("create_card", card={"title": "Conference notes"})["card_id"]
    source = {"object_type": "card", "object_id": card}
    call("add_card_link", card_id=card, link=person_link(first))
    call("set_my_identity", choice={"expected_identity_id": None, "identity_id": a})
    account = {"kind": "account", "service": "gitlab", "host": "git.example.org",
               "identifier_type": "login", "identifier": "alice"}
    for person in (first, second):
        call("add_claim", claim={**name(person, "shared@example.org"), "property": "email"})
        call("add_claim", claim={"subject": ref(person), "property": "account", "value": account})
    work = call("create_resource", resource={"type": "letter", "label": "Invitation"})["resource_id"]
    credit = call("add_resource_attribution", resource_id=work, attribution={"identity_id": b, "role": "sender"})
    promise = call("add_card_milestone", card_id=card, milestone={
        "description": "Send catalogue", "dates": [], "people": [{"identity_id": c, "role": "responsible"}]})

    def group(who):
        return call("get_identity_group", identity_id=who)

    def propose(left, right):
        return call("propose_identity_match", identity_id=left,
                    proposal={"other_id": right, "source": source, "asserted_by": c})

    def confirm(proposal):
        return call("decide_identity_match", claim_id=proposal["claim_id"],
                    review={"decision": "confirm", "source": source, "asserted_by": b})

    def original_evidence():
        for person in (first, second, third):
            assert call("get_identity", identity_id=person["identity_id"]) == person
        assert call("get_my_identity")["identity_id"] == a
        assert [row["source_id"] for row in call("list_identity_backlinks", identity_id=a)] == [card]
        assert call("list_identity_backlinks", identity_id=b) == []
        assert call("list_identity_attributions", identity_id=b)["items"] == [credit]
        assert call("list_identity_attributions", identity_id=a)["items"] == []
        assert call("list_identity_milestones", identity_id=c)["items"] == [promise]
        assert call("list_identity_milestones", identity_id=b)["items"] == []

    isolated = {"project_id": project, "identity_id": a, "identity_ids": [a], "matches": []}
    assert group(a) == isolated
    ab = propose(a, b)
    assert ab["property"] == "same_person_as" and ab["subject"] == ref(first)
    assert ab["value"] == {"kind": "reference", "target": ref(second)}
    assert ab["asserted_by"] == c and ab["source"] == source
    low, high = sorted([a, b])
    pair = {"first_id": low, "second_id": high, "state": "proposed",
            "proposal_ids": [ab["claim_id"]], "confirmation_ids": [], "decline_ids": []}
    assert group(a) == {**isolated, "matches": [pair]}
    assert group(b)["identity_ids"] == [b]
    yes = confirm(ab)
    assert yes["subject"] == {"object_type": "claim", "object_id": ab["claim_id"]}
    assert yes["asserted_by"] == b and yes["source"] == source
    assert group(b)["identity_ids"] == [low, high]
    assert group(a)["matches"] == [{**pair, "state": "confirmed", "confirmation_ids": [yes["claim_id"]]}]
    bc = propose(b, c)
    assert group(a)["identity_ids"] == [low, high]
    assert len(group(a)["matches"]) == 2
    confirm(bc)
    chain = group(a)
    assert chain["identity_ids"] == sorted([a, b, c])
    assert group(c) == {**chain, "identity_id": c}
    original_evidence()
    ca = propose(c, a)
    confirm(ca)
    cycle = group(c)
    assert cycle["identity_ids"] == chain["identity_ids"]
    assert len(cycle["matches"]) == 3
    assert cycle["matches"] == sorted(cycle["matches"], key=lambda row: (row["first_id"], row["second_id"]))
    transport.call("rebuild_project", request={"project_id": project})
    assert group(c) == cycle
    # A dispute blocks the direct link, but A and C still have a confirmed path through B.
    no = call("decide_identity_match", claim_id=ca["claim_id"], review={"decision": "decline"})
    contested = group(a)
    assert contested["identity_ids"] == chain["identity_ids"]
    disputed, = [pair for pair in contested["matches"] if pair["state"] == "disputed"]
    assert disputed["proposal_ids"] == [ca["claim_id"]]
    assert disputed["decline_ids"] == [no["claim_id"]]
    call("withdraw_claim", claim_id=ca["claim_id"])
    assert group(a) == chain
    call("withdraw_claim", claim_id=ab["claim_id"])
    assert group(a) == isolated
    assert group(c)["identity_ids"] == sorted([b, c])
    assert call("get_claim", claim_id=yes["claim_id"]) == yes
    assert call("get_claim", claim_id=ab["claim_id"]) == {**ab, "withdrawn": True}
    refused("Conflict", call, "decide_identity_match", claim_id=ab["claim_id"], review={"decision": "confirm"})
    transport.call("rebuild_project", request={"project_id": project})
    assert group(a) == isolated and group(c)["identity_ids"] == sorted([b, c])
    original_evidence()


def test_identity_group_disagreements(call):
    left, right = (call("create_identity") for _ in range(2))
    a, b = left["identity_id"], right["identity_id"]
    forward = call("add_claim", claim={"subject": ref(left), "property": "same_person_as",
                                       "value": {"kind": "reference", "target": ref(right)}})["claim_id"]
    reverse = call("propose_identity_match", identity_id=b, proposal={"other_id": a})["claim_id"]

    def inspect(state, connected=False):
        group = call("get_identity_group", identity_id=a)
        assert group["identity_ids"] == (sorted([a, b]) if connected else [a])
        pair, = group["matches"]
        assert pair["state"] == state
        return pair

    assert inspect("proposed")["proposal_ids"] == sorted([forward, reverse])
    no = call("decide_identity_match", claim_id=reverse, review={"decision": "decline"})["claim_id"]
    assert inspect("declined")["decline_ids"] == [no]
    yes = call("decide_identity_match", claim_id=forward, review={"decision": "confirm"})["claim_id"]
    assert inspect("disputed")["confirmation_ids"] == [yes]
    assert call("get_identity_group", identity_id=b)["identity_ids"] == [b]
    call("withdraw_claim", claim_id=no)
    assert inspect("confirmed", True)["decline_ids"] == []
    call("withdraw_claim", claim_id=yes)
    assert inspect("proposed")["confirmation_ids"] == []
    assert call("get_claim", claim_id=no)["withdrawn"]


def test_identity_group_scope(transport, call):
    first, second = call("create_identity"), call("create_identity")
    a, b = first["identity_id"], second["identity_id"]
    other = transport.create_project("Other project")
    outsider = transport.call("create_identity", project_id=other)["identity_id"]
    refused("NotFound", call, "get_identity_group", identity_id=outsider)
    refused("InvalidArgument", call, "propose_identity_match", identity_id=a, proposal={"other_id": a})
    for detail in ({"other_id": outsider}, {"asserted_by": outsider},
                   {"source": {"object_type": "identity", "object_id": outsider}}):
        refused("NotFound", call, "propose_identity_match", identity_id=a, proposal={"other_id": b, **detail})
    alias = call("add_claim", claim=name(first, "Alice"))
    refused("InvalidArgument", call, "decide_identity_match", claim_id=alias["claim_id"],
            review={"decision": "confirm"})
    proposal = call("propose_identity_match", identity_id=a, proposal={"other_id": b})["claim_id"]
    refused("NotFound", transport.call, "decide_identity_match", project_id=other, claim_id=proposal,
            review={"decision": "confirm"})
    refused("NotFound", call, "decide_identity_match", claim_id=proposal,
            review={"decision": "confirm", "asserted_by": outsider})
    for claim in ({"subject": ref(first), "property": "same_person_as", "value": {"kind": "text", "text": "Alice"}},
                  {"subject": ref(first), "property": "same_person_as", "value": {"kind": "reference", "target": ref(first)}},
                  {"subject": {"object_type": "claim", "object_id": proposal}, "property": "same_person_decision",
                   "value": {"kind": "text", "text": "confirm"}, "validity": {"kind": "until", "valid_until": 1}},
                  {"subject": ref(first), "property": "same_person_decision", "value": {"kind": "text", "text": "confirm"}}):
        refused("InvalidArgument", call, "add_claim", claim=claim)
    assert call("get_identity_group", identity_id=a)["identity_ids"] == [a]


def test_resource_attributions_and_corrections(call, transport):
    alice = named(call, "Alice Smith")
    bob = named(call, "Bob Jones")
    other = named(call, "Alice Smith")
    project = alice["project_id"]

    def resource(label, **metadata):
        return call("create_resource", resource={"type": "paper", "label": label, "metadata": metadata})

    paper = resource("Catalogue", author=["A. Smith", "Bob Jones"])
    second = resource("Index", author=["Alice Smith"])
    first_id, second_id = paper["resource_id"], second["resource_id"]
    letter = call("create_resource", resource={"type": "letter", "label": "Cover letter"})
    letter_id = letter["resource_id"]
    note = call("create_card", card={"title": "Title page"})
    source = {"object_type": "card", "object_id": note["card_id"]}

    def add(work, person, role="creator", **details):
        return call("add_resource_attribution", resource_id=work, attribution={
            "identity_id": person["identity_id"], "role": role, **details})

    def works(person, **params):
        return call("list_identity_attributions", identity_id=person["identity_id"], **params)

    def people(work, **params):
        return call("list_resource_attributions", resource_id=work, **params)

    def ordered(*claims):
        return sorted(claims, key=lambda c: c["claim_id"])

    assert works(alice)["items"] == people(first_id)["items"] == []
    assert len(call("list_identities")["items"]) == 3
    credit = {"field": "author", "index": 0, "text": "A. Smith"}
    mistaken = add(first_id, other, credit=credit, source=source, asserted_by=bob["identity_id"])
    quote = call("get_claim", claim_id=mistaken["source"]["object_id"])
    assert quote["subject"] == mistaken["subject"] == {"object_type": "resource", "object_id": first_id}
    assert quote["property"] == "credit:0:author"
    assert quote["value"] == {"kind": "text", "text": "A. Smith"} and quote["source"] == source
    assert quote["asserted_by"] == mistaken["asserted_by"] == bob["identity_id"]
    coauthor = add(first_id, bob, credit={**credit, "index": 1, "text": "Bob Jones"})
    disputed = add(first_id, other, source=source)
    correct = {"identity_id": alice["identity_id"], "role": "creator", "replaces": mistaken["claim_id"]}
    for changed in ({"text": "Alice Smith"}, {"index": 1}, {"field": "translator"}):
        refused("Conflict", call, "add_resource_attribution", resource_id=first_id,
                attribution={**correct, "credit": {**credit, **changed}})
    for work, change in ((second_id, {}), (first_id, {"role": "sender"}),
                         (first_id, {"replaces": quote["claim_id"]})):
        refused("InvalidArgument", call, "add_resource_attribution", resource_id=work,
                attribution={**correct, **change})
    history = call("list_claims", **quote["subject"])
    lock = Path(call("get_project")["root_path"]) / ".git" / "index.lock"
    lock.touch()
    try:
        refused("RepositoryLocked", call, "add_resource_attribution", resource_id=first_id,
                attribution={**correct, "credit": credit})
    finally:
        lock.unlink()
    assert call("list_claims", **quote["subject"]) == history
    assert people(first_id)["items"] == ordered(mistaken, coauthor, disputed)
    fixed = add(first_id, alice, replaces=mistaken["claim_id"], source=mistaken["source"])
    assert fixed["corrects"] == mistaken["claim_id"] and fixed["source"] == mistaken["source"]
    assert call("get_claim", claim_id=mistaken["claim_id"]) == {**mistaken, "withdrawn": True}
    refused("Conflict", call, "add_resource_attribution", resource_id=first_id, attribution=correct)
    assert works(other)["items"] == [disputed]
    assert people(first_id, role="creator")["items"] == ordered(fixed, coauthor, disputed)
    assert call("get_resource", resource_id=first_id) == paper

    full = add(second_id, alice, credit={**credit, "text": "Alice Smith"})
    portrait = add(second_id, alice, "depicted_person")
    sender = add(letter_id, alice, "sender")
    recipient = add(letter_id, bob, "recipient")
    assert people(letter_id)["items"] == ordered(sender, recipient)
    assert works(bob, role="recipient")["items"] == [recipient]
    assert works(alice, role="sender")["items"] == [sender]
    assert works(alice, role="depicted_person")["items"] == [portrait]
    assert works(alice, role="creator")["items"] == ordered(fixed, full)
    assert works(alice)["items"] == ordered(fixed, full, portrait, sender)
    assert people(second_id)["items"] == ordered(full, portrait)
    for read, key, expected in ((people, first_id, ordered(fixed, coauthor, disputed)),
                                (works, alice, ordered(fixed, full))):
        page = read(key, role="creator", limit=1)
        cursor = page["next_cursor"]
        assert cursor and page["items"] == expected[:1]
        assert read(key, role="creator", cursor=cursor) == {"items": expected[1:], "next_cursor": None}
        for op, params in (("list_identity_attributions", {"identity_id": bob["identity_id"]}),
                           ("list_resource_attributions", {"resource_id": second_id}),
                           ("list_identity_attributions", {"identity_id": alice["identity_id"], "role": "sender"})):
            refused("InvalidArgument", call, op, cursor=cursor, **{"role": "creator", **params})
    # A generic relationship in another role still has its ordinary claim history.
    call("add_claim", claim={"subject": quote["subject"], "property": "reviewer",
                             "value": {"kind": "reference", "target": ref(alice)}})
    assert people(first_id)["items"] == ordered(fixed, coauthor, disputed)
    head = call("list_resource_history", resource_id=first_id)["head_oid"]
    call("update_resource", resource_id=first_id, update={"metadata": {"author": ["Jones", "Smith"]}})
    assert works(alice, role="creator")["items"] == ordered(fixed, full)
    assert call("get_claim", claim_id=quote["claim_id"]) == quote
    call("restore_resource_history_snapshot", resource_id=first_id, oid=head)
    transport.call("rebuild_project", request={"project_id": project})
    assert call("get_resource", resource_id=first_id)["metadata"] == paper["metadata"]
    assert people(first_id)["items"] == ordered(fixed, coauthor, disputed)
    call("withdraw_claim", claim_id=disputed["claim_id"])
    assert works(other)["items"] == []
    assert people(first_id)["items"] == ordered(fixed, coauthor)
    call("delete_resource", resource_id=first_id)
    refused("NotFound", call, "list_resource_attributions", resource_id=first_id)
    refused("NotFound", call, "add_resource_attribution", resource_id=first_id, attribution=correct)
    assert works(alice, role="creator")["items"] == [full]
    assert call("get_claim", claim_id=fixed["claim_id"]) == fixed
    assert call("get_claim", claim_id=quote["claim_id"]) == quote


def test_resource_attribution_preserves_attachment_bytes(tmp_path):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to check the stored attachment")
    daemon = shared_daemon(binary)
    api = Http(IR, load_contract(CONTRACT, "interface"), daemon)
    project = api.create_project("Original paper")
    card = api.call("create_card", project_id=project, card={"title": "Paper"})
    location = api.call("create_storage_location", request={
        "project_id": project, "name": "Files", "provider": "local_directory"})["location_id"]
    api.call("put_location_binding", location_id=location, request={
        "values": {"root_path": str(tmp_path / "files")}, "preview": "Local files"})
    paper = tmp_path / "paper.txt"
    contents = b"A. Smith, Bob Jones\r\nField notes\r\n"
    paper.write_bytes(contents)
    job = api.call("start_asset_import", request={
        "project_id": project, "card_id": card["card_id"], "location_id": location, "source_path": str(paper)})
    deadline = time.monotonic() + 30
    while job["status"] not in ("completed", "failed") and time.monotonic() < deadline:
        time.sleep(0.05)
        job = api.call("get_asset_import_job", job_id=job["job_id"])
    assert job["status"] == "completed", job
    key = {"project_id": project, "resource_id": job["resource_id"]}
    before = api.call("update_resource", **key, update={"metadata": {"author": ["A. Smith", "Bob Jones"]}})
    alice, other = [api.call("create_identity", project_id=project)["identity_id"] for _ in range(2)]
    initial = api.call("add_resource_attribution", **key, attribution={
        "identity_id": other, "role": "creator", "credit": {"field": "author", "index": 0, "text": "A. Smith"}})
    fixed = api.call("add_resource_attribution", **key, attribution={
        "identity_id": alice, "role": "creator", "replaces": initial["claim_id"], "source": initial["source"]})
    assert api.call("list_resource_attributions", **key)["items"] == [fixed]
    assert api.call("get_resource", **key) == before
    status, _, data = daemon.exchange("GET", f"/resources/{job['resource_id']}/assets/{job['asset_id']}/content")
    assert status == 200 and data == contents


def test_resource_attributions_require_local_evidence(transport, call):
    alice = call("create_identity")["identity_id"]
    work = {"type": "paper", "label": "Article"}
    local = call("create_resource", resource=work)["resource_id"]
    project = transport.create_project("Elsewhere")
    foreign = transport.call("create_resource", project_id=project, resource=work)["resource_id"]
    person = transport.call("create_identity", project_id=project)["identity_id"]
    match = {"identity_id": alice, "role": "creator"}
    refused("NotFound", call, "list_resource_attributions", resource_id=foreign)
    refused("NotFound", call, "list_identity_attributions", identity_id=person)
    refused("NotFound", call, "add_resource_attribution", resource_id=foreign, attribution=match)
    for detail in ({"asserted_by": person}, {"identity_id": person},
                   {"source": {"object_type": "resource", "object_id": foreign}}):
        refused("NotFound", call, "add_resource_attribution", resource_id=local, attribution={**match, **detail})
    assert call("list_resource_attributions", resource_id=local)["items"] == []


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
    transport.call("set_my_identity", project_id=pid, choice={"expected_identity_id": None, "identity_id": alice["identity_id"]})
    assert transport.call("list_project_history", project_id=pid)["activities"][0]["author"]["attribution"]
    key = keys / (project["project_key_id"] + ".key")
    key.rename(key.with_suffix(".away"))
    try:
        # Raw Git metadata is still available. The cached Identity projection must stay private.
        history = transport.call("list_project_history", project_id=pid)["activities"]
        assert history and all("attribution" not in row["author"] for row in history)
        for op, fields in (("get_identity", {"identity_id": alice["identity_id"]}), ("list_identities", {}),
                           ("get_my_identity", {}), ("get_my_commit_author", {}),
                           ("set_my_commit_author", {"choice": {"expected_revision": None, "mode": "anonymous",
                                                                "name": "Holder", "email": "holder@localhost"}}),
                           ("set_my_identity", {"choice": {"expected_identity_id": alice["identity_id"], "identity_id": None}}),
                           ("search_identities", {"q": "Alice"}),
                           ("list_identity_backlinks", {"identity_id": alice["identity_id"]}),
                           ("list_identity_milestones", {"identity_id": alice["identity_id"]}),
                           ("list_git_authors", {}), ("list_git_contributors", {}), ("list_git_author_claims", {}),
                           ("list_contributor_accounts", {"as_of": 42}),
                           ("confirm_git_author", {"confirmation": {"identity_id": alice["identity_id"],
                                                                    "name": "A", "email": "a@example.org"}}),
                           ("apply_git_author_review", {"review": {"action": "link", "expected_head_oid": "head",
                                                                   "authors": [{"name": "A", "email": "a@example.org",
                                                                                "expected_claim_ids": []}],
                                                                   "identity_id": alice["identity_id"]}}),
                           ("resolve_git_author", {"name": "Holder", "email": "holder@localhost", "authored_at": 0}),
                           ("get_identity_group", {"identity_id": alice["identity_id"]}),
                           ("propose_identity_match", {"identity_id": alice["identity_id"], "proposal": {"other_id": "b"}}),
                           ("decide_identity_match", {"claim_id": saved["claim_id"], "review": {"decision": "confirm"}}),
                           ("list_identity_attributions", {"identity_id": alice["identity_id"]}),
                           ("list_resource_attributions", {"resource_id": "paper"}),
                           ("add_resource_attribution", {"resource_id": "paper", "attribution": {
                               "identity_id": alice["identity_id"], "role": "creator"}}),
                           ("get_identity_briefing", {"identity_id": alice["identity_id"], **WINDOW}),
                           ("get_claim", {"claim_id": saved["claim_id"]}), ("list_claims", ref(alice)),
                           ("create_identity", {}), ("add_claim", {"claim": name(alice, "A")}),
                           ("set_preferred_name", {"identity_id": alice["identity_id"],
                                                   "choice": {"expected_claim_id": None, "claim_id": saved["claim_id"]}}),
                           ("withdraw_claim", {"claim_id": saved["claim_id"]})):
            refused("KeyMissing", transport.call, op, project_id=pid, **fields)
    finally:
        key.with_suffix(".away").rename(key)
    assert transport.call("get_claim", project_id=pid, claim_id=saved["claim_id"]) == saved
    assert transport.call("get_my_identity", project_id=pid)["identity_id"] == alice["identity_id"]


def test_milestone_people(transport, call):
    alice = named(call, "Alice")["identity_id"]
    bob = named(call, "Bob")["identity_id"]
    card = call("create_card", card={"title": "Meeting notes"})
    source = {"card_id": card["card_id"]}

    def add(description, people, dates=()):
        return call("add_card_milestone", **source, milestone={
            "description": description, "dates": list(dates), "people": people})

    def listed():
        return {row["milestone_id"]: row for row in call("list_card_milestones", **source)}

    attendees = [{"identity_id": person, "role": "participant"} for person in (alice, bob)]
    outbound = [{"identity_id": bob, "role": "responsible"}, {"identity_id": alice, "role": "promised_to"}]
    inbound = [{"identity_id": alice, "role": "responsible"}, {"identity_id": bob, "role": "promised_to"}]
    meeting = add("Discuss the paper", attendees, [{"role": "start", "date": "2026-06-01"}])
    draft = add("Send the draft", outbound, [{"role": "due", "date": "2026-06-02"}])
    review = add("Return comments", inbound)
    assert meeting["people"] == attendees and draft["people"] == outbound and review["people"] == inbound
    assert review["dates"] == []
    assert listed() == {row["milestone_id"]: row for row in (draft, review, meeting)}

    # The private choice of "me" changes the answer without rewriting a shared promise.
    def my_promises():
        me = call("get_my_identity")["identity_id"]
        return [row for row in listed().values() if {"identity_id": me, "role": "responsible"} in row["people"]]

    assert my_promises() == []
    call("set_my_identity", choice={"expected_identity_id": None, "identity_id": bob})
    assert my_promises() == [draft]
    call("set_my_identity", choice={"expected_identity_id": bob, "identity_id": alice})
    assert my_promises() == [review]

    # Closing my undated promise does not record an occurrence or settle Bob's promise.
    mine = {**source, "milestone_id": review["milestone_id"]}
    assert review["resolution"] == draft["resolution"] == {"outcome": "outstanding"}
    done = call("update_card_milestone", **mine, update={"resolution": {"outcome": "completed"}})
    assert done["people"] == inbound and done["dates"] == []
    assert done["resolution"] == {"outcome": "completed"}
    assert listed()[draft["milestone_id"]] == draft
    assert call("update_card_milestone", **mine, update={"resolution": done["resolution"]}) == done
    review = call("update_card_milestone", **mine, update={"resolution": {"outcome": "outstanding"}})
    assert review["resolution"] == {"outcome": "outstanding"} and review["dates"] == []

    target = {**source, "milestone_id": draft["milestone_id"]}
    day = {"first_day": "2026-06-03", "last_day": "2026-06-03"}
    moved = call("update_card_milestone", **target, update={"dates": [{"role": "due", "date": day["first_day"]}]})
    assert moved["people"] == outbound
    assert call("list_milestones_by_day", role="due", **day) == [moved]
    assert call("get_calendar", **day, time_zone="UTC")["milestones"] == [{**moved, "card_title": card["title"]}]

    other = transport.create_project("Other")
    foreign = transport.call("create_identity", project_id=other)
    for people, kind in ((outbound * 2, "InvalidArgument"),
                         ([{"identity_id": "alice", "role": "responsible"}], "InvalidArgument"),
                         ([{"identity_id": foreign["identity_id"], "role": "participant"}], "NotFound")):
        refused(kind, call, "add_card_milestone", **source, milestone={"dates": [], "people": people})
        refused(kind, call, "update_card_milestone", **target, update={"people": people})

    call("trash_card", **source)
    assert call("list_milestones_by_day", **day) == []
    refused("NotFound", call, "list_card_milestones", **source)
    call("restore_card", **source)
    assert listed() == {row["milestone_id"]: row for row in (moved, review, meeting)}
    corrected = call("update_card_milestone", **target, update={"people": [*attendees, *outbound]})
    assert corrected["people"] == [*attendees, *outbound] and corrected["dates"] == moved["dates"]
    cleared = call("update_card_milestone", **target, update={"people": []})
    assert cleared["people"] == [] and cleared["dates"] == moved["dates"]
    call("remove_card_milestone", **source, milestone_id=meeting["milestone_id"])
    assert listed() == {row["milestone_id"]: row for row in (cleared, review)}


def test_milestone_outcome_is_independent_of_dates(call):
    card = call("create_card", card={"title": "Service"})
    source = {"card_id": card["card_id"]}
    dates = [{"role": role, "date": "2020-06-01"} for role in ("due", "end", "occurred", "resolved")]
    item = call("add_card_milestone", **source, milestone={"dates": dates})
    assert item["resolution"] == {"outcome": "outstanding"}
    target = {**source, "milestone_id": item["milestone_id"]}
    day = {"first_day": "2020-06-01", "last_day": "2020-06-01"}
    for outcome in ("completed", "cancelled", "skipped", "outstanding"):
        result = call("update_card_milestone", **target, update={"resolution": {"outcome": outcome}})
        assert result["resolution"] == {"outcome": outcome} and result["dates"] == dates
        assert call("list_milestones_by_day", role="due", **day) == [result]
        assert call("get_calendar", **day, time_zone="UTC")["milestones"] == [{**result, "card_title": "Service"}]
    skipped = call("add_card_milestone", **source, milestone={"dates": [], "resolution": {"outcome": "skipped"}})
    moved = call("update_card_milestone", **source, milestone_id=skipped["milestone_id"], update={"dates": dates})
    assert moved["resolution"] == {"outcome": "skipped"} and moved["dates"] == dates


def test_identity_milestones(transport, call):
    alice = named(call, "Alice")["identity_id"]
    bob = named(call, "Bob")["identity_id"]
    other = named(call, "Alice")["identity_id"]
    card_id = call("create_card", card={"title": "Meeting notes"})["card_id"]

    def person(who, role):
        return {"identity_id": who, "role": role}

    def make(people, dates=(), **values):
        return call("add_card_milestone", card_id=card_id, milestone={"dates": list(dates), "people": people, **values})

    def query(who=alice, **filters):
        return call("list_identity_milestones", identity_id=who, **filters)

    def rejected(error, who=alice, **filters):
        refused(error, call, "list_identity_milestones", identity_id=who, **filters)

    def update(item, **changes):
        return call("update_card_milestone", card_id=card_id, milestone_id=item["milestone_id"], update=changes)

    attendees = [person(alice, "participant"), person(bob, "participant")]
    outgoing = [person(alice, "responsible"), person(bob, "promised_to")]
    incoming = [person(bob, "responsible"), person(alice, "promised_to")]
    first = {"date": "2026-01-01", "role": "occurred"}
    last = {"date": "2026-02-01", "role": "occurred"}
    due = {"date": "2026-03-01", "role": "due"}
    meeting = make(attendees, [last, first, due], kind="meeting")
    paper = make(outgoing, description="Send paper")
    notes = make(incoming, [due], description="Return comments")
    separate = make([*attendees, person(alice, "responsible"), person(other, "promised_to")],
                    [first], kind="meeting")
    assert query()["items"] == sorted([paper, notes, meeting, separate],
                                      key=lambda m: (-m["created_at"], m["milestone_id"]))
    assert query(other)["items"] == [separate]
    mine = {"role": "responsible", "counterpart_id": bob, "outcome": "outstanding"}
    theirs = {**mine, "role": "promised_to"}
    assert query(**mine) == {"items": [paper], "next_cursor": None}
    assert query(**theirs)["items"] == [notes]
    assert query(bob, role="promised_to", counterpart_id=alice)["items"] == [paper]
    assert query(role="participant", counterpart_id=bob, kind="Meeting")["items"] == []
    assert query(role="participant", counterpart_id=other)["items"] == []
    assert query(**mine, date_role="due")["items"] == []
    assert query(**theirs, date_role="due")["items"] == [notes]
    window = {"role": "participant", "counterpart_id": bob, "kind": "meeting",
              "date_role": "occurred", "last_day": due["date"]}
    assert query(**window)["items"] == [meeting, separate]
    assert query(**window, first_day=due["date"])["items"] == []
    assert query(**window, first_day="2026-04-01")["items"] == []
    page = query(limit=1, **window)
    assert page["items"] == [meeting] and page["next_cursor"]
    cursor = page["next_cursor"]
    assert query(cursor=cursor, **window) == {"items": [separate], "next_cursor": None}
    for changed in ({"role": "responsible"}, {"outcome": "completed"}, {"counterpart_id": other},
                    {"kind": "visit"}, {"date_role": "due"}, {"last_day": first["date"]}):
        rejected("InvalidArgument", cursor=cursor, **{**window, **changed})
    rejected("InvalidArgument", who=bob, cursor=cursor, **window)
    rejected("InvalidArgument", cursor="bad")
    rejected("InvalidArgument", counterpart_id=bob)
    rejected("InvalidArgument", counterpart_id=bob, role="any")
    rejected("InvalidArgument", first_day="2026-02-29")
    rejected("InvalidArgument", first_day=first["date"], last_instant=0)
    foreign_project = transport.create_project("Foreign")
    foreign = transport.call("create_identity", project_id=foreign_project)["identity_id"]
    rejected("NotFound", who=foreign)
    rejected("NotFound", role="responsible", counterpart_id=foreign)

    equal_days = query(date_role="occurred", last_day=first["date"], limit=1)
    again = query(date_role="occurred", last_day=first["date"], cursor=equal_days["next_cursor"])
    assert equal_days["items"] + again["items"] == sorted([meeting, separate], key=lambda m: m["milestone_id"])
    paper = update(paper, dates=[{"role": "due", "datetime": "1970-01-01T01:00:00+01:00"},
                                 {"role": "due", "datetime": "1969-12-31T23:59:59Z"}])
    assert query(**mine, first_instant=0, last_instant=0)["items"] == [paper]
    assert query(last_instant=-1)["items"] == [paper]
    assert query(first_instant=1)["items"] == []
    assert query(**mine, first_day="1900-01-01")["items"] == []
    for outcome in ("completed", "cancelled", "skipped"):
        paper = update(paper, resolution={"outcome": outcome})
        assert query(**mine)["items"] == []
        assert query(**theirs)["items"] == [notes]
        assert query(outcome=outcome)["items"] == [paper]
    paper = update(paper, resolution={"outcome": "outstanding"}, dates=[])
    assert query(**mine)["items"] == [paper]
    follow_up = call("create_card", card={"title": "Follow-up"})["card_id"]
    copy = call("add_card_milestone", card_id=follow_up,
                milestone={"dates": [], "people": outgoing, "description": "Send paper"})
    page = query(**mine, limit=1)
    assert page["next_cursor"]
    rest = query(**mine, cursor=page["next_cursor"])
    assert rest["next_cursor"] is None
    assert page["items"] + rest["items"] == sorted([paper, copy], key=lambda m: (-m["created_at"], m["milestone_id"]))
    call("trash_card", card_id=card_id)
    assert query()["items"] == [copy]
    call("restore_card", card_id=card_id)
    assert {m["card_id"] for m in query(**mine)["items"]} == {card_id, follow_up}
    call("remove_card_milestone", card_id=card_id, milestone_id=paper["milestone_id"])
    assert query(**mine)["items"] == [copy]


WINDOW = {"since": "2026-05-01T00:00:00Z", "as_of": "2026-06-01T00:00:00+01:00",
          "until": "2026-07-01T00:00:00+01:00"}


def test_identity_briefing(transport, call):
    alice, namesake, viewer = (named(call, spelling) for spelling in ("Alice", "Alice", "Bob"))
    project = alice["project_id"]
    private = transport.call("create_project", project={"name": "Elsewhere", "privacy_mode": "encrypted_git"})
    elsewhere = private["project_id"]
    foreign = transport.call("create_identity", project_id=elsewhere)
    other_card = transport.call("create_card", project_id=elsewhere, card={"title": "Private manuscripts"})
    transport.call("add_card_link", project_id=elsewhere, card_id=other_card["card_id"], link=person_link(foreign))
    conference = call("create_card", card={"title": "Birmingham", "content": "Digitising manuscripts"})["card_id"]
    call("add_card_link", card_id=conference, link=person_link(alice))
    paper = call("create_card", card={"title": "Her paper", "content": "Original text"})["card_id"]
    call("add_card_link", card_id=paper, link=person_link(alice, "sent_by"))
    resource = call("create_resource", resource={"type": "letter", "label": "Cover letter",
                                                  "metadata": {"author": ["Alice"]}})
    target = {"object_type": "resource", "object_id": resource["resource_id"]}
    claim = call("add_claim", claim={"subject": target, "property": "sender",
                                      "value": {"kind": "reference", "target": ref(alice)}})
    hit, = call("search_identities", q="manuscripts")["items"]
    assert hit["identity_id"] == alice["identity_id"]

    def brief(who=hit["identity_id"], **options):
        window = {"since": "2000-01-01T00:00:00Z", "as_of": "2099-01-01T00:00:00Z",
                  "until": "2099-01-02T00:00:00Z", "viewer_id": viewer["identity_id"], **options}
        return call("get_identity_briefing", identity_id=who, **window)

    def promise(subject, recipient, dates):
        people = [{"identity_id": subject["identity_id"], "role": "responsible"},
                  {"identity_id": recipient["identity_id"], "role": "promised_to"}]
        return call("add_card_milestone", card_id=conference, milestone={"people": people, "dates": dates})

    mine = promise(viewer, alice, [])
    theirs = promise(alice, viewer, [{"role": "due", "date": "1999-01-01"}])
    promise(alice, namesake, [])
    result = brief()
    assert result["project_id"] == project and result["viewer_id"] == viewer["identity_id"]
    assert result["identity_id"] == alice["identity_id"] and not result["more"]
    assert result["responsible"] == [theirs] and result["promised_to"] == [mine]
    assert len(brief(viewer_id=None)["responsible"]) == 2
    assert brief(viewer_id=None)["viewer_id"] is None
    assert brief(viewer_id=None, limit=1)["more"] == ["recent_cards", "responsible"]
    assert brief(**WINDOW)["promised_to"] == [mine]
    assert {(c["card_id"], c["role"]) for c in result["recent_cards"]} == {(paper, "sent_by"), (conference, "mentions")}
    source, = [c for c in result["recent_cards"] if c["role"] == "sent_by"]
    assert call("get_card", card_id=source["card_id"])["content"] == "Original text"
    letter, = result["recent_resources"]
    assert letter["claim_id"] == claim["claim_id"] and letter["role"] == "sender"
    assert call("get_resource", resource_id=letter["resource_id"]) == resource
    assert not brief(namesake["identity_id"])["recent_resources"]
    assert brief(limit=1)["recent_cards"] == result["recent_cards"][:1]
    assert brief(as_of="2000-01-01T00:00:00Z")["recent_cards"] == []
    transport.call("rebuild_project", request={"project_id": project})
    assert brief() == result

    assert call("list_identity_attributions", identity_id=alice["identity_id"], role="sender")["items"] == [claim]
    corrected = call("add_resource_attribution", resource_id=resource["resource_id"], attribution={
        "identity_id": namesake["identity_id"], "role": "sender", "replaces": claim["claim_id"]})
    assert not brief()["recent_resources"]
    replacement, = brief(namesake["identity_id"])["recent_resources"]
    assert replacement["claim_id"] == corrected["claim_id"]
    call("withdraw_claim", claim_id=corrected["claim_id"])
    assert not brief(namesake["identity_id"])["recent_resources"]
    call("remove_card_link", card_id=paper, **person_link(alice, "sent_by"))
    call("add_card_link", card_id=paper, link=person_link(namesake, "sent_by"))
    assert [c["card_id"] for c in brief()["recent_cards"]] == [conference]
    assert [c["card_id"] for c in brief(namesake["identity_id"])["recent_cards"]] == [paper]
    call("update_card_milestone", card_id=conference, milestone_id=mine["milestone_id"],
         update={"resolution": {"outcome": "completed"}})
    assert brief()["promised_to"] == [] and brief()["responsible"] == [theirs]
    call("trash_card", card_id=conference)
    assert not brief()["recent_cards"] and not brief()["responsible"]
    call("restore_card", card_id=conference)
    assert brief()["responsible"] == [theirs]
    for person, other in ((foreign, viewer), (alice, foreign)):
        refused("NotFound", call, "get_identity_briefing", identity_id=person["identity_id"],
                viewer_id=other["identity_id"], **WINDOW)


def test_briefing_meetings(call):
    alice, bob = named(call, "Alice")["identity_id"], named(call, "Bob")["identity_id"]
    card_id = call("create_card", card={"title": "Meeting notes"})["card_id"]
    people = [{"identity_id": who, "role": "participant"} for who in (alice, bob)]

    def make(role, *dates, attendees=people, kind="meeting", outcome="outstanding"):
        labels = [{"role": role, ("date" if len(d) == 10 else "datetime"): d} for d in dates]
        return call("add_card_milestone", card_id=card_id, milestone={
            "kind": kind, "dates": labels, "people": attendees, "resolution": {"outcome": outcome}})

    def brief(**params):
        return call("get_identity_briefing", identity_id=alice, **{"viewer_id": bob, **WINDOW, **params})

    earlier = make("occurred", "2026-05-01", "2026-05-31")
    recent = make("occurred", "2026-06-01")
    recorded = make("occurred", "2026-05-31T23:00:00Z")
    next_day = make("start", "2026-06-12", "2026-06-01")
    later = make("start", "2026-07-01")
    instant = make("start", "2026-06-30T23:00:00Z")
    soon = make("start", "2026-06-01T00:00:00+01:00")
    conference = call("add_card_milestone", card_id=card_id, milestone={
        "kind": "meeting", "people": people,
        "dates": [{"role": "start", "date": "2026-05-31"}, {"role": "end", "date": "2026-06-02"}]})
    first_day = make("start", "2026-05-01")
    ten_minutes_ago = make("start", "2026-05-31T22:50:00Z")
    first_instant = make("start", WINDOW["since"])
    make("start", "2026-04-30", "2026-04-30T23:59:59Z")
    make("start", "2026-05-30", attendees=people[:1])
    make("start", "2026-05-30", kind="concert")
    for outcome in ("completed", "cancelled", "skipped"):
        make("start", "2026-05-30", outcome=outcome)
    make("start", "2026-06-30T23:00:01Z")
    make("start", "2026-06-02", outcome="cancelled")
    make("start", "2026-06-02", attendees=people[:1])
    make("occurred", "2026-06-02")
    make("occurred", "2026-05-05", kind="concert")
    make("due", "2026-06-02")
    call("add_card_milestone", card_id=card_id, milestone={"people": people, "kind": "meeting",
         "dates": [{"date": "2026-04-01", "role": "occurred"}, {"date": "2026-06-02", "role": "start"},
                   {"datetime": "2026-05-30T09:00:00Z", "role": "start"}]})
    result = brief()
    assert result["recorded_days"] == [recent, earlier]
    assert result["recorded_instants"] == [recorded]
    assert result["unconfirmed_days"] == [conference, first_day]
    assert result["unconfirmed_instants"] == [ten_minutes_ago, first_instant]
    assert result["upcoming_days"] == [next_day, later]
    assert result["upcoming_instants"] == [soon, instant]
    assert result["responsible"] == result["promised_to"] == []
    one = brief(limit=1)
    assert one["more"] == ["recorded_days", "unconfirmed_days", "unconfirmed_instants",
                           "upcoming_days", "upcoming_instants"]
    assert all(one[field] == result[field][:1] for field in one["more"])
    after = brief(as_of="2026-06-01T00:00:01+01:00")
    assert after["unconfirmed_instants"] == [soon, ten_minutes_ago, first_instant]
    assert after["upcoming_instants"] == [instant]
    assert after["upcoming_days"] == [next_day, later]
    for invalid in ({"since": "2026-05-32T00:00:00Z"}, {"until": WINDOW["since"]},
                    {"viewer_id": alice}, {"since": "2026-06-01T00:00:01+01:00"},
                    {"until": "2026-05-31T23:00:00Z"}):
        refused("InvalidArgument", call, "get_identity_briefing", identity_id=alice, **{**WINDOW, **invalid})


def test_last_meeting_needs_both_kinds_of_date(call):
    alice, bob = named(call, "Alice")["identity_id"], named(call, "Bob")["identity_id"]
    people = [{"identity_id": who, "role": "participant"} for who in (alice, bob)]
    card_id = call("create_card", card={"title": "Two meetings"})["card_id"]

    def meeting(**when):
        return call("add_card_milestone", card_id=card_id,
                    milestone={"kind": "meeting", "people": people, "dates": [{"role": "occurred", **when}]})

    january = meeting(date="2026-01-03")
    may = meeting(datetime="2026-05-12T09:00:00Z")
    query = {"identity_id": alice, "role": "participant", "counterpart_id": bob,
             "kind": "meeting", "date_role": "occurred", "limit": 1}
    assert call("list_identity_milestones", **query, last_day="2026-06-01")["items"] == [january]
    assert call("list_identity_milestones", **query, last_instant=1780272000)["items"] == [may]
    report = call("get_identity_briefing", identity_id=alice, viewer_id=bob, limit=1,
                  since="2026-01-01T00:00:00Z", as_of="2026-06-01T00:00:00Z", until="2026-06-02T00:00:00Z")
    assert report["recorded_days"] == [january]
    assert report["recorded_instants"] == [may]
    assert report["more"] == []


def test_read_only_briefing_example():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run the example")
    daemon = shared_daemon(binary)
    client = Http(IR, load_contract(CONTRACT, "interface"), daemon)
    project = client.create_project("Before the meeting")

    def invoke(operation, **args):
        return client.call(operation, project_id=project, **args)

    alice = named(invoke, "Alice")
    bob = named(invoke, "Bob")
    card = invoke("create_card", card={"title": "Digitising manuscripts"})["card_id"]
    invoke("add_card_link", card_id=card, link=person_link(alice))
    item = invoke("add_card_milestone", card_id=card, milestone={
        "dates": [], "description": "Send a catalogue",
        "people": [{"identity_id": alice["identity_id"], "role": "promised_to"},
                   {"identity_id": bob["identity_id"], "role": "responsible"}]})
    start = (datetime.now(UTC) - timedelta(minutes=10)).isoformat(timespec="seconds")
    plan = invoke("add_card_milestone", card_id=card, milestone={
        "kind": "meeting", "description": "Discuss the collection",
        "dates": [{"role": "start", "datetime": start}],
        "people": [{"identity_id": who["identity_id"], "role": "participant"} for who in (alice, bob)]})
    script = CONTRACT.parent / "api/examples/briefing.py"
    command = [sys.executable, script, project, "--server-file", daemon.directory / "data/holder/server/holder.json"]
    candidates = subprocess.check_output([*command, "--find", "manuscripts"], text=True, timeout=60)
    assert alice["identity_id"] in candidates and bob["identity_id"] not in candidates and card in candidates
    person = [*command, "--person", alice["identity_id"]]
    general = subprocess.check_output(person, text=True, timeout=60)
    assert "Promised to them Send a catalogue undated" in general
    unavailable = subprocess.run([*person, "--as-me"], text=True, timeout=60, capture_output=True, check=False)
    assert unavailable.returncode and "No available identity" in unavailable.stderr
    assert invoke("get_my_identity")["identity_id"] is None
    invoke("set_my_identity", choice={"expected_identity_id": None, "identity_id": bob["identity_id"]})
    personal = subprocess.check_output([*person, "--as-me"], text=True, timeout=60)
    assert "Planned meeting (unconfirmed) Discuss the collection" in personal
    assert plan["milestone_id"] in personal and "Recorded meeting" not in personal
    assert "I owe them Send a catalogue undated" in personal
    assert card in personal and item["milestone_id"] in personal
