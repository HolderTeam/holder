#include "extraction/PdfText.h"
#include "extraction/ManagedOcrData.h"
#include "platform/DetachedProcess.h"
#include "resource/ExtractionStore.h"

#include <leptonica/allheaders.h>
#include <poppler/cpp/poppler-document.h>
#include <poppler/cpp/poppler-page-renderer.h>
#include <poppler/cpp/poppler-page.h>
#include <poppler/cpp/poppler-version.h>
#include <spdlog/spdlog.h>
#include <tesseract/baseapi.h>
#include <tesseract/ocrclass.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <ranges>
#include <stdexcept>

namespace holder::extraction {
namespace {

constexpr int max_raster_side = 4096;
constexpr std::int64_t max_image_pixels = std::int64_t{max_raster_side} * max_raster_side;

std::vector<char> read_input(const std::filesystem::path& file) {
  std::ifstream input(file, std::ios::binary | std::ios::ate);
  const auto size = input.tellg();
  if (size <= 0 || size > max_extraction_bytes)
    throw std::runtime_error("unsupported extraction input size");
  std::vector<char> bytes(static_cast<std::size_t>(size));
  input.seekg(0);
  if (!input.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
    throw std::runtime_error("could not read extraction input");
  return bytes;
}

bool blank(std::string_view text) {
  return text.find_first_not_of(" \t\r\n\f\v") == std::string_view::npos;
}

std::string first_page_title(const poppler::page& page) {
  struct Word {
    double x;
    double y;
    double height;
    std::string text;
  };
  std::vector<Word> words;
  std::vector<double> heights;
  for (const auto& box : page.text_list()) {
    const auto bounds = box.bbox();
    if (box.rotation() != 0 || bounds.height() <= 0) continue;
    const auto utf8 = box.text().to_utf8();
    if (utf8.empty()) continue;
    words.push_back({bounds.x(), bounds.y(), bounds.height(), {utf8.begin(), utf8.end()}});
    heights.push_back(bounds.height());
  }
  if (words.empty()) return {};
  const auto median = heights.begin() + static_cast<std::ptrdiff_t>(heights.size() / 2);
  std::ranges::nth_element(heights, median);
  const double min_height = std::max(12.0, *median * (heights.size() > 8 ? 1.20 : 0.9));
  const double lower_limit = page.page_rect().height() * 0.55;
  const Word* most_prominent = nullptr;
  for (const auto& word : words) {
    if (word.y > lower_limit || word.height < min_height) continue;
    if (!most_prominent || word.height > most_prominent->height + 0.5 ||
        (std::abs(word.height - most_prominent->height) <= 0.5 && word.y < most_prominent->y))
      most_prominent = &word;
  }
  if (!most_prominent) return {};
  const double y = most_prominent->y;
  const double size = most_prominent->height;
  std::ranges::sort(words, {}, &Word::x);
  std::string title;
  for (const auto& word : words) {
    if (std::abs(word.y - y) > size * 0.3 || word.height < size * 0.75) continue;
    if (!title.empty()) title += ' ';
    title += word.text;
  }
  return title;
}

std::filesystem::path bundled_ocr_directory(std::string_view requested) {
  const char* configured = std::getenv("TESSDATA_PREFIX");
  if (configured && *configured) return {};

  const auto executable = holder::platform::current_executable_path();
  if (executable.empty()) return {};
  const auto bin = executable.parent_path();
  const auto prefix = bin.parent_path();
  const std::array directories{
      bin / "tessdata",
      prefix / "tessdata",
      prefix / "share/holder-daemon/tessdata"
  };
  for (const auto& directory : directories) {
    bool has_model = false;
    for (const auto part : requested | std::views::split('+')) {
      const std::string_view language(part.begin(), part.end());
      if (language.empty() || language.front() == '~') continue;
      std::error_code error;
      has_model = (language == "eng" || language == "fra") &&
                  std::filesystem::is_regular_file(
                      directory / (std::string(language) + ".traineddata"),
                      error
                  );
      if (!has_model) break;
    }
    if (has_model) return directory;
  }
  return {};
}

// Open the UTF-8 path from Tesseract through the native filesystem API on Windows.
bool read_bundled_ocr_file(const char* filename, std::vector<char>* data) {
  try {
    const std::string_view name(filename);
    *data = read_input(std::filesystem::path(std::u8string(name.begin(), name.end())));
    return true;
  } catch (const std::runtime_error&) {
    return false;
  }
}

class Ocr {
  std::vector<char> managed_model_;

 public:
  explicit Ocr(std::optional<std::string_view> language) {
    const std::string requested(language.value_or(default_ocr_language()));
    available = load(requested);
    if (!available && language)
      throw OcrLanguageUnavailable("The requested OCR language data is unavailable.");
  }

  std::optional<std::string> recognize(int page, const std::atomic<bool>& stop) {
    tesseract::ETEXT_DESC monitor;
    monitor.set_deadline_msecs(30000);
    monitor.cancel_this = this;
    stop_ = &stop;
    monitor.cancel = [](void* context, int) {
      return static_cast<Ocr*>(context)->stop_->load();
    };
    if (api.Recognize(&monitor) != 0 || stop.load()) return std::nullopt;
    const std::unique_ptr<char[]> result(api.GetUTF8Text());
    if (!result) return std::nullopt;
    if (blank(result.get())) return std::string{};
    std::string text(result.get());
    text.erase(text.find_last_not_of("\r\n\f") + 1);
    provenance.pages.push_back({page});
    return text;
  }

  tesseract::TessBaseAPI api;
  holder::contract::OcrProvenance provenance;
  bool available = false;

 private:
  int initialize(const std::string& requested) {
    managed_model_ = load_managed_ocr_data(requested);
    if (!managed_model_.empty()) {
      return api.Init(
          managed_model_.data(),
          static_cast<int>(managed_model_.size()),
          requested.c_str(),
          tesseract::OEM_LSTM_ONLY,
          nullptr,
          0,
          nullptr,
          nullptr,
          false,
          nullptr
      );
    }
    if (auto directory = bundled_ocr_directory(requested); !directory.empty()) {
      const auto utf8 = directory.generic_u8string();
      return api.Init(
          reinterpret_cast<const char*>(utf8.c_str()),
          0,
          requested.c_str(),
          tesseract::OEM_LSTM_ONLY,
          nullptr,
          0,
          nullptr,
          nullptr,
          false,
          read_bundled_ocr_file
      );
    }
    return api.Init(nullptr, requested.c_str(), tesseract::OEM_LSTM_ONLY);
  }

  bool load(const std::string& requested) {
    if (initialize(requested) != 0) return false;
    std::vector<std::string> loaded;
    api.GetLoadedLanguagesAsVector(&loaded);
    for (const auto part : requested | std::views::split('+')) {
      const std::string_view name(part.begin(), part.end());
      if (!name.empty() && name.front() != '~' && std::ranges::find(loaded, name) == loaded.end())
        return false;
    }
    for (const auto& name : loaded) {
      if (!provenance.language.empty()) provenance.language += '+';
      provenance.language += name;
    }
    provenance.processor_version = tesseract::TessBaseAPI::Version();
    return !provenance.language.empty();
  }

  const std::atomic<bool>* stop_ = nullptr;
};

std::optional<std::string> recognize_page(
    const poppler::page& page,
    Ocr& ocr,
    int number,
    const std::atomic<bool>& stop,
    const ExtractedText* reusable_sample,
    std::string_view timing_label
) {
  if (!ocr.available) return {};
  if (reusable_sample && reusable_sample->ocr &&
      reusable_sample->ocr->language == ocr.provenance.language &&
      reusable_sample->ocr->processor_version == ocr.provenance.processor_version) {
    const auto cached = std::ranges::find(
        reusable_sample->pages,
        number,
        &holder::contract::ExtractionPage::page_number
    );
    if (cached != reusable_sample->pages.end() && !blank(cached->text)) {
      ocr.provenance.pages.push_back({number});
      if (!timing_label.empty())
        spdlog::info("OCR {} page {}: reused sample", timing_label, number);
      return cached->text;
    }
  }
  const auto bounds = page.page_rect();
  if (bounds.width() <= 0 || bounds.height() <= 0) return {};
  const auto extent = std::max(bounds.width(), bounds.height());
  if (!std::isfinite(extent) || extent <= 0) return {};
  const auto dpi = std::min(200.0, (max_raster_side - 1) * 72.0 / extent);
  poppler::page_renderer renderer;
  renderer.set_image_format(poppler::image::format_gray8);
  if (!timing_label.empty())
    spdlog::info("OCR {} page {}: rendering at {:.1f} DPI", timing_label, number, dpi);
  const auto image = renderer.render_page(&page, dpi, dpi);
  if (!image.is_valid() || stop.load()) return {};
  if (!timing_label.empty())
    spdlog::info(
        "OCR {} page {}: rendered {} x {}, recognizing",
        timing_label,
        number,
        image.width(),
        image.height()
    );
  ocr.api.SetImage(
      reinterpret_cast<const unsigned char*>(image.const_data()),
      image.width(),
      image.height(),
      1,
      image.bytes_per_row()
  );
  auto text = ocr.recognize(number, stop);
  if (!timing_label.empty())
    spdlog::info(
        "OCR {} page {}: recognition {}; has text: {}",
        timing_label,
        number,
        text ? "finished" : "did not complete",
        text && !text->empty()
    );
  return text;
}

std::unique_ptr<poppler::document> open_pdf(const std::vector<char>& bytes) {
  std::unique_ptr<poppler::document> doc(
      poppler::document::load_from_raw_data(bytes.data(), static_cast<int>(bytes.size()))
  );
  if (!doc || doc->is_locked() || doc->pages() <= 0)
    throw std::runtime_error("could not open PDF for extraction");
  return doc;
}

} // namespace

holder::contract::ExtractionProvenance pdf_provenance() {
  return {pdf_extraction_operation, "poppler-cpp", poppler::version_string(), "reading_order"};
}

std::optional<std::string_view> configured_ocr_language() {
  if (const char* configured = std::getenv("HOLDER_OCR_LANGUAGE"); configured && *configured)
    return configured;
  return std::nullopt;
}

std::string_view default_ocr_language() { return configured_ocr_language().value_or("eng"); }

bool ocr_language_available(std::string_view language) {
  try {
    return Ocr(language).available;
  } catch (const OcrLanguageUnavailable&) {
    return false;
  }
}

PdfTitleEvidence read_pdf_title_evidence(const std::filesystem::path& file) {
  const auto bytes = read_input(file);
  const auto doc = open_pdf(bytes);
  const auto title = doc->get_title().to_utf8();
  const std::unique_ptr<poppler::page> first(doc->pages() > 0 ? doc->create_page(0) : nullptr);
  return {{title.begin(), title.end()}, first ? first_page_title(*first) : std::string{}};
}

ExtractedText extract_pdf_text(
    const std::filesystem::path& file,
    const std::atomic<bool>& stop,
    std::optional<std::string_view> language,
    PdfTextMode mode,
    const ExtractedText* reusable_sample,
    bool log_timing
) {
  if (stop.load()) return {};
  // Read with a native filesystem path. The byte buffer also avoids Poppler's narrow file
  // name API on Windows and must outlive the document.
  const auto bytes = read_input(file);
  if (stop.load()) return {};
  const auto doc = open_pdf(bytes);

  ExtractedText result{{}, pdf_provenance(), std::nullopt, {}};
  const auto metadata_title = doc->get_title().to_utf8();
  result.metadata_title.assign(metadata_title.begin(), metadata_title.end());
  std::optional<Ocr> ocr;
  for (int index = 0; index < doc->pages(); ++index) {
    if (stop.load()) return {};
    const std::unique_ptr<poppler::page> page(doc->create_page(index));
    if (!page) throw std::runtime_error("could not read PDF page");
    if (index == 0) result.layout_title = first_page_title(*page);
    auto text = page->text({}, poppler::page::non_raw_non_physical_layout).to_utf8();
    // Poppler's text output adds page separators. The result stores those boundaries explicitly.
    while (!text.empty() && (text.back() == '\f' || text.back() == '\n' || text.back() == '\r'))
      text.pop_back();
    std::string recognized(text.begin(), text.end());
    if (blank(recognized)) {
      if (mode == PdfTextMode::RecognizeBlankPages && !ocr) ocr.emplace(language);
      if (!ocr || !ocr->available) {
        result.deferred_ocr_pages.push_back(index + 1);
      } else {
        auto fallback = recognize_page(
            *page,
            *ocr,
            index + 1,
            stop,
            reusable_sample,
            log_timing ? "final" : ""
        );
        if (fallback && !fallback->empty()) recognized = std::move(*fallback);
      }
    }
    result.pages.push_back({index + 1, std::move(recognized)});
  }
  if (stop.load()) return {};
  if (ocr && !ocr->provenance.pages.empty()) result.ocr = std::move(ocr->provenance);
  return result;
}

ExtractedText sample_pdf_ocr(
    const std::filesystem::path& file,
    const std::atomic<bool>& stop,
    std::span<const int> page_numbers,
    std::string_view language,
    bool log_timing
) {
  if (stop.load()) return {};
  const auto bytes = read_input(file);
  if (stop.load()) return {};
  const auto doc = open_pdf(bytes);
  ExtractedText result{{}, pdf_provenance(), std::nullopt, {}};
  Ocr ocr(language);
  for (const auto number : page_numbers) {
    if (stop.load()) return {};
    const std::unique_ptr<poppler::page> page(doc->create_page(number - 1));
    if (!page) throw std::runtime_error("could not read PDF sample page");
    auto recognized = recognize_page(*page, ocr, number, stop, nullptr, log_timing ? "sample" : "");
    if (recognized && !recognized->empty())
      result.pages.push_back({number, std::move(*recognized)});
  }
  if (!result.pages.empty()) result.ocr = std::move(ocr.provenance);
  return result;
}

ExtractedText extract_image_text(
    const std::filesystem::path& file,
    const std::atomic<bool>& stop,
    std::optional<std::string_view> language
) {
  if (stop.load()) return {};
  const auto bytes = read_input(file);
  const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
  int format = 0;
  int width = 0;
  int height = 0;
  if (pixReadHeaderMem(data, bytes.size(), &format, &width, &height, nullptr, nullptr, nullptr) !=
          0 ||
      (format != IFF_PNG && format != IFF_JFIF_JPEG) || width <= 0 || height <= 0 ||
      std::int64_t{width} * height > max_image_pixels)
    throw std::runtime_error("unsupported OCR image");
  if (stop.load()) return {};
  Ocr ocr(language);
  if (!ocr.available) return {};
  const auto destroy = [](PIX* pix) {
    pixDestroy(&pix);
  };
  const std::unique_ptr<PIX, decltype(destroy)> image(pixReadMem(data, bytes.size()), destroy);
  if (!image) throw std::runtime_error("could not decode OCR image");
  ocr.api.SetImage(image.get());
  auto text = ocr.recognize(1, stop);
  if (!text) return {};
  ExtractedText result{
      {{1, std::move(*text)}},
      {holder::resource::image_ocr_operation,
       "tesseract",
       ocr.provenance.processor_version,
       "reading_order"},
      std::nullopt,
      {}
  };
  if (!ocr.provenance.pages.empty()) result.ocr = std::move(ocr.provenance);
  return result;
}

} // namespace holder::extraction
