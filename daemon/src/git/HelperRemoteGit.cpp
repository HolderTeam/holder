#include "git/HelperRemoteGit.h"

#include "git/GitHelper.h"
#include "model/GitLockedError.h"
#include "platform/DetachedProcess.h"

#include <boost/asio.hpp>
#include <boost/process/v2/process.hpp>
#include <boost/process/v2/stdio.hpp>
#ifdef _WIN32
#include <boost/process/v2/windows/creation_flags.hpp>
#endif
#include <git2.h>
#include <git2/sys/credential.h>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace fs = std::filesystem;
namespace asio = boost::asio;
namespace process = boost::process::v2;

namespace holder::git {
namespace {

using json = nlohmann::json;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr auto kLookAgain = 100ms; // For closing, and for being stuck.
constexpr auto kOthersLockFor = 1s; // Far longer than Git holds a lock on a ref.

class HelperStuckError : public std::runtime_error {
 public:
  HelperStuckError()
      : std::runtime_error("The server stopped answering: timed out") {}
};

fs::path program_to_start(const fs::path& chosen) {
  if (!chosen.empty()) return chosen;
#ifdef _WIN32
  std::wstring buffer(32768, L'\0');
  buffer.resize(GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size())));
  return buffer;
#else
  const auto path = holder::platform::current_executable_path();
#ifdef __linux__
  // An update has replaced the file, but this still names the one that's running.
  std::error_code ec;
  if (!fs::exists(path, ec)) return "/proc/self/exe";
#endif
  return path;
#endif
}

// A helper that was ended leaves what libgit2 would have cleared up: locks on the refs it was
// updating, which would stop every later transfer, and the part of a pack it had received.
class Leftovers {
 public:
  Leftovers(const std::string& git_directory, const std::string& remote)
      : git_directory_(std::u8string(git_directory.begin(), git_directory.end())),
        shared_(shared_directory(git_directory, git_directory_)),
        remote_(remote),
        before_(find()) {}

  // Only what appeared during the operation, and isn't in use by another program.
  void clear() const {
    auto left = find();
    std::erase_if(left, [&](const auto& file) {
      return before_.contains(file.first);
    });
    if (left.empty()) return;
    std::this_thread::sleep_for(kOthersLockFor);
    for (const auto& [path, seen] : left) {
      std::error_code ec;
      if (fs::last_write_time(path, ec) != seen || ec) continue;
      fs::remove(path, ec);
      if (!ec)
        spdlog::info("Cleared what a stopped Git transfer left: {}", path.filename().string());
    }
  }

 private:
  // A linked worktree keeps its refs and packs with the main one's.
  static fs::path shared_directory(const std::string& git_directory, const fs::path& otherwise) {
    git_repository* repo = nullptr;
    if (git_repository_open(&repo, git_directory.c_str()) != 0) return otherwise;
    const std::string shared = git_repository_commondir(repo);
    git_repository_free(repo);
    return std::u8string(shared.begin(), shared.end());
  }

  std::map<fs::path, fs::file_time_type> find() const {
    std::map<fs::path, fs::file_time_type> found;
    const auto add = [&](const fs::path& path) {
      std::error_code ec;
      const auto time = fs::last_write_time(path, ec);
      if (!ec) found.emplace(path, time);
    };
    std::error_code ec;
    for (const auto& refs : {shared_ / "refs" / "remotes" / remote_, shared_ / "refs" / "tags"}) {
      ec.clear();
      for (fs::recursive_directory_iterator it(refs, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == ".lock") add(it->path());
      }
    }
    add(git_directory_ / "FETCH_HEAD.lock");
    ec.clear();
    for (fs::directory_iterator it(shared_ / "objects" / "pack", ec), end; !ec && it != end;
         it.increment(ec)) {
      if (it->path().filename().string().starts_with("pack_git2_")) add(it->path());
    }
    return found;
  }

  fs::path git_directory_;
  fs::path shared_;
  std::string remote_;
  std::map<fs::path, fs::file_time_type> before_;
};

// A running helper. It has ended by the time this has gone.
class Helper {
 public:
  // Throws when it can't be started.
  explicit Helper(const fs::path& program)
      : input_(io_),
        output_(io_),
        process_(
            io_.get_executor(),
            process::filesystem::path(program.native()),
            {kGitHelperArgument},
            process::process_stdio{input_, output_, nullptr}
#ifdef _WIN32
            ,
            process::windows::process_creation_flags<CREATE_NO_WINDOW>{}
#endif
        ) {
  }
  ~Helper() {
    boost::system::error_code ec;
    process_.terminate(ec);
    process_.wait(ec);
    input_.close(ec);
    output_.close(ec);
    // A read still waiting ends now, while what it uses is here.
    io_.restart();
    io_.run();
  }
  Helper(const Helper&) = delete;
  Helper& operator=(const Helper&) = delete;

  void tell(const json& message) {
    boost::system::error_code ec;
    asio::write(input_, asio::buffer(message.dump() + "\n"), ec);
    if (ec) throw stopped(); // LCOV_EXCL_LINE - the read notices first, unless they race.
  }

  // The next message, or nothing yet after waiting for a moment.
  std::optional<json> next() {
    if (!reading_) {
      reading_ = true;
      asio::async_read_until(
          output_,
          asio::dynamic_buffer(received_),
          '\n',
          [this](const boost::system::error_code& ec, std::size_t size) {
            reading_ = false;
            error_ = ec;
            line_ = size;
          }
      );
    }
    io_.restart();
    io_.run_for(kLookAgain);
    if (reading_) return std::nullopt;
    if (error_) throw stopped();
    const auto line = received_.substr(0, line_);
    received_.erase(0, line_);
    auto message = json::parse(line, nullptr, false);
    if (!message.is_object()) throw stopped();
    return message;
  }

  // Lets the helper end by itself, now that it has answered.
  void finish() {
    boost::system::error_code ec;
    input_.close(ec);
    const auto until = Clock::now() + 5s;
    while (process_.running(ec) && !ec && Clock::now() < until)
      std::this_thread::sleep_for(1ms);
  }

 private:
  static std::runtime_error stopped() {
    return std::runtime_error("Git stopped unexpectedly while syncing.");
  }

  asio::io_context io_;
  asio::writable_pipe input_;
  asio::readable_pipe output_;
  process::process process_;
  std::string received_;
  boost::system::error_code error_;
  std::size_t line_ = 0;
  bool reading_ = false;
};

// What Holder's own credentials say to the helper's question.
json answer(const json& question, GitCredentialProvider* credentials) {
  json reply = json::object();
  if (credentials == nullptr) return reply;
  const auto ask = question.at("ask").get<std::string>();
  if (ask == "begin") {
    credentials->begin_operation();
  } else if (ask == "signed_in_url") {
    if (const auto url = credentials->signed_in_url(question.at("url").get<std::string>()))
      reply["url"] = *url;
  } else if (ask == "password") {
    git_credential* found = nullptr;
    const auto url = question.at("url").get<std::string>();
    const auto username = question.at("username").get<std::string>();
    if (credentials->acquire(
            &found,
            url.c_str(),
            username.empty() ? nullptr : username.c_str(),
            GIT_CREDENTIAL_USERPASS_PLAINTEXT
        ) &&
        found != nullptr) {
      if (found->credtype == GIT_CREDENTIAL_USERPASS_PLAINTEXT) {
        const auto& login = *reinterpret_cast<const git_credential_userpass_plaintext*>(found);
        reply["username"] = login.username;
        reply["password"] = login.password;
      }
      git_credential_free(found);
    }
  }
  return reply;
}

class HelperRemoteGit final : public RemoteGit {
 public:
  explicit HelperRemoteGit(GitHelperSettings settings)
      : settings_(std::move(settings)) {}

  std::optional<std::string> fetch(const RemoteTransfer& transfer) override {
    const auto result = run_transfer(request("fetch", transfer), transfer);
    if (!result.contains("branch")) return std::nullopt;
    return result["branch"].get<std::string>();
  }

  std::vector<std::string> list(const RemoteTransfer& transfer, const std::string& prefix)
      override {
    auto asked = request("list", transfer);
    asked["prefix"] = prefix;
    std::vector<std::string> names;
    for (const auto& name :
         run(asked, transfer.access).at("names").get<std::vector<std::vector<unsigned char>>>())
      names.emplace_back(name.begin(), name.end());
    return names;
  }

  PushResult push(const RemoteTransfer& transfer, const std::string& branch) override {
    auto asked = request("push", transfer);
    asked["branch"] = branch;
    PushResult pushed;
    try {
      const auto result = run_transfer(asked, transfer);
      pushed.status = static_cast<PushStatus>(result.at("status").get<int>());
      pushed.local_head_commit = result.at("local_head_commit").get<std::string>();
      pushed.error_message = result.at("message").get<std::string>();
    } catch (const HelperStuckError& stuck) {
      pushed.status = PushStatus::NetworkError;
      pushed.error_message = stuck.what();
    }
    return pushed;
  }

  RemoteProbeResult probe(const std::string& url, const RemoteAccess& access) override {
    try {
      const auto result = run({{"operation", "probe"}, {"url", url}}, access);
      RemoteProbeResult probed{
          static_cast<RemoteProbeStatus>(result.at("status").get<int>()),
          result.at("remote_has_head").get<bool>(),
          result.at("message").get<std::string>()
      };
      if (const auto shown = result.find("server"); shown != result.end())
        probed.server = ServerKey{
            shown->at("host").get<std::string>(),
            shown->at("port").get<int>(),
            shown->at("key").get<std::string>()
        };
      return probed;
    } catch (const HelperStuckError& stuck) {
      return {RemoteProbeStatus::NetworkError, false, stuck.what()};
    } catch (const std::exception& error) {
      return {RemoteProbeStatus::UnknownError, false, error.what()};
    }
  }

 private:
  static json request(const char* operation, const RemoteTransfer& transfer) {
    json asked{
        {"operation", operation},
        {"git_directory", transfer.git_directory},
        {"remote", transfer.remote}
    };
    if (transfer.expected_url) asked["expected_url"] = *transfer.expected_url;
    if (transfer.most_bytes) asked["most_bytes"] = *transfer.most_bytes;
    // As bytes: Git allows names that aren't UTF-8, which JSON has no text for.
    for (const auto& refspec : transfer.refspecs)
      asked["refspecs"].push_back(std::vector<unsigned char>(refspec.begin(), refspec.end()));
    return asked;
  }

  json run_transfer(const json& asked, const RemoteTransfer& transfer) const {
    const Leftovers leftovers(transfer.git_directory, transfer.remote);
    try {
      return run(asked, transfer.access);
    } catch (...) {
      leftovers.clear();
      throw;
    }
  }

  json run(json asked, const RemoteAccess& access) const {
    if (out_of_time()) throw TransferStoppedError();
    asked["version"] = CARD_SERVER_VERSION;
    Helper helper(program_to_start(settings_.program));
    helper.tell(asked);
    auto heard = Clock::now();
    while (true) {
      const auto message = helper.next();
      const bool stop = out_of_time();
      if (!message) {
        if (stop) throw TransferStoppedError();
        if (Clock::now() - heard >= settings_.stuck_after) throw HelperStuckError();
        continue;
      }
      if (message->contains("result")) {
        helper.finish();
        return message->at("result");
      }
      if (message->contains("error")) {
        helper.finish();
        rethrow(*message);
      }
      if (message->contains("ask")) {
        helper.tell(answer(*message, access.credentials.get()));
      } else if (access.on_progress) {
        access.on_progress();
      }
      // Now, not when it arrived: signing in may have waited for the service.
      heard = Clock::now();
    }
  }

  // Whether Holder has been closing for longer than the grace, which all operations share: one
  // for each of many projects would add up.
  bool out_of_time() const {
    if (!settings_.stopping()) return false;
    const std::lock_guard lock(closing_mutex_);
    if (!closing_since_) closing_since_ = Clock::now();
    return Clock::now() - *closing_since_ >= settings_.closing_grace;
  }

  [[noreturn]] static void rethrow(const json& failure) {
    const auto kind = failure.at("error").get<std::string>();
    const auto message = failure.at("message").get<std::string>();
    if (kind == "remote_changed") throw RemoteChangedError();
    if (kind == "too_big") throw TransferTooBigError();
    if (kind == "locked") throw holder::model::GitLockedError(message);
    throw std::runtime_error(message);
  }

  GitHelperSettings settings_;
  mutable std::mutex closing_mutex_;
  mutable std::optional<Clock::time_point> closing_since_;
};

} // namespace

std::shared_ptr<RemoteGit> helper_remote_git(GitHelperSettings settings) {
  return std::make_shared<HelperRemoteGit>(std::move(settings));
}

} // namespace holder::git
