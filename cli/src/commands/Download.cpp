#include "commands/Download.h"
#include "commands/HttpStream.h"

#include "identity/Uuid.h"

#include <fstream>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace holder::cli {
namespace {

std::string download_filename(const std::string& disposition) {
  // Holderd supplies a sanitized quoted filename. Keep the raw header as well.
  const auto start = disposition.find("filename=\"");
  if (start == std::string::npos) return {};
  const auto value_start = start + 10;
  const auto end = disposition.find('"', value_start);
  return end == std::string::npos
             ? std::string()
             : disposition.substr(value_start, end - value_start); // LCOV_EXCL_LINE
}

class StagedFile {
 public:
  explicit StagedFile(const std::filesystem::path& output)
      : output_(std::filesystem::absolute(output).lexically_normal()) {
    if (std::filesystem::is_directory(output_)) {
      throw CliError("invalid_output", "Output must be a file, not a directory.");
    }
    directory_ = output_.parent_path() / (".holderctl-export-" + holder::identity::uuid_v4());
    // LCOV_EXCL_START: requires an external filesystem race after the validated parent lookup.
    if (!std::filesystem::create_directory(directory_)) {
      throw CliError("output_failed", "Could not create export staging directory.");
    }
    // LCOV_EXCL_STOP
    file_ = directory_ / "payload";
#ifndef _WIN32
    std::error_code error;
    std::filesystem::permissions(
        directory_,
        std::filesystem::perms::owner_all,
        std::filesystem::perm_options::replace,
        error
    );
    // LCOV_EXCL_START: requires chmod to fail on the newly created local staging directory.
    if (error) {
      std::error_code ignored;
      std::filesystem::remove(directory_, ignored);
      throw CliError("output_failed", "Could not secure export staging directory.");
    }
    // LCOV_EXCL_STOP
#endif
  }
  ~StagedFile() {
    std::error_code ignored;
    std::filesystem::remove(file_, ignored);
    std::filesystem::remove(directory_, ignored);
  }
  StagedFile(const StagedFile&) = delete;
  StagedFile& operator=(const StagedFile&) = delete;
  const std::filesystem::path& path() const { return file_; }
  void commit() {
#ifdef _WIN32
    if (!MoveFileExW(
            file_.c_str(),
            output_.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH
        )) {
      throw CliError(
          "output_failed",
          "Could not replace export destination.",
          {{"system_error", GetLastError()}}
      );
    }
#else
    std::error_code error;
    std::filesystem::rename(file_, output_, error);
    if (error)
      throw CliError("output_failed", "Could not replace export destination: " + error.message());
#endif
  }

 private:
  std::filesystem::path output_;
  std::filesystem::path directory_;
  std::filesystem::path file_;
};

} // namespace

DownloadMetadata http_download(
    const DaemonConnection& connection,
    const std::string& target,
    std::chrono::seconds timeout,
    const std::function<void(const char*, std::size_t)>& sink
) {
  namespace http = boost::beast::http;
  DownloadMetadata metadata;
  http_stream_response(
      connection,
      {http::verb::get, target, 11},
      timeout,
      "download_failed",
      [&](const auto& header) {
        metadata.content_type = std::string(header[http::field::content_type]);
        metadata.content_disposition = std::string(header[http::field::content_disposition]);
        metadata.filename = download_filename(metadata.content_disposition);
      },
      [&](std::string_view bytes) {
        sink(bytes.data(), bytes.size());
        metadata.byte_size += bytes.size();
        return true;
      }
  );
  return metadata;
}

DownloadMetadata download_to_file(
    const DaemonConnection& connection,
    const std::string& target,
    const std::filesystem::path& output,
    std::chrono::seconds timeout
) try {
  StagedFile staging(output);
  std::ofstream file(staging.path(), std::ios::binary | std::ios::trunc);
  if (!file) throw CliError("output_failed", "Could not open export staging file.");
#ifndef _WIN32
  std::filesystem::permissions(
      staging.path(),
      std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
      std::filesystem::perm_options::replace
  );
#endif
  const auto metadata =
      http_download(connection, target, timeout, [&](const char* bytes, std::size_t count) {
        file.write(bytes, static_cast<std::streamsize>(count));
        if (!file) throw CliError("output_failed", "Could not write export staging file.");
      });
  file.close();
  if (!file) throw CliError("output_failed", "Could not close export staging file.");
  staging.commit();
  return metadata;
} catch (const std::filesystem::filesystem_error& error) {
  throw CliError("output_failed", "Export output failed: " + std::string(error.what()));
}

} // namespace holder::cli
