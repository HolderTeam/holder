#pragma once

#include <filesystem>
#include <optional>
#include <vector>

namespace holder::platform {

// Where OpenSSL looks for certificates, and where else they may be.
struct CertificatePlaces {
  std::filesystem::path default_file;
  std::filesystem::path default_directory;
  std::vector<std::filesystem::path> others;
};

// The file of trusted certificates to use, or nothing if OpenSSL finds some by itself or there is
// none.
std::optional<std::filesystem::path> find_certificate_file(const CertificatePlaces& places);

// A packaged Holder brings an OpenSSL that looks where its build machine kept certificates. This
// points it, and Git, at this device's, unless SSL_CERT_FILE or SSL_CERT_DIR is set. Call it
// before starting threads, as it sets SSL_CERT_FILE. Windows doesn't need it.
void use_system_certificate_file();

// The file use_system_certificate_file found, or empty. Never one the person set.
const std::filesystem::path& found_certificate_file();

} // namespace holder::platform
