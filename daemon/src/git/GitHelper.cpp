#include "git/GitHelper.h"

#include "git/GitRepo.h"
#include "git/RemoteGit.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "model/GitLockedError.h"
#include "platform/Signal.h"

#include <git2.h>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace holder::git {
namespace {

using json = nlohmann::json;

// The Holder that started this.
class Parent {
 public:
  Parent()
      : reader_([this] {
          read();
        }) {}

  // Waits until Holder has the result, which it shows by closing the input.
  ~Parent() {
    {
      const std::lock_guard lock(mutex_);
      finished_ = true;
    }
    reader_.join();
  }
  Parent(const Parent&) = delete;
  Parent& operator=(const Parent&) = delete;

  json next() {
    std::unique_lock lock(mutex_);
    arrived_.wait(lock, [this] {
      return !lines_.empty();
    });
    const auto line = std::move(lines_.front());
    lines_.pop_front();
    return json::parse(line);
  }

  void tell(const json& message) {
    // libgit2 passes on what a server says, which needn't be UTF-8.
    std::cout << message.dump(-1, ' ', false, json::error_handler_t::replace) << std::endl;
  }

  json ask(json question) {
    tell(question);
    return next();
  }

 private:
  void read() {
    std::string line;
    while (std::getline(std::cin, line)) {
      const std::lock_guard lock(mutex_);
      lines_.push_back(std::move(line));
      arrived_.notify_one();
    }
    const std::lock_guard lock(mutex_);
    // Holder has gone, so nobody wants the rest of this.
    if (!finished_) std::_Exit(1);
  }

  std::mutex mutex_;
  std::condition_variable arrived_;
  std::deque<std::string> lines_;
  bool finished_ = false;
  std::thread reader_;
};

// Signs in with what Holder's own provider answers, then with this person's SSH keys, which this
// process can use as well as Holder can.
class ParentCredentials final : public GitCredentialProvider {
 public:
  explicit ParentCredentials(Parent& parent)
      : parent_(parent) {}

  void begin_operation() override {
    parent_.ask({{"ask", "begin"}});
    keys_.begin_operation();
  }

  std::optional<std::string> signed_in_url(const std::string& url) override {
    const auto answer = parent_.ask({{"ask", "signed_in_url"}, {"url", url}});
    if (!answer.contains("url")) return std::nullopt;
    return answer["url"].get<std::string>();
  }

  bool acquire(
      git_credential** out,
      const char* url,
      const char* username_from_url,
      unsigned int allowed_types
  ) override {
    if ((allowed_types & GIT_CREDENTIAL_USERPASS_PLAINTEXT) != 0U) {
      const auto answer = parent_.ask(
          {{"ask", "password"},
           {"url", url ? url : ""},
           {"username", username_from_url ? username_from_url : ""}}
      );
      if (answer.contains("password"))
        return git_credential_userpass_plaintext_new(
                   out,
                   answer["username"].get<std::string>().c_str(),
                   answer["password"].get<std::string>().c_str()
               ) == 0;
    }
    return keys_.acquire(out, url, username_from_url, allowed_types);
  }

 private:
  Parent& parent_;
  SshAgentAndFileCredentialProvider keys_;
};

json run(const json& request, Parent& parent) {
  auto last_report = std::chrono::steady_clock::time_point{};
  const RemoteAccess access{
      std::make_shared<ParentCredentials>(parent),
      [&] {
        const auto now = std::chrono::steady_clock::now();
        if (now - last_report < kGitHelperReports) return;
        last_report = now;
        parent.tell({{"progress", true}});
      },
  };
  const auto git = in_process_remote_git();
  const auto operation = request.at("operation").get<std::string>();
  if (operation == "probe") {
    const auto probed = git->probe(request.at("url").get<std::string>(), access);
    json answer{
        {"status", static_cast<int>(probed.status)},
        {"remote_has_head", probed.remote_has_head},
        {"message", probed.error_message}
    };
    if (probed.server)
      answer["server"] = {
          {"host", probed.server->host},
          {"port", probed.server->port},
          {"key", probed.server->key}
      };
    return answer;
  }

  RemoteTransfer transfer{
      .git_directory = request.at("git_directory").get<std::string>(),
      .remote = request.at("remote").get<std::string>(),
      .expected_url = std::nullopt,
      .access = access,
      .refspecs = {},
  };
  for (const auto& refspec : request.value("refspecs", std::vector<std::vector<unsigned char>>{}))
    transfer.refspecs.emplace_back(refspec.begin(), refspec.end());
  if (request.contains("expected_url"))
    transfer.expected_url = request["expected_url"].get<std::string>();
  if (request.contains("most_bytes"))
    transfer.most_bytes = request["most_bytes"].get<std::size_t>();
  if (operation == "list") {
    auto names = json::array();
    for (const auto& name : git->list(transfer, request.at("prefix").get<std::string>()))
      names.push_back(std::vector<unsigned char>(name.begin(), name.end()));
    return {{"names", std::move(names)}};
  }
  if (operation == "fetch") {
    const auto branch = git->fetch(transfer);
    return branch ? json{{"branch", *branch}} : json::object();
  }
  const auto pushed = git->push(transfer, request.at("branch").get<std::string>());
  return {
      {"status", static_cast<int>(pushed.status)},
      {"local_head_commit", pushed.local_head_commit},
      {"message", pushed.error_message}
  };
}

json failure(const char* kind, const std::string& message) {
  return {{"error", kind}, {"message", message}};
}

} // namespace

int run_git_helper() {
  // Whoever stops Holder may signal this as well. Holder decides when this ends.
  std::signal(SIGINT, SIG_IGN);
  std::signal(SIGTERM, SIG_IGN);
  // As in Holder: a server that hangs up is an error to report, not the end of this.
  holder::core::survive_broken_pipes();
  // The output is for Holder, not for a log.
  spdlog::set_level(spdlog::level::off);
  set_git_stall_limit(kGitStallLimit);

  Parent parent;
  try {
    const auto request = parent.next();
    if (request.at("version") != CARD_SERVER_VERSION) {
      parent.tell(failure("other", "Holder was updated while it was running. Restart it to sync."));
      return 0;
    }
    parent.tell({{"result", run(request, parent)}});
  } catch (const RemoteChangedError& error) {
    parent.tell(failure("remote_changed", error.what()));
  } catch (const TransferTooBigError& error) {
    parent.tell(failure("too_big", error.what()));
  } catch (const holder::model::GitLockedError& error) {
    // Holder's own error adds these words around the detail again.
    const std::string words = holder::model::GitLockedError("").what();
    const std::string message = error.what();
    parent.tell(failure("locked", message.substr(words.size() - 1, message.size() - words.size())));
  } catch (const std::exception& error) {
    parent.tell(failure("other", error.what()));
  }
  return 0;
}

} // namespace holder::git
