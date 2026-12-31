#include "platform/ComputerName.h"

#include <boost/asio/ip/host_name.hpp>

#ifdef __APPLE__
#include <SystemConfiguration/SystemConfiguration.h>

#include <memory>
#include <type_traits>
#include <vector>
#elif defined(_WIN32)
#include <windows.h>

#include <vector>
#endif

namespace holder::platform {

namespace {

#ifdef __APPLE__
// The name in System Settings. The host name can come from the network instead.
std::string name_in_settings() {
  const std::unique_ptr<std::remove_pointer_t<CFStringRef>, decltype(&CFRelease)> name(
      SCDynamicStoreCopyComputerName(nullptr, nullptr),
      &CFRelease
  );
  if (!name) return {};
  const auto length =
      CFStringGetMaximumSizeForEncoding(CFStringGetLength(name.get()), kCFStringEncodingUTF8) + 1;
  std::vector<char> text(static_cast<size_t>(length));
  if (!CFStringGetCString(name.get(), text.data(), length, kCFStringEncodingUTF8)) return {};
  return text.data();
}
#elif defined(_WIN32)
// The host name comes in the system's own code page, which breaks a name with accents.
std::string name_in_settings() {
  DWORD size = 0;
  GetComputerNameExW(ComputerNameDnsHostname, nullptr, &size);
  std::vector<wchar_t> wide(size);
  if (size == 0 || !GetComputerNameExW(ComputerNameDnsHostname, wide.data(), &size)) return {};
  const auto length = static_cast<int>(size);
  const int needed =
      WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, nullptr, 0, nullptr, nullptr);
  std::string name(static_cast<size_t>(needed), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, name.data(), needed, nullptr, nullptr);
  return name;
}
#endif

} // namespace

std::string computer_name() {
#if defined(__APPLE__) || defined(_WIN32)
  if (auto name = name_in_settings(); !name.empty()) return name;
#endif
  // Without a network's part, such as ".local".
  auto name = boost::asio::ip::host_name();
  name = name.substr(0, name.find('.'));
  // One without a name of its own can be called by its address.
  if (name.find_first_not_of("0123456789") == std::string::npos) name.clear();
  return name;
}

} // namespace holder::platform
