#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "home/DeviceMessages.h"

#include "core_test_helpers.h"
#include "git/GitRepo.h"
#include "home/AddDevice.h"

#include <git2.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <random>
#include <thread>

#ifndef _WIN32
#include <arpa/inet.h>
#include <csignal>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
using holder::git::GitRepo;
using holder::git::RefMessages;
using holder::home::DeviceInvitation;
using holder::home::DeviceJoining;
using holder::home::DeviceMessages;
using Kind = DeviceMessages::Kind;

namespace {

constexpr long long kNow = 1'000'000;

// Home's repository on a server, which already has a card.
struct Server {
  fs::path root = holder::test::make_temp_dir();
  std::string address = (root / "server").string();
  GitRepo repo;
  int folders = 0;

  Server() {
    git_repository* made = nullptr;
    REQUIRE(git_repository_init(&made, (root / "server").generic_string().c_str(), 1) == 0);
    git_repository_free(made);
    repo.open_or_init(root / "home");
    repo.write_file("card.md", "one");
    repo.stage_path("card.md");
    repo.commit("Add card");
    repo.set_remote("origin", address);
    REQUIRE(repo.push_branch("origin", "main", false).status == holder::git::PushStatus::Pushed);
  }

  fs::path folder() { return root / ("messages" + std::to_string(++folders)); }
  DeviceMessages messages(const std::string& id) { return {folder(), address, id, {}}; }

  // As somebody else who can write to Home's repository.
  void push(std::vector<std::string> refspecs) {
    const auto pushed = holder::git::in_process_remote_git()->push(
        {.git_directory = (root / "home" / ".git").generic_string(),
         .remote = "origin",
         .access = {},
         .refspecs = std::move(refspecs)},
        ""
    );
    REQUIRE(pushed.status == holder::git::PushStatus::Pushed);
  }

  std::vector<std::string> refs(const fs::path& where) const {
    git_repository* opened = nullptr;
    REQUIRE(git_repository_open(&opened, where.generic_string().c_str()) == 0);
    git_strarray names{};
    REQUIRE(git_reference_list(&names, opened) == 0);
    std::vector<std::string> out(names.strings, names.strings + names.count);
    git_strarray_dispose(&names);
    git_repository_free(opened);
    return out;
  }
  std::vector<std::string> asked(const std::string& id) {
    std::vector<std::string> out;
    for (auto& [request, value] : messages(id).asked())
      out.push_back(std::move(request));
    std::ranges::sort(out);
    return out;
  }
  bool has_messages() const {
    return std::ranges::any_of(refs(root / "server"), [](const std::string& ref) {
      return ref.starts_with("refs/holder/");
    });
  }
};

} // namespace

TEST_CASE("Two devices exchange Home's key through its repository", "[home][add-device]") {
  Server server;
  DeviceInvitation laptop({"https://git.example.com/alice/home.git", {}}, kNow);
  DeviceJoining phone(laptop.code());
  auto from_laptop = server.messages(laptop.id());
  auto from_phone = server.messages(phone.id());
  CHECK(from_laptop.asked().empty());

  const auto request = phone.request("Alice's Pixel");
  from_phone.ask(request, kNow);
  from_phone.ask(request, kNow + 1); // As when the first try seemed to fail.
  CHECK_FALSE(from_phone.answers_to(request).answer);

  auto asked = from_laptop.asked();
  REQUIRE(asked.size() == 1);
  CHECK(asked[0].request == request);
  CHECK_FALSE(asked[0].value);
  std::string answer;
  REQUIRE(laptop.receive_request(request, answer, kNow) == DeviceInvitation::Request::Answered);
  from_laptop.send(request, Kind::Answer, answer, kNow);
  const auto value = phone.receive_answer(from_phone.answers_to(request).answer.value());
  REQUIRE(value);
  from_phone.send(request, Kind::Value, *value, kNow);
  asked = from_laptop.asked();
  REQUIRE(asked.size() == 1);
  REQUIRE(
      laptop.receive_value(asked[0].value.value(), kNow) == DeviceInvitation::Request::Answered
  );
  CHECK_FALSE(from_phone.answers_to(request).home);

  std::string opens_home;
  REQUIRE(
      laptop.confirm(phone.number(), "what opens Home", opens_home, kNow) ==
      DeviceInvitation::Typed::Right
  );
  from_laptop.send(request, Kind::Home, opens_home, kNow);
  CHECK(phone.receive_home(from_phone.answers_to(request).home.value()) == "what opens Home");

  // Another device that syncs Home meanwhile gets none of it.
  server.repo.fetch_remote("origin", server.address);
  CHECK(std::ranges::none_of(server.refs(server.root / "home"), [](const std::string& ref) {
    return ref.starts_with("refs/holder/");
  }));
  CHECK(server.has_messages());
  from_phone.remove();
  CHECK_FALSE(server.has_messages());
  from_laptop.remove(); // The other side may do it as well.
  CHECK(from_laptop.asked().empty());
  CHECK(server.refs(server.root / "server") == std::vector<std::string>{"refs/heads/main"});
}

TEST_CASE("Every device that asks is seen", "[home][add-device]") {
  Server server;
  auto laptop = server.messages("x");
  auto one = server.messages("x");
  auto two = server.messages("x");
  one.ask("first", kNow);
  two.ask("second", kNow);
  server.messages("y").ask("for another code", kNow);
  CHECK(server.asked("x") == std::vector<std::string>{"first", "second"});

  // Each gets its own answer.
  laptop.send("first", Kind::Answer, "for the first", kNow);
  CHECK(one.answers_to("first").answer == "for the first");
  CHECK_FALSE(two.answers_to("second").answer);
  laptop.remove();
  CHECK(server.asked("y").size() == 1);
}

TEST_CASE("What somebody else leaves there is passed over, and removed", "[home][add-device]") {
  Server server;
  auto laptop = server.messages("x");
  server.messages("x").ask("a request", kNow);
  RefMessages other(server.folder(), server.address, "refs/holder/join/x", {});
  other.send("junk", "not a request", kNow);
  other.send("0123/request", "in the wrong place", kNow);
  // A project's own commit, and one with too much in it.
  server.repo.write_file("message", std::string(RefMessages::kLongest + 1, 'x'));
  server.repo.stage_path("message");
  server.repo.commit("Too long");
  server.push({"refs/remotes/origin/main:refs/holder/join/x/card"});
  server.push({"HEAD:refs/holder/join/x/long"});
  CHECK_THROWS_AS(
      other.send("long", std::string(RefMessages::kLongest + 1, 'x'), kNow),
      std::invalid_argument
  );

  CHECK(server.asked("x") == std::vector<std::string>{"a request"});
  laptop.remove();
  CHECK_FALSE(server.has_messages());
}

TEST_CASE("Names that differ only in case are kept apart", "[home][add-device]") {
  Server server;
  auto messages = server.messages("x");
  messages.ask("a request", kNow);
  // Written as a server lists them, since a Mac's disk couldn't have both as files.
  const auto refs = server.refs(server.root / "server");
  const auto request = std::ranges::find_if(refs, [](const std::string& ref) {
    return ref.starts_with("refs/holder/");
  });
  REQUIRE(request != refs.end());
  const std::string prefix = "refs/holder/join/x/";
  auto place = request->substr(prefix.size());
  place.resize(place.find('/'));
  std::ranges::transform(place, place.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });
  const auto commit = server.repo.head_oid().value();
  const auto bare = server.root / "server";
  std::string sent;
  std::ifstream(bare / *request) >> sent;
  // The request too: as a file, it would keep this server from removing the other on a Mac.
  fs::remove_all(bare / "refs" / "holder");
  std::ofstream(bare / "packed-refs", std::ios::binary)
      << commit << " " << prefix << place << (GENERATE(true, false) ? "/request" : "") << "\n"
      << sent << " " << *request << "\n";

  CHECK(server.asked("x") == std::vector<std::string>{"a request"});
  messages.remove();
  CHECK_FALSE(server.has_messages());
}

TEST_CASE("Old exchanges are cleared, and none in use", "[home][add-device]") {
  Server server;
  server.messages("old").ask("from yesterday", kNow - 86'400);
  server.messages("wrong").ask("from a wrong clock", kNow + 86'400);
  server.messages("new").ask("from now", kNow - 60);
  DeviceMessages::remove_old(server.folder(), server.address, {}, kNow);
  CHECK(server.asked("old").empty());
  CHECK(server.asked("wrong").empty());
  CHECK(server.asked("new").size() == 1);
}

TEST_CASE("Nothing left on purpose stops the next exchange", "[home][add-device]") {
  Server server;
  SECTION("something where the exchanges should be") {
    server.push({"HEAD:refs/holder/join"});
    CHECK_THROWS(server.messages("x").ask("a request", kNow));
    DeviceMessages::remove_old(server.folder(), server.address, {}, kNow);
  }
  SECTION("what isn't a message, beside something of somebody else's") {
    server.push(
        {"HEAD:refs/holder/join/x/card", "HEAD:refs/holder/join/x/it's", "HEAD:refs/holder/other"}
    );
    DeviceMessages::remove_old(server.folder(), server.address, {}, kNow);
    CHECK(
        server.refs(server.root / "server") ==
        std::vector<std::string>{"refs/heads/main", "refs/holder/other"}
    );
  }
  SECTION("more than is read at once") {
    std::vector<std::string> many;
    for (int i = 0; i < 1100; ++i)
      many.push_back("HEAD:refs/holder/join/x/" + std::to_string(i));
    server.push(many);
    CHECK_THROWS_AS(server.asked("x"), std::runtime_error);
    if (GENERATE(true, false))
      server.messages("x").remove();
    else
      DeviceMessages::remove_old(server.folder(), server.address, {}, kNow);
    CHECK_FALSE(server.has_messages());
  }
  SECTION("more than is brought at once, which can't be made smaller to send") {
    std::string noise(RefMessages::kMostBytes + 1024 * 1024, '\0');
    std::mt19937 random; // NOLINT(cert-msc32-c,cert-msc51-cpp)
    std::ranges::generate(noise, [&] {
      return static_cast<char>(random());
    });
    server.repo.write_file("message", noise);
    server.repo.stage_path("message");
    server.repo.commit("Noise");
    server.push({"HEAD:refs/holder/join/x/noise"});
    CHECK_THROWS_AS(server.asked("x"), holder::git::TransferTooBigError);
    if (GENERATE(true, false))
      server.messages("x").remove();
    else
      DeviceMessages::remove_old(server.folder(), server.address, {}, kNow);
    CHECK_FALSE(server.has_messages());
  }
  SECTION("what takes little to send and much memory to unpack") {
    // Alike, so that Git sends one of them as its few differences from the other.
    for (const std::size_t more : {1, 2}) {
      server.repo.write_file("message", std::string(2 * RefMessages::kMostBytes + more, 'x'));
      server.repo.stage_path("message");
      server.repo.commit("Much of the same");
      server.push({"HEAD:refs/holder/join/x/" + std::to_string(more)});
    }
    CHECK_THROWS_AS(server.asked("x"), holder::git::TransferTooBigError);
    if (GENERATE(true, false))
      server.messages("x").remove();
    else
      DeviceMessages::remove_old(server.folder(), server.address, {}, kNow);
    CHECK_FALSE(server.has_messages());
  }
  auto messages = server.messages("x");
  messages.ask("a request", kNow);
  CHECK(server.asked("x").size() == 1);
}

TEST_CASE("Messages say when they couldn't be sent, and leave no folder", "[home][add-device]") {
  Server server;
  const auto folder = server.folder();
  {
    DeviceMessages messages(folder, server.address, "x", {});
    CHECK(fs::exists(folder));
    CHECK_THROWS_AS(DeviceMessages(folder, server.address, "x", {}), std::invalid_argument);
    messages.ask("a request", kNow);
  }
  CHECK_FALSE(fs::exists(folder));
  {
    // The server can't have a message where it has a folder of them.
    RefMessages messages(folder, server.address, "refs/holder/join", {});
    CHECK_THROWS_AS(messages.send("x", "in the way", kNow), std::runtime_error);
    messages.remove({"never/there"});
  }
  DeviceMessages nowhere(folder, (server.root / "nowhere").string(), "x", {});
  CHECK_THROWS_AS(nowhere.ask("a request", kNow), std::runtime_error);
  CHECK_THROWS_AS(nowhere.asked(), std::runtime_error);
}

namespace {

// The first [failures] fetches fail with [error].
class FailingFetches : public holder::git::RemoteGit {
 public:
  int failures = 0;
  std::function<void()> before_fetch;
  std::string error;
  // How many commits the repository that pushed last had.
  int commits_at_push = -1;

  std::optional<std::string> fetch(const holder::git::RemoteTransfer& transfer) override {
    if (before_fetch) before_fetch();
    if (failures-- > 0) throw std::runtime_error(error);
    return git_->fetch(transfer);
  }
  std::vector<std::string> list(
      const holder::git::RemoteTransfer& transfer,
      const std::string& prefix
  ) override {
    return git_->list(transfer, prefix);
  }
  holder::git::PushResult push(
      const holder::git::RemoteTransfer& transfer,
      const std::string& branch
  ) override {
    commits_at_push = commits_in(transfer.git_directory);
    return git_->push(transfer, branch);
  }
  holder::git::RemoteProbeResult probe(
      const std::string& url,
      const holder::git::RemoteAccess& access
  ) override {
    return git_->probe(url, access);
  }

 private:
  static int commits_in(const std::string& git_directory) {
    git_odb* objects = nullptr;
    REQUIRE(
        git_odb_open(&objects, (fs::path(git_directory) / "objects").generic_string().c_str()) == 0
    );
    std::pair<git_odb*, int> found{objects, 0};
    git_odb_foreach(
        objects,
        [](const git_oid* id, void* data) {
          auto& [from, count] = *static_cast<std::pair<git_odb*, int>*>(data);
          std::size_t size = 0;
          git_object_t type{};
          if (git_odb_read_header(&size, &type, from, id) == 0 && type == GIT_OBJECT_COMMIT)
            ++count;
          return 0;
        },
        &found
    );
    git_odb_free(objects);
    return found.second;
  }

  std::shared_ptr<holder::git::RemoteGit> git_ = holder::git::in_process_remote_git();
};

} // namespace

TEST_CASE("A message removed while others are read doesn't stop it", "[home][add-device]") {
  Server server;
  const auto git = std::make_shared<FailingFetches>();
  const holder::git::RemoteGitScope scope(git);
  RefMessages messages(server.folder(), server.address, "refs/holder/join/x", {});
  messages.send("one", "text", kNow);
  // What libgit2 said when that happened.
  git->error = "git_remote_fetch failed (rc=-1): reference 'refs/holder/join/x/two' not found";
  git->failures = 2;
  CHECK(messages.read().at("one").text == "text");
  git->failures = 3;
  CHECK_THROWS(messages.read());
  // Without a network, once is enough.
  git->error = "failed to connect to git.example.com: timed out";
  git->failures = 1;
  CHECK_THROWS(messages.read());
}

TEST_CASE("Messages are removed without loading them", "[home][add-device]") {
  Server server;
  const auto git = std::make_shared<FailingFetches>();
  const holder::git::RemoteGitScope scope(git);
  // libgit2 loads a commit it has when it removes what leads to it, even one of a gigabyte.
  auto messages = server.messages("x");
  messages.ask("a request", kNow);
  CHECK(git->commits_at_push == 1);
  if (GENERATE(true, false)) {
    REQUIRE(messages.asked().size() == 1);
    messages.remove();
  } else {
    DeviceMessages::remove_old(server.folder(), server.address, {}, kNow + 86400);
  }
  CHECK(git->commits_at_push == 0);
  CHECK_FALSE(server.has_messages());
}

TEST_CASE(
    "Names that would be too long for Windows go before anything is read",
    "[home][add-device]"
) {
  Server server;
  server.messages("a-code-has-22-letters_").ask("a request", kNow);
  // Not longer, as on Windows this server's folder couldn't have them.
  server.push({
      "HEAD:refs/holder/join/x/" + std::string(100, 'x'),
      "HEAD:refs/holder/" + std::string(100, 'y'),
  });
  const auto git = std::make_shared<FailingFetches>();
  const holder::git::RemoteGitScope scope(git);
  int fetches = 0;
  git->before_fetch = [&] {
    ++fetches;
    for (const auto& ref : server.refs(server.root / "server"))
      CHECK_FALSE(ref.starts_with("refs/holder/join/x/"));
  };
  DeviceMessages::remove_old(server.folder(), server.address, {}, kNow);
  CHECK(fetches == 1);
  CHECK(server.asked("a-code-has-22-letters_").size() == 1);
  // Somebody else's.
  CHECK(server.refs(server.root / "server").size() == 3);
}

TEST_CASE("Messages can be removed while another device looks", "[home][add-device]") {
  Server server;
  constexpr int kMany = 100;
  std::vector<std::string> add, remove;
  for (int i = 0; i < kMany; ++i) {
    const auto ref = "refs/holder/join/x/" + std::to_string(i);
    add.push_back("HEAD:" + ref);
    remove.push_back(":" + ref);
  }
  std::string error;
  std::atomic<bool> done = false;
  std::thread looks([&] {
    holder::git::RefMessages all(server.folder(), server.address, "refs/holder", {});
    try {
      while (!done)
        all.names();
    } catch (const std::exception& e) {
      error = e.what();
    }
  });
  {
    // Also if a push fails. Not std::jthread, which a Mac's library doesn't have for this yet.
    struct Ends {
      std::thread& thread;
      std::atomic<bool>& done;
      ~Ends() {
        done = true;
        thread.join();
      }
    } const ends{looks, done};
    for (int i = 0; i < 10; ++i) {
      server.push(add);
      server.push(remove);
    }
  }
  CHECK(error == "");
}

#ifndef _WIN32
namespace {

// Serves a folder over Git's own protocol. From a folder, libgit2 packs everything itself.
class GitDaemon {
 public:
  explicit GitDaemon(const fs::path& folder) {
    const int found = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof(at);
    REQUIRE(bind(found, reinterpret_cast<sockaddr*>(&at), size) == 0);
    REQUIRE(getsockname(found, reinterpret_cast<sockaddr*>(&at), &size) == 0);
    close(found);
    const auto port = std::to_string(ntohs(at.sin_port));
    address = "git://127.0.0.1:" + port + "/server";
    const auto listen = "--port=" + port;
    const auto base = "--base-path=" + folder.string();
    child_ = fork();
    REQUIRE(child_ >= 0);
    if (child_ == 0) {
      setpgid(0, 0);
      execlp(
          "git",
          "git",
          "daemon",
          "--reuseaddr",
          "--listen=127.0.0.1",
          listen.c_str(),
          "--export-all",
          "--enable=receive-pack",
          base.c_str(),
          folder.c_str(),
          nullptr
      );
      _exit(127);
    }
    for (int i = 0; i < 100 && !runs; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      if (waitpid(child_, nullptr, WNOHANG) == child_) {
        child_ = -1;
        return;
      }
      const int tried = socket(AF_INET, SOCK_STREAM, 0);
      runs = connect(tried, reinterpret_cast<sockaddr*>(&at), size) == 0;
      close(tried);
    }
  }
  ~GitDaemon() {
    if (child_ < 0) return;
    kill(-child_, SIGTERM);
    waitpid(child_, nullptr, 0);
  }
  GitDaemon(const GitDaemon&) = delete;
  GitDaemon& operator=(const GitDaemon&) = delete;

  std::string address;
  bool runs = false;

 private:
  pid_t child_ = -1;
};

} // namespace

TEST_CASE("A small message that is much work to unpack is refused", "[home][add-device]") {
  Server server;
  const auto repack = "git -C '" + (server.root / "server").string() + "' repack -adfq";
  if (std::system((repack + " >/dev/null 2>&1").c_str()) != 0) SKIP("needs git");
  const GitDaemon daemon(server.root);
  if (!daemon.runs) SKIP("needs git daemon");
  server.address = daemon.address;
  for (int i = 0; i < 20; ++i)
    server.messages("y").ask(std::string(20'000, 'x') + std::to_string(i), kNow);
  CHECK(server.asked("y").size() == 20);

  SECTION("each piece of it") {
    // Alike, so that one is sent as its few differences from the other.
    for (const std::size_t more : {1, 2}) {
      server.repo.write_file("message", std::string(1024 * 1024 + more, 'x'));
      server.repo.stage_path("message");
      server.repo.commit("Much of the same");
      server.push({"HEAD:refs/holder/join/x/" + std::to_string(more)});
    }
  }
  SECTION("all of it together") {
    // Git makes them at once. A file for each took most of the time a test may have.
    const auto stream = server.root / "many";
    {
      std::ofstream out(stream, std::ios::binary);
      out << "commit refs/holder/join/x/many\ncommitter A <a@example.org> 1 +0000\ndata 0\n";
      for (std::size_t i = 0; i <= holder::git::kMostObjects; ++i) {
        const auto text = std::to_string(i);
        out << "M 100644 inline " << text << "\ndata " << text.size() << "\n" << text << "\n";
      }
      out << "done\n";
    }
    const auto import = "git -C '" + (server.root / "server").string() +
                        "' fast-import --quiet --done < '" + stream.string() + "'";
    REQUIRE(std::system(import.c_str()) == 0);
  }
  REQUIRE(std::system(repack.c_str()) == 0);
  CHECK_THROWS_AS(server.asked("x"), holder::git::TransferTooBigError);
  DeviceMessages::remove_old(server.folder(), server.address, {}, kNow);
  CHECK_FALSE(server.has_messages());
}
#endif
