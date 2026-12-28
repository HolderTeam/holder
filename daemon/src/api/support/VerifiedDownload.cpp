#include "api/support/VerifiedDownload.h"

#include "platform/CurlCertificates.h"

#include <curl/curl.h>
#include <sodium.h>

#include <array>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace holder::api::support {
namespace {

namespace fs = std::filesystem;

struct Transfer {
  std::ofstream output;
  std::atomic<long long>& received;
  const std::atomic<bool>& stop;
  long long expected_size;
};

std::size_t write_download(char* data, std::size_t size, std::size_t count, void* user) {
  auto& transfer = *static_cast<Transfer*>(user);
  const auto bytes = size * count;
  const auto written = transfer.received.load();
  if (transfer.stop.load() || std::cmp_greater(bytes, transfer.expected_size - written)) return 0;
  transfer.output.write(data, static_cast<std::streamsize>(bytes));
  if (!transfer.output) return 0;
  transfer.received.fetch_add(static_cast<long long>(bytes));
  return bytes;
}

int download_progress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
  return static_cast<const Transfer*>(user)->stop.load() ? 1 : 0;
}

} // namespace

void download_file(
    const char* url,
    long long expected_size,
    const fs::path& destination,
    std::atomic<long long>& received,
    const std::atomic<bool>& stop,
    long timeout_seconds
) {
  static const auto curl_status = curl_global_init(CURL_GLOBAL_DEFAULT);
  if (curl_status != CURLE_OK) throw std::runtime_error("Could not initialize model download");
  const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(
      curl_easy_init(),
      curl_easy_cleanup
  );
  Transfer transfer{std::ofstream(destination, std::ios::binary), received, stop, expected_size};
  if (!curl || !transfer.output) throw std::runtime_error("Could not open model download");
  curl_easy_setopt(curl.get(), CURLOPT_URL, url);
  curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, "https");
  holder::platform::use_certificate_file(curl.get());
  curl_easy_setopt(curl.get(), CURLOPT_REDIR_PROTOCOLS_STR, "https");
  curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_MAXREDIRS, 3L);
  curl_easy_setopt(curl.get(), CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 15L);
  curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, timeout_seconds);
  curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_TIME, 20L);
  curl_easy_setopt(curl.get(), CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(expected_size));
  curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, write_download);
  curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &transfer);
  curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, download_progress);
  curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &transfer);
  const auto result = curl_easy_perform(curl.get());
  transfer.output.close();
  if (result != CURLE_OK || !transfer.output)
    throw std::runtime_error("Could not download the model");
  if (received.load() != expected_size)
    throw std::runtime_error("Model download size does not match the catalog");
}

bool matches_file_checksum(
    const fs::path& path,
    std::string_view expected,
    const std::atomic<bool>& stop
) {
  crypto_hash_sha256_state state;
  crypto_hash_sha256_init(&state);
  std::ifstream input(path, std::ios::binary);
  std::array<unsigned char, 64 * 1024> buffer;
  while (input) {
    if (stop.load()) return false;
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

} // namespace holder::api::support
