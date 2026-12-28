#include "platform/TrustedCertificates.h"

#include <catch2/catch_test_macros.hpp>

#if defined(_WIN32)
#include <winsock2.h>

#include <windows.h>

#include <wincrypt.h>

#include <openssl/evp.h>
#include <openssl/x509.h>

#include <memory>

namespace {

struct Free {
  void operator()(X509* p) const { X509_free(p); }
  void operator()(X509_STORE* p) const { X509_STORE_free(p); }
  void operator()(X509_STORE_CTX* p) const { X509_STORE_CTX_free(p); }
  void operator()(EVP_PKEY* p) const { EVP_PKEY_free(p); }
};
template <typename T> using Owned = std::unique_ptr<T, Free>;

// Checks a certificate that nothing but Windows could vouch for.
bool trusted(X509* certificate) {
  const Owned<X509_STORE> store(X509_STORE_new());
  const Owned<X509_STORE_CTX> check(X509_STORE_CTX_new());
  REQUIRE(X509_STORE_CTX_init(check.get(), store.get(), certificate, nullptr) == 1);
  return holder::platform::verify_with_windows(check.get()) == 1;
}

} // namespace

TEST_CASE("Certificates Windows trusts are trusted", "[platform]") {
  int found = 0;
  auto* store = CertOpenSystemStoreW(0, L"ROOT");
  REQUIRE(store != nullptr);
  const CERT_CONTEXT* next = nullptr;
  while ((next = CertEnumCertificatesInStore(store, next)) != nullptr) {
    const unsigned char* der = next->pbCertEncoded;
    const Owned<X509> root(d2i_X509(nullptr, &der, static_cast<long>(next->cbCertEncoded)));
    if (root && trusted(root.get())) ++found;
  }
  CertCloseStore(store, 0);
  CHECK(found > 0);
}

TEST_CASE("A certificate Windows doesn't know is refused", "[platform]") {
  const Owned<EVP_PKEY> key(EVP_RSA_gen(2048));
  const Owned<X509> made(X509_new());
  REQUIRE(key);
  REQUIRE(made);
  X509_set_version(made.get(), X509_VERSION_3);
  ASN1_INTEGER_set(X509_get_serialNumber(made.get()), 1);
  X509_gmtime_adj(X509_getm_notBefore(made.get()), -3600);
  X509_gmtime_adj(X509_getm_notAfter(made.get()), 3600);
  auto* name = X509_get_subject_name(made.get());
  X509_NAME_add_entry_by_txt(
      name,
      "CN",
      MBSTRING_ASC,
      reinterpret_cast<const unsigned char*>("holder.invalid"),
      -1,
      -1,
      0
  );
  X509_set_issuer_name(made.get(), name);
  X509_set_pubkey(made.get(), key.get());
  REQUIRE(X509_sign(made.get(), key.get(), EVP_sha256()) > 0);
  CHECK_FALSE(trusted(made.get()));
}
#endif

TEST_CASE("Trusting the device's certificates sets up a usable context", "[platform]") {
  boost::asio::ssl::context context(boost::asio::ssl::context::tls_client);
  CHECK_NOTHROW(holder::platform::trust_system_certificates(context));
}
