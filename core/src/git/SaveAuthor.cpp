#include "git/GitRepo.h"

#include "git/GitErrors.h"
#include "git/GitHubAccount.h"
#include "identity/Uuid.h"
#include "model/ConflictError.h"
#include "text/Segment.h"
#include "text/Unicode.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <memory>
#include <string_view>

namespace holder::git {
namespace {

using Mode = AuthorMode;
using Source = AuthorSource;
using Config = std::unique_ptr<git_config, decltype(&git_config_free)>;

constexpr auto setting = "holder.saveAuthor";
constexpr auto alias_domain = "@holder.invalid";
const CommitAuthor anonymous{"Holder", "holder@localhost"};

struct Preference {
  Mode mode = Mode::Automatic;
  std::optional<std::string> revision;
  std::optional<CommitAuthor> pinned;
  std::optional<std::string> alias;
  bool invalid = false;
};

// Read only this repository's config, never a Holder setting from a global file. Read it afresh:
// the repository's own copy can miss a change of the same length right after another on Windows.
Config local_config(git_repository* repo) {
  git_buf path = GIT_BUF_INIT;
  git_config* local = nullptr;
  int rc = git_repository_item_path(&path, repo, GIT_REPOSITORY_ITEM_CONFIG);
  if (rc == 0) rc = git_config_open_ondisk(&local, path.ptr);
  git_buf_dispose(&path);
  return {rc == 0 ? local : nullptr, git_config_free};
}

std::optional<CommitAuthor> signature(int rc, git_signature* sig) {
  std::unique_ptr<git_signature, decltype(&git_signature_free)> guard(sig, git_signature_free);
  if (rc != 0 || !sig || !text::valid_text(sig->name) || !text::valid_text(sig->email))
    return std::nullopt;
  return CommitAuthor{sig->name, sig->email};
}

std::optional<CommitAuthor> as_written(const CommitAuthor& author) {
  git_signature* sig = nullptr;
  const int rc = git_signature_now(&sig, author.name.c_str(), author.email.c_str());
  return signature(rc, sig);
}

bool usable(const CommitAuthor& author) {
  const auto clean = [](const std::string& part) {
    return !part.empty() && text::trim_whitespace(part) == part &&
           std::none_of(part.begin(), part.end(), [](unsigned char c) {
             return c < 32 || c == 127;
           });
  };
  const auto& email = author.email;
  const auto at = email.find('@');
  return clean(author.name) && clean(email) && at != std::string::npos && at > 0 &&
         at + 1 < email.size() && at == email.rfind('@') && email.find(' ') == std::string::npos &&
         !text::equal_ignoring_case(email, anonymous.email) && as_written(author) == author;
}

bool valid_alias(const std::string& email) {
  const auto id = std::string_view(email).substr(0, email.find('@'));
  return email.ends_with(alias_domain) && email.find('@') == email.rfind('@') &&
         identity::is_valid_uuid(id) && id[14] == '4';
}

Preference invalid_preference() {
  Preference pref;
  pref.invalid = true;
  pref.mode = Mode::Anonymous;
  return pref;
}

Preference parse_preference(std::string_view value) {
  const auto invalid = invalid_preference();
  try {
    const auto json = nlohmann::json::parse(value);
    if (json.at("version") != 1) return invalid;
    Preference pref;
    // A backup can arrive before Home. This temporary default carries no choice
    // to publish and may yield to the owner's real setting later.
    if (json.at("revision").is_null() && json.at("mode") == "anonymous") {
      pref.mode = Mode::Anonymous;
      return pref;
    }
    pref.revision = json.at("revision").get<std::string>();
    if (!identity::is_valid_uuid(*pref.revision)) return invalid;
    if (json.contains("alias")) {
      pref.alias = json.at("alias").get<std::string>();
      if (!valid_alias(*pref.alias)) return invalid;
    }
    const auto& mode = json.at("mode");
    if (mode == "automatic")
      pref.mode = Mode::Automatic;
    else if (mode == "anonymous")
      pref.mode = Mode::Anonymous;
    else if (mode == "pseudonym" && pref.alias)
      pref.mode = Mode::Pseudonym;
    else if (mode == "git" || mode == "github" || mode == "custom") {
      pref.mode = mode == "git" ? Mode::Git : mode == "github" ? Mode::Github : Mode::Custom;
      pref.pinned = CommitAuthor{json.at("name"), json.at("email")};
      if (!usable(*pref.pinned)) return invalid;
    } else
      return invalid;
    return pref;
  } catch (const nlohmann::json::exception&) {
    return invalid;
  }
}

Preference read_preference(git_config* local) {
  const auto invalid = invalid_preference();
  if (!local) return invalid;
  git_config_entry* entry = nullptr;
  const auto rc = git_config_get_entry(&entry, local, setting);
  if (rc == GIT_ENOTFOUND) return {};
  std::unique_ptr<git_config_entry, decltype(&git_config_entry_free)> guard(
      entry,
      git_config_entry_free
  );
  if (rc || !entry || !entry->value || entry->include_depth) return invalid;
  return parse_preference(entry->value);
}

// Keep a pinned pair even when it can't be used on this device. Never copy
// unrelated configuration or the account that automatic would pick here.
std::string encode_preference(const Preference& pref) {
  if (!pref.revision) return R"({"version":1,"mode":"anonymous","revision":null})";
  nlohmann::json json = {{"version", 1}, {"revision", *pref.revision}};
  switch (pref.mode) {
  case Mode::Automatic:
    json["mode"] = "automatic";
    break;
  case Mode::Anonymous:
    json["mode"] = "anonymous";
    break;
  case Mode::Pseudonym:
    json["mode"] = "pseudonym";
    break;
  case Mode::Custom:
  case Mode::Git:
  case Mode::Github:
    json["mode"] = pref.mode == Mode::Custom ? "custom" : pref.mode == Mode::Git ? "git" : "github";
    json["name"] = pref.pinned->name;
    json["email"] = pref.pinned->email;
    break;
  }
  if (pref.alias) json["alias"] = *pref.alias;
  return json.dump();
}

std::optional<CommitAuthor> account(git_repository* repo, bool github_only) {
  git_remote* origin = nullptr;
  const auto rc = git_remote_lookup(&origin, repo, "origin");
  if (rc != 0 && rc != GIT_ENOTFOUND) return std::nullopt;
  std::unique_ptr<git_remote, decltype(&git_remote_free)> guard(origin, git_remote_free);
  const auto* url = origin ? git_remote_url(origin) : nullptr;
  const std::string remote = url ? url : "";
  if (github_only && origin) {
    // A separate push URL can send history elsewhere even with a GitHub fetch URL.
    const auto* push = git_remote_pushurl(origin);
    if (!github_repository(remote) || (push && !github_repository(push))) return std::nullopt;
  }
  auto author = commit_author_for(remote);
  if (!author) return std::nullopt;
  if (github_only) {
    if (!author->email.ends_with("@users.noreply.github.com") || !usable(*author))
      return std::nullopt;
    return author;
  }
  // Preserve automatic credit: prefer Git's user.name with the account's address,
  // even if no user.email was configured. Git can reject an unwritable name.
  git_config* config = nullptr;
  if (git_repository_config(&config, repo) == 0) {
    git_buf name = GIT_BUF_INIT;
    const bool found = git_config_get_string_buf(&name, config, "user.name") == 0;
    git_config_free(config);
    const std::string own = found ? std::string(name.ptr, name.size) : "";
    git_buf_dispose(&name);
    if (found) {
      if (const auto combined = as_written({own, author->email})) return combined;
    }
  }
  return as_written(*author);
}

SaveAuthor resolve(git_repository* repo, const Preference& pref) {
  auto result = [&](Source source, const CommitAuthor& author = anonymous) {
    return SaveAuthor{pref.mode, source, author, pref.revision};
  };
  if (pref.invalid) return result(Source::Invalid);
  switch (pref.mode) {
  case Mode::Anonymous:
    return result(Source::Anonymous);
  case Mode::Pseudonym:
    return result(Source::Pseudonym, {"Contributor", *pref.alias});
  case Mode::Custom:
    return result(Source::Custom, *pref.pinned);
  case Mode::Github: {
    const auto user = account(repo, true);
    if (!user || (pref.pinned && user != pref.pinned)) return result(Source::Unavailable);
    return result(Source::Github, *user);
  }
  case Mode::Automatic:
    if (const auto user = account(repo, false)) return result(Source::Host, *user);
    [[fallthrough]];
  case Mode::Git: {
    git_signature* sig = nullptr;
    const int rc = git_signature_default(&sig, repo);
    const auto user = signature(rc, sig);
    if (pref.mode == Mode::Automatic)
      return user ? result(Source::Git, *user) : result(Source::Anonymous);
    if (!user || !usable(*user) || (pref.pinned && user != pref.pinned))
      return result(Source::Unavailable);
    return result(Source::Git, *user);
  }
  }
  throw std::logic_error("unknown author mode");
}

// A lock on a Git configuration file, given up unless it is committed.
class ConfigLock {
 public:
  explicit ConfigLock(git_config* config) {
    if (int rc = git_config_lock(&transaction_, config))
      throw git_err("lock Git configuration", rc);
  }
  // Before 1.8, libgit2 frees the caller's config when a lock is given up without a commit. With
  // nothing set, a commit leaves the file's text as it was.
  ~ConfigLock() {
    if (!committed_) git_transaction_commit(transaction_);
    git_transaction_free(transaction_);
  }
  ConfigLock(const ConfigLock&) = delete;
  ConfigLock& operator=(const ConfigLock&) = delete;

  void save(git_config* local, const Preference& pref) {
    if (int rc = git_config_set_string(local, setting, encode_preference(pref).c_str()))
      throw git_err("write Git author preference", rc);
    committed_ = true;
    if (int rc = git_transaction_commit(transaction_))
      throw git_err("save Git author preference", rc);
  }

 private:
  git_transaction* transaction_ = nullptr;
  bool committed_ = false;
};

} // namespace

SaveAuthor GitRepo::save_author(std::optional<AuthorMode> preview) const {
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  auto pref = read_preference(local_config(repo).get());
  if (preview) {
    if (*preview == Mode::Custom) throw std::invalid_argument("provide a custom name and email");
    pref.mode = *preview;
    pref.invalid = false;
    pref.pinned.reset();
    if (*preview == Mode::Pseudonym && !pref.alias) pref.alias = identity::uuid_v4() + alias_domain;
  }
  return resolve(repo, pref);
}

SaveAuthor GitRepo::set_save_author(const AuthorChoice& choice) {
  require_unlocked();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  auto local = local_config(repo);
  if (!local) throw std::runtime_error("local Git configuration unavailable");
  ConfigLock lock(local.get());
  // Read again, as another program may have saved a choice just before the lock.
  auto pref = read_preference(local_config(repo).get());
  if (pref.revision != choice.expected_revision)
    throw model::ConflictError("Git author preference changed. Preview again.");
  pref.invalid = false;
  pref.mode = choice.mode;
  pref.pinned.reset();
  pref.revision = identity::uuid_v4();
  switch (pref.mode) {
  case Mode::Automatic:
  case Mode::Anonymous:
    break;
  case Mode::Pseudonym:
    if (!valid_alias(choice.author.email) || (pref.alias && pref.alias != choice.author.email))
      throw std::invalid_argument("use this project's pseudonym preview");
    pref.alias = choice.author.email;
    break;
  case Mode::Custom:
  case Mode::Git:
  case Mode::Github:
    if (!usable(choice.author)) throw std::invalid_argument("provide a valid Git name and email");
    pref.pinned = choice.author;
    break;
  }
  const auto next = resolve(repo, pref);
  if (next.source == Source::Unavailable || next.author != choice.author)
    throw model::ConflictError("Git credit changed or is unavailable. Preview again.");
  lock.save(local.get(), pref);
  return next;
}

std::optional<SaveAuthorSetting> GitRepo::save_author_setting() const {
  ensure_open();
  const auto pref = read_preference(local_config(reinterpret_cast<git_repository*>(repo_)).get());
  if (!pref.revision) return std::nullopt;
  return SaveAuthorSetting{*pref.revision, encode_preference(pref)};
}

void GitRepo::inherit_save_author(const std::string& value) {
  require_unlocked();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  auto local = local_config(repo);
  if (!local) throw std::runtime_error("local Git configuration unavailable");
  ConfigLock lock(local.get());
  const auto current = read_preference(local_config(repo).get());
  if (current.revision || current.invalid) return;
  // A missing, damaged or newer Home setting cannot authorise naming someone.
  const auto pref = parse_preference(value);
  if (!pref.revision && current.mode == Mode::Anonymous) return;
  lock.save(local.get(), pref);
}

} // namespace holder::git
