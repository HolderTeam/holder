// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
// git, github, history, home, identities, language, links, locations, maintenance, messages,
// milestones, pagination, planning, projects, recovery, resources, runtime, scripts, search, text,
// titles, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
//
// The C callback adapters for host-implemented contract interfaces.
#include "Contract.h"
#include "holder/holder_api.h"

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace holder::contract::detail {

holder::contract::Segmentation host_result(const holder_segmentation& value);

} // namespace holder::contract::detail

namespace {

class CTimeZoneProviderCallbacks final : public holder::contract::TimeZoneProvider {
 public:
  CTimeZoneProviderCallbacks(
      holder_time_zone_provider_callbacks callbacks,
      void* user_data,
      holder_destroy_fn destroy
  )
      : callbacks_(callbacks),
        user_data_(user_data),
        destroy_(destroy) {}
  ~CTimeZoneProviderCallbacks() override {
    if (destroy_) destroy_(user_data_);
  }

  std::optional<long long> utc_offset(const std::string& zone, long long utc_seconds) override {
    int64_t value_ = 0;
    int present_ = 0;
    char* error_ = nullptr;
    const int status_ =
        callbacks_.utc_offset(user_data_, zone.c_str(), utc_seconds, &value_, &present_, &error_);
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "time_zone utc_offset failed");
    if (present_ != 0 && present_ != 1)
      throw std::runtime_error("TimeZoneProvider.utc_offset: invalid presence flag");
    return present_ ? std::optional<long long>(value_) : std::nullopt;
  }

  std::string current_zone() override {
    char* value_ = nullptr;
    char* error_ = nullptr;
    const int status_ = callbacks_.current_zone(user_data_, &value_, &error_);
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    std::unique_ptr<char, decltype(&std::free)> value_owner_(value_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "time_zone current_zone failed");
    if (!value_) throw std::runtime_error("TimeZoneProvider.current_zone: null string result");
    return std::string(value_);
  }

 private:
  holder_time_zone_provider_callbacks callbacks_;
  void* user_data_;
  holder_destroy_fn destroy_;
};

class CUserWorkCallbacks final : public holder::contract::UserWork {
 public:
  CUserWorkCallbacks(
      holder_user_work_callbacks callbacks,
      void* user_data,
      holder_destroy_fn destroy
  )
      : callbacks_(callbacks),
        user_data_(user_data),
        destroy_(destroy) {}
  ~CUserWorkCallbacks() override {
    if (destroy_) destroy_(user_data_);
  }

  bool waiting() override {
    int value_ = 0;
    char* error_ = nullptr;
    const int status_ = callbacks_.waiting(user_data_, &value_, &error_);
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "user_work waiting failed");
    if (value_ != 0 && value_ != 1)
      throw std::runtime_error("UserWork.waiting: invalid boolean result");
    return value_ == 1;
  }

 private:
  holder_user_work_callbacks callbacks_;
  void* user_data_;
  holder_destroy_fn destroy_;
};

class CKeyringProviderCallbacks final : public holder::contract::KeyringProvider {
 public:
  CKeyringProviderCallbacks(
      holder_keyring_provider_callbacks callbacks,
      void* user_data,
      holder_destroy_fn destroy
  )
      : callbacks_(callbacks),
        user_data_(user_data),
        destroy_(destroy) {}
  ~CKeyringProviderCallbacks() override {
    if (destroy_) destroy_(user_data_);
  }

  std::optional<std::string> lookup(
      int kind,
      const std::string& service,
      const std::string& account,
      const std::optional<std::string>& project_id
  ) override {
    char* value_ = nullptr;
    char* error_ = nullptr;
    const int status_ = callbacks_.lookup(
        user_data_,
        kind,
        service.c_str(),
        account.c_str(),
        project_id ? project_id->c_str() : nullptr,
        &value_,
        &error_
    );
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    std::unique_ptr<char, decltype(&std::free)> value_owner_(value_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "keyring lookup failed");
    return value_ ? std::optional<std::string>(value_) : std::nullopt;
  }

  void store(
      int kind,
      const std::string& service,
      const std::string& account,
      const std::optional<std::string>& project_id,
      const std::string& label,
      const std::string& secret
  ) override {
    char* error_ = nullptr;
    const int status_ = callbacks_.store(
        user_data_,
        kind,
        service.c_str(),
        account.c_str(),
        project_id ? project_id->c_str() : nullptr,
        label.c_str(),
        secret.c_str(),
        &error_
    );
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "keyring store failed");
  }

  void remove(
      int kind,
      const std::string& service,
      const std::string& account,
      const std::optional<std::string>& project_id
  ) override {
    char* error_ = nullptr;
    const int status_ = callbacks_.remove(
        user_data_,
        kind,
        service.c_str(),
        account.c_str(),
        project_id ? project_id->c_str() : nullptr,
        &error_
    );
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "keyring remove failed");
  }

 private:
  holder_keyring_provider_callbacks callbacks_;
  void* user_data_;
  holder_destroy_fn destroy_;
};

class CSshSignerCallbacks final : public holder::contract::SshSigner {
 public:
  CSshSignerCallbacks(
      holder_ssh_signer_callbacks callbacks,
      void* user_data,
      holder_destroy_fn destroy
  )
      : callbacks_(callbacks),
        user_data_(user_data),
        destroy_(destroy) {}
  ~CSshSignerCallbacks() override {
    if (destroy_) destroy_(user_data_);
  }

  std::vector<unsigned char> sign(const std::vector<unsigned char>& data) override {
    unsigned char* value_ = nullptr;
    size_t value_len_ = 0;
    char* error_ = nullptr;
    const int status_ =
        callbacks_.sign(user_data_, data.data(), data.size(), &value_, &value_len_, &error_);
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    std::unique_ptr<unsigned char, decltype(&std::free)> value_owner_(value_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "ssh_signer sign failed");
    if (!value_ && value_len_ != 0) throw std::runtime_error("SshSigner.sign: null byte result");
    return value_len_ ? std::vector<unsigned char>(value_, value_ + value_len_)
                      : std::vector<unsigned char>{};
  }

 private:
  holder_ssh_signer_callbacks callbacks_;
  void* user_data_;
  holder_destroy_fn destroy_;
};

class CGitSignInCallbacks final : public holder::contract::GitSignIn {
 public:
  CGitSignInCallbacks(
      holder_git_sign_in_callbacks callbacks,
      void* user_data,
      holder_destroy_fn destroy
  )
      : callbacks_(callbacks),
        user_data_(user_data),
        destroy_(destroy) {}
  ~CGitSignInCallbacks() override {
    if (destroy_) destroy_(user_data_);
  }

  std::optional<std::string> access_token() override {
    char* value_ = nullptr;
    char* error_ = nullptr;
    const int status_ = callbacks_.access_token(user_data_, &value_, &error_);
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    std::unique_ptr<char, decltype(&std::free)> value_owner_(value_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "git_sign_in access_token failed");
    return value_ ? std::optional<std::string>(value_) : std::nullopt;
  }

  std::optional<std::string> account() override {
    char* value_ = nullptr;
    char* error_ = nullptr;
    const int status_ = callbacks_.account(user_data_, &value_, &error_);
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    std::unique_ptr<char, decltype(&std::free)> value_owner_(value_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "git_sign_in account failed");
    return value_ ? std::optional<std::string>(value_) : std::nullopt;
  }

 private:
  holder_git_sign_in_callbacks callbacks_;
  void* user_data_;
  holder_destroy_fn destroy_;
};

class CStorageProviderCallbacks final : public holder::contract::StorageProvider {
 public:
  CStorageProviderCallbacks(
      holder_storage_provider_callbacks callbacks,
      void* user_data,
      holder_destroy_fn destroy
  )
      : callbacks_(callbacks),
        user_data_(user_data),
        destroy_(destroy) {}
  ~CStorageProviderCallbacks() override {
    if (destroy_) destroy_(user_data_);
  }

  void put(
      const std::string& object_key,
      const std::string& staged_file_path,
      long long stored_size,
      const std::string& stored_sha256
  ) override {
    int error_code_ = 0;
    char* error_ = nullptr;
    const int status_ = callbacks_.put(
        user_data_,
        object_key.c_str(),
        staged_file_path.c_str(),
        stored_size,
        stored_sha256.c_str(),
        &error_code_,
        &error_
    );
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    if (status_ != 0)
      throw holder::contract::StorageProviderFailure(
          error_code_ >= 0 && error_code_ < 8 ? error_code_ : 0,
          error_ ? error_ : "storage put failed"
      );
  }

  void get(const std::string& object_key, const std::string& destination_file_path) override {
    int error_code_ = 0;
    char* error_ = nullptr;
    const int status_ = callbacks_.get(
        user_data_,
        object_key.c_str(),
        destination_file_path.c_str(),
        &error_code_,
        &error_
    );
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    if (status_ != 0)
      throw holder::contract::StorageProviderFailure(
          error_code_ >= 0 && error_code_ < 8 ? error_code_ : 0,
          error_ ? error_ : "storage get failed"
      );
  }

  bool exists(const std::string& object_key) override {
    int value_ = 0;
    int error_code_ = 0;
    char* error_ = nullptr;
    const int status_ =
        callbacks_.exists(user_data_, object_key.c_str(), &value_, &error_code_, &error_);
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    if (status_ != 0)
      throw holder::contract::StorageProviderFailure(
          error_code_ >= 0 && error_code_ < 8 ? error_code_ : 0,
          error_ ? error_ : "storage exists failed"
      );
    if (value_ != 0 && value_ != 1)
      throw std::runtime_error("StorageProvider.exists: invalid boolean result");
    return value_ == 1;
  }

  void remove(const std::string& object_key) override {
    int error_code_ = 0;
    char* error_ = nullptr;
    const int status_ = callbacks_.remove(user_data_, object_key.c_str(), &error_code_, &error_);
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    if (status_ != 0)
      throw holder::contract::StorageProviderFailure(
          error_code_ >= 0 && error_code_ < 8 ? error_code_ : 0,
          error_ ? error_ : "storage remove failed"
      );
  }

 private:
  holder_storage_provider_callbacks callbacks_;
  void* user_data_;
  holder_destroy_fn destroy_;
};

class CTextSegmenterCallbacks final : public holder::contract::TextSegmenter {
 public:
  CTextSegmenterCallbacks(
      holder_text_segmenter_callbacks callbacks,
      void* user_data,
      holder_destroy_fn destroy
  )
      : callbacks_(callbacks),
        user_data_(user_data),
        destroy_(destroy) {}
  ~CTextSegmenterCallbacks() override {
    if (destroy_) destroy_(user_data_);
  }

  holder::contract::Segmentation segment(
      const std::string& text,
      const std::optional<std::string>& language
  ) override {
    std::unique_ptr<::holder_arena, decltype(&::holder_arena_free)> arena_(
        ::holder_arena_new(),
        &::holder_arena_free
    );
    if (!arena_) throw std::bad_alloc();
    ::holder_segmentation value_{};
    char* error_ = nullptr;
    const int status_ = callbacks_.segment(
        user_data_,
        text.c_str(),
        language ? language->c_str() : nullptr,
        arena_.get(),
        &value_,
        &error_
    );
    std::unique_ptr<char, decltype(&std::free)> error_owner_(error_, &std::free);
    if (status_ != 0) throw std::runtime_error(error_ ? error_ : "text_segmenter segment failed");
    try {
      return ::holder::contract::detail::host_result(value_);
    } catch (const std::bad_alloc&) {
      throw;
    } catch (const std::exception& bad_result_) {
      throw std::runtime_error(std::string("TextSegmenter.segment: ") + bad_result_.what());
    }
  }

 private:
  holder_text_segmenter_callbacks callbacks_;
  void* user_data_;
  holder_destroy_fn destroy_;
};

} // namespace

extern "C" int holder_register_time_zone_provider(
    const holder_time_zone_provider_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
) {
  if (out_error) *out_error = nullptr;
  std::shared_ptr<CTimeZoneProviderCallbacks> provider;
  try {
    provider = std::make_shared<CTimeZoneProviderCallbacks>(
        callbacks ? *callbacks : holder_time_zone_provider_callbacks{},
        user_data,
        destroy_user_data
    );
  } catch (const std::bad_alloc&) {
    if (destroy_user_data) destroy_user_data(user_data);
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  }
  if (!callbacks || callbacks->utc_offset == nullptr || callbacks->current_zone == nullptr)
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "TimeZoneProvider callbacks are required"
    );
  try {
    holder::contract::register_time_zone_provider(provider);
    return HOLDER_OK;
  } catch (const std::bad_alloc&) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  } catch (const std::invalid_argument& error) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, error.what());
    // LCOV_EXCL_STOP
  } catch (const std::exception& error) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, error.what());
  } catch (...) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, "unknown holder error");
  }
  // LCOV_EXCL_STOP
}

extern "C" int holder_register_user_work(
    const holder_user_work_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
) {
  if (out_error) *out_error = nullptr;
  std::shared_ptr<CUserWorkCallbacks> provider;
  try {
    provider = std::make_shared<CUserWorkCallbacks>(
        callbacks ? *callbacks : holder_user_work_callbacks{},
        user_data,
        destroy_user_data
    );
  } catch (const std::bad_alloc&) {
    if (destroy_user_data) destroy_user_data(user_data);
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  }
  if (!callbacks || callbacks->waiting == nullptr)
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "UserWork callbacks are required"
    );
  try {
    holder::contract::register_user_work(provider);
    return HOLDER_OK;
  } catch (const std::bad_alloc&) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  } catch (const std::invalid_argument& error) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, error.what());
    // LCOV_EXCL_STOP
  } catch (const std::exception& error) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, error.what());
  } catch (...) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, "unknown holder error");
  }
  // LCOV_EXCL_STOP
}

extern "C" int holder_register_keyring_provider(
    const holder_keyring_provider_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
) {
  if (out_error) *out_error = nullptr;
  std::shared_ptr<CKeyringProviderCallbacks> provider;
  try {
    provider = std::make_shared<CKeyringProviderCallbacks>(
        callbacks ? *callbacks : holder_keyring_provider_callbacks{},
        user_data,
        destroy_user_data
    );
  } catch (const std::bad_alloc&) {
    if (destroy_user_data) destroy_user_data(user_data);
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  }
  if (!callbacks || callbacks->lookup == nullptr || callbacks->store == nullptr ||
      callbacks->remove == nullptr)
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "KeyringProvider callbacks are required"
    );
  try {
    holder::contract::register_keyring_provider(provider);
    return HOLDER_OK;
  } catch (const std::bad_alloc&) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  } catch (const std::invalid_argument& error) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, error.what());
    // LCOV_EXCL_STOP
  } catch (const std::exception& error) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, error.what());
  } catch (...) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, "unknown holder error");
  }
  // LCOV_EXCL_STOP
}

extern "C" int holder_register_ssh_signer(
    holder_context* context,
    const char* username,
    const unsigned char* public_key_blob,
    size_t public_key_blob_len,
    const holder_ssh_signer_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
) {
  if (out_error) *out_error = nullptr;
  std::shared_ptr<CSshSignerCallbacks> provider;
  try {
    provider = std::make_shared<CSshSignerCallbacks>(
        callbacks ? *callbacks : holder_ssh_signer_callbacks{},
        user_data,
        destroy_user_data
    );
  } catch (const std::bad_alloc&) {
    if (destroy_user_data) destroy_user_data(user_data);
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  }
  if (!callbacks || callbacks->sign == nullptr)
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "SshSigner callbacks are required"
    );
  if (!context)
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "context is required"
    );
  if (!username || username[0] == '\0')
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "username is required"
    );
  if (!public_key_blob || public_key_blob_len == 0)
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "public_key_blob is required"
    );
  try {
    holder::contract::register_ssh_signer(
        context,
        std::string(username),
        std::vector<unsigned char>(public_key_blob, public_key_blob + public_key_blob_len),
        provider
    );
    return HOLDER_OK;
  } catch (const std::bad_alloc&) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  } catch (const std::invalid_argument& error) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, error.what());
  } catch (const std::exception& error) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, error.what());
  } catch (...) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, "unknown holder error");
  }
  // LCOV_EXCL_STOP
}

extern "C" int holder_register_git_sign_in(
    const holder_git_sign_in_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
) {
  if (out_error) *out_error = nullptr;
  std::shared_ptr<CGitSignInCallbacks> provider;
  try {
    provider = std::make_shared<CGitSignInCallbacks>(
        callbacks ? *callbacks : holder_git_sign_in_callbacks{},
        user_data,
        destroy_user_data
    );
  } catch (const std::bad_alloc&) {
    if (destroy_user_data) destroy_user_data(user_data);
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  }
  if (!callbacks || callbacks->access_token == nullptr || callbacks->account == nullptr)
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "GitSignIn callbacks are required"
    );
  try {
    holder::contract::register_git_sign_in(provider);
    return HOLDER_OK;
  } catch (const std::bad_alloc&) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  } catch (const std::invalid_argument& error) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, error.what());
    // LCOV_EXCL_STOP
  } catch (const std::exception& error) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, error.what());
  } catch (...) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, "unknown holder error");
  }
  // LCOV_EXCL_STOP
}

extern "C" int holder_register_storage_provider(
    holder_register_storage_provider_kind kind,
    const holder_storage_provider_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
) {
  if (out_error) *out_error = nullptr;
  std::shared_ptr<CStorageProviderCallbacks> provider;
  try {
    provider = std::make_shared<CStorageProviderCallbacks>(
        callbacks ? *callbacks : holder_storage_provider_callbacks{},
        user_data,
        destroy_user_data
    );
  } catch (const std::bad_alloc&) {
    if (destroy_user_data) destroy_user_data(user_data);
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  }
  if (!callbacks || callbacks->put == nullptr || callbacks->get == nullptr ||
      callbacks->exists == nullptr || callbacks->remove == nullptr)
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "StorageProvider callbacks are required"
    );
  holder::contract::RegisterStorageProviderKind kind_value;
  switch (kind) {
  case HOLDER_REGISTER_STORAGE_PROVIDER_KIND_S3_COMPATIBLE:
    kind_value = holder::contract::RegisterStorageProviderKind::S3Compatible;
    break;
  case HOLDER_REGISTER_STORAGE_PROVIDER_KIND_GOOGLE_DRIVE:
    kind_value = holder::contract::RegisterStorageProviderKind::GoogleDrive;
    break;
  default:
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "kind is not a holder_register_storage_provider_kind value"
    );
  }
  try {
    holder::contract::register_storage_provider(kind_value, provider);
    return HOLDER_OK;
  } catch (const std::bad_alloc&) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  } catch (const std::invalid_argument& error) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, error.what());
    // LCOV_EXCL_STOP
  } catch (const std::exception& error) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, error.what());
  } catch (...) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, "unknown holder error");
  }
  // LCOV_EXCL_STOP
}

extern "C" int holder_register_text_segmenter(
    const holder_text_segmenter_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
) {
  if (out_error) *out_error = nullptr;
  std::shared_ptr<CTextSegmenterCallbacks> provider;
  try {
    provider = std::make_shared<CTextSegmenterCallbacks>(
        callbacks ? *callbacks : holder_text_segmenter_callbacks{},
        user_data,
        destroy_user_data
    );
  } catch (const std::bad_alloc&) {
    if (destroy_user_data) destroy_user_data(user_data);
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  }
  if (!callbacks || callbacks->segment == nullptr)
    return holder::contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "TextSegmenter callbacks are required"
    );
  try {
    holder::contract::register_text_segmenter(provider);
    return HOLDER_OK;
  } catch (const std::bad_alloc&) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  } catch (const std::invalid_argument& error) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, error.what());
    // LCOV_EXCL_STOP
  } catch (const std::exception& error) {
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, error.what());
  } catch (...) {
    // LCOV_EXCL_START - defensive registration fallback; see core coverage audit.
    return holder::contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, "unknown holder error");
  }
  // LCOV_EXCL_STOP
}
