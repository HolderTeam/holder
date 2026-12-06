#include "translation/NativeTranslationPacks.h"

#include "api/TranslationPreviewRoutes.h"
#include "core/ActivityTracker.h"

#include <archive.h>
#include <archive_entry.h>
#include <curl/curl.h>
#include <sodium.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <utility>

namespace holder::translation {
namespace {

using holder::api::TranslationPack;
namespace fs = std::filesystem;

constexpr auto pack_id = "de-en";
constexpr auto version = "1.3";
constexpr auto checksum = "becc2b0011f8249fcb89be9ecb75ba0d876b1fab93c28ee6ff0420936897d637";
constexpr auto receipt = ".archive-sha256";
constexpr long long download_bytes = 150512831;
constexpr long long max_extracted_bytes = 256LL * 1024 * 1024;
constexpr auto url = "https://argos-net.com/v1/translate-de_en-1_3.argosmodel?download=1";
constexpr std::string_view archive_prefix = "translate-de_en-1_3/";
constexpr std::array<std::string_view, 5> files{
    "metadata.json",
    "sentencepiece.model",
    "model/config.json",
    "model/model.bin",
    "model/shared_vocabulary.json"
};

struct Stage {
  fs::path path;
  ~Stage() {
    std::error_code error;
    fs::remove_all(path, error);
  }
};

void ensure_running(const std::atomic<bool>& stop) {
  if (stop.load()) throw std::runtime_error("Translation pack installation cancelled");
}

struct Transfer {
  std::ofstream output;
  std::atomic<long long>& received;
  const std::atomic<bool>& stop;
};

std::size_t write_download(char* data, std::size_t size, std::size_t count, void* user) {
  auto& transfer = *static_cast<Transfer*>(user);
  const auto bytes = size * count;
  const auto written = transfer.received.load();
  if (transfer.stop.load() || std::cmp_greater(bytes, download_bytes - written)) return 0;
  transfer.output.write(data, static_cast<std::streamsize>(bytes));
  if (!transfer.output) return 0;
  transfer.received.fetch_add(static_cast<long long>(bytes));
  return bytes;
}

int download_progress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
  return static_cast<const Transfer*>(user)->stop.load() ? 1 : 0;
}

void download_pack(
    const fs::path& archive_path,
    std::atomic<long long>& received,
    const std::atomic<bool>& stop
) {
  static const auto curl_status = curl_global_init(CURL_GLOBAL_DEFAULT);
  if (curl_status != CURLE_OK) throw std::runtime_error("Could not initialize pack download");
  const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(
      curl_easy_init(),
      curl_easy_cleanup
  );
  Transfer transfer{std::ofstream(archive_path, std::ios::binary), received, stop};
  if (!curl || !transfer.output) throw std::runtime_error("Could not open pack download");
  curl_easy_setopt(curl.get(), CURLOPT_URL, url);
  curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, "https");
  curl_easy_setopt(curl.get(), CURLOPT_REDIR_PROTOCOLS_STR, "https");
  curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_MAXREDIRS, 3L);
  curl_easy_setopt(curl.get(), CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 15L);
  curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_TIME, 20L);
  curl_easy_setopt(curl.get(), CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(download_bytes));
  curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, write_download);
  curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &transfer);
  curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, download_progress);
  curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &transfer);
  const auto result = curl_easy_perform(curl.get());
  transfer.output.close();
  if (result != CURLE_OK || !transfer.output)
    throw std::runtime_error("Could not download the translation pack");
  if (received.load() != download_bytes)
    throw std::runtime_error("Translation pack download size does not match the catalog");
}

void verify_pack(const fs::path& archive_path, const std::atomic<bool>& stop) {
  crypto_hash_sha256_state state;
  crypto_hash_sha256_init(&state);
  std::ifstream input(archive_path, std::ios::binary);
  std::array<unsigned char, 64 * 1024> buffer;
  while (input) {
    ensure_running(stop);
    input.read(reinterpret_cast<char*>(buffer.data()), buffer.size());
    crypto_hash_sha256_update(
        &state,
        buffer.data(),
        static_cast<unsigned long long>(input.gcount())
    );
  }
  if (!input.eof() || input.bad()) throw std::runtime_error("Could not read the downloaded pack");
  std::array<unsigned char, crypto_hash_sha256_BYTES> digest;
  crypto_hash_sha256_final(&state, digest.data());
  std::array<char, crypto_hash_sha256_BYTES * 2 + 1> hex;
  sodium_bin2hex(hex.data(), hex.size(), digest.data(), digest.size());
  if (std::string_view(hex.data()) != checksum)
    throw std::runtime_error("Translation pack checksum does not match the catalog");
}

void unpack_model(const fs::path& source, const fs::path& target, const std::atomic<bool>& stop) {
  const std::unique_ptr<archive, decltype(&archive_read_free)> zip(
      archive_read_new(),
      archive_read_free
  );
  if (!zip || archive_read_support_format_zip(zip.get()) != ARCHIVE_OK)
    throw std::runtime_error("Could not initialize the pack archive reader");
#ifdef _WIN32
  const auto opened = archive_read_open_filename_w(zip.get(), source.c_str(), 64 * 1024);
#else
  const auto opened = archive_read_open_filename(zip.get(), source.c_str(), 64 * 1024);
#endif
  if (opened != ARCHIVE_OK) throw std::runtime_error("Could not open the verified pack archive");

  fs::create_directories(target / "model");
  std::array<char, 64 * 1024> buffer;
  long long remaining = max_extracted_bytes;
  size_t extracted = 0;
  archive_entry* entry = nullptr;
  int status = ARCHIVE_OK;
  while ((status = archive_read_next_header(zip.get(), &entry)) == ARCHIVE_OK) {
    ensure_running(stop);
    const char* pathname = archive_entry_pathname(entry);
    std::string_view name = pathname ? pathname : "";
    if (!name.starts_with(archive_prefix)) continue;
    name.remove_prefix(archive_prefix.size());
    if (std::ranges::find(files, name) == files.end()) continue;
    const auto output_path = target / name;
    if (archive_entry_filetype(entry) != AE_IFREG || archive_entry_hardlink(entry) ||
        fs::exists(output_path))
      throw std::runtime_error("Unexpected model entry in the verified pack");
    std::ofstream output(output_path, std::ios::binary);
    if (!output) throw std::runtime_error("Could not create the model file");
    long long count = 0;
    while ((count = archive_read_data(zip.get(), buffer.data(), buffer.size())) > 0) {
      ensure_running(stop);
      if (count > remaining)
        throw std::runtime_error("Translation pack exceeds its expanded size limit");
      remaining -= count;
      output.write(buffer.data(), static_cast<std::streamsize>(count));
      if (!output) throw std::runtime_error("Could not write the model file");
    }
    output.close();
    if (count < 0 || !output) throw std::runtime_error("Could not extract the model file");
    ++extracted;
  }
  if (status != ARCHIVE_EOF || extracted != files.size())
    throw std::runtime_error("Verified pack is missing required model files");
}

class NativeTranslationPacks final : public holder::api::TranslationPackService {
 public:
  explicit NativeTranslationPacks(fs::path path)
      : path_(std::move(path)) {
    std::ifstream verified(path_ / receipt, std::ios::binary);
    std::array<char, 64> hash{};
    if (verified.read(hash.data(), hash.size()) &&
        std::string_view(hash.data(), hash.size()) == checksum &&
        std::ranges::all_of(files, [&](auto name) {
          std::error_code error;
          return fs::is_regular_file(path_ / name, error);
        })) {
      status_ = "installed";
      received_ = download_bytes;
    }
  }

  TranslationPack status() const override {
    const std::lock_guard lock(mutex_);
    return current();
  }

  TranslationPack install() override {
    const std::lock_guard lock(mutex_);
    if (stop_.load())
      throw holder::api::TranslationPreviewUnavailable("Translation pack service is shutting down");
    if (status_ == "installed" || status_ == "installing") return current();
    auto activity = std::make_shared<holder::core::ActivityTracker::Scope>(
        holder::core::activity().begin()
    );
    status_ = "installing";
    error_.reset();
    received_ = 0;
    try {
      worker_.submit([this, activity = std::move(activity)] {
        (void)activity;
        run();
      });
    } catch (...) {
      status_ = "failed";
      error_ = "Could not start translation pack installation";
    }
    return current();
  }

  void request_stop() override { stop_.store(true); }

  void stop() override {
    request_stop();
    worker_.stop(holder::core::SerialExecutor::Shutdown::DiscardPending);
  }

 private:
  TranslationPack current() const {
    return {
        pack_id,
        "de",
        "en",
        version,
        checksum,
        download_bytes,
        status_,
        received_.load(),
        error_
    };
  }

  void run() {
    try {
      ensure_running(stop_);
      fs::create_directories(path_.parent_path());
      const auto staging = path_.parent_path() / ".de-en-install";
      fs::remove_all(staging);
      fs::create_directory(staging);
      const Stage stage{staging};
      const auto archive_path = stage.path / "download.zip";
      download_pack(archive_path, received_, stop_);
      verify_pack(archive_path, stop_);
      const auto model = stage.path / "pack";
      unpack_model(archive_path, model, stop_);
      std::ofstream verified(model / receipt, std::ios::binary);
      verified << checksum;
      verified.close();
      if (!verified) throw std::runtime_error("Could not record translation pack verification");
      ensure_running(stop_);
      fs::rename(model, path_);
      const std::lock_guard lock(mutex_);
      status_ = "installed";
    } catch (const fs::filesystem_error&) {
      const std::lock_guard lock(mutex_);
      error_ = "Could not write the translation pack to local storage";
      status_ = "failed";
    } catch (const std::exception& error) {
      const std::lock_guard lock(mutex_);
      error_ = error.what();
      status_ = "failed";
    }
  }

  fs::path path_;
  mutable std::mutex mutex_;
  std::string status_{"available"};
  std::optional<std::string> error_;
  std::atomic<long long> received_{0};
  std::atomic<bool> stop_{false};
  holder::core::SerialExecutor worker_{"translation-packs"};
};

} // namespace

fs::path managed_translation_model_path(const fs::path& data) {
  return data / "translation-packs" / "de-en-1.3";
}

std::string_view managed_translation_model_checksum() { return checksum; }

std::unique_ptr<holder::api::TranslationPackService> make_native_translation_packs(
    const fs::path& data
) {
  return std::make_unique<NativeTranslationPacks>(managed_translation_model_path(data));
}

} // namespace holder::translation
