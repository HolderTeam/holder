#include "extraction/PdfText.h"

#include <poppler/cpp/poppler-document.h>
#include <poppler/cpp/poppler-page.h>
#include <poppler/cpp/poppler-version.h>

#include <fstream>
#include <memory>
#include <stdexcept>

namespace holder::extraction {

holder::contract::ExtractionProvenance pdf_provenance() {
  return {"pdf_embedded_text", "poppler-cpp", poppler::version_string(), "reading_order"};
}

std::vector<holder::contract::ExtractionPage> extract_pdf_text(
    const std::filesystem::path& file,
    const std::atomic<bool>& stop
) {
  if (stop.load()) return {};
  // Read with a native filesystem path. The byte buffer also avoids Poppler's narrow file
  // name API on Windows and must outlive the document.
  std::ifstream input(file, std::ios::binary | std::ios::ate);
  const auto size = input.tellg();
  if (size <= 0 || size > max_pdf_bytes) throw std::runtime_error("unsupported PDF input size");
  std::vector<char> bytes(static_cast<std::size_t>(size));
  input.seekg(0);
  if (!input.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
    throw std::runtime_error("could not read PDF input");
  if (stop.load()) return {};
  const std::unique_ptr<poppler::document> doc(
      poppler::document::load_from_raw_data(bytes.data(), static_cast<int>(bytes.size()))
  );
  if (!doc || doc->is_locked() || doc->pages() <= 0)
    throw std::runtime_error("could not open PDF for extraction");

  std::vector<holder::contract::ExtractionPage> pages;
  for (int index = 0; index < doc->pages(); ++index) {
    if (stop.load()) return {};
    const std::unique_ptr<poppler::page> page(doc->create_page(index));
    if (!page) throw std::runtime_error("could not read PDF page");
    auto text = page->text({}, poppler::page::non_raw_non_physical_layout).to_utf8();
    // Poppler's text output adds page separators. The result stores those boundaries explicitly.
    while (!text.empty() && (text.back() == '\f' || text.back() == '\n' || text.back() == '\r'))
      text.pop_back();
    pages.push_back({index + 1, std::string(text.begin(), text.end())});
  }
  return pages;
}

} // namespace holder::extraction
