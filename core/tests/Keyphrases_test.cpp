#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "text/HtmlEntities.h"
#include "text/Keyphrases.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {

using holder::contract::extract_keyphrases;
using holder::contract::InvalidArgument;
using holder::contract::KeyphraseRequest;
using holder::contract::KeyphraseRequestFormat;
using holder::contract::Keyphrases;

Keyphrases markdown(const std::string& text, std::int32_t limit = 100) {
  return extract_keyphrases({text, "en", KeyphraseRequestFormat::Markdown, limit, 3});
}

std::vector<std::string> keys(const Keyphrases& result) {
  std::vector<std::string> out;
  for (const auto& phrase : result.keyphrases)
    out.push_back(phrase.key);
  return out;
}

bool has(const std::vector<std::string>& all, const std::string& key) {
  return std::find(all.begin(), all.end(), key) != all.end();
}

const holder::contract::Keyphrase* find(const Keyphrases& result, const std::string& key) {
  for (const auto& phrase : result.keyphrases)
    if (phrase.key == key) return &phrase;
  return nullptr;
}

std::vector<std::string> pieces(
    const std::string& text,
    const holder::contract::Keyphrase& phrase
) {
  std::vector<std::string> out;
  for (const auto& span : phrase.occurrences)
    out.push_back(text.substr(
        static_cast<std::size_t>(span.start),
        static_cast<std::size_t>(span.end - span.start)
    ));
  return out;
}

} // namespace

TEST_CASE("Markdown keyphrases leave out code, HTML, link targets and autolinks", "[keyphrases]") {
  const std::string text = "Gardens need water.\n\n"
                           "```\nfunction compile() {}\n```\n\n"
                           "Use `inline code` sparingly. <span>markup</span> stays out.\n\n"
                           "See [the garden guide](https://example.org/target) or "
                           "https://autolink.example.com today.\n";
  const auto found = keys(markdown(text));
  for (const auto* left_out : {"function", "compil", "inlin", "code", "span", "target", "autolink"})
    for (const auto& key : found)
      CHECK(key.find(left_out) == std::string::npos);
  CHECK(has(found, "garden"));
  CHECK(has(found, "guid"));
}

TEST_CASE("No Markdown keyphrase runs across a character reference", "[keyphrases]") {
  const auto found = keys(
      markdown("Quartz &amp; Zephyr shine. Quartz &#38; Zephyr again. Quartz &#x26; Zephyr too.\n")
  );
  CHECK(has(found, "quartz"));
  for (const auto& key : found)
    CHECK(key.find("quartz zephyr") == std::string::npos);
}

TEST_CASE("A character reference to whitespace stays within a Markdown keyphrase", "[keyphrases]") {
  for (const auto* space : {"&nbsp;", "&#160;", "&#xA0;", "&#x2009;", "&thinsp;", "&#32;"}) {
    const auto spaced = std::string("Quartz") + space + "Zephyr";
    const auto found = keys(
        markdown(spaced + " shines. " + spaced + " again. " + spaced + " too.\n")
    );
    CAPTURE(space);
    CHECK(has(found, "quartz zephyr"));
  }
  // Not whitespace, or not a reference: the phrase ends there.
  for (const auto* other : {"&#38;", "&#x2014;", "&mdash;", "&#1;"}) {
    const auto joined = std::string("Quartz ") + other + " Zephyr";
    const auto found = keys(
        markdown(joined + " shines. " + joined + " again. " + joined + " too.\n")
    );
    CAPTURE(other);
    for (const auto& key : found)
      CHECK(key.find("quartz zephyr") == std::string::npos);
  }
}

TEST_CASE("Markdown keyphrases read character references as what they stand for", "[keyphrases]") {
  const std::string text = "The caf&eacute; serves tur&#98;ine tea. The caf&eacute; opens early.\n";
  const auto result = markdown(text);
  const auto* cafe = find(result, "café");
  REQUIRE(cafe != nullptr);
  CHECK(cafe->text == "café");
  // Each occurrence covers the whole reference in the Markdown.
  REQUIRE_FALSE(cafe->occurrences.empty());
  CHECK(
      text.substr(
          static_cast<std::size_t>(cafe->occurrences[0].start),
          static_cast<std::size_t>(cafe->occurrences[0].end - cafe->occurrences[0].start)
      ) == "caf&eacute;"
  );
  CHECK(has(keys(result), "turbin"));
  for (const auto& key : keys(result))
    CHECK((key != "caf" && key != "tur" && key != "ine"));
}

TEST_CASE("Character references decode as CommonMark reads them", "[keyphrases]") {
  using holder::text::decode_character_reference;
  CHECK(decode_character_reference("&eacute;") == "é");
  CHECK(decode_character_reference("&amp;") == "&");
  CHECK(decode_character_reference("&ngE;") == "≧̸"); // Two code points.
  CHECK(decode_character_reference("&#233;") == "é");
  CHECK(decode_character_reference("&#xE9;") == "é");
  CHECK(decode_character_reference("&#0;") == "\xEF\xBF\xBD");
  CHECK(decode_character_reference("&#xD800;") == "\xEF\xBF\xBD");
  CHECK(decode_character_reference("&#x110000;") == "\xEF\xBF\xBD");
  CHECK_FALSE(decode_character_reference("&notaname;"));
  CHECK_FALSE(decode_character_reference("&#12345678;"));
  CHECK_FALSE(decode_character_reference("&#x;"));
  CHECK_FALSE(decode_character_reference("eacute"));
}

TEST_CASE("Markdown keyphrases keep a link label that matches its address", "[keyphrases]") {
  for (const auto* label :
       {"[Quartz](Quartz)",
        "[*Quartz*](Quartz)",
        "[Quartz][q]\n\n[q]: Quartz",
        "[Quartz]\n\n[Quartz]: Quartz",
        "[Quartz](<Quartz>)",
        "[Quartz-Zephyr](Quartz\\-Zephyr)",
        "[Quartz&amp;Zephyr](Quartz&amp;Zephyr)"}) {
    CAPTURE(label);
    CHECK(has(keys(markdown(std::string("See ") + label + " here.\n")), "quartz"));
  }
  // An & md4c copies the address for: R&D's words stay.
  for (const auto* label : {"[R&D](R&D)", "[R&D]\n\n[R&D]: R&D"}) {
    CAPTURE(label);
    // Some phrase occurs at the label, just after "The [".
    bool kept = false;
    for (const auto& phrase : markdown(std::string("The ") + label + " team ships.\n").keyphrases)
      for (const auto& occurrence : phrase.occurrences)
        if (occurrence.start == 5) kept = true;
    CHECK(kept);
  }
}

TEST_CASE("Markdown keyphrases keep the labels of relative links", "[keyphrases]") {
  // Page names that hold an @ or start with www., linked by themselves, are no addresses.
  for (const auto* label :
       {"[@Quartz](@Quartz)",
        "[notes@quartz.md](notes@quartz.md)",
        "[www.quartz.md](www.quartz.md)",
        "[Quartz/notes.md](Quartz/notes.md)",
        "[../Quartz](../Quartz)",
        "[Quartz#notes](Quartz#notes)"}) {
    CAPTURE(label);
    bool kept = false;
    for (const auto& key : keys(markdown(std::string("See ") + label + " here.\n")))
      kept = kept || key.find("quartz") != std::string::npos;
    CHECK(kept);
  }
}

TEST_CASE("Markdown keyphrases leave out an autolink within brackets", "[keyphrases]") {
  for (const auto* text :
       {"See [https://bracketed.example] now.\n",
        "See [someone@bracketed.example] now.\n",
        "See https://bracketed.example/?a=1&b=2 now.\n",
        "See <https://bracketed.example/a\\b> now.\n",
        "See www.bracketed.example/?a&b now.\n",
        "See [https://bracketed.example](https://bracketed.example) now.\n",
        "See [www.bracketed.example](http://www.bracketed.example) now.\n",
        "See [a@bracketed.example](mailto:a@bracketed.example) now.\n",
        "See <www.bracketed@bracketed.example> now.\n",
        "See www.bracketed@bracketed.example now.\n"}) {
    CAPTURE(text);
    for (const auto& key : keys(markdown(text))) {
      CHECK(key.find("bracket") == std::string::npos);
      CHECK(key.find("https") == std::string::npos);
    }
  }
}

TEST_CASE("Markdown keyphrases leave out every kind of autolink", "[keyphrases]") {
  // Each form md4c finds, with or without its is_autolink (md4c 0.5), and a link that shows text
  // of its own, which stays.
  const std::string text = "Write to <https://angle.example/page> or <someone@mailbox.example>, "
                           "or see www.wwwsite.example and bare@bareemail.example and "
                           "http://plain.example/path. "
                           "[Quokka facts](https://quokka.example) help.\n";
  const auto found = keys(markdown(text));
  for (const auto* left_out : {"angl", "mailbox", "wwwsite", "bareemail", "plain", "page", "path"})
    for (const auto& key : found)
      CHECK(key.find(left_out) == std::string::npos);
  CHECK(has(found, "quokka"));
  // No phrase runs across a left-out address.
  for (const auto& key : found)
    CHECK(key != "see bare");
}

TEST_CASE("Markdown keyphrases weigh headings, emphasis and links", "[keyphrases]") {
  // The same text, with one word in a heading, emphasis or a link, or plain.
  const auto score_of = [](const std::string& text) {
    const auto result = markdown(text);
    const auto* phrase = find(result, "epsilon");
    REQUIRE(phrase != nullptr);
    return phrase->score;
  };
  const auto body = score_of("Alpha beta here.\n\nEpsilon\n\nGamma delta there.");
  const auto h1 = score_of("Alpha beta here.\n\n# Epsilon\n\nGamma delta there.");
  const auto h3 = score_of("Alpha beta here.\n\n### Epsilon\n\nGamma delta there.");
  const auto strong = score_of("Alpha beta here.\n\n**Epsilon**\n\nGamma delta there.");
  const auto em = score_of("Alpha beta here.\n\n*Epsilon*\n\nGamma delta there.");
  const auto link = score_of("Alpha beta here.\n\n[Epsilon](https://x.test)\n\nGamma delta there.");
  CHECK(h1 > h3);
  CHECK(h3 > strong);
  CHECK(strong == link);
  CHECK(strong > em);
  CHECK(em > body);
}

TEST_CASE(
    "Markdown keyphrases point into the source and continue across emphasis",
    "[keyphrases]"
) {
  const std::string text = "## Search index\n\nThe *search* index keeps cards.\n\n"
                           "- a search index\n- `search` index\n";
  const auto result = markdown(text);
  const auto* phrase = find(result, "search index");
  REQUIRE(phrase != nullptr);
  CHECK(phrase->text == "search index");
  // Across emphasis, but not across left-out code.
  CHECK(
      pieces(text, *phrase) ==
      std::vector<std::string>{"Search index", "search* index", "search index"}
  );
}

TEST_CASE("Markdown blocks divide phrases as sentences do", "[keyphrases]") {
  const std::string text = "| Apples | Pears |\n|---|---|\n| ripe | green |\n\n"
                           "Apples pears grow. Apples pears fall.";
  const auto result = markdown(text);
  const auto* phrase = find(result, "appl pear");
  REQUIRE(phrase != nullptr);
  // Not the table's: its cells are blocks of their own.
  CHECK(pieces(text, *phrase) == std::vector<std::string>{"Apples pears", "Apples pears"});
}

TEST_CASE("Plain keyphrases read Markdown's markup as text", "[keyphrases]") {
  const std::string text = "Use `code`. Code too.";
  const auto plain = extract_keyphrases({text, "en", KeyphraseRequestFormat::Plain, 100, 3});
  const auto* phrase = find(plain, "code");
  REQUIRE(phrase != nullptr);
  CHECK(phrase->occurrences.size() == 2);
  const auto read = markdown(text);
  const auto* in_markdown = find(read, "code");
  REQUIRE(in_markdown != nullptr);
  CHECK(in_markdown->occurrences.size() == 1);
}

TEST_CASE("Keyphrases report what tokenized the text", "[keyphrases]") {
  const auto result = extract_keyphrases(
      {"Cats run.", "en-GB", KeyphraseRequestFormat::Plain, 10, 3}
  );
  CHECK(result.language == "en-GB");
  CHECK(result.stemmer == "en");
  CHECK(result.stopwords == "en");
  CHECK(result.segmenter == "utf8proc");
  CHECK(result.version == holder::text::kKeyphraseVersion);
  CHECK(result.text_version == 3);
  CHECK_FALSE(result.unicode_version.empty());
  const auto none = extract_keyphrases(
      {"Cats run.", std::nullopt, KeyphraseRequestFormat::Plain, 10, 3}
  );
  CHECK_FALSE(none.stemmer.has_value());
  CHECK(keys(none) == keys(none)); // Deterministic.
}

TEST_CASE("Keyphrases keep to the limit and length asked for", "[keyphrases]") {
  std::string text;
  for (int i = 0; i < 40; ++i)
    text += "topic" + std::to_string(i) + " word" + std::to_string(i) + " thing" +
            std::to_string(i) + " more" + std::to_string(i) + ". ";
  for (const auto [limit, words] : {std::pair{1, 1}, std::pair{7, 2}, std::pair{100, 5}}) {
    const auto result = extract_keyphrases({text, "en", KeyphraseRequestFormat::Plain, limit, words}
    );
    CHECK(result.keyphrases.size() == static_cast<std::size_t>(limit));
    for (const auto& phrase : result.keyphrases) {
      CHECK(std::count(phrase.key.begin(), phrase.key.end(), ' ') < words);
      CHECK(phrase.score > 0);
      CHECK(phrase.score < 1);
    }
    for (std::size_t i = 1; i < result.keyphrases.size(); ++i)
      CHECK(result.keyphrases[i - 1].score >= result.keyphrases[i].score);
  }
}

TEST_CASE("Keyphrases refuse bad requests", "[keyphrases]") {
  const auto refuses = [](KeyphraseRequest request) {
    CHECK_THROWS_AS(extract_keyphrases(request), InvalidArgument);
  };
  refuses({"text", "en", KeyphraseRequestFormat::Plain, 0, 3});
  refuses({"text", "en", KeyphraseRequestFormat::Plain, 101, 3});
  refuses({"text", "en", KeyphraseRequestFormat::Plain, 10, 0});
  refuses({"text", "en", KeyphraseRequestFormat::Plain, 10, 6});
  refuses({std::string("a\0b", 3), "en", KeyphraseRequestFormat::Plain, 10, 3});
  refuses({std::string("a\xff", 2), "en", KeyphraseRequestFormat::Markdown, 10, 3});
}
