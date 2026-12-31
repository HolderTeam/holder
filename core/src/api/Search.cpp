#include "api/Contract.h"

#include "capi/Context.h"
#include "card/CardRepo.h"
#include "index/FtsIndexer.h"
#include "resource/AssetEnvelope.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace holder::contract {
namespace {

std::vector<SearchTextRange> search_ranges(
    const std::vector<holder::index::FtsIndexer::TextRange>& ranges
) {
  std::vector<SearchTextRange> result;
  result.reserve(ranges.size());
  for (const auto& range : ranges)
    result.push_back({range.start_byte, range.end_byte});
  return result;
}

SearchPdfMatch pdf_match(holder::index::FtsIndexer::SearchRow& row) {
  auto& page = *row.pdf_page;
  return {
      std::move(row.id),
      std::move(row.title),
      std::move(row.snippet),
      row.rank,
      {std::move(page.asset_id), std::move(page.filename), page.page_number},
      std::move(page.extraction_id),
      holder::resource::digest_bytes(page.text),
      std::move(page.translation_id),
      page.attachment_sha256,
      search_ranges(page.snippet_ranges),
      search_ranges(page.page_match_ranges)
  };
}

} // namespace

static std::vector<SearchCard> card_matches(
    bool attachments,
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
) {
  try {
    std::vector<SearchCard> items;
    auto rows = attachments ? context.fts.search_attachment_cards(project_id, q, limit, offset)
                            : context.fts.search_cards(project_id, q, limit, offset);
    for (auto& row : rows) {
      items.push_back(
          {std::move(row.id),
           std::move(row.title),
           row.updated_at,
           row.created_at,
           std::move(row.snippet),
           row.rank,
           std::move(row.card_type)}
      );
    }
    return items;
  } catch (const holder::index::FtsQueryError& error) {
    throw InvalidArgument(error.what());
  }
}

std::vector<SearchCard> search_cards(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
) {
  return card_matches(false, context, std::move(project_id), std::move(q), limit, offset);
}

std::vector<SearchCard> search_attachment_cards(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
) {
  return card_matches(true, context, std::move(project_id), std::move(q), limit, offset);
}

std::vector<CardSummary> search_cards_by_exact_title(
    holder_context& context,
    std::string project_id,
    std::string title,
    std::int32_t limit,
    std::int32_t offset
) {
  holder::card::CardRepo repo(context.db);
  auto cards =
      repo.find_by_exact_title(project_id, title, holder::model::CardScope::Live, limit, offset);
  std::vector<CardSummary> items;
  items.reserve(cards.size());
  for (auto& card : cards) {
    items.push_back({std::move(card.card_id), std::move(card.title), card.deleted_at});
  }
  return items;
}

std::vector<SearchMessage> search_ai_messages(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
) {
  try {
    std::vector<SearchMessage> items;
    for (auto& row : context.fts.search_messages(project_id, q, limit, offset)) {
      items.push_back({std::move(row.id), row.created_at, std::move(row.snippet), row.rank});
    }
    return items;
  } catch (const holder::index::FtsQueryError& error) {
    throw InvalidArgument(error.what());
  }
}

std::vector<SearchResource> search_resources(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
) {
  try {
    std::vector<SearchResource> items;
    for (auto& row : context.fts.search_resources(project_id, q, limit, offset)) {
      items.push_back({std::move(row.id), std::move(row.title), std::move(row.snippet), row.rank});
    }
    return items;
  } catch (const holder::index::FtsQueryError& error) {
    throw InvalidArgument(error.what());
  }
}

std::vector<SearchPdfMatch> search_pdf_pages(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
) {
  try {
    std::vector<SearchPdfMatch> items;
    for (auto& row : context.fts.search_pdf_pages(project_id, q, limit, offset))
      items.push_back(pdf_match(row));
    return items;
  } catch (const holder::index::FtsQueryError& error) {
    throw InvalidArgument(error.what());
  }
}

} // namespace holder::contract
