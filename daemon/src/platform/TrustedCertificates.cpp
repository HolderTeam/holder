#if defined(_WIN32)
#define CERT_CHAIN_PARA_HAS_EXTRA_FIELDS // for dwUrlRetrievalTimeout
#endif

#include "platform/TrustedCertificates.h"

#if defined(_WIN32)
#include <winsock2.h>

#include <windows.h>

#include <wincrypt.h>

#include <openssl/err.h>
#include <openssl/x509_vfy.h>

#include <memory>
#endif

namespace holder::platform {
#if defined(_WIN32)
namespace {

struct FreeCertificate {
  void operator()(const CERT_CONTEXT* certificate) const {
    CertFreeCertificateContext(certificate);
  }
};
struct FreeChain {
  void operator()(const CERT_CHAIN_CONTEXT* chain) const { CertFreeCertificateChain(chain); }
};
struct CloseStore {
  void operator()(void* store) const { CertCloseStore(store, 0); }
};

using Certificate = std::unique_ptr<const CERT_CONTEXT, FreeCertificate>;
using Chain = std::unique_ptr<const CERT_CHAIN_CONTEXT, FreeChain>;
using Store = std::unique_ptr<void, CloseStore>;

constexpr DWORD kEncoding = X509_ASN_ENCODING;
constexpr DWORD kDownloadLimitMs = 10'000;

Certificate for_windows(X509* certificate) {
  unsigned char* der = nullptr;
  const int size = i2d_X509(certificate, &der);
  if (size <= 0) return nullptr;
  Certificate converted(CertCreateCertificateContext(kEncoding, der, static_cast<DWORD>(size)));
  OPENSSL_free(der);
  return converted;
}

// The chain Windows trusts for the server's certificate, or nothing. Windows starts with few
// authorities and downloads others when a chain needs them, so its store can't just be read.
Chain chain_windows_trusts(X509_STORE_CTX* check) {
  const auto* sent = X509_STORE_CTX_get0_untrusted(check);
  auto* server = X509_STORE_CTX_get0_cert(check);
  const auto certificate = server ? for_windows(server) : nullptr;
  const Store others(CertOpenStore(CERT_STORE_PROV_MEMORY, 0, 0, 0, nullptr));
  if (!certificate || !others) return nullptr;
  for (int i = 0; i < sk_X509_num(sent); ++i) {
    if (const auto other = for_windows(sk_X509_value(sent, i)))
      CertAddCertificateContextToStore(others.get(), other.get(), CERT_STORE_ADD_ALWAYS, nullptr);
  }

  char server_auth[] = szOID_PKIX_KP_SERVER_AUTH;
  char* usages[] = {server_auth};
  CERT_CHAIN_PARA wanted{};
  wanted.cbSize = sizeof wanted;
  wanted.RequestedUsage.dwType = USAGE_MATCH_TYPE_OR;
  wanted.RequestedUsage.Usage = {1, usages};
  wanted.dwUrlRetrievalTimeout = kDownloadLimitMs;
  const CERT_CHAIN_CONTEXT* found = nullptr;
  if (!CertGetCertificateChain(
          nullptr,
          certificate.get(),
          nullptr,
          others.get(),
          &wanted,
          0,
          nullptr,
          &found
      ))
    return nullptr;
  Chain chain(found);
  if (chain->TrustStatus.dwErrorStatus != CERT_TRUST_NO_ERROR || chain->cChain == 0) return nullptr;
  return chain;
}

} // namespace

int verify_with_windows(X509_STORE_CTX* check, void*) {
  if (const auto chain = chain_windows_trusts(check)) {
    auto* trusted = X509_STORE_CTX_get0_store(check);
    const auto& links = *chain->rgpChain[0];
    for (DWORD i = 0; i < links.cElement; ++i) {
      const auto& link = *links.rgpElement[i]->pCertContext;
      const unsigned char* der = link.pbCertEncoded;
      if (auto* certificate = d2i_X509(nullptr, &der, static_cast<long>(link.cbCertEncoded))) {
        X509_STORE_add_cert(trusted, certificate);
        X509_free(certificate);
      }
    }
    ERR_clear_error();
  }
  // OpenSSL decides, so the dates, the host name and the caller's checks apply as elsewhere.
  return X509_verify_cert(check);
}
#endif

void trust_system_certificates(boost::asio::ssl::context& context) {
  context.set_default_verify_paths();
#if defined(_WIN32)
  // OpenSSL's own paths lead nowhere on Windows, unless SSL_CERT_FILE says otherwise.
  SSL_CTX_set_cert_verify_callback(context.native_handle(), verify_with_windows, nullptr);
#endif
}

} // namespace holder::platform
