#pragma once

#include "api/Contract.h"
#include "platform/Db.h"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace holder::index {

// The search text is not a valid FTS5 query (for example an unbalanced quote or an unknown
// column filter). Other search failures are std::runtime_error.
struct FtsQueryError : std::invalid_argument {
  using std::invalid_argument::invalid_argument;
};

// Tags as cards_fts holds them.
std::string tags_text(const std::vector<std::string>& tags);
// What cards_fts holds above a card's body, so that search finds the card by its prompt.
std::string prompt_text(const std::optional<holder::contract::CardPrompt>& prompted);

class FtsIndexer {
 public:
  explicit FtsIndexer(holder::platform::Db& db);

  void upsert_card(
      const std::string& card_id,
      const std::string& project_id,
      const std::string& title,
      const std::string& body,
      const std::vector<std::string>& tags, // Listed in its front matter, so not in the body.
      const std::optional<holder::contract::CardPrompt>& prompted = std::nullopt
  );
  void delete_card(const std::string& card_id);

  // Reads a single card's indexed body text, without its prompt, back out, without going through
  // search -- e.g. for the Android backup snapshot (BACKUP_RESTORE_IMPLEMENTATION_PLAN.md step 1),
  // which needs plain card text. Returns nullopt if the card has no cards_fts row (e.g.
  // mid-rebuild).
  std::optional<std::string> get_body(const std::string& card_id) const;

  void upsert_message(
      const std::string& message_id,
      const std::string& thread_id,
      const std::string& project_id,
      const std::string& content
  );
  void delete_message(const std::string& message_id);

  void insert_resource(const std::string& resource_id, const std::string& type = {});
  void delete_resource(const std::string& resource_id);
  void delete_project_resources(const std::string& project_id);
  void rebuild_resources();

  struct TextRange {
    std::int32_t start_byte;
    std::int32_t end_byte;
  };

  struct PdfPage {
    std::string asset_id;
    std::string filename;
    int page_number;
    std::string extraction_id;
    std::string text;
    std::optional<std::string> translation_id;
    std::string attachment_sha256;
    std::vector<TextRange> snippet_ranges;
    std::vector<TextRange> page_match_ranges;
  };

  struct SearchRow {
    std::string id;
    std::string title;
    long long updated_at = 0;
    long long created_at = 0;
    std::string snippet;
    double rank = 0.0;
    std::optional<std::string> card_type = std::nullopt; // For a card that isn't a plain one.
    std::optional<PdfPage> pdf_page;
  };

  std::vector<SearchRow> search_cards(
      const std::string& project_id,
      const std::string& query,
      int limit,
      int offset
  );
  std::vector<SearchRow> search_attachment_cards(
      const std::string& project_id,
      const std::string& query,
      int limit,
      int offset
  );
  std::vector<SearchRow> search_messages(
      const std::string& project_id,
      const std::string& query,
      int limit,
      int offset
  );
  std::vector<SearchRow> search_resources(
      const std::string& project_id,
      const std::string& query,
      int limit,
      int offset
  );

  std::vector<SearchRow> search_pdf_pages(
      const std::string& project_id,
      const std::string& query,
      int limit,
      int offset
  );

 private:
  holder::platform::Db& db_;
};

} // namespace holder::index
