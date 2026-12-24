#include "message/SshPublicKey.h"

#include <sodium.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace holder::message {
namespace {

using Bytes = std::vector<unsigned char>;

constexpr std::size_t kMinRsaModulusBytes = 128;

std::optional<Bytes> decode(std::string_view base64) {
  Bytes blob(base64.size());
  std::size_t length = 0;
  if (sodium_base642bin(
          blob.data(),
          blob.size(),
          base64.data(),
          base64.size(),
          nullptr,
          &length,
          nullptr,
          sodium_base64_VARIANT_ORIGINAL
      ) != 0)
    return std::nullopt;
  blob.resize(length);
  return blob;
}

// Reads a key's length-prefixed fields. A field that is cut off reads as empty and fails the key.
class Fields {
 public:
  explicit Fields(const Bytes& blob)
      : blob_(blob) {}

  std::string next() {
    if (blob_.size() - at_ < 4) return fail();
    std::uint32_t length = 0;
    for (int byte = 0; byte < 4; ++byte)
      length = (length << 8) | blob_[at_++];
    if (length > blob_.size() - at_) return fail();
    const auto start = blob_.begin() + static_cast<std::ptrdiff_t>(at_);
    at_ += length;
    return {start, start + static_cast<std::ptrdiff_t>(length)};
  }

  // Whether every field was whole, and nothing follows them.
  bool finished() const { return !cut_off_ && at_ == blob_.size(); }

 private:
  std::string fail() {
    cut_off_ = true;
    return {};
  }

  const Bytes& blob_;
  std::size_t at_ = 0;
  bool cut_off_ = false;
};

// The curve's name, then an uncompressed point of its size.
bool ec_point(Fields& fields, std::string_view curve) {
  if (fields.next() != curve) return false;
  const auto point = fields.next();
  const std::size_t size = curve == "nistp256" ? 65 : curve == "nistp384" ? 97 : 133;
  return point.size() == size && point[0] == 4;
}

bool key_fields(Fields& fields, std::string_view type) {
  if (type == "ssh-ed25519") return fields.next().size() == 32;
  if (type == "ssh-rsa") {
    const auto exponent = fields.next();
    return !exponent.empty() && fields.next().size() >= kMinRsaModulusBytes;
  }
  // A security key's fields end with its application, such as ssh:.
  if (type == "sk-ssh-ed25519@openssh.com")
    return fields.next().size() == 32 && !fields.next().empty();
  if (type == "sk-ecdsa-sha2-nistp256@openssh.com")
    return ec_point(fields, "nistp256") && !fields.next().empty();
  return ec_point(fields, type.substr(std::string_view("ecdsa-sha2-").size()));
}

} // namespace

bool is_complete_ssh_key(std::string_view type, std::string_view base64) {
  if (std::ranges::find(kSshKeyTypes, type) == kSshKeyTypes.end()) return false;
  const auto blob = decode(base64);
  if (!blob) return false;
  Fields fields(*blob);
  return fields.next() == type && key_fields(fields, type) && fields.finished();
}

std::string ssh_key_fingerprint(const std::string& key) {
  const auto blob = decode(std::string_view(key).substr(key.find(' ') + 1));
  if (!blob) throw std::invalid_argument("not an SSH public key"); // LCOV_EXCL_LINE
  unsigned char digest[crypto_hash_sha256_BYTES];
  crypto_hash_sha256(digest, blob->data(), blob->size());
  char text[sodium_base64_ENCODED_LEN(sizeof digest, sodium_base64_VARIANT_ORIGINAL_NO_PADDING)];
  sodium_bin2base64(
      text,
      sizeof text,
      digest,
      sizeof digest,
      sodium_base64_VARIANT_ORIGINAL_NO_PADDING
  );
  return std::string("SHA256:") + text;
}

} // namespace holder::message
