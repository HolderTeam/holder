"""A new domain contributes a typed fact without editing the planning declarations."""

import shutil
import subprocess
from pathlib import Path
from typing import Literal

import pytest

from authoring import PlanningFact
from compiler.pipeline import Compiler, ContractSource
from generators.android.client import generate_android_client
from generators.core import render_core

CONTRACT = Path(__file__).resolve().parents[1]


def test_independent_fact_joins_the_union_and_native_bindings(tmp_path):
    interface = tmp_path / "interface"
    shutil.copytree(CONTRACT / "interface", interface, ignore=shutil.ignore_patterns("__pycache__"))
    domain = interface / "test_domain"
    domain.mkdir()
    (domain / "facts.py").write_text('''
from typing import Literal
from authoring import PlanningFact

class TestAvailability(PlanningFact):
    """Whether a test capability is available."""

    kind: Literal["test.available"] = "test.available"
    """Stable fact identity."""
    value: bool
    """The observed availability."""
''', encoding="utf-8")
    manifest = interface / "__init__.py"
    manifest.write_text(
        manifest.read_text(encoding="utf-8").replace('    "planning.models",',
                                                       '    "test_domain.facts",\n    "planning.models",'),
        encoding="utf-8",
    )
    ir = Compiler().compile(ContractSource(tmp_path, "interface"))
    assert ir.record("TestAvailability").base is None
    union = ir.alias("Fact")
    assert union.discriminator == "kind"
    assert "TestAvailability" in [item.name for item in union.alternatives]
    assert "test.available" in ir.alias("FactKind").values
    native = render_core(ir)
    assert "const struct holder_test_availability* test_availability;" in native["holder_api.h"]
    assert "TestAvailability" in native["Contract.h"]
    android = generate_android_client(ir)
    domain_binding = next(text for name, text in android.items() if name.endswith("/TestDomain.kt"))
    assert "val value: Boolean," in domain_binding
    assert ") : Fact" in domain_binding

    compiler = shutil.which("c++")
    if compiler is None:
        pytest.skip("a C++ compiler is needed to exercise the new fact in Core")
    include = tmp_path / "api"
    include.mkdir()
    (include / "Contract.h").write_text(native["Contract.h"], encoding="utf-8")
    harness = tmp_path / "planning_fact.cpp"
    harness.write_text('''#include "api/Contract.h"

using namespace holder::contract;

int main() {
  const PlanningRequest input{
    {{TestAvailability{.value = false}}},
    {{{Fact{TestAvailability{.value = true}}, std::nullopt}}},
    {{"make-available", {}, {{Fact{TestAvailability{.value = true}}, std::nullopt}}, 1}},
    8,
  };
  const auto result = plan_actions(input);
  return result.status != PlanStatus::Found ||
         result.action_ids != std::vector<std::string>{"make-available"};
}
''', encoding="utf-8")
    binary = tmp_path / "planning-fact"
    subprocess.run(
        [compiler, "-std=c++20", "-I", str(tmp_path),
         str(CONTRACT.parent / "core/src/api/Planning.cpp"), str(harness), "-o", str(binary)],
        check=True, capture_output=True, text=True,
    )
    subprocess.run([str(binary)], check=True, capture_output=True, text=True)


def test_fact_subclass_requires_a_concrete_value_field():
    with pytest.raises(TypeError, match="must declare exactly two planning fact fields"):
        class MissingValue(PlanningFact):
            kind: Literal["test.missing_value"] = "test.missing_value"


def test_fact_subclass_requires_the_kind_to_match_its_default():
    with pytest.raises(TypeError, match="Literal kind with that default"):
        class WrongDefault(PlanningFact):
            kind: Literal["test.expected"] = "test.other"
            value: bool
