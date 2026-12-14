#include "api/Contract.h"
#include "api/CoreErrors.h"

#include <string>
#include <utility>

namespace holder::contract {
namespace {

// The first line with any text, trimmed. Titles get a proper search in #807.
std::optional<std::string> first_line(const std::vector<std::string>& pages) {
  constexpr std::string_view blank = " \t\r\f\v";
  for (const auto& page : pages) {
    std::size_t start = 0;
    while (start <= page.size()) {
      const auto end = std::min(page.find_first_of("\r\n", start), page.size());
      const auto line = std::string_view(page).substr(start, end - start);
      const auto first = line.find_first_not_of(blank);
      if (first != std::string_view::npos)
        return std::string(line.substr(first, line.find_last_not_of(blank) - first + 1));
      start = end + 1;
    }
  }
  return std::nullopt;
}

template <class Page, class Text>
std::vector<std::string> texts(const std::vector<Page>& pages, Text text) {
  std::vector<std::string> out;
  out.reserve(pages.size());
  for (const auto& page : pages)
    out.push_back(text(page));
  return out;
}

// One attached file: its saved text, and its translations. A translation is current only when
// it was made from the text shown here, as that text is now.
AttachmentSummary summarise(
    holder_context& context,
    const std::string& project_id,
    const std::string& resource_id,
    const ResourceAsset& asset
) {
  AttachmentSummary summary{
      resource_id,
      asset.asset_id,
      asset.original_filename,
      asset.media_type,
      std::nullopt,
      std::nullopt,
      std::nullopt,
      {}
  };
  const ExtractionSource source{resource_id, asset.asset_id, asset.plaintext_sha256};
  for (const auto& extraction : list_asset_extractions(context, project_id, asset.asset_id)) {
    if (extraction.source.resource_id != source.resource_id ||
        extraction.source.plaintext_sha256 != source.plaintext_sha256)
      continue;
    summary.title = first_line(texts(extraction.pages, [](const auto& page) {
      return page.text;
    }));
    summary.page_count = static_cast<std::int32_t>(extraction.pages.size());
    summary.extraction_id = extraction.extraction_id;
    break;
  }
  for (const auto& reference : list_asset_translations(context, project_id, source)) {
    try {
      const auto translation = get_translation(context, project_id, reference.resource_id);
      summary.translations.push_back({
          reference.resource_id,
          translation.target_language,
          translation.provenance.source_language,
          first_line(texts(
              translation.pages,
              [](const auto& page) {
                return page.text;
              }
          )),
          translation.provenance.processor,
          reference.automatic,
          translation.source.resource_id == summary.extraction_id ? reference.source_is_current
                                                                  : std::optional<bool>(false),
      });
    } catch (const NotFound&) {
      // Deleted since it was listed.
    } catch (const DataCorrupted&) {
      // One unreadable translation must not hide the rest.
    }
  }
  return summary;
}

} // namespace

std::vector<AttachmentSummary> list_card_attachments(
    holder_context& context,
    std::string project_id,
    std::string card_id
) {
  return with_contract_errors([&] {
    std::vector<AttachmentSummary> result;
    for (const auto& resource : list_card_resources(context, project_id, card_id)) {
      for (const auto& asset : resource.assets)
        result.push_back(summarise(context, project_id, resource.resource_id, asset));
    }
    return result;
  });
}

} // namespace holder::contract