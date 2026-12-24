#include "auth/OAuthRequest.h"

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <memory>
#include <stdexcept>

namespace holder::auth::oauth {
namespace {

std::string url_encode(const std::string& value) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(value.size() * 3);
  for (const char raw_ch : value) {
    const unsigned int ch = static_cast<unsigned char>(raw_ch);
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
        ch == '-' || ch == '_' || ch == '.' || ch == '~') {
      out.push_back(static_cast<char>(ch));
    } else {
      out.push_back('%');
      out.push_back(kHex[(ch >> 4U) & 0x0FU]);
      out.push_back(kHex[ch & 0x0FU]);
    }
  }
  return out;
} // LCOV_EXCL_LINE: GCC emits an unreachable exception-cleanup edge for the completed return.

// OpenSSL's EVP_EncodeBlock produces standard base64 with padding; RFC 7636 wants the
// URL-safe alphabet with no padding, so translate + -> -, / -> _, and stop at the first
// padding character.
std::string base64url_no_pad(const std::vector<unsigned char>& bytes) {
  std::string standard;
  standard.resize(4 * ((bytes.size() + 2) / 3));
  const auto written = EVP_EncodeBlock(
      reinterpret_cast<unsigned char*>(standard.data()),
      bytes.data(),
      static_cast<int>(bytes.size())
  );
  standard.resize(static_cast<std::size_t>(written));
  std::string out;
  out.reserve(standard.size());
  for (const char ch : standard) {
    if (ch == '+') {
      out.push_back('-');
    } else if (ch == '/') {
      out.push_back('_');
    } else if (ch == '=') {
      break;
    } else {
      out.push_back(ch);
    }
  }
  return out;
}

std::vector<unsigned char> random_bytes(std::size_t count) {
  std::vector<unsigned char> bytes(count);
  // LCOV_EXCL_START: OpenSSL entropy failure guard.
  if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1) {
    throw std::runtime_error("failed to generate random bytes for OAuth");
  }
  // LCOV_EXCL_STOP
  return bytes;
} // LCOV_EXCL_LINE: GCC emits an unreachable exception-cleanup edge for the completed return.

std::vector<unsigned char> sha256_bytes(const std::string& value) {
  std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(
      EVP_MD_CTX_new(),
      EVP_MD_CTX_free
  );
  // LCOV_EXCL_START: OpenSSL allocation/failure guards.
  if (!context || EVP_DigestInit_ex(context.get(), EVP_sha256(), nullptr) != 1 ||
      EVP_DigestUpdate(context.get(), value.data(), value.size()) != 1) {
    throw std::runtime_error("SHA-256 failed while building a PKCE challenge");
  }
  // LCOV_EXCL_STOP
  std::vector<unsigned char> digest(EVP_MAX_MD_SIZE);
  unsigned int size = 0;
  // LCOV_EXCL_START: OpenSSL finalization failure guard.
  if (EVP_DigestFinal_ex(context.get(), digest.data(), &size) != 1) {
    throw std::runtime_error("SHA-256 failed while building a PKCE challenge");
  }
  // LCOV_EXCL_STOP
  digest.resize(size);
  return digest;
}

} // namespace

std::string form_encode(const std::vector<std::pair<std::string, std::string>>& fields) {
  std::string out;
  for (const auto& [key, value] : fields) {
    if (!out.empty()) out += '&';
    out += url_encode(key) + "=" + url_encode(value);
  }
  return out;
} // LCOV_EXCL_LINE: GCC emits an unreachable exception-cleanup edge for the completed return.

PkceChallenge generate_pkce_challenge() {
  PkceChallenge out;
  // 32 random bytes -> 43 base64url characters, comfortably within RFC 7636's
  // required 43-128 character range for a code_verifier.
  out.code_verifier = base64url_no_pad(random_bytes(32));
  out.code_challenge = base64url_no_pad(sha256_bytes(out.code_verifier));
  return out;
} // LCOV_EXCL_LINE: GCC emits an unreachable exception-cleanup edge for the completed return.

std::string generate_state() { return base64url_no_pad(random_bytes(24)); }

} // namespace holder::auth::oauth
