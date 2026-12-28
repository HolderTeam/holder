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
#include <map>
#include <utility>

namespace holder::translation {
namespace {

using holder::api::TranslationPack;
namespace fs = std::filesystem;

constexpr auto receipt = ".archive-sha256";

struct PackFile {
  std::string_view path;
  std::uintmax_t size;
  std::string_view sha256;
};

struct PackSpec {
  TranslationPack pack;
  const char* url;
  std::string_view prefix;
  std::vector<PackFile> files;
};

const PackSpec translation_packs[] = {
#include "translation/BpePacks.inc"
#include "translation/SentencePiecePacks.inc"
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
    // Documentation is retained on new installs. An existing model may
    // contain only its runtime files and receipt.
    if (entry.path == "README.md") {
      std::error_code error;
      const auto status = fs::symlink_status(model / entry.path, error);
      if (status.type() == fs::file_type::not_found) return true;
      if (error) return false;
    }
    return matches_size(model, entry) &&
           holder::api::support::matches_file_checksum(model / entry.path, entry.sha256, stop);
  });
}

bool valid_installed_pack(
    const fs::path& model,
    const PackSpec& spec,
    const std::atomic<bool>& stop
) {
  if (!matches_receipt(model, spec.pack.sha256)) return false;
  // An additional, unverified tokenizer must never override the pinned one.
  std::error_code error;
  const auto extra = std::ranges::find(spec.files, "bpe.model", &PackFile::path) == spec.files.end()
                         ? "bpe.model"
                         : "sentencepiece.model";
  return !fs::exists(model / extra, error) && !error && valid_files(model, spec.files, stop);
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

// Owned by the serial translation worker. A switch drops the previous model
// before the new engine opens its files on first use.
struct ActiveModel {
  const PackSpec* spec = nullptr;
  NativeTranslateSegments engine;
};

class BundledFrenchModel final {
 public:
  BundledFrenchModel(const PackSpec& spec, ActiveModel& active)
      : spec_(spec),
        active_(active) {
    refresh();
  }

  TranslationPack status() const {
    const std::lock_guard lock(mutex_);
    return current();
  }

  TranslationPack install() {
    const std::lock_guard lock(mutex_);
    if (stop_.load())
      throw holder::api::TranslationPreviewUnavailable("Translation pack service is shutting down");
    refresh();
    return current();
  }

  void request_stop() { stop_.store(true); }

  EngineResult translate(
      std::span<const TranslationSegment> segments,
      std::string_view source,
      std::string_view target,
      const std::atomic<bool>& stop,
      bool allow_gpu
  ) {
    {
      const std::lock_guard lock(mutex_);
      if (active_.spec != &spec_ || reload_) {
        // Check again before opening the model in case files changed after startup.
        refresh();
        if (!selected_) throw SourceLanguageError(french_repair_message);
        active_ = {&spec_, make_native_translation_engine(*selected_, spec_.pack.sha256)};
        reload_ = false;
      }
    }
    return active_.engine(segments, source, target, stop, allow_gpu);
  }

 private:
  TranslationPack current() const {
    auto result = spec_.pack;
    result.status = selected_ ? "installed" : "failed";
    if (!selected_) result.error = french_repair_message;
    return result;
  }

  void refresh() {
    const auto candidates = bundled_french_candidates();
    const auto verified = std::ranges::find_if(candidates, [&](const fs::path& path) {
      return !stop_.load() && valid_installed_pack(path, spec_, stop_);
    });
    const auto next = verified == candidates.end() ? std::nullopt : std::optional(*verified);
    if (selected_ != next) {
      selected_ = next;
      reload_ = true;
    }
  }

  const PackSpec& spec_;
  ActiveModel& active_;
  mutable std::mutex mutex_;
  std::atomic<bool> stop_{false};
  std::optional<fs::path> selected_;
  bool reload_ = false;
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

void unpack_model(
    const fs::path& source,
    const fs::path& target,
    const PackSpec& spec,
    const std::atomic<bool>& stop
) {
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
  size_t extracted = 0;
  archive_entry* entry = nullptr;
  int status = ARCHIVE_OK;
  while ((status = archive_read_next_header(zip.get(), &entry)) == ARCHIVE_OK) {
    ensure_running(stop);
    const char* pathname = archive_entry_pathname(entry);
    std::string_view name = pathname ? pathname : "";
    if (!name.starts_with(spec.prefix)) continue;
    name.remove_prefix(spec.prefix.size());
    const auto file = std::ranges::find(spec.files, name, &PackFile::path);
    if (file == spec.files.end()) continue;
    auto remaining = file->size;
    const auto output_path = target / name;
    if (archive_entry_filetype(entry) != AE_IFREG || archive_entry_hardlink(entry) ||
        fs::exists(output_path))
      throw std::runtime_error("Unexpected model entry in the verified pack");
    std::ofstream output(output_path, std::ios::binary);
    if (!output) throw std::runtime_error("Could not create the model file");
    long long count = 0;
    while ((count = archive_read_data(zip.get(), buffer.data(), buffer.size())) > 0) {
      ensure_running(stop);
      if (std::cmp_greater(count, remaining))
        throw std::runtime_error("Translation pack exceeds its expanded size limit");
      remaining -= static_cast<std::uintmax_t>(count);
      output.write(buffer.data(), static_cast<std::streamsize>(count));
      if (!output) throw std::runtime_error("Could not write the model file");
    }
    output.close();
    if (count < 0 || remaining != 0 || !output)
      throw std::runtime_error("Could not extract the model file");
    ++extracted;
  }
  if (status != ARCHIVE_EOF || extracted != spec.files.size())
    throw std::runtime_error("Verified pack is missing required model files");
}

class ManagedPack {
 public:
  ManagedPack(
      const fs::path& root,
      const PackSpec& spec,
      holder::core::SerialExecutor& worker,
      std::function<void()> installed
  )
      : spec_(spec),
        path_(root / (spec.pack.pack_id + "-" + spec.pack.version)),
        backup_(root / ("." + spec.pack.pack_id + "-repair-backup")),
        worker_(worker),
        installed_(std::move(installed)) {}

  NativeTranslateSegments engine() const {
    return make_native_translation_engine(path_, spec_.pack.sha256, publication_);
  }

  void verify_existing() {
    std::error_code error;
    if (fs::exists(fs::symlink_status(path_, error)) ||
        fs::exists(fs::symlink_status(backup_, error))) {
      const std::lock_guard lock(mutex_);
      queue(false);
    }
  }

  TranslationPack status() const {
    const std::lock_guard lock(mutex_);
    return current();
  }

  TranslationPack install() {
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

  void request_stop() { stop_.store(true); }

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
    auto result = spec_.pack;
    result.status = status_;
    result.received_bytes = received_.load();
    result.error = error_;
    return result;
  }

  void run() {
    const auto& checksum = spec_.pack.sha256;
    try {
      ensure_running(stop_);
      if (!fs::exists(fs::symlink_status(path_)) && fs::exists(fs::symlink_status(backup_)))
        fs::rename(backup_, path_);
      if (valid_installed_pack(path_, spec_, stop_)) {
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
      const auto staging = path_.parent_path() / ("." + spec_.pack.pack_id + "-install");
      fs::remove_all(staging);
      fs::create_directory(staging);
      const Stage stage{staging};
      const auto archive_path = stage.path / "download.zip";
      try {
        holder::api::support::download_file(
            spec_.url,
            spec_.pack.download_bytes,
            archive_path,
            received_,
            stop_
        );
      } catch (const std::runtime_error&) {
        throw std::runtime_error("Could not download the translation pack");
      }
      if (!holder::api::support::matches_file_checksum(archive_path, checksum, stop_))
        throw std::runtime_error("Translation pack checksum does not match the catalog");
      const auto model = stage.path / "pack";
      unpack_model(archive_path, model, spec_, stop_);
      std::ofstream verified(model / receipt, std::ios::binary);
      verified << checksum;
      verified.close();
      if (!verified) throw std::runtime_error("Could not record translation pack verification");
      if (!valid_installed_pack(model, spec_, stop_))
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
    {
      const std::lock_guard lock(mutex_);
      received_ = spec_.pack.download_bytes;
      status_ = "installed";
    }
    installed_();
  }

  const PackSpec& spec_;
  fs::path path_;
  fs::path backup_;
  std::shared_ptr<ModelPublication> publication_ = std::make_shared<ModelPublication>();
  mutable std::mutex mutex_;
  std::string status_{"available"};
  std::optional<std::string> error_;
  bool install_requested_{false};
  std::atomic<long long> received_{0};
  std::atomic<bool> stop_{false};
  holder::core::SerialExecutor& worker_;
  std::function<void()> installed_;
};

class NativeTranslationPacks final : public holder::api::TranslationPackService {
 public:
  explicit NativeTranslationPacks(const fs::path& root) {
    const auto candidates = bundled_french_candidates();
    for (const auto& spec : translation_packs) {
      if (spec.pack.pack_id == "fr-en" && std::ranges::any_of(candidates, [](const auto& path) {
            std::error_code error;
            return fs::exists(fs::symlink_status(path, error));
          })) {
        bundled_ = std::make_unique<BundledFrenchModel>(spec, active_);
        continue;
      }
      auto& pack = managed_[spec.pack.pack_id];
      pack = std::make_unique<ManagedPack>(root, spec, worker_, [this] {
        const std::lock_guard lock(callback_mutex_);
        if (notify_) notify_();
      });
      pack->verify_existing();
    }
  }

  void on_installed(std::function<void()> notify) override {
    const std::lock_guard lock(callback_mutex_);
    notify_ = std::move(notify);
  }

  holder::api::TranslationPackCatalog catalog() const override {
    holder::api::TranslationPackCatalog result;
    for (const auto& [id, pack] : managed_)
      result.packs.push_back(pack->status());
    if (bundled_) {
      result.packs.push_back(bundled_->status());
      std::ranges::sort(result.packs, {}, &TranslationPack::pack_id);
    }
    return result;
  }

  TranslationPack install(const std::string& id) override {
    if (bundled_ && id == "fr-en") return bundled_->install();
    const auto pack = managed_.find(id);
    if (pack == managed_.end())
      throw holder::api::TranslationPreviewNotFound("Translation pack not found");
    return pack->second->install();
  }

  void request_stop() override {
    if (bundled_) bundled_->request_stop();
    for (auto& [id, pack] : managed_)
      pack->request_stop();
  }

  void stop() override {
    request_stop();
    worker_.stop(holder::core::SerialExecutor::Shutdown::DiscardPending);
  }

  EngineResult translate(
      std::span<const TranslationSegment> segments,
      std::string_view source,
      std::string_view target,
      const std::atomic<bool>& stop,
      bool allow_gpu
  ) {
    if (bundled_ && source == "fr" && target == "en")
      return bundled_->translate(segments, source, target, stop, allow_gpu);
    for (const auto& spec : translation_packs) {
      if (spec.pack.source_language != model_language(source) ||
          spec.pack.target_language != target)
        continue;
      auto& pack = *managed_.at(spec.pack.pack_id);
      const auto state = pack.status();
      if (state.status == "failed" && state.error) throw SourceLanguageError(*state.error);
      if (state.status != "installed")
        throw SourceLanguageError(
            "Install the " + spec.pack.source_name + " to English translation model first."
        );
      if (active_.spec != &spec) active_ = {&spec, pack.engine()};
      return active_.engine(segments, source, target, stop, allow_gpu);
    }
    throw SourceLanguageError("No translation model is installed for this language pair.");
  }

 private:
  ActiveModel active_;
  std::unique_ptr<BundledFrenchModel> bundled_;
  std::map<std::string, std::unique_ptr<ManagedPack>> managed_;
  std::mutex callback_mutex_;
  std::function<void()> notify_;
  holder::core::SerialExecutor worker_{"translation-packs"};
};

} // namespace

std::unique_ptr<holder::api::TranslationPreviewJobs> make_native_translation_jobs(
    const fs::path& data
) {
  auto packs = std::make_unique<NativeTranslationPacks>(data / "translation-packs");
  const auto make_jobs = [&](NativeTranslateSegments translate, bool manual_model) {
    const auto select_mode = [&](bool allow_gpu) -> TranslateSegments {
      return [translate, allow_gpu](
                 std::span<const TranslationSegment> segments,
                 std::string_view source,
                 std::string_view target,
                 const std::atomic<bool>& stop
             ) {
        return translate(segments, source, target, stop, allow_gpu);
      };
    };
    return std::make_unique<holder::api::TranslationPreviewJobs>(
        select_mode(false),
        std::move(packs),
        manual_model,
        native_translation_gpu_available,
        select_mode(true)
    );
  };
  if (const auto* package = std::getenv("HOLDER_TRANSLATION_MODEL_DIR"); package && *package) {
    return make_jobs(make_native_translation_engine(package), true);
  }
  auto* registry = packs.get();
  auto engine = [registry](
                    std::span<const TranslationSegment> segments,
                    std::string_view source,
                    std::string_view target,
                    const std::atomic<bool>& stop,
                    bool allow_gpu
                ) {
    return registry->translate(segments, source, target, stop, allow_gpu);
  };
  return make_jobs(std::move(engine), false);
}

} // namespace holder::translation
