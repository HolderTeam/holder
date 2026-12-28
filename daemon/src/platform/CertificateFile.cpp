#include "platform/CertificateFile.h"

#include <openssl/x509.h>

#include <cstdlib>
#include <system_error>

namespace fs = std::filesystem;

namespace holder::platform {
namespace {

bool is_file(const fs::path& path) {
  std::error_code ec;
  return fs::is_regular_file(path, ec);
}

// OpenSSL finds a certificate in a directory by its hash: 1a2b3c4d.0.
bool has_certificates(const fs::path& directory) {
  std::error_code ec;
  for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
    if (it->path().extension() == ".0") return true;
  }
  return false;
}

fs::path& found_file() {
  static fs::path file;
  return file;
}

} // namespace

std::optional<fs::path> find_certificate_file(const CertificatePlaces& places) {
  // Named even though OpenSSL knows it: a package can bring two, and curl, which look elsewhere.
  if (is_file(places.default_file)) return places.default_file;
  if (has_certificates(places.default_directory)) return std::nullopt;
  for (const auto& other : places.others) {
    if (is_file(other)) return other;
  }
  return std::nullopt;
}

void use_system_certificate_file() {
  found_file().clear();
#if !defined(_WIN32)
  if (std::getenv("SSL_CERT_FILE") || std::getenv("SSL_CERT_DIR")) return;
  const auto file = find_certificate_file(
      {X509_get_default_cert_file(),
       X509_get_default_cert_dir(),
       {
           "/etc/ssl/certs/ca-certificates.crt", // Debian, Ubuntu, Arch
           "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem", // Fedora
           "/etc/ssl/ca-bundle.pem", // openSUSE
           "/etc/ssl/cert.pem", // macOS, Alpine
       }}
  );
  if (!file) return;
  found_file() = *file;
  setenv("SSL_CERT_FILE", file->c_str(), 1);
#endif
}

const fs::path& found_certificate_file() { return found_file(); }

} // namespace holder::platform
