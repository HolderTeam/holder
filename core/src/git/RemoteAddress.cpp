#include "git/RemoteAddress.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string_view>

namespace holder::git {
namespace {

char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

// "host/path" for a remote on a server; the address as it is for anything else, such as a folder.
std::string repository_key(std::string_view url) {
  std::string_view host;
  std::string_view path;
  if (const auto scheme = url.find("://"); scheme != std::string_view::npos) {
    if (url.substr(0, scheme) == "file") return std::string(url);
    const auto rest = url.substr(scheme + 3);
    const auto slash = rest.find('/');
    if (slash == std::string_view::npos) return std::string(url);
    host = rest.substr(0, slash);
    path = rest.substr(slash);
    if (const auto at = host.rfind('@'); at != std::string_view::npos) host.remove_prefix(at + 1);
    // SSH and HTTPS listen on different ports of the same server.
    const auto port = host.rfind(':');
    if (port != std::string_view::npos && host.find(']', port) == std::string_view::npos)
      host = host.substr(0, port);
  } else {
    // git@host:path, unless a slash comes first, which makes it a folder.
    const auto colon = url.find(':');
    if (colon == std::string_view::npos || colon < 2 || url.find('/') < colon)
      return std::string(url);
    host = url.substr(0, colon);
    path = url.substr(colon + 1);
    if (const auto at = host.rfind('@'); at != std::string_view::npos) host.remove_prefix(at + 1);
  }
  while (path.starts_with('/'))
    path.remove_prefix(1);
  while (path.ends_with('/'))
    path.remove_suffix(1);
  if (path.ends_with(".git")) path.remove_suffix(4);
  std::string key;
  std::ranges::transform(host, std::back_inserter(key), lower);
  key += '/';
  key += path;
  return key;
}

} // namespace

std::optional<std::string> remote_for_sharing(const std::optional<std::string>& url) {
  if (!url) return url;
  for (const char* scheme : {"https://", "http://"}) {
    const std::string prefix = scheme;
    if (url->size() < prefix.size() ||
        !std::equal(prefix.begin(), prefix.end(), url->begin(), [](char a, char b) {
          return lower(a) == lower(b);
        }))
      continue;
    const auto host_start = prefix.size();
    const auto path_start = url->find('/', host_start);
    const auto at =
        url->rfind('@', path_start == std::string::npos ? std::string::npos : path_start);
    if (at == std::string::npos || at < host_start) return url;
    return url->substr(0, host_start) + url->substr(at + 1);
  }
  return url;
}

bool same_repository(const std::string& a, const std::string& b) {
  return repository_key(a) == repository_key(b);
}

} // namespace holder::git
