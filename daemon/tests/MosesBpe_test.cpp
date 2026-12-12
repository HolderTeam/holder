#include "translation/MosesBpe.h"

#include <catch2/catch_test_macros.hpp>

#include <sstream>
#include <stdexcept>

namespace {
using holder::translation::MosesBpe;
using Tokens = std::vector<std::string>;

// Remove subword boundaries to inspect the words passed to the merge rules.
Tokens words(const MosesBpe& tokenizer, std::string_view input) {
  Tokens result;
  std::string word;
  for (const auto& piece : tokenizer.encode(input, 150)) {
    if (piece.ends_with("@@")) {
      word.append(piece, 0, piece.size() - 2);
    } else {
      result.push_back(word + piece);
      word.clear();
    }
  }
  return result;
}

TEST_CASE("BPE merges follow rank, word endings and Unicode scalar boundaries") {
  std::istringstream rules("#version: 0.2\r\nb c</w>\r\na b\r\na a\r\naa a</w>\r\n");
  MosesBpe tokenizer(rules, "fi");
  CHECK(tokenizer.encode("abc", 2) == Tokens{"a@@", "bc"});
  CHECK(tokenizer.encode("ab", 2) == Tokens{"a@@", "b"});
  CHECK(tokenizer.encode("aaa aaaaa", 3) == Tokens{"aaa", "aa@@", "aaa"});
  CHECK(tokenizer.encode("yö 🌍", 3) == Tokens{"y@@", "ö", "🌍"});
  CHECK(tokenizer.encode("  ", 0).empty());
  CHECK_THROWS_AS(tokenizer.encode("abc abc", 3), std::length_error);
  CHECK_THROWS_AS(tokenizer.encode(std::string(100000, 'a'), 150), std::length_error);
}

TEST_CASE("BPE rejects unsupported and incomplete merge tables") {
  for (const auto* data : {"#version: 0.1\na b\n", "#version: 0.2\n", "#version: 0.2\na b c\n"}) {
    std::istringstream rules(data);
    CHECK_THROWS_AS(MosesBpe(rules, "es"), std::runtime_error);
  }
}

TEST_CASE("Moses tokenization preserves titles, decimal commas and escaped punctuation") {
  std::istringstream rules("#version: 0.2\na b\n");
  MosesBpe spanish(rules, "es");
  CHECK(
      words(spanish, "La Dra. Pérez pagó 12,50 €.") ==
      Tokens{"La", "Dra.", "Pérez", "pagó", "12,50", "€", "."}
  );
  CHECK(
      words(spanish, "¿Sí? «Escucha», dijo Pérez.") ==
      Tokens{"¿", "Sí", "?", "&quot;", "Escucha", "&quot;", ",", "dijo", "Pérez", "."}
  );
  std::istringstream finnish_rules("#version: 0.2\na b\n");
  MosesBpe finnish(finnish_rules, "fi");
  CHECK(
      words(finnish, "EU:ssa – Anu & Matti…") ==
      Tokens{"EU", ":", "ssa", "-", "Anu", "&amp;", "Matti", "..."}
  );
}

TEST_CASE("Moses English detokenization joins subwords, contractions, quotes and amounts") {
  CHECK(
      MosesBpe::decode(Tokens{"&quot;", "Hel@@", "lo", ",", "&quot;", "they", "said", "."}) ==
      "\"Hello,\" they said."
  );
  CHECK(
      MosesBpe::decode(Tokens{"It", "&apos;s", "Joe", "&apos;s", "book", "."}) == "It's Joe's book."
  );
  CHECK(
      MosesBpe::decode(Tokens{"The", "boys", "&apos;", "coats", "&#91;", "£", "25", "&#93;"}) ==
      "The boys' coats [£25]"
  );
}
} // namespace
