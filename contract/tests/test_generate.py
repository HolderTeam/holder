"""The C generator on Holder's contract.

Core holds the generated files (see generators.core.CORE_PATHS). After an intended change
to the contract or the generator, rewrite them with make -C contract update and review the
difference. tests/c/ compiles the output with a stand-in for core and runs it.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

from compiler.ir import ContractView
from generators.common import Unsupported
from generators.core import CORE_PATHS
from generators.core.abi import snake
from generators.core.types import CoreTypes, camel
from generators.daemon.contract_json import generate_codec
from test_support.contract import extract, generate, generate_formatted

CONTRACT = Path(__file__).resolve().parents[1]
TESTS = CONTRACT / "tests"
STRICT = ["-Wall", "-Wextra", "-Wpedantic", "-Werror"]
SANITIZE = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
NLOHMANN = [Path(p) for p in ("/usr/include/nlohmann/json.hpp", "/usr/local/include/nlohmann/json.hpp")]


def holder_ir():
    return extract(CONTRACT, "interface")


def test_cores_generated_files_are_up_to_date():
    for name, text in generate_formatted(holder_ir()).items():
        assert text == (CONTRACT.parent / CORE_PATHS[name]).read_text(encoding="utf-8"), CORE_PATHS[name]


def excluded_blocks(text: str) -> list[list[str]]:
    """The code lines coverage leaves out, as one block per marker: a line carrying LCOV_EXCL_LINE, or
    the lines between LCOV_EXCL_START and LCOV_EXCL_STOP. clang-format may spread an excluded
    statement over several lines, so tests look at blocks rather than single lines."""
    blocks, current = [], None
    for line in text.splitlines():
        if "LCOV_EXCL_START" in line:
            current = []
        elif "LCOV_EXCL_STOP" in line:
            blocks.append(current)
            current = None
        elif current is not None:
            current.append(line)
        elif "LCOV_EXCL_LINE" in line:
            blocks.append([line])
    assert current is None, "an LCOV_EXCL_START without its LCOV_EXCL_STOP"
    return blocks


def statement(block: list[str]) -> str:
    return " ".join(line.strip() for line in block)


def test_generated_coverage_exclusions_preserve_validation_and_returns():
    glue = generate_formatted(holder_ir())["ContractCApi.cpp"]
    blocks = excluded_blocks(glue)
    guards = [b for b in blocks if re.fullmatch(r'throw std::logic_error\("not a contract::\w+ value" ?\);',
                                                statement(b))]
    unwind_ends = [b for b in blocks
                   if len(b) == 1 and b[0].startswith("} // LCOV_EXCL_LINE - GCC unwind")]
    assert len(guards) == 27
    assert len(unwind_ends) == 13
    assert len(blocks) == len(guards) + len(unwind_ends)
    excluded = [line for block in blocks for line in block]
    assert not any(line.lstrip().startswith("return ") for line in excluded)
    # Caller-supplied C enum validation must remain measured.
    assert not any("throw ArgumentError" in line or line.lstrip().startswith("require(") for line in excluded)


def test_host_coverage_annotations_preserve_validation_allocation_and_mutex_failures():
    glue = generate_formatted(holder_ir())["HostCApi.cpp"]
    functions = glue.split('extern "C" int ')[1:]
    assert len(functions) == 6
    for function in functions:
        validation, registration = function.split("try {", 1)
        assert "LCOV_EXCL" not in validation
        allocation, rest = registration.split("} catch (const std::invalid_argument& error)", 1)
        assert "LCOV_EXCL" not in allocation
        assert "HOLDER_ERROR_ALLOCATION" in allocation
        blocks = [statement(block) for block in excluded_blocks(function)]
        if function.startswith("holder_register_ssh_signer("):
            # The SSH signer's runtime handler cannot be reached either.
            assert len(blocks) == 1
            assert all(part in blocks[0] for part in
                       ("HOLDER_ERROR_INVALID_ARGUMENT", "HOLDER_ERROR_RUNTIME, error.what()", "unknown holder error"))
        else:
            assert len(blocks) == 2
            assert "HOLDER_ERROR_INVALID_ARGUMENT" in blocks[0] and "HOLDER_ERROR_RUNTIME" not in blocks[0]
            assert "unknown holder error" in blocks[1] and "error.what()" not in blocks[1]
            mutex_handler = rest.split("catch (const std::exception& error)", 1)[1].split("catch (...)", 1)[0]
            assert "LCOV_EXCL" not in mutex_handler
            assert "HOLDER_ERROR_RUNTIME" in mutex_handler


def test_every_generated_file_names_its_source():
    for name, text in generate(holder_ir()).items():
        header = " ".join(line.strip(" /*") for line in text.splitlines()[:6])
        assert "Generated from contract/interface (" in header, name
        assert "cards" in header and "errors.py" in header, name


def test_unsupported_parts_of_the_contract_stop_generation():
    with pytest.raises(Unsupported, match="enums"):
        generate(extract(TESTS / "fixtures", "sample"))


@pytest.mark.parametrize("constraint, message", [({"pattern": "[a-z]+"}, "patterns"),
                                                 ({"kind": "float64", "ge": 0}, "bounds on a float64")])
def test_constraints_the_glue_cannot_check_stop_generation(constraint, message):
    ir = holder_ir()
    get_card = next(op for op in ir["operations"] if op["name"] == "get_card")
    get_card["parameters"][0]["type"] = {"kind": "string", **constraint}
    with pytest.raises(Unsupported, match=message):
        generate(ir)


@pytest.mark.parametrize("name, expected", [("CardListItem", "card_list_item"), ("Card", "card"),
                                            ("NotFound", "not_found")])
def test_snake_case(name, expected):
    assert snake(name) == expected


def test_camel_case():
    assert camel("card_id_asc") == "CardIdAsc"


@pytest.mark.skipif(not (shutil.which("gcc") and shutil.which("g++")), reason="needs gcc and g++")
def test_generated_code_compiles_and_runs(tmp_path):
    (tmp_path / "holder").mkdir()
    for name, text in generate(holder_ir()).items():
        (tmp_path / ("holder" if name == "holder_api.h" else ".") / name).write_text(text, encoding="utf-8")

    def run(*command):
        subprocess.run(command, check=True, cwd=tmp_path, capture_output=True, text=True)

    for header in ("holder_api.h",):
        source = tmp_path / "include.c"
        source.write_text(f'#include "holder/{header}"\n')
        run("gcc", "-std=c17", *STRICT, "-fsyntax-only", "-I.", "include.c")
        run("g++", "-std=c++20", *STRICT, "-fsyntax-only", "-I.", "-x", "c++", "include.c")
    run("g++", "-std=c++20", *STRICT, *SANITIZE, "-I.", "-I", str(TESTS / "c"), "-c", "ContractCApi.cpp", "-o", "glue.o")
    run("g++", "-std=c++20", *STRICT, *SANITIZE, "-I.", "-c", str(TESTS / "c" / "stub_core.cpp"), "-o", "stub.o")
    run("gcc", "-std=c17", *STRICT, *SANITIZE, "-I.", "-c", str(TESTS / "c" / "exercise.c"), "-o", "exercise.o")
    run("g++", *SANITIZE, "glue.o", "stub.o", "exercise.o", "-o", "exercise")
    result = subprocess.run([str(tmp_path / "exercise")], capture_output=True, text=True, check=True)
    assert result.stdout == (TESTS / "c" / "exercise.expected").read_text(encoding="utf-8")


# ---- partial updates and choices in records ---------------------------------------------------


def with_partial_update(ir):
    """Holder's contract plus change_card, whose CardChange keeps, sets or clears a card's parent,
    and says how with a choice of literals."""
    ir["records"].append({"name": "CardChange", "source": "interface/cards/models.py", "doc": "A change to a card.",
                          "fields": [{"name": "intent", "doc": "How to place it.",
                                      "type": {"kind": "literal", "values": ["into", "to_end"]}},
                                     {"name": "parent_card_id", "doc": "Null makes it a root card.", "omittable": True,
                                      "type": {"kind": "nullable", "value": {"kind": "named", "name": "CardId"}}}]})
    ir["operations"].append({"name": "change_card", "source": "interface/app.py", "summary": "Change a card.",
                             "description": None, "errors": [], "daemon_only": False,
                             "parameters": [{"name": "card_id", "type": {"kind": "named", "name": "CardId"}},
                                            {"name": "change", "type": {"kind": "named", "name": "CardChange"}}],
                             "returns": {"kind": "named", "name": "Card"}})
    return ir


# What core sees: the change_card the tests below link, which names the change in the card's title.
CHANGE_CARD = r"""
#include "Contract.h"

namespace holder::contract {

Card change_card(holder_context&, std::string card_id, const CardChange& change) {
  Card card{};
  card.card_id = card_id;
  card.title = std::string(change.intent == CardChangeIntent::Into ? "into, " : "to end, ") +
               (!change.parent_card_id ? "keep" : !*change.parent_card_id ? "clear" : "set " + **change.parent_card_id);
  return card;
}

}  // namespace holder::contract
"""


def test_a_partial_update_is_a_change_in_c_and_cpp():
    files = generate(with_partial_update(holder_ir()))
    assert "typedef enum holder_change {" in files["holder_api.h"]
    assert "    holder_string_change parent_card_id; /* Null makes it a root card. Zero keeps it. */" in files["holder_api.h"]
    assert "using Change = std::optional<std::optional<T>>;" in files["Contract.h"]
    assert "  Change<std::string> parent_card_id;  ///< Null makes it a root card." in files["Contract.h"]
    # A choice of literals in a record is an enum named for the record and the field.
    assert "    HOLDER_CARD_CHANGE_INTENT_INTO = 1," in files["holder_api.h"]
    assert "    holder_card_change_intent intent; /* How to place it. */" in files["holder_api.h"]
    assert "enum class CardChangeIntent { Into, ToEnd };" in files["Contract.h"]


def test_a_partial_update_of_anything_but_text_stops_generation():
    ir = with_partial_update(holder_ir())
    ir["records"][-1]["fields"][1]["type"]["value"] = {"kind": "int64"}
    with pytest.raises(Unsupported, match="a partial update of a int64, which only strings have so far"):
        generate(ir)


def test_a_partial_update_in_a_result_stops_generation():
    ir = with_partial_update(holder_ir())
    ir["operations"][-1]["returns"] = {"kind": "named", "name": "CardChange"}
    with pytest.raises(Unsupported, match="CardChange.parent_card_id: a partial update in a result"):
        generate(ir)


def test_a_choice_in_a_result_is_converted_to_its_c_enum():
    ir = with_partial_update(holder_ir())
    ir["records"][-1]["fields"].pop(1)
    ir["operations"][-1]["returns"] = {"kind": "named", "name": "CardChange"}
    glue = generate(ir)["ContractCApi.cpp"]
    assert "holder_card_change_intent to_c_enum(contract::CardChangeIntent value) {" in glue
    assert "  case contract::CardChangeIntent::ToEnd: return HOLDER_CARD_CHANGE_INTENT_TO_END;" in glue
    assert "  out.intent = to_c_enum(value.intent);" in glue


def test_an_optional_choice_in_a_record_stops_generation():
    ir = with_partial_update(holder_ir())
    ir["records"][-1]["fields"][0]["omittable"] = True
    with pytest.raises(Unsupported, match="CardChange.intent: an optional choice of literals in a record"):
        generate(ir)


@pytest.mark.skipif(not (shutil.which("gcc") and shutil.which("g++")), reason="needs gcc and g++")
def test_a_partial_update_keeps_sets_or_clears_through_the_c_api(tmp_path):
    (tmp_path / "holder").mkdir()
    for name, text in generate(with_partial_update(holder_ir())).items():
        (tmp_path / ("holder" if name == "holder_api.h" else ".") / name).write_text(text, encoding="utf-8")
    (tmp_path / "change_card.cpp").write_text(CHANGE_CARD, encoding="utf-8")
    (tmp_path / "main.c").write_text(r"""
#include "holder/holder_api.h"

#include <stdio.h>

holder_context* stub_context_new(void);
void stub_context_free(holder_context* context);

static void change(holder_context* context, holder_arena* arena, int intent, int kind, const char* value) {
    holder_card_change card_change = {0};
    card_change.intent = (holder_card_change_intent)intent;
    card_change.parent_card_id.change = (holder_change)kind;
    card_change.parent_card_id.value = value;
    const holder_card* card = NULL;
    holder_error* error = NULL;
    if (holder_change_card(context, "c1", &card_change, arena, &card, &error) == HOLDER_OK) {
        printf("%s\n", card->title);
    } else {
        printf("%s\n", holder_error_message(error));
        holder_error_destroy(error);
    }
}

int main(void) {
    holder_context* context = stub_context_new();
    holder_arena* arena = holder_arena_new();
    change(context, arena, HOLDER_CARD_CHANGE_INTENT_INTO, HOLDER_KEEP, "ignored");
    change(context, arena, HOLDER_CARD_CHANGE_INTENT_TO_END, HOLDER_SET, "c2");
    change(context, arena, HOLDER_CARD_CHANGE_INTENT_INTO, HOLDER_CLEAR, "ignored");
    change(context, arena, HOLDER_CARD_CHANGE_INTENT_INTO, HOLDER_SET, NULL);
    change(context, arena, HOLDER_CARD_CHANGE_INTENT_INTO, HOLDER_SET, "");
    change(context, arena, HOLDER_CARD_CHANGE_INTENT_INTO, 7, "c2");
    change(context, arena, 0, HOLDER_KEEP, NULL);
    holder_arena_free(arena);
    stub_context_free(context);
    return 0;
}
""", encoding="utf-8")

    def run(*command):
        subprocess.run(command, check=True, cwd=tmp_path, capture_output=True, text=True)

    run("g++", "-std=c++20", *STRICT, *SANITIZE, "-I.", "-I", str(TESTS / "c"), "-c", "ContractCApi.cpp", "-o", "glue.o")
    run("g++", "-std=c++20", *STRICT, *SANITIZE, "-I.", "-c", str(TESTS / "c" / "stub_core.cpp"), "-o", "stub.o")
    run("g++", "-std=c++20", *STRICT, *SANITIZE, "-I.", "-c", "change_card.cpp", "-o", "change_card.o")
    run("gcc", "-std=c17", *STRICT, *SANITIZE, "-I.", "-c", "main.c", "-o", "main.o")
    run("g++", *SANITIZE, "glue.o", "stub.o", "change_card.o", "main.o", "-o", "main")
    result = subprocess.run([str(tmp_path / "main")], capture_output=True, text=True, check=True)
    assert result.stdout.splitlines() == [
        "into, keep", "to end, set c2", "into, clear",
        "card_change.parent_card_id.value must not be null",
        "card_change.parent_card_id.value must not be empty",
        "card_change.parent_card_id.change is not a holder_change value",
        "card_change.intent is not a holder_card_change_intent value"]


@pytest.mark.skipif(not shutil.which("g++") or not any(p.exists() for p in NLOHMANN),
                    reason="needs g++ and nlohmann/json")
def test_a_partial_update_keeps_sets_or_clears_through_json(tmp_path):
    ir = with_partial_update(holder_ir())
    (tmp_path / "Contract.h").write_text(generate(ir)["Contract.h"], encoding="utf-8")
    (tmp_path / "ContractJson.h").write_text(generate_codec(CoreTypes(ContractView.model_validate(ir)), "Contract.h"), encoding="utf-8")
    (tmp_path / "main.cpp").write_text(r"""
#include "ContractJson.h"

#include <iostream>

int main() {
  using holder::contract::CardChange;
  for (const char* text : {R"({"intent": "into"})", R"({"intent": "into", "parent_card_id": null})",
                           R"({"intent": "to_end", "parent_card_id": "c2"})", R"({"intent": "into", "parent_card_id": ""})",
                           R"({"intent": "into", "parent_card_id": 7})", R"({"intent": "up"})", R"({})"}) {
    try {
      const auto change = contract_json::decode<CardChange>(nlohmann::json::parse(text));
      std::cout << contract_json::encode(change).dump() << "\n";
    } catch (const std::invalid_argument& error) {
      std::cout << error.what() << "\n";
    }
  }
}
""", encoding="utf-8")
    subprocess.run(["g++", "-std=c++20", *STRICT, *SANITIZE, "-I.", "main.cpp", "-o", "main"], check=True,
                   cwd=tmp_path, capture_output=True, text=True)
    result = subprocess.run([str(tmp_path / "main")], capture_output=True, text=True, check=True)
    assert result.stdout.splitlines() == [
        '{"intent":"into"}', '{"intent":"into","parent_card_id":null}', '{"intent":"to_end","parent_card_id":"c2"}',
        "parent_card_id must not be empty", "parent_card_id must be a string",
        "intent must be one of into, to_end", "intent is required and must not be null"]


def test_runtime_operations_get_the_c_and_cpp_signatures_of_their_context_modes():
    files = generate(holder_ir())
    header, cpp, glue = files["holder_api.h"], files["Contract.h"], files["ContractCApi.cpp"]
    assert ("int holder_context_open(const char* data_dir, const char* schema_sql, holder_context** out_context, "
            "holder_error** out_error);") in header
    assert "void holder_context_destroy(holder_context* context);" in header
    assert ("int holder_version(holder_arena* arena, const holder_core_version** out_core_version, "
            "holder_error** out_error);") in header
    assert "int holder_database_rebuild(const char* data_dir, const char* schema_sql, bool dry_run, holder_arena* arena" in header
    assert "holder_context* context_open(std::string data_dir, std::optional<std::string> schema_sql);" in cpp
    assert "void context_destroy(holder_context* context) noexcept;" in cpp
    assert "CoreVersion version();" in cpp
    assert "{ contract::context_destroy(context); }" in glue
    assert "*out_context = contract::context_open(data_dir_value, schema_sql_value);" in glue


def test_error_operations_keep_their_c_signatures_and_forward_to_core():
    files = generate(holder_ir())
    header, cpp, glue = files["holder_api.h"], files["Contract.h"], files["ContractCApi.cpp"]
    assert "const char* holder_error_message(const holder_error* error);" in header
    assert "void holder_error_destroy(holder_error* error);" in header
    assert "const char* error_message(const holder_error* error) noexcept;" in cpp
    assert "void error_destroy(holder_error* error) noexcept;" in cpp
    assert "{ return contract::error_message(error); }" in glue
    assert "{ contract::error_destroy(error); }" in glue


def test_an_operation_with_no_result_takes_no_arena():
    raw = holder_ir()
    files = generate(raw)
    header, glue = files["holder_api.h"], files["ContractCApi.cpp"]
    assert "int holder_configure_git_home(const char* path, holder_error** out_error);" in header
    assert "return run_guarded(out_error, [&] {" in glue.split("int holder_configure_git_home(")[1].split("\n}")[0]
    # One with a result still takes its arena.
    assert "int holder_version(holder_arena* arena, const holder_core_version** out_core_version," in header
    # A context-bound operation with no result also takes none.
    get_card = next(op for op in raw["operations"] if op["name"] == "get_card")
    raw["operations"].append({**get_card, "name": "touch_card", "returns": {"kind": "none"}})
    touched = generate(raw)["holder_api.h"]
    assert ("int holder_touch_card(holder_context* context, const char* project_id, const char* card_id, "
            "holder_error** out_error);") in touched


# ---- record results from host callbacks -------------------------------------------------------


def with_record_results(ir):
    """The contract's records, with one host interface that returns them in place of the real ones."""
    ir["interfaces"] = [{
        "name": "TextSegmenter", "source": "interface/text/hosts.py", "doc": "Splits text.", "error_codes": [],
        "methods": [
            # Parameters named as the C++ adapter's own locals once were, which must still compile.
            {"name": "segment", "summary": "Every token.", "description": None,
             "parameters": [{"name": "value", "type": {"kind": "string"}}],
             "returns": {"kind": "list", "items": {"kind": "named", "name": "Token"}}},
            {"name": "describe", "summary": "A whole result.", "description": None,
             "parameters": [{"name": "status", "type": {"kind": "string"}}],
             "returns": {"kind": "named", "name": "Tokenization"}},
            # Parameters named as the C names the result code uses, which must not hide them.
            {"name": "shadow", "summary": "Names the generated code uses.", "description": None,
             "parameters": [{"name": name, "type": {"kind": "string"}} for name in
                            ("holder_arena", "holder_arena_new", "holder_arena_free", "holder_token_list",
                             "holder")],
             "returns": {"kind": "list", "items": {"kind": "named", "name": "Token"}}}]}]
    ir["operations"] = [op for op in ir["operations"] if not op.get("host")] + [{
        "name": "register_text_segmenter", "source": "interface/text/operations.py",
        "summary": "Install the segmenter.", "description": None, "parameters": [], "returns": {"kind": "none"},
        "errors": [], "daemon_only": False, "context": "none", "host": "TextSegmenter"}]
    return ir


SEGMENTER_HOST = r"""
#include "holder/holder_api.h"

#include <stdio.h>
#include <string.h>

void run(const char* text);

static const char* keep(holder_arena* arena, const char* text) {
    char* out = holder_arena_alloc(arena, strlen(text) + 1);
    return out ? strcpy(out, text) : NULL;
}

static int segment(void* user_data, const char* text, holder_arena* arena, struct holder_token_list* out,
                   char** out_error) {
    (void)user_data, (void)out_error;
    holder_token* tokens = holder_arena_alloc(arena, 2 * sizeof(holder_token));
    tokens[0] = (holder_token){0, 1, keep(arena, "A"), HOLDER_TOKEN_KIND_WORD, keep(arena, "a"), false};
    tokens[1] = (holder_token){2, 3, keep(arena, "B"), HOLDER_TOKEN_KIND_WORD, strcmp(text, "null") ? keep(arena, "b") : NULL, false};
    if (!strcmp(text, "negative")) tokens[1].start = -1;
    out->items = tokens;
    out->count = 2;
    return 0;
}

static int describe(void* user_data, const char* text, holder_arena* arena, struct holder_tokenization* out,
                    char** out_error) {
    (void)user_data, (void)out_error;
    if (strcmp(text, "unset")) out->scheme = HOLDER_TOKENIZATION_SCHEME_INDEX;
    out->version = 1;
    out->unicode_version = keep(arena, "16.0.0");
    holder_token* token = holder_arena_alloc(arena, sizeof(holder_token));
    *token = (holder_token){0, 1, keep(arena, "A"), HOLDER_TOKEN_KIND_WORD, keep(arena, "a"), false};
    out->tokens.items = token;
    out->tokens.count = 1;
    return 0;
}

static int shadow(void* user_data, const char* holder_arena, const char* holder_arena_new,
                  const char* holder_arena_free, const char* holder_token_list, const char* holder,
                  struct holder_arena* arena, struct holder_token_list* out, char** out_error) {
    (void)holder_arena_new, (void)holder_arena_free, (void)holder_token_list, (void)holder;
    return segment(user_data, holder_arena, arena, out, out_error);
}

int main(void) {
    holder_arena* arena = holder_arena_new();
    printf("%d %d\n", holder_arena_alloc(NULL, 1) == NULL, holder_arena_alloc(arena, 0) != NULL);
    printf("%d\n", holder_arena_alloc(arena, (size_t)-1) == NULL);
    holder_arena_free(arena);
    holder_text_segmenter_callbacks callbacks = {segment, describe, shadow};
    holder_error* error = NULL;
    if (holder_register_text_segmenter(&callbacks, NULL, NULL, &error) != HOLDER_OK) return 1;
    run("a b");
    run("null");
    run("negative");
    run("unset");
    return 0;
}
"""

SEGMENTER_CORE = r"""
#include "Contract.h"

#include <cstdio>
#include <exception>
#include <memory>

namespace {
std::shared_ptr<holder::contract::TextSegmenter> segmenter;
}

void holder::contract::register_text_segmenter(std::shared_ptr<TextSegmenter> provider) { segmenter = provider; }

extern "C" void run(const char* text) {
  try {
    for (const auto& token : segmenter->segment(text))
      std::printf("%d-%d %s %s\n", token.start, token.end, token.text.c_str(), token.normalized.c_str());
    const auto whole = segmenter->describe(text);
    std::printf("%s %zu\n", whole.language ? whole.language->c_str() : "null", whole.tokens.size());
    std::printf("%zu\n", segmenter->shadow(text, "", "", "", "").size());
  } catch (const std::exception& error) {
    std::printf("%s\n", error.what());
  }
}
"""


@pytest.mark.parametrize("names, refused", [(["arena"], "arena"), (["user_data"], "user_data"),
                                            (["text_"], "text_"), (["data", "data_len"], "data_len")])
def test_a_callback_parameter_cannot_take_a_name_the_generated_callback_uses(names, refused):
    ir = with_record_results(holder_ir())
    ir["interfaces"][0]["methods"][0]["parameters"] = [
        {"name": name, "type": {"kind": "bytes" if name == "data" else "string"}} for name in names]
    with pytest.raises(Unsupported, match=rf"TextSegmenter.segment\({refused}\): a name the generated"):
        generate(ir)


@pytest.mark.skipif(not (shutil.which("gcc") and shutil.which("g++")), reason="needs gcc and g++")
def test_a_host_returns_records_built_in_core_arena(tmp_path):
    (tmp_path / "holder").mkdir()
    for name, text in generate(with_record_results(holder_ir())).items():
        (tmp_path / ("holder" if name == "holder_api.h" else ".") / name).write_text(text, encoding="utf-8")
    (tmp_path / "host.c").write_text(SEGMENTER_HOST, encoding="utf-8")
    (tmp_path / "segmenter.cpp").write_text(SEGMENTER_CORE, encoding="utf-8")

    def run(*command):
        subprocess.run(command, check=True, cwd=tmp_path, capture_output=True, text=True)

    for source in ("ContractCApi.cpp", "HostCApi.cpp", "segmenter.cpp"):
        run("g++", "-std=c++20", *STRICT, *SANITIZE, "-I.", "-I", str(TESTS / "c"), "-c", source, "-o", source + ".o")
    run("g++", "-std=c++20", *STRICT, *SANITIZE, "-I.", "-c", str(TESTS / "c" / "stub_core.cpp"), "-o", "stub.o")
    run("gcc", "-std=c17", *STRICT, *SANITIZE, "-I.", "-c", "host.c", "-o", "host.o")
    run("g++", *SANITIZE, "ContractCApi.cpp.o", "HostCApi.cpp.o", "segmenter.cpp.o", "stub.o", "host.o", "-o", "host")
    result = subprocess.run([str(tmp_path / "host")], capture_output=True, text=True, check=True)
    assert result.stdout.splitlines() == [
        "1 1", "1",
        "0-1 A a", "2-3 B b", "null 1", "2",
        # A result gets the checks an argument does; a bad one is the host's failure.
        "TextSegmenter.segment: token.normalized must not be null",
        "TextSegmenter.segment: token.start must be from 0 to 2147483647",
        "0-1 A a", "2-3 B b",
        "TextSegmenter.describe: tokenization.scheme is not a holder_tokenization_scheme value"]
