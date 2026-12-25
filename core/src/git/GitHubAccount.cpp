#include "git/GitHubAccount.h"

#include "message/HolderMessage.h"

#include <git2.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <exception>
#include <string_view>
#include <utility>

namespace holder::git {
namespace {

constexpr std::string_view kGitHub = "https://github.com/";

// Schemes and host names are ASCII and ignore case.
std::string lower(std::string_view name) {
  std::string out(name);
  std::ranges::transform(out, out.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return out;
}

class GitHubCredentials final : public GitCredentialProvider {
 public:
  GitHubCredentials(
      std::shared_ptr<GitHubAccount> account,
      std::shared_ptr<GitCredentialProvider> others
  )
      : account_(std::move(account)),
        others_(std::move(others)) {}

  void begin_operation() override {
    token_.clear();
    others_->begin_operation();
  }

  std::optional<std::string> signed_in_url(const std::string& url) override {
    const auto repository = github_repository(url);
    if (!repository) return std::nullopt;
    try {
      token_ = account_->access_token().value_or("");
    } catch (const std::exception& error) {
      spdlog::warn("couldn't use the GitHub sign-in to sync: {}", error.what());
      return std::nullopt;
    }
    if (token_.empty()) return std::nullopt;
    return std::string(kGitHub) + *repository + ".git";
  }

  bool acquire(
      git_credential** out,
      const char* url,
      const char* username_from_url,
      unsigned int allowed_types
  ) override {
    if (!token_.empty() && (allowed_types & GIT_CREDENTIAL_USERPASS_PLAINTEXT) != 0U &&
        std::string_view(url ? url : "").starts_with(kGitHub)) {
      // Offered once: GitHub asking again means that it refused it.
      const auto token = std::exchange(token_, {});
      return git_credential_userpass_plaintext_new(out, "x-access-token", token.c_str()) == 0;
    }
    return others_->acquire(out, url, username_from_url, allowed_types);
  }

 private:
  std::shared_ptr<GitHubAccount> account_;
  std::shared_ptr<GitCredentialProvider> others_;
  std::string token_;
};

} // namespace

std::optional<std::string> github_repository(const std::string& remote_url) {
  // Git's forms: scheme://[user@]host[:port]/path, and [user@]host:path for SSH.
  std::string_view rest = remote_url;
  std::string scheme;
  char path_after = ':';
  if (const auto end = rest.find("://"); end != std::string_view::npos) {
    scheme = lower(rest.substr(0, end));
    rest.remove_prefix(end + 3);
    path_after = '/';
  }
  const auto end = rest.find(path_after);
  if (end == std::string_view::npos) return std::nullopt;
  auto host = rest.substr(0, end);
  if (host.find('/') != std::string_view::npos)
    return std::nullopt; // a path that happens to have a colon
  rest.remove_prefix(end + 1);
  if (const auto user = host.rfind('@'); user != std::string_view::npos)
    host.remove_prefix(user + 1);
  const auto name = lower(host);
  const bool on_github = scheme.empty()    ? name == "github.com"
                         : scheme == "ssh" ? name == "github.com" || name == "github.com:22" ||
                                                 name == "ssh.github.com:443"
                                           : scheme == "https" &&
                                                 (name == "github.com" || name == "github.com:443");
  if (!on_github) return std::nullopt;
  if (rest.ends_with('/')) rest.remove_suffix(1);
  if (rest.ends_with(".git")) rest.remove_suffix(4);
  std::string repository(rest);
  if (!message::is_repository(repository)) return std::nullopt;
  return repository;
}

std::shared_ptr<GitCredentialProvider> github_credentials(
    std::shared_ptr<GitHubAccount> account,
    std::shared_ptr<GitCredentialProvider> others
) {
  return std::make_shared<GitHubCredentials>(std::move(account), std::move(others));
}

std::optional<CommitAuthor> github_author(GitHubAccount& account, const std::string& remote_url) {
  if (!remote_url.empty() && !github_repository(remote_url)) return std::nullopt;
  const auto signed_in = account.login();
  if (!signed_in) return std::nullopt;
  return CommitAuthor{
      signed_in->login,
      std::to_string(signed_in->id) + "+" + signed_in->login + "@users.noreply.github.com",
  };
}

} // namespace holder::git
