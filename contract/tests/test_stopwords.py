"""The stopword data in data/stopwords, and core's table generated from it."""

import json

from generators.core.stopwords import DATA, codes, fold, generate_stopwords, parse, stopwords


def test_parse_reads_the_words_before_each_comment():
    text = " | A comment\nthe   | article\n|will\nminä minun  minut\n\n"
    assert parse(text) == ["the", "minä", "minun", "minut"]


def test_words_are_folded_and_given_both_apostrophes(tmp_path):
    (tmp_path / "languages.json").write_text(json.dumps({"xx": {"snowball": "x", "aliases": ["xxx"]}}))
    (tmp_path / "xx.txt").write_text("Daß\ndon't\nthe\nThe\n", encoding="utf-8")
    assert stopwords(tmp_path) == {"xx": ["dass", "don't", "don’t", "the"]}
    assert codes(tmp_path) == {"xx": "xx", "xxx": "xx"}


def test_every_language_has_its_list_and_no_list_is_unlisted():
    languages = json.loads((DATA / "languages.json").read_text(encoding="utf-8"))
    assert {path.stem for path in DATA.glob("*.txt")} == set(languages)
    selectors = [code for code in languages] + [alias for entry in languages.values() for alias in entry["aliases"]]
    assert len(selectors) == len(set(selectors))
    assert all(code.isascii() and code.islower() and len(code) in (2, 3) for code in selectors)


def test_the_lists_are_short_function_words():
    lists = stopwords()
    assert "the" in lists["en"] and "table" not in lists["en"]
    assert "dass" in lists["de"] and fold("Daß") == "dass"
    assert all(20 <= len(words) <= 1000 for words in lists.values())


def test_the_generated_table_names_its_licence():
    assert "contract/data/stopwords/LICENSE" in generate_stopwords()


def test_core_ships_the_same_licence():
    # core/ is packaged on its own, so it holds a copy to install with libholder.
    core_copy = DATA.parents[2] / "core" / "licenses" / "snowball.txt"
    assert core_copy.read_bytes() == (DATA / "LICENSE").read_bytes()
