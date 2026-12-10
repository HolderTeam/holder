#include "translation/NativeTranslationPacks.h"

#include "api/TranslationPreviewRoutes.h"
#include "api/support/VerifiedDownload.h"
#include "core/ActivityTracker.h"
#include "platform/DetachedProcess.h"
#include "platform/InstalledDataPath.h"
#include "translation/LanguageDetection.h"
#include "translation/NativeTranslation.h"

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <array>
#include <cstdlib>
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

constexpr auto french_checksum = HOLDER_FRENCH_MODEL_SHA256;
constexpr std::array<PackFile, 5> french_files{{
    {"metadata.json", 134, "b10f3c55823794941855b002d8056db85cb5ae19e58ceb3349f2f27461255188"},
    {"sentencepiece.model",
     802397,
     "78d0e717c77053f1c4b856d8661d9cb87c64f083a35418c087b9146300e4f585"},
    {"model/config.json", 196, "b28e3136fc7a103e29585c10c8124849fb01d649531f58e00cbe240111560cd7"},
    {"model/model.bin", 79860078, "12f4dd41956b8975067b710675ce0668073b4d682892a9b1c496287cecbd0802"
    },
    {"model/shared_vocabulary.json",
     1112211,
     "528a527b3504bda364600f8bd7a2db1b0d7f82ef97a33ba0e80c289c4ae63c24"},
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

bool matches_receipt(const fs::path& model, std::string_view expected) {
  std::ifstream verified(model / receipt, std::ios::binary);
  std::array<char, 64> hash{};
  return verified.read(hash.data(), hash.size()) &&
         std::string_view(hash.data(), hash.size()) == expected;
}

bool matches_size(const fs::path& model, const PackFile& entry) {
  const auto path = model / entry.path;
  std::error_code error;
  return fs::is_regular_file(fs::symlink_status(path, error)) &&
         fs::file_size(path, error) == entry.size;
}

bool valid_files(
    const fs::path& model,
    std::span<const PackFile> entries,
    const std::atomic<bool>& stop
) {
  return std::ranges::all_of(entries, [&](const PackFile& entry) {
    ensure_running(stop);
    return matches_size(model, entry) &&
           holder::api::support::matches_file_checksum(model / entry.path, entry.sha256, stop);
  });
}

bool valid_installed_pack(const fs::path& model, const std::atomic<bool>& stop) {
  return matches_receipt(model, checksum) && valid_files(model, files, stop);
}

std::vector<fs::path> bundled_french_candidates() {
  std::vector<fs::path> candidates;
  const fs::path relative = "translation-models/fr-en";
  const auto executable = holder::platform::current_executable_path();
  if (!executable.empty()) {
    const auto bin = executable.parent_path();
    const auto prefix = bin.parent_path();
    candidates = {bin / relative, prefix / relative, prefix / "share/holder-daemon" / relative};
  }
  const auto installed = holder::core::installed_data_path(relative);
  if (installed && std::ranges::find(candidates, *installed) == candidates.end())
    candidates.push_back(*installed);
  return candidates;
}

constexpr auto french_repair_message =
    "The bundled French translation model is damaged. Repair or reinstall Holder.";

class BundledFrenchModel final : public holder::api::TranslationPackService {
 public:
  BundledFrenchModel() { refresh(); }

  TranslationPack status() const override {
    const std::lock_guard lock(mutex_);
    return current();
  }

  TranslationPack install() override {
    const std::lock_guard lock(mutex_);
    if (stop_.load())
      throw holder::api::TranslationPreviewUnavailable("Translation pack service is shutting down");
    refresh();
    return current();
  }

  void request_stop() override { stop_.store(true); }
  void stop() override { request_stop(); }

  EngineResult translate(
      std::span<const TranslationSegment> segments,
      std::string_view source,
      std::string_view target,
      const std::atomic<bool>& stop
  ) {
    TranslateSegments engine;
    {
      const std::lock_guard lock(mutex_);
      if (!engine_) {
        // Check again before opening the model in case files changed after startup.
        refresh();
        if (!selected_) throw SourceLanguageError(french_repair_message);
        engine_ = make_native_translation_engine(*selected_, french_checksum);
      }
      engine = engine_;
    }
    return engine(segments, source, target, stop);
  }

 private:
  TranslationPack current() const {
    return {
        "fr-en",
        "fr",
        "en",
        "1.9",
        french_checksum,
        66585033,
        selected_ ? "installed" : "failed",
        0,
        selected_ ? std::nullopt : std::optional<std::string>(french_repair_message)
    };
  }

  void refresh() {
    const auto candidates = bundled_french_candidates();
    const auto verified = std::ranges::find_if(candidates, [&](const fs::path& path) {
      return !stop_.load() && matches_receipt(path, french_checksum) &&
             valid_files(path, french_files, stop_);
    });
    const auto next = verified == candidates.end() ? std::nullopt : std::optional(*verified);
    if (selected_ != next) {
      selected_ = next;
      engine_ = {};
    }
  }

  mutable std::mutex mutex_;
  std::atomic<bool> stop_{false};
  std::optional<fs::path> selected_;
  TranslateSegments engine_;
};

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
      try {
        holder::api::support::download_file(url, download_bytes, archive_path, received_, stop_);
      } catch (const std::runtime_error&) {
        throw std::runtime_error("Could not download the translation pack");
      }
      if (!holder::api::support::matches_file_checksum(archive_path, checksum, stop_))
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

std::unique_ptr<holder::api::TranslationPreviewJobs> make_native_translation_jobs(
    const fs::path& data
) {
  const auto german_path = data / "translation-packs" / "de-en-1.3";
  auto publication = std::make_shared<ModelPublication>();
  auto packs = std::make_unique<NativeTranslationPacks>(german_path, publication);
  if (const auto* package = std::getenv("HOLDER_TRANSLATION_MODEL_DIR"); package && *package) {
    return std::make_unique<holder::api::TranslationPreviewJobs>(
        make_native_translation_engine(package),
        std::move(packs),
        true
    );
  }

  const auto candidates = bundled_french_candidates();
  std::unique_ptr<BundledFrenchModel> bundled;
  if (std::ranges::any_of(candidates, [](const auto& path) {
        std::error_code error;
        return fs::exists(fs::symlink_status(path, error));
      }))
    bundled = std::make_unique<BundledFrenchModel>();

  auto german = make_native_translation_engine(german_path, checksum, std::move(publication));
  auto engine = [german = std::move(german), french = bundled.get(), german_pack = packs.get()](
                    std::span<const TranslationSegment> segments,
                    std::string_view source,
                    std::string_view target,
                    const std::atomic<bool>& stop
                ) {
    if (source == "fr" && target == "en" && french)
      return french->translate(segments, source, target, stop);
    if (source == "de" && target == "en") {
      if (german_pack->status().status != "installed")
        throw SourceLanguageError("Install the German to English translation model first.");
      return german(segments, source, target, stop);
    }
    throw SourceLanguageError("No translation model is installed for this language pair.");
  };
  return std::make_unique<holder::api::TranslationPreviewJobs>(
      std::move(engine),
      std::move(packs),
      false,
      std::move(bundled)
  );
}

} // namespace holder::translation
