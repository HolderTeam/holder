#include "api/Contract.h"

#include "capi/Context.h"
#include "index/FtsIndexer.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::contract {

std::vector<SearchCard> search_cards(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
) {
  try {
    std::vector<SearchCard> items;
    for (auto& row : context.fts.search_cards(project_id, q, limit, offset)) {
      items.push_back(
          {std::move(row.id),
           std::move(row.title),
           row.updated_at,
           row.created_at,
           std::move(row.snippet),
           row.rank}
      );
    }
    return items;
  } catch (const holder::index::FtsQueryError& error) {
    throw InvalidArgument(error.what());
  }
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
      std::optional<SearchPdfPage> page;
      if (row.pdf_page) {
        page = SearchPdfPage{
            std::move(row.pdf_page->asset_id),
            std::move(row.pdf_page->filename),
            row.pdf_page->page_number
        };
      }
      items.push_back(
          {std::move(row.id),
           std::move(row.title),
           std::move(row.snippet),
           row.rank,
           std::move(page)}
      );
    }
    return items;
  } catch (const holder::index::FtsQueryError& error) {
    throw InvalidArgument(error.what());
  }
}

} // namespace holder::contract
