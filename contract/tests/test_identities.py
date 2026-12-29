"""Identity examples and a test-only transport for the records before there are public operations."""

import json
import shutil
import subprocess
from pathlib import Path

import pytest
from pydantic import ValidationError

from compiler.pipeline import Compiler, ContractSource
from generators.android.client import KOTLIN_DIR, generate_android_client
from generators.core import render_core
from generators.core.types import CoreTypes
from generators.daemon.contract_json import generate_codec
from generators.daemon.openapi import document
from interface.identities.models import Claim, Identity

CONTRACT = Path(__file__).resolve().parents[1]


def person(key, preferred=None):
    return {"project_id": "research", "identity_id": key, "created_at": 100, "preferred_name_claim_id": preferred}


def ref(kind, key):
    return {"object_type": kind, "object_id": key}


def claim(key, subject, property_name, value, **details):
    return {
        "project_id": "research",
        "claim_id": key,
        "subject": subject,
        "property": property_name,
        "value": value,
        "validity": None,
        "recorded_at": 200,
        "asserted_by": None,
        "source": None,
        "corrects": None,
        "withdrawn": False,
        **details,
    }


def name(key, who, text, **details):
    return claim(key, ref("identity", who), "known_as", {"kind": "text", "text": text}, **details)


def attribution(key, scholar, edition):
    return claim(
        key, ref("card", "play"), "attributed_to", {"kind": "reference", "target": ref("identity", "shakespeare")},
        asserted_by=scholar, source=ref("resource", edition),
    )


PEOPLE = [person("a", "name-a"), person("b", "name-b"), person("bookbinder"), person("shakespeare")]
ACCOUNT = {
    "kind": "account",
    "service": "gitlab",
    "host": "git.example.org",
    "identifier_type": "id",
    "identifier": "123",
}
NAMES = [
    name("name-a", "a", "Alice"),
    name("name-b", "b", "Alice"),
    name("alias", "a", "A. Smith", validity={"kind": "until", "valid_until": -100}),
    name("full-name", "bookbinder", "Zoë", validity={"kind": "from", "valid_from": -10, "duration_seconds": None}),
]
ATTRIBUTIONS = [attribution("first", "a", "edition-1"), attribution("second", "b", "edition-2")]
ACCOUNTS = [
    claim("id", ref("identity", "a"), "account", ACCOUNT,
          validity={"kind": "from", "valid_from": 1, "duration_seconds": 60}),
    claim("login", ref("identity", "b"), "account", dict(ACCOUNT, identifier_type="login", host="other.example.org")),
]


def round_trip(model, row):
    record = model.model_validate_json(json.dumps(row), strict=True)
    assert json.loads(record.model_dump_json()) == row
    return record


def test_namesakes_and_the_bookbinder():
    alice, other, bookbinder, _ = [round_trip(Identity, p) for p in PEOPLE]
    names = {c.claim_id: c for c in (round_trip(Claim, row) for row in NAMES)}
    assert alice.identity_id != other.identity_id
    assert names[alice.preferred_name_claim_id].value.text == names[other.preferred_name_claim_id].value.text == "Alice"
    assert names["alias"].subject.object_id == alice.identity_id
    assert names["alias"].validity.valid_until < names["alias"].recorded_at
    assert bookbinder.preferred_name_claim_id is None
    named = round_trip(Identity, person("bookbinder", "full-name"))
    assert named.identity_id == bookbinder.identity_id == names["full-name"].subject.object_id
    assert names[named.preferred_name_claim_id].value.text == "Zoë"


def test_external_identifiers_retain_their_scope_and_kind():
    stable, login = [round_trip(Claim, row) for row in ACCOUNTS]
    assert stable.value.identifier == login.value.identifier
    assert stable.value.host != login.value.host
    assert stable.value.identifier_type != login.value.identifier_type


def test_attributions_retain_separate_provenance_and_can_be_corrected_individually():
    first, second = [round_trip(Claim, row) for row in ATTRIBUTIONS]
    assert (first.subject, first.property, first.value) == (second.subject, second.property, second.value)
    assert first.claim_id != second.claim_id
    assert first.asserted_by != second.asserted_by
    assert first.source != second.source
    correction = round_trip(Claim, dict(attribution("third", "a", "edition-3"), corrects=first.claim_id))
    withdrawn = round_trip(Claim, dict(first.model_dump(), withdrawn=True))
    assert correction.corrects == withdrawn.claim_id
    assert withdrawn.source == first.source
    assert not second.withdrawn


@pytest.mark.parametrize(
    "change",
    [
        {"project_id": ""},
        {"claim_id": ""},
        {"property": ""},
        {"subject": ref("identity", "")},
        {"subject": ref("unknown", "a")},
        {"subject": dict(ref("identity", "a"), project_id="another")},
        {"value": {"kind": "text", "text": ""}},
        {"value": {"kind": "text", "text": "Alice", "target": ref("card", "c")}},
        {"value": {"kind": "reference"}},
        {"value": {"kind": "other", "text": "Alice"}},
        {"value": dict(ACCOUNT, host="")},
        {"value": dict(ACCOUNT, service="")},
        {"value": dict(ACCOUNT, identifier_type="email")},
        {"validity": {"kind": "from", "valid_from": 10, "duration_seconds": 0}},
        {"validity": {"kind": "from", "valid_from": 10, "duration_seconds": -1}},
        {"validity": {"kind": "until", "valid_from": 10, "valid_until": 5}},
    ],
)
def test_invalid_claims(change):
    with pytest.raises(ValidationError):
        Claim.model_validate({**NAMES[0], **change})


def example_contract(tmp_path):
    # Only records reachable from operations get bindings. Exercise the actual declarations in isolation.
    package = tmp_path / "identity_example"
    package.mkdir()
    (package / "__init__.py").touch()
    for path in ("projects/ids.py", "cards/models.py", "identities/models.py"):
        (package / path).parent.mkdir()
        shutil.copyfile(CONTRACT / "interface" / path, package / path)
    (package / "examples.py").write_text('''
from authoring import Record
from .identities.models import Claim, Identity

class Examples(Record):
    """A set of examples."""
    people: list[Identity]
    """The people."""
    claims: list[Claim]
    """Their claims."""
''')
    (package / "app.py").write_text('''
from typing import Annotated
from fastapi import Body
from authoring import Contract
from .examples import Examples

contract = Contract()

@contract.route("POST", "/examples", context="none")
def echo_examples(request: Annotated[Examples, Body()]) -> Examples:
    """Return the examples unchanged."""
''')
    return Compiler().compile(ContractSource(tmp_path, package.name))


def test_identity_bindings(tmp_path):
    ir = example_contract(tmp_path)
    schemas = document(ir)["components"]["schemas"]
    assert set(schemas["ClaimValue"]["discriminator"]["mapping"]) == {"text", "reference", "account"}
    assert schemas["ClaimFrom"]["properties"]["duration_seconds"]["anyOf"][0]["minimum"] == 1
    native = render_core(ir)
    assert "holder_claim_value value;" in native["holder_api.h"]
    # The list contains claims. Neither tagged field inside a claim needs list conversions.
    assert "holder_claim_value_list" not in native["ContractCApi.cpp"]
    assert "holder_claim_validity_list" not in native["ContractCApi.cpp"]
    kotlin = generate_android_client(ir)[f"{KOTLIN_DIR}/Identities.kt"]
    assert "val value: ClaimValue," in kotlin
    assert "val validity: ClaimValidity?" in kotlin
    codec = generate_codec(CoreTypes(ir), "Contract.h")
    if not shutil.which("c++") or not any(
        Path(p, "nlohmann/json.hpp").exists() for p in ("/usr/include", "/usr/local/include")
    ):
        pytest.skip("C++ and nlohmann/json.hpp are needed for the native round trip")
    (tmp_path / "holder").mkdir()
    for filename, text in native.items():
        (tmp_path / ("holder" if filename == "holder_api.h" else ".") / filename).write_text(text)
    (tmp_path / "ContractJson.h").write_text(codec)
    (tmp_path / "example.cpp").write_text("""
#include "ContractCApi.cpp"
#include "ContractJson.h"
#include <iostream>

namespace holder::contract {
int detail::fail(holder_error**, int code, const std::string&) { return code; }
Examples echo_examples(const Examples& request) { return request; }
}

int main() {
  holder_arena arena;
  const auto data = contract_json::decode<contract::Examples>(nlohmann::json::parse(std::cin));
  const auto input = to_c(&arena, data);
  const holder_examples* output = nullptr;
  if (holder_echo_examples(&input, &arena, &output, nullptr) != HOLDER_OK) return 1;
  std::cout << contract_json::encode(from_c(*output));
}
""")
    subprocess.run(
        ["c++", "-std=c++20", "-I", str(CONTRACT / "tests/c"), "example.cpp", "-o", "example"], cwd=tmp_path, check=True
    )
    data = {"people": PEOPLE, "claims": NAMES + ACCOUNTS + ATTRIBUTIONS}
    result = subprocess.run(
        [str(tmp_path / "example")], input=json.dumps(data), text=True, capture_output=True, check=True
    )
    assert json.loads(result.stdout) == data
