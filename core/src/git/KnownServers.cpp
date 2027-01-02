#include "git/KnownServers.h"

#include "git/GitErrors.h"
#include "message/SshPublicKey.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "text/Ascii.h"

#include <git2.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <mutex>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace holder::git {
namespace {

namespace fs = std::filesystem;

std::string lowered(std::string text) {
  std::ranges::transform(text, text.begin(), [](unsigned char c) {
    return static_cast<char>(holder::text::ascii::to_lower(c));
  });
  return text;
}

std::string name_in_file(const ServerKey& server) {
  const auto host = lowered(server.host);
  return server.port == 22 ? host : "[" + host + "]:" + std::to_string(server.port);
}

std::vector<unsigned char> decoded(const std::string& base64) {
  std::vector<unsigned char> out(base64.size());
  const int size = EVP_DecodeBlock(
      out.data(),
      reinterpret_cast<const unsigned char*>(base64.data()),
      static_cast<int>(base64.size())
  );
  if (size < 0) return {};
  const auto padding = std::ranges::count(base64, '=');
  out.resize(static_cast<std::size_t>(std::max<std::ptrdiff_t>(0, size - padding)));
  return out;
}

// ssh can keep names as |1|salt|hash, so that the file doesn't list where someone connects.
bool is_hash_of(const std::string& hashed, const std::string& name) {
  const auto middle = hashed.find('|', 3);
  if (middle == std::string::npos) return false;
  const auto salt = decoded(hashed.substr(3, middle - 3));
  const auto expected = decoded(hashed.substr(middle + 1));
  std::array<unsigned char, EVP_MAX_MD_SIZE> hash{};
  unsigned int size = 0;
  if (salt.empty() || HMAC(
                          EVP_sha1(),
                          salt.data(),
                          static_cast<int>(salt.size()),
                          reinterpret_cast<const unsigned char*>(name.data()),
                          name.size(),
                          hash.data(),
                          &size
                      ) == nullptr)
    return false;
  return std::ranges::equal(expected, std::span(hash.data(), size));
}

// The end of a line from KeysToAskFor.
constexpr std::string_view kOnlyAskedFor = " holder-only-asks-for-this";

struct Line {
  std::string names;
  std::string key;

  bool names_server(const std::string& name) const {
    std::istringstream each(names);
    for (std::string one; std::getline(each, one, ',');)
      if (one.starts_with("|1|") ? is_hash_of(one, name) : lowered(one) == name) return true;
    return false;
  }
};

// Nothing for a comment, or a line with a marker such as @revoked, which libgit2 doesn't use.
std::optional<Line> parse(const std::string& text) {
  if (text.ends_with(kOnlyAskedFor)) return std::nullopt;
  std::istringstream words(text);
  std::string names;
  std::string type;
  std::string key;
  if (!(words >> names >> type >> key) || names.starts_with('#') || names.starts_with('@'))
    return std::nullopt;
  return Line{names, type + " " + key};
}

// As ssh matches a name in the file: * is any text, and ? any one character.
bool matches(std::string_view pattern, std::string_view name) {
  std::size_t p = 0;
  std::size_t n = 0;
  // Where the last * was, and what it has to start again from.
  auto star = std::string_view::npos;
  std::size_t from = 0;
  while (n < name.size()) {
    if (p < pattern.size() && pattern[p] == '*') {
      star = p++;
      from = n;
    } else if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == name[n])) {
      ++p;
      ++n;
    } else if (star != std::string_view::npos) {
      p = star + 1;
      n = ++from;
    } else {
      return false;
    }
  }
  return pattern.find_first_not_of('*', p) == std::string_view::npos;
}

// Whether a line says anything about the server, even in a way libgit2 doesn't use: a marker, such
// as @revoked, or a pattern.
bool mentions(const std::string& text, const ServerKey& server) {
  if (text.ends_with(kOnlyAskedFor)) return false;
  std::istringstream words(text);
  std::string names;
  if (!(words >> names) || names.starts_with('#')) return false;
  std::vector<std::string> wanted{name_in_file(server)};
  if (names.starts_with('@')) {
    if (!(words >> names)) return false;
    // ssh also uses these for the same host on another port.
    wanted.push_back(lowered(server.host));
  }
  std::istringstream each(names);
  for (std::string one; std::getline(each, one, ',');) {
    if (one.starts_with('!')) one.erase(0, 1);
    for (const auto& name : wanted)
      if (one.starts_with("|1|") ? is_hash_of(one, name) : matches(lowered(one), name)) return true;
  }
  return false;
}

std::vector<std::string> lines_of(const fs::path& file) {
  std::error_code ec;
  if (!fs::exists(file, ec)) return {};
  std::istringstream text(holder::core::RealFs().read_file(file));
  std::vector<std::string> out;
  for (std::string line; std::getline(text, line);)
    out.push_back(std::move(line));
  return out;
}

bool is_host(const std::string& host) {
  return !host.empty() && std::ranges::all_of(host, [](unsigned char c) {
    return holder::text::ascii::is_letter_or_digit(c) ||
           std::string_view(".-_:%").find(static_cast<char>(c)) != std::string_view::npos;
  });
}

void require_valid(const ServerKey& server) {
  const auto space = server.key.find(' ');
  if (!is_host(server.host)) throw std::invalid_argument("not a server's name");
  if (server.port < 1 || server.port > 65535) throw std::invalid_argument("not a port");
  if (space == std::string::npos || !holder::message::is_complete_ssh_key(
                                        std::string_view(server.key).substr(0, space),
                                        std::string_view(server.key).substr(space + 1)
                                    ))
    throw std::invalid_argument("not a server's key");
}

// The file without the server's keys, or without only [key].
std::string without(
    const fs::path& file,
    const std::string& name,
    const std::optional<std::string>& key
) {
  std::string kept;
  for (const auto& text : lines_of(file)) {
    const auto line = parse(text);
    if (line && line->names_server(name) && (!key || line->key == *key)) {
      // Its other names keep their key.
      std::string others;
      std::istringstream each(line->names);
      for (std::string one; std::getline(each, one, ',');)
        if (!(one.starts_with("|1|") ? is_hash_of(one, name) : lowered(one) == name))
          others += (others.empty() ? "" : ",") + one;
      if (!others.empty()) kept += others + " " + line->key + "\n";
      continue;
    }
    kept += text + "\n";
  }
  return kept;
}

// The lines of every KeysToAskFor there is now. one_change_at_a_time() guards it.
std::multiset<std::string>& being_asked_for() {
  static std::multiset<std::string> lines;
  return lines;
}

// Only what a crash left: another connection may need the others just now.
void forget_asked_for(const fs::path& file) {
  std::string kept;
  bool found = false;
  for (const auto& line : lines_of(file)) {
    if (line.ends_with(kOnlyAskedFor) && !being_asked_for().contains(line))
      found = true;
    else
      kept += line + "\n";
  }
  if (found) holder::core::RealFs().write_file(file, kept);
}

// Adds whole lines to [file], and makes it if it isn't there.
void add_lines(const fs::path& file, std::string added) {
  std::error_code ec;
  if (fs::exists(file, ec)) {
    // Added to, not written again: on a computer it's the person's own file.
    const auto before = holder::core::RealFs().read_file(file);
    if (!before.empty() && !before.ends_with('\n')) added.insert(0, "\n");
    std::ofstream out(file, std::ios::binary | std::ios::app);
    out << added;
    if (!out.flush()) throw std::runtime_error("can't add to the list of known servers");
    return;
  }
  // As ssh makes it.
  if (fs::create_directories(file.parent_path()))
    fs::permissions(file.parent_path(), fs::perms::owner_all);
  holder::core::RealFs().write_file(file, added);
}

// Two changes at once would lose each other's servers.
std::mutex& one_change_at_a_time() {
  static std::mutex mutex;
  return mutex;
}

} // namespace

fs::path known_servers_file() {
  // Without it, libgit2 doesn't know the folder yet.
  git_libgit2_init();
  git_buf home = GIT_BUF_INIT;
  const int rc = git_libgit2_opts(GIT_OPT_GET_HOMEDIR, &home);
  const std::string folder = rc == 0 && home.ptr != nullptr ? home.ptr : "";
  git_buf_dispose(&home);
  git_libgit2_shutdown();
  if (rc != 0) throw git_err("finding Git's home folder failed", rc);
    // It can be a list, of which SSH uses the first.
#ifdef _WIN32
  constexpr char separator = ';';
#else
  constexpr char separator = ':';
#endif
  const auto first = folder.substr(0, folder.find(separator));
  return path_from_utf8(first) / ".ssh" / "known_hosts";
}

bool known_by_another_key(const fs::path& file, const ServerKey& server) {
  const auto name = name_in_file(server);
  bool another = false;
  for (const auto& text : lines_of(file)) {
    const auto line = parse(text);
    if (!line || !line->names_server(name)) continue;
    if (line->key == server.key) return false;
    another = true;
  }
  return another;
}

bool known_by_this_key(const fs::path& file, const ServerKey& server) {
  const auto name = name_in_file(server);
  return std::ranges::any_of(lines_of(file), [&](const std::string& text) {
    const auto line = parse(text);
    return line && line->names_server(name) && line->key == server.key;
  });
}

std::set<std::string> known_kinds(const fs::path& file, const std::string& host, int port) {
  const auto name = name_in_file({host, port, ""});
  std::set<std::string> kinds;
  for (const auto& text : lines_of(file)) {
    const auto line = parse(text);
    if (line && line->names_server(name)) kinds.insert(line->key.substr(0, line->key.find(' ')));
  }
  return kinds;
}

void trust_server(const fs::path& file, const ServerKey& server) {
  require_valid(server);
  const std::scoped_lock lock(one_change_at_a_time());
  const auto name = name_in_file(server);
  const auto kept = without(file, name, std::nullopt);
  fs::create_directories(file.parent_path());
  holder::core::RealFs().write_file(file, kept + name + " " + server.key + "\n");
}

std::vector<std::string> known_keys(const fs::path& file, const std::string& host, int port) {
  const auto name = name_in_file({host, port, ""});
  std::vector<std::string> keys;
  for (const auto& text : lines_of(file))
    if (auto line = parse(text); line && line->names_server(name))
      keys.push_back(std::move(line->key));
  std::ranges::sort(keys);
  const auto repeated = std::ranges::unique(keys);
  keys.erase(repeated.begin(), repeated.end());
  return keys;
}

void trust_new_server(
    const fs::path& file,
    const std::string& host,
    int port,
    const std::vector<std::string>& keys
) {
  std::string added;
  for (const auto& key : keys) {
    const ServerKey server{host, port, key};
    require_valid(server);
    added += name_in_file(server) + " " + key + "\n";
  }
  const std::scoped_lock lock(one_change_at_a_time());
  if (added.empty() || std::ranges::any_of(lines_of(file), [&](const std::string& line) {
        return mentions(line, {host, port, ""});
      }))
    return;
  add_lines(file, std::move(added));
}

KeysToAskFor::KeysToAskFor(
    fs::path file,
    const std::string& own_name,
    const std::string& name,
    int port,
    const std::vector<std::string>& keys
)
    : file_(std::move(file)) {
  std::string added;
  for (const auto& key : keys) {
    require_valid({name, port, key});
    // ssh takes capitals for the same, so it's told that this isn't for the server's own name.
    const auto for_port = "]:" + std::to_string(port);
    lines_.push_back(
        "[" + name + for_port + ",![" + own_name + for_port + " " + key + std::string(kOnlyAskedFor)
    );
    added += lines_.back() + "\n";
  }
  const std::scoped_lock lock(one_change_at_a_time());
  forget_asked_for(file_);
  add_lines(file_, std::move(added));
  being_asked_for().insert(lines_.begin(), lines_.end());
}

KeysToAskFor::~KeysToAskFor() {
  {
    const std::scoped_lock lock(one_change_at_a_time());
    auto& all = being_asked_for();
    for (const auto& line : lines_)
      if (const auto one = all.find(line); one != all.end()) all.erase(one);
  }
  forget_keys_to_ask_for(file_);
}

void forget_keys_to_ask_for(const fs::path& file) {
  const std::scoped_lock lock(one_change_at_a_time());
  try {
    forget_asked_for(file);
  } catch (const std::exception& error) {
    spdlog::warn("Couldn't clean the list of known servers: {}", error.what());
  }
}

void forget_server_key(const fs::path& file, const ServerKey& server) {
  require_valid(server);
  const std::scoped_lock lock(one_change_at_a_time());
  if (known_by_this_key(file, server))
    holder::core::RealFs().write_file(file, without(file, name_in_file(server), server.key));
}

} // namespace holder::git
