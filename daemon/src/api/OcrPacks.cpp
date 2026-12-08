#include "api/OcrPacks.h"

#include "api/generated/DaemonTypes.h"
#include "api/support/VerifiedDownload.h"
#include "core/ActivityTracker.h"
#include "extraction/ManagedOcrData.h"
#include "extraction/PdfText.h"
#include "platform/Paths.h"

#include <sodium.h>

#include <array>
#include <fstream>
#include <mutex>

namespace {

namespace fs = std::filesystem;
constexpr auto language = "deu";
constexpr auto version = "4.1.0";
constexpr auto checksum = "19d219bbb6672c869d20a9636c6816a81eb9a71796cb93ebe0cb1530e2cdb22d";
constexpr int download_bytes = 1525436;
constexpr auto url = "https://raw.githubusercontent.com/tesseract-ocr/tessdata_fast/"
                     "65727574dfcd264acbb0c3e07860e4e9e9b22185/deu.traineddata";
std::mutex installer;

fs::path model_path() {
  return holder::core::Paths::resolve().data_dir / "ocr-packs" / "deu.traineddata";
}

holder::api::OcrPack describe(bool installed) {
  return {
      language,
      language,
      version,
      checksum,
      download_bytes,
      installed ? "installed" : "available"
  };
}

struct DownloadFile {
  fs::path path;
  ~DownloadFile() {
    std::error_code error;
    fs::remove(path, error);
  }
};

} // namespace

namespace holder::extraction {

std::vector<char> load_managed_ocr_data(std::string_view requested) {
  if (requested != language) return {};
  const auto path = model_path();
  std::error_code error;
  if (!fs::is_regular_file(fs::symlink_status(path, error))) return {};
  std::ifstream input(path, std::ios::binary | std::ios::ate);
  if (input.tellg() != download_bytes) return {};
  std::vector<char> data(download_bytes);
  input.seekg(0);
  if (!input.read(data.data(), download_bytes)) return {};
  std::array<unsigned char, crypto_hash_sha256_BYTES> digest;
  crypto_hash_sha256(
      digest.data(),
      reinterpret_cast<const unsigned char*>(data.data()),
      data.size()
  );
  std::array<char, crypto_hash_sha256_BYTES * 2 + 1> hex;
  sodium_bin2hex(hex.data(), hex.size(), digest.data(), digest.size());
  if (std::string_view(hex.data()) != checksum) return {};
  return data;
}

} // namespace holder::extraction

namespace holder::api {

OcrPackCatalog list_ocr_packs() {
  return {{describe(holder::extraction::ocr_language_available(language))}};
}

OcrPack install_ocr_pack(std::string pack_id) {
  if (pack_id != language) throw OcrPackNotFound("OCR pack not found");
  const std::unique_lock lock(installer, std::try_to_lock);
  if (!lock) throw OcrPackConflict("Another OCR pack installation is running");
  const auto activity = holder::core::activity().begin();
  try {
    if (holder::extraction::ocr_language_available(language)) return describe(true);
    const auto path = model_path();
    fs::create_directories(path.parent_path());
    const DownloadFile temporary{path.parent_path() / ".deu.download"};
    fs::remove(temporary.path);
    std::atomic<long long> received{0};
    const std::atomic<bool> stop{false};
    support::download_file(url, download_bytes, temporary.path, received, stop, 20);
    if (!support::matches_file_checksum(temporary.path, checksum, stop))
      throw OcrPackUnavailable("OCR pack checksum does not match the catalog");
    fs::rename(temporary.path, path);
    return describe(true);
  } catch (const OcrPackUnavailable&) {
    throw;
  } catch (const std::exception&) {
    throw OcrPackUnavailable("Could not download or install the OCR pack");
  }
}

} // namespace holder::api
