#include "translation/NativeTranslationPacks.h"

#include "api/TranslationPreviewRoutes.h"
#include "core/ActivityTracker.h"
#include "translation/NativeTranslation.h"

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
struct PackFile {
  std::string_view path;
  std::uintmax_t size;
  std::string_view sha256;
};

// These entries are from the pinned archive above. The receipt alone cannot
// attest to the integrity of the unpacked files after installation.
constexpr std::array<PackFile, 5> files{{
    {"metadata.json", 133, "3894fcd5fb92120a3238d101824c5cbcc366a42a6c56a587c41ab3281aea6e83"},
    {"sentencepiece.model",
     821672,
     "f46578fd7ce855911e1746b1f900900572fecb1c2f55355c091171249804492d"},
    {"model/config.json", 197, "2a0f8459304832ff6a611f93cde29a58d64f8b7250d4cc916a67c06b535f6ab8"},
    {"model/model.bin",
     162736973,
     "8035a90049ecfb74c61ee8c84189a848b39f91023084e9eeadfd51d01b978c3f"},
    {"model/shared_vocabulary.json",
     605348,
     "41e881d1ac9afab5ccb383d87eb7423808423de35a41cab227a57685f72d3c02"},
}};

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

bool matches_checksum(
    const fs::path& path,
    std::string_view expected,
    const std::atomic<bool>& stop
) {
  crypto_hash_sha256_state state;
  crypto_hash_sha256_init(&state);
  std::ifstream input(path, std::ios::binary);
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
  if (!input.eof() || input.bad()) return false;
  std::array<unsigned char, crypto_hash_sha256_BYTES> digest;
  crypto_hash_sha256_final(&state, digest.data());
  std::array<char, crypto_hash_sha256_BYTES * 2 + 1> hex;
  sodium_bin2hex(hex.data(), hex.size(), digest.data(), digest.size());
  return std::string_view(hex.data()) == expected;
}

bool valid_installed_pack(const fs::path& model, const std::atomic<bool>& stop) {
  std::ifstream verified(model / receipt, std::ios::binary);
  std::array<char, 64> hash{};
  return verified.read(hash.data(), hash.size()) &&
         std::string_view(hash.data(), hash.size()) == checksum &&
         std::ranges::all_of(files, [&](const PackFile& entry) {
           ensure_running(stop);
           const auto path = model / entry.path;
           std::error_code error;
           return fs::is_regular_file(fs::symlink_status(path, error)) &&
                  fs::file_size(path, error) == entry.size &&
                  matches_checksum(path, entry.sha256, stop);
         });
}

void publish_pack(const fs::path& model, const fs::path& path, const fs::path& backup) {
  fs::remove_all(backup);
  const bool replacing = fs::exists(fs::symlink_status(path));
  if (replacing) fs::rename(path, backup);
  try {
    fs::rename(model, path);
  } catch (...) {
    if (replacing) {
      // If restoration also fails, keep the backup for recovery on the next run.
      std::error_code error;
      fs::rename(backup, path, error);
    }
    throw;
  }
  std::error_code error;
  fs::remove_all(backup, error);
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
    if (std::ranges::find(files, name, &PackFile::path) == files.end()) continue;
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
  NativeTranslationPacks(fs::path path, std::shared_ptr<ModelPublication> publication)
      : path_(std::move(path)),
        backup_(path_.parent_path() / ".de-en-repair-backup"),
        publication_(std::move(publication)) {
    std::error_code error;
    if (fs::exists(fs::symlink_status(path_, error)) ||
        fs::exists(fs::symlink_status(backup_, error))) {
      const std::lock_guard lock(mutex_);
      queue(false);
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
    if (status_ == "installing") {
      // Upgrade startup validation to an explicit repair without queuing another job.
      install_requested_ = true;
    } else {
      queue(true);
    }
    return current();
  }

  void request_stop() override { stop_.store(true); }

  void stop() override {
    request_stop();
    worker_.stop(holder::core::SerialExecutor::Shutdown::DiscardPending);
  }

 private:
  void queue(bool install_requested) {
    auto activity = std::make_shared<holder::core::ActivityTracker::Scope>(
        holder::core::activity().begin()
    );
    status_ = "installing";
    install_requested_ = install_requested;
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
  }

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
      if (!fs::exists(fs::symlink_status(path_)) && fs::exists(fs::symlink_status(backup_)))
        fs::rename(backup_, path_);
      if (valid_installed_pack(path_, stop_)) {
        std::error_code error;
        fs::remove_all(backup_, error);
        mark_installed();
        return;
      }
      {
        const std::lock_guard lock(mutex_);
        if (!install_requested_) {
          status_ = "failed";
          error_ = "The local translation pack is damaged. Run install to repair it.";
          return;
        }
      }
      fs::create_directories(path_.parent_path());
      const auto staging = path_.parent_path() / ".de-en-install";
      fs::remove_all(staging);
      fs::create_directory(staging);
      const Stage stage{staging};
      const auto archive_path = stage.path / "download.zip";
      download_pack(archive_path, received_, stop_);
      if (!matches_checksum(archive_path, checksum, stop_))
        throw std::runtime_error("Translation pack checksum does not match the catalog");
      const auto model = stage.path / "pack";
      unpack_model(archive_path, model, stop_);
      std::ofstream verified(model / receipt, std::ios::binary);
      verified << checksum;
      verified.close();
      if (!verified) throw std::runtime_error("Could not record translation pack verification");
      if (!valid_installed_pack(model, stop_))
        throw std::runtime_error("Extracted model files do not match the catalog");
      {
        const std::lock_guard lock(publication_->mutex);
        ensure_running(stop_);
        publish_pack(model, path_, backup_);
        ++publication_->generation;
      }
      mark_installed();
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

  void mark_installed() {
    const std::lock_guard lock(mutex_);
    received_ = download_bytes;
    status_ = "installed";
  }

  fs::path path_;
  fs::path backup_;
  std::shared_ptr<ModelPublication> publication_;
  mutable std::mutex mutex_;
  std::string status_{"available"};
  std::optional<std::string> error_;
  bool install_requested_{false};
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
    const fs::path& data,
    std::shared_ptr<ModelPublication> publication
) {
  return std::make_unique<NativeTranslationPacks>(
      managed_translation_model_path(data),
      std::move(publication)
  );
}

} // namespace holder::translation
