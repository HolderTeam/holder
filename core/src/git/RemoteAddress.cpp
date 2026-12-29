#include "git/RemoteAddress.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <iterator>
#include <string_view>

namespace holder::git {
namespace {

char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

struct Address {
  std::string scheme; // "ssh", "https" and so on; empty for anything not on a server.
  std::string host;
  std::string port;
  std::string path; // The whole address when it isn't on a server, such as a folder.

  bool on_web() const { return scheme == "https" || scheme == "http"; }
  bool operator==(const Address&) const = default;
};

std::string lowered(std::string_view text) {
  std::string out;
  std::ranges::transform(text, std::back_inserter(out), lower);
  return out;
}

std::string default_port(const std::string& scheme) {
  if (scheme == "ssh") return "22";
  if (scheme == "https") return "443";
  if (scheme == "http") return "80";
  return "";
}

Address parse(std::string_view url) {
  const Address elsewhere{"", "", "", std::string(url)};
  Address out;
  std::string_view host;
  std::string_view path;
  if (const auto scheme = url.find("://"); scheme != std::string_view::npos) {
    out.scheme = lowered(url.substr(0, scheme));
    if (out.scheme == "file") return elsewhere;
    const auto rest = url.substr(scheme + 3);
    const auto slash = rest.find('/');
    if (slash == std::string_view::npos) return elsewhere;
    host = rest.substr(0, slash);
    path = rest.substr(slash);
    if (const auto at = host.rfind('@'); at != std::string_view::npos) host.remove_prefix(at + 1);
    const auto port = host.rfind(':');
    if (port != std::string_view::npos && host.find(']', port) == std::string_view::npos) {
      out.port = host.substr(port + 1);
      host = host.substr(0, port);
    }
  } else {
    // git@host:path, unless a slash comes first, which makes it a folder.
    const auto colon = url.find(':');
    if (colon == std::string_view::npos || colon < 2 || url.find('/') < colon) return elsewhere;
    out.scheme = "ssh";
    host = url.substr(0, colon);
    path = url.substr(colon + 1);
    if (const auto at = host.rfind('@'); at != std::string_view::npos) host.remove_prefix(at + 1);
  }
  if (out.port.empty()) out.port = default_port(out.scheme);
  while (path.starts_with('/'))
    path.remove_prefix(1);
  while (path.ends_with('/'))
    path.remove_suffix(1);
  if (path.ends_with(".git")) path.remove_suffix(4);
  out.host = lowered(host);
  out.path = path;
  return out;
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
  auto one = parse(a);
  auto other = parse(b);
  // SSH and the web listen on different ports of the same server. Otherwise another port, or http
  // in place of https, may well be another server.
  if (one.on_web() != other.on_web() && !one.scheme.empty() && !other.scheme.empty())
    return one.host == other.host && one.path == other.path;
  return one == other;
}

std::optional<std::pair<std::string, int>> ssh_server(const std::string& url) {
  auto address = parse(url);
  if (address.scheme != "ssh" && address.scheme != "git+ssh" && address.scheme != "ssh+git")
    return std::nullopt;
  if (address.port.empty()) address.port = "22";
  if (address.host.starts_with('[') && address.host.ends_with(']'))
    address.host = address.host.substr(1, address.host.size() - 2);
  int port = 0;
  const auto* end = address.port.data() + address.port.size();
  const auto [read, error] = std::from_chars(address.port.data(), end, port);
  if (address.host.empty() || error != std::errc() || read != end || port < 1 || port > 65535)
    return std::nullopt;
  return std::pair{address.host, port};
}

std::string with_known_name(const std::string& url) {
  if (!ssh_server(url)) return url;
  const auto scheme = url.find("://");
  auto start = scheme == std::string::npos ? 0 : scheme + 3;
  const auto end = url.find(scheme == std::string::npos ? ':' : '/', start);
  if (const auto at = url.rfind('@', end); at != std::string::npos && at >= start) start = at + 1;
  // After it comes the name of a network interface, where capitals matter.
  const auto stop = std::min(end, url.find('%', start));
  auto out = url;
  for (auto i = start; i < stop; ++i)
    out[i] = lower(out[i]);
  return out;
}

} // namespace holder::git
