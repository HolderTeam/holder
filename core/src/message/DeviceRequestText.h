// Device requests as text, and the deploy key titles Holder gives the devices it adds; see
// contract/interface/messages/device_requests.py.
#pragma once

#include "message/HolderMessage.h"

#include <optional>
#include <string>

namespace holder::message {

// Marks an issue as a device request.
inline constexpr const char* kDeviceRequestLabel = "holder:device-request";

enum class DeviceRequestTextStatus { Found, NoKey, Ambiguous, Incomplete, InvalidDetails };

struct DeviceRequestTextReading {
  DeviceRequestTextStatus status = DeviceRequestTextStatus::NoKey;
  std::optional<DeviceRequest> request; // when Found
};

// [request], already checked(), as the text read_device_request reads back.
std::string device_request_text(const DeviceRequest& request);

DeviceRequestTextReading read_device_request(const std::string& text);

struct KeyAccount {
  long long id = 0;
  std::string login;
};

// Whether [login] could be an account's on the host, so can go in a title.
bool is_login(const std::string& login);

// A deploy key's title on [repository] (owner/repo), ending with [account] when there is one.
std::string device_key_title(
    const std::string& repository,
    const std::optional<std::string>& device_name,
    const std::optional<KeyAccount>& account
);

struct KeyTitle {
  KeyAccount account;
  std::optional<std::string> device_name;
};

// What device_key_title put in [title], or nothing for a title that names no account.
std::optional<KeyTitle> read_device_key_title(const std::string& title);

} // namespace holder::message
