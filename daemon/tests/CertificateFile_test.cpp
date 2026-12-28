#include "platform/CertificateFile.h"

#include <catch2/catch_test_macros.hpp>

#include "http_test_helpers.h"
#include "platform/CurlCertificates.h"

#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>

namespace fs = std::filesystem;
using holder::platform::find_certificate_file;

namespace {

fs::path make_file(const fs::path& path) {
  fs::create_directories(path.parent_path());
  std::ofstream(path) << "certificates";
  return path;
}

} // namespace

TEST_CASE("Certificates are found where this device keeps them", "[platform]") {
  const auto root = holder::test::make_temp_dir();
  const holder::platform::CertificatePlaces places{
      root / "built" / "cert.pem",
      root / "built" / "certs",
      {root / "a.pem", root / "b.pem"},
  };

  CHECK_FALSE(find_certificate_file(places));

  // An empty folder, as Homebrew leaves, holds nothing to trust.
  fs::create_directories(places.default_directory);
  make_file(places.default_directory / ".keepme");
  const auto second = make_file(places.others[1]);
  CHECK(find_certificate_file(places) == second);
  const auto first = make_file(places.others[0]);
  CHECK(find_certificate_file(places) == first);

  SECTION("OpenSSL's own folder is enough") {
    make_file(places.default_directory / "1a2b3c4d.0");
    CHECK_FALSE(find_certificate_file(places));
  }
  SECTION("OpenSSL's own file comes first") {
    make_file(places.default_directory / "1a2b3c4d.0");
    make_file(places.default_file);
    CHECK(find_certificate_file(places) == places.default_file);
  }
}

TEST_CASE("Certificates the person set are left alone", "[platform]") {
  const std::string theirs = "/nonexistent/theirs.pem";
  const holder::test::EnvGuard file("SSL_CERT_FILE", theirs);
  holder::platform::use_system_certificate_file();

  CHECK(std::getenv("SSL_CERT_FILE") == theirs);
  CHECK(holder::platform::found_certificate_file().empty());

  const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> request(
      curl_easy_init(),
      curl_easy_cleanup
  );
  REQUIRE(request);
  CHECK_FALSE(holder::platform::use_certificate_file(request.get()));
}
