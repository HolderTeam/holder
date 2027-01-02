#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "home/ShareHome.h"

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "core_test_helpers.h"
#include "git/GitRepo.h"
#include "git/KnownServers.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "home/DeviceMessages.h"
#include "home/Home.h"
#include "home/HomeDevices.h"
#include "home/UseHome.h"
#include "identity/Uuid.h"
#include "model/AccessDeniedError.h"
#include "model/ConflictError.h"
#include "platform/Fs.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <memory>

namespace fs = std::filesystem;
namespace contract = holder::contract;
using holder::home::DeviceInvitation;
using holder::home::DeviceMessages;
using holder::home::HomeInvitation;
using holder::home::HomeJoining;
using Step = HomeInvitation::Step;

namespace {

constexpr long long kNow = 1'000'000;
constexpr const char* kServerKey =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl";

const std::string kEcdsaKey =
    "ecdsa-sha2-nistp256 AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBN6x4r/bIEYkg"
    "FXM+EWuFks8F6jvWt+ivKkG2n9XepKTYOEdZwSYLlSdyiz64WxPi+NpuEM3Y5k3PzTJ40dT6mQ=";

// The network, which can be off, and an SSH server with [server_keys]. As a real one, it shows the
// first of a kind that this device knows it by, or its first one.
class Network : public holder::git::RemoteGit {
 public:
  bool off = false;
  bool cant_push = false;
  bool cant_send_home = false;
  int lost_at = 0; // The connection goes at this push, counted down to,
  bool arrives = false; // and whether the server had it by then.
  std::string refuses; // What the server says to a push.
  std::vector<std::string> server_keys{kServerKey};
  std::shared_ptr<holder::git::GitCredentialProvider> used;
  int probes = 0;
  // What probing always says, without a key.
  std::optional<holder::git::RemoteProbeStatus> says;
  // Nothing may be trusted before the server was asked.
  std::vector<std::string> known_when_probed;

  std::optional<std::string> fetch(const holder::git::RemoteTransfer& transfer) override {
    if (off) throw std::runtime_error("no network");
    return git_->fetch(transfer);
  }
  std::vector<std::string> list(
      const holder::git::RemoteTransfer& transfer,
      const std::string& prefix
  ) override {
    if (off) throw std::runtime_error("no network");
    return git_->list(transfer, prefix);
  }
  holder::git::PushResult push(
      const holder::git::RemoteTransfer& transfer,
      const std::string& branch
  ) override {
    const bool sends_home = std::ranges::any_of(transfer.refspecs, [](const std::string& refspec) {
      return refspec.ends_with("/home");
    });
    if (off || cant_push || (cant_send_home && sends_home)) throw std::runtime_error("no network");
    used = transfer.access.credentials;
    if (lost_at > 0 && --lost_at == 0) {
      if (arrives) (void)git_->push(transfer, branch);
      off = true;
      throw std::runtime_error("no network");
    }
    if (!refuses.empty()) {
      holder::git::PushResult out;
      out.error_message = refuses;
      return out;
    }
    return git_->push(transfer, branch);
  }
  holder::git::RemoteProbeResult probe(const std::string&, const holder::git::RemoteAccess&)
      override {
    ++probes;
    holder::git::RemoteProbeResult out;
    known_when_probed =
        holder::git::known_keys(holder::git::known_servers_file(), "git.example.com", 22);
    if (says) {
      out.status = *says;
      return out;
    }
    if (off) {
      out.status = holder::git::RemoteProbeStatus::NetworkError;
      return out;
    }
    const auto file = holder::git::known_servers_file();
    const auto kinds = holder::git::known_kinds(file, "git.example.com", 22);
    const auto known = std::ranges::find_if(server_keys, [&](const std::string& key) {
      return kinds.contains(key.substr(0, key.find(' ')));
    });
    out.server = holder::git::ServerKey{
        "git.example.com",
        22,
        known == server_keys.end() ? server_keys.front() : *known
    };
    if (holder::git::known_by_this_key(file, *out.server)) {
      out.status = holder::git::RemoteProbeStatus::Reachable;
      out.server.reset();
    } else {
      out.status = kinds.empty() ? holder::git::RemoteProbeStatus::UnknownServer
                                 : holder::git::RemoteProbeStatus::ServerChanged;
    }
    return out;
  }
  std::optional<std::string> key_like(const std::string&, int, const std::vector<std::string>& keys)
      override {
    for (const auto& own : server_keys)
      for (const auto& key : keys)
        if (own.substr(0, own.find(' ')) == key.substr(0, key.find(' '))) return own;
    return std::nullopt;
  }

 private:
  std::shared_ptr<holder::git::RemoteGit> git_ = holder::git::in_process_remote_git();
};

// With its own files, database and keyring.
struct Device {
  fs::path root;
  holder::platform::Db db;
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};

  template <class Body> auto use(const Body& body) {
    holder::test::EnvGuard keys("HOLDER_TEST_KEYSTORE_DIR", (root / "keys").string());
    contract::configure_git_home(root.string());
    return body();
  }

  explicit Device(const fs::path& at)
      : root(at),
        db((fs::create_directories(at / "keys"),
            holder::test::open_db_with_schema(at / "holder.db"))) {
    context.projects_root = root / "projects";
    context.registry_path = root / "projects.json";
    context.data_dir = root / "data";
    use([&] {
      return contract::ensure_home_project(context);
    });
  }

  holder::model::Project home() {
    return use([&] {
      const auto projects = holder::project::ProjectRepo(db).list();
      const auto found = std::ranges::find_if(projects, holder::home::is_home);
      REQUIRE(found != projects.end());
      return *found;
    });
  }

  void sync(const std::string& id, bool pull = true) {
    use([&] {
      const auto synced = holder::sync::run_project_sync(
          db,
          &fts,
          git,
          id,
          {.pull = pull,
           .push = true,
           .branch = "",
           .now = kNow,
           .finish_home =
               [&](const std::string& home) {
                 contract::use_project_as_home(context, home);
               }}
      );
      INFO(synced.pull.error_message.value_or("") << synced.push.error_message.value_or(""));
      REQUIRE(synced.succeeded());
    });
  }

  std::vector<holder::home::HomeDevice> devices() {
    const auto mine = home();
    return use([&] {
      return holder::home::list_home_devices(mine);
    });
  }

  fs::path known_servers() const { return root / ".ssh" / "known_hosts"; }
};

// Leads the servers' addresses to folders in [servers].
class Servers {
 public:
  explicit Servers(const fs::path& servers) {
    git_libgit2_init(); // Which would forget the path if it came later.
    fs::create_directories(servers);
    std::ofstream(servers / ".gitconfig") << "[url \"" << servers.generic_string() << "/\"]\n"
                                          << "\tinsteadOf = https://git.example.com/\n"
                                          << "\tinsteadOf = git@git.example.com:\n";
    set(servers.generic_string().c_str());
  }
  ~Servers() {
    set(nullptr);
    git_libgit2_shutdown();
  }
  Servers(const Servers&) = delete;
  Servers& operator=(const Servers&) = delete;

 private:
  static void set(const char* path) {
    git_libgit2_opts(GIT_OPT_SET_SEARCH_PATH, GIT_CONFIG_LEVEL_GLOBAL, path);
  }
};

struct World {
  fs::path root = holder::test::make_temp_dir();
  std::shared_ptr<Network> network = std::make_shared<Network>();
  holder::git::RemoteGitScope scope{network};
  Servers servers{root / "servers"};
  Device laptop{root / "laptop"};
  Device phone{root / "phone"};
  int folders = 0;

  explicit World(const std::string& prefix = "https://git.example.com/") {
    for (const auto* name : {"home.git", "garden.git"}) {
      git_repository* made = nullptr;
      REQUIRE(
          git_repository_init(&made, (root / "servers" / name).generic_string().c_str(), 1) == 0
      );
      git_repository_free(made);
    }
    const auto home = laptop.home().project_id;
    holder::project::ProjectRepo(laptop.db).update_git_remote(home, prefix + "home.git", kNow);
  }

  void sync_laptop() { laptop.sync(laptop.home().project_id, false); }

  std::unique_ptr<HomeInvitation> invite() {
    return laptop.use([&] {
      return std::make_unique<HomeInvitation>(
          laptop.db,
          laptop.git,
          holder::git::RemoteAccess{},
          root / ("messages" + std::to_string(++folders)),
          kNow
      );
    });
  }
  Step check(HomeInvitation& invitation, long long now = kNow) {
    return laptop.use([&] {
      return invitation.check(now);
    });
  }
  DeviceInvitation::Typed confirm(HomeInvitation& invitation, const std::string& number) {
    return laptop.use([&] {
      return invitation.confirm(number, kNow);
    });
  }
  void ask(HomeJoining& joining) {
    phone.use([&] {
      joining.ask({}, root / ("messages" + std::to_string(++folders)), "Alice's Pixel", kNow);
    });
  }
  std::optional<std::string> number(HomeJoining& joining) {
    return phone.use([&] {
      return joining.number();
    });
  }
  // As far as the phone showing its number, and the laptop knowing it too.
  std::string meet(HomeInvitation& invitation, HomeJoining& joining) {
    ask(joining);
    REQUIRE(check(invitation) == Step::WaitingForDevice);
    const auto shown = number(joining);
    REQUIRE(shown);
    REQUIRE(check(invitation) == Step::WaitingForNumber);
    return *shown;
  }
  std::optional<holder::model::Project> receive(HomeJoining& joining) {
    return phone.use([&] {
      return joining.receive(
          phone.db,
          phone.git,
          phone.context.projects_root,
          phone.context.registry_path,
          kNow
      );
    });
  }

  // Commits one file more to Home on the server.
  void push_as_another_device() {
    const auto copy = root / "tablet";
    git_repository* cloned = nullptr;
    REQUIRE(
        git_clone(
            &cloned,
            (root / "servers/home.git").generic_string().c_str(),
            copy.generic_string().c_str(),
            nullptr
        ) == 0
    );
    git_repository_free(cloned);
    holder::git::GitRepo git;
    git.open_or_init(copy);
    git.write_file("from-the-tablet.txt", "hello");
    git.stage_path("from-the-tablet.txt");
    git.commit("From the tablet");
    REQUIRE(git.push_branch("origin", "", false).status == holder::git::PushStatus::Pushed);
  }

  static std::string head_of(const fs::path& where) {
    git_repository* opened = nullptr;
    REQUIRE(git_repository_open(&opened, where.generic_string().c_str()) == 0);
    git_oid id{};
    const int rc = git_reference_name_to_id(&id, opened, "HEAD");
    git_repository_free(opened);
    REQUIRE(rc == 0);
    return git_oid_tostr_s(&id);
  }

  bool has_messages() const {
    git_repository* opened = nullptr;
    REQUIRE(
        git_repository_open(&opened, (root / "servers/home.git").generic_string().c_str()) == 0
    );
    git_strarray names{};
    REQUIRE(git_reference_list(&names, opened) == 0);
    const bool found =
        std::any_of(names.strings, names.strings + names.count, [](const std::string& name) {
          return name.starts_with("refs/holder/");
        });
    git_strarray_dispose(&names);
    git_repository_free(opened);
    return found;
  }
};

} // namespace

TEST_CASE("A new device joins Home and gets the person's projects", "[home][share-home]") {
  World world;
  auto& laptop = world.laptop;
  auto& phone = world.phone;
  const auto garden = laptop.use([&] {
    contract::NewProject request;
    request.name = "Garden";
    request.git_remote_url = "https://git.example.com/garden.git";
    const auto made = contract::create_project(laptop.context, request);
    contract::NewCard card;
    card.title = "Tomatoes";
    contract::create_card(laptop.context, made.project_id, card);
    return made.project_id;
  });
  laptop.sync(garden, false);
  world.sync_laptop();
  const auto home = laptop.home();

  const auto invitation = world.invite();
  CHECK(world.check(*invitation) == Step::WaitingForDevice);
  HomeJoining joining(invitation->code());
  CHECK(joining.home().address == "https://git.example.com/home.git");
  CHECK(joining.server() == "git.example.com");
  CHECK_FALSE(world.number(joining));
  CHECK_FALSE(world.receive(joining));

  world.ask(joining);
  CHECK_FALSE(world.number(joining));
  CHECK(world.check(*invitation) == Step::WaitingForDevice);
  CHECK(invitation->device_name() == "Alice's Pixel");
  // No number is shown that the laptop can't know yet.
  world.network->cant_push = true;
  CHECK_THROWS(world.number(joining));
  world.network->cant_push = false;
  CHECK(world.check(*invitation) == Step::WaitingForDevice);
  const auto number = world.number(joining);
  REQUIRE(number);
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
  CHECK(world.number(joining) == number);
  CHECK_FALSE(world.receive(joining));
  CHECK(laptop.devices().empty());

  // The network goes just as the number is typed: the device is noted, and gets the key later.
  world.network->off = true;
  CHECK_THROWS(world.confirm(*invitation, *number));
  REQUIRE(laptop.devices().size() == 1);
  CHECK(laptop.devices()[0].name == "Alice's Pixel");
  CHECK(laptop.devices()[0].added_at == kNow);
  CHECK_FALSE(laptop.devices()[0].joined_at);
  CHECK_THROWS(world.check(*invitation));
  CHECK_FALSE(invitation->is_sending());
  world.network->off = false;
  CHECK_FALSE(world.receive(joining));
  CHECK(world.check(*invitation) == Step::Sent);
  CHECK(world.check(*invitation) == Step::Sent);
  CHECK_FALSE(invitation->is_sending());

  const auto received = world.receive(joining);
  REQUIRE(received);
  CHECK(received->project_id == home.project_id);
  CHECK(received->git_remote_url == "https://git.example.com/home.git");
  CHECK_FALSE(world.has_messages());
  // Closing the code afterwards is harmless.
  laptop.use([&] {
    invitation->cancel();
  });

  phone.sync(home.project_id);
  phone.use([&] {
    return contract::use_project_as_home(phone.context, home.project_id);
  });
  CHECK(phone.home().project_id == home.project_id);
  phone.sync(garden);
  const auto cards = holder::card::CardRepo(phone.db).list_all(garden);
  CHECK(std::ranges::any_of(cards, [](const auto& card) {
    return card.title == "Tomatoes";
  }));

  // The laptop hears that it got there.
  REQUIRE(phone.devices().size() == 1);
  CHECK(phone.devices()[0].joined_at);
  phone.sync(home.project_id);
  laptop.sync(home.project_id);
  REQUIRE(laptop.devices().size() == 1);
  CHECK(laptop.devices()[0].joined_at);
}

TEST_CASE(
    "Every device lists itself in Home, and can be taken off the list",
    "[home][share-home]"
) {
  World world;
  auto& laptop = world.laptop;
  auto& phone = world.phone;
  const auto home = laptop.home();
  const auto listed = [](Device& device) {
    return device.use([&] {
      return contract::list_home_devices(device.context);
    });
  };
  const auto name = [](Device& device, const std::string& called, std::optional<std::string> key) {
    device.use([&] {
      contract::name_this_device(device.context, called, std::move(key));
    });
  };
  const auto remove = [](Device& device, const std::string& id) {
    return device.use([&] {
      return contract::remove_home_device(device.context, id);
    });
  };
  const auto latest = [](Device& device) {
    holder::git::GitRepo repo;
    repo.open_or_init(device.home().root_path);
    return repo.head_oid();
  };
  world.sync_laptop();
  laptop.sync(home.project_id);
  CHECK(listed(laptop).empty()); // Nobody has said what it's called.
  name(laptop, "alice-laptop", std::nullopt);
  laptop.sync(home.project_id);
  REQUIRE(listed(laptop).size() == 1);
  CHECK(listed(laptop)[0].name == "alice-laptop");
  CHECK(listed(laptop)[0].this_device);
  CHECK_FALSE(listed(laptop)[0].ssh_key);
  const auto before = latest(laptop);
  laptop.sync(home.project_id);
  CHECK(latest(laptop) == before); // Only once.

  // One that was added, and then says more about itself.
  const auto invitation = world.invite();
  holder::home::HomeJoining joining(invitation->code());
  world.ask(joining);
  world.check(*invitation);
  world.number(joining);
  world.check(*invitation);
  world.confirm(*invitation, *world.number(joining));
  REQUIRE(world.receive(joining));
  REQUIRE(listed(laptop).size() == 2);
  CHECK(std::ranges::count_if(listed(laptop), [](const auto& device) {
          return !device.joined_at;
        }) == 1);
  name(phone, "Alice's Pixel 9", "SHA256:abc");
  phone.sync(home.project_id);
  phone.use([&] {
    return contract::use_project_as_home(phone.context, home.project_id);
  });
  phone.sync(home.project_id);
  laptop.sync(home.project_id);
  const auto devices = listed(laptop);
  REQUIRE(devices.size() == 2);
  const auto pixel = *std::ranges::find_if(devices, [](const auto& device) {
    return !device.this_device;
  });
  CHECK(pixel.name == "Alice's Pixel 9");
  CHECK(pixel.ssh_key == "SHA256:abc");
  CHECK(pixel.joined_at);

  // Off the list, and it stays off when the phone syncs again.
  CHECK_THROWS_AS(remove(phone, pixel.device_id), contract::Conflict);
  CHECK_THROWS_AS(remove(laptop, holder::identity::uuid_v4()), contract::NotFound);
  CHECK_THROWS_AS(remove(laptop, "../device"), contract::NotFound);
  CHECK(remove(laptop, pixel.device_id).size() == 1);
  CHECK(listed(laptop).size() == 1);
  CHECK_THROWS_AS(remove(laptop, pixel.device_id), contract::NotFound);
  laptop.sync(home.project_id);
  name(phone, "Somebody's Pixel", "SHA256:abc");
  phone.sync(home.project_id);
  laptop.sync(home.project_id);
  for (auto* device : {&laptop, &phone}) {
    REQUIRE(listed(*device).size() == 1);
    CHECK(listed(*device)[0].name == "alice-laptop");
  }

  // It was a mistake.
  const auto restore = [&](const std::string& id) {
    return laptop.use([&] {
      return contract::restore_home_device(laptop.context, id);
    });
  };
  CHECK_THROWS_AS(restore(holder::identity::uuid_v4()), contract::NotFound);
  CHECK(restore(pixel.device_id).size() == 2);
  CHECK(restore(pixel.device_id).size() == 2);
  laptop.sync(home.project_id);
  phone.sync(home.project_id);
  laptop.sync(home.project_id);
  for (auto* device : {&laptop, &phone}) {
    const auto all = listed(*device);
    REQUIRE(all.size() == 2);
    CHECK(std::ranges::any_of(all, [](const auto& one) {
      return one.name == "Somebody's Pixel";
    }));
  }
}

TEST_CASE("A device taken off the list doesn't list itself again", "[home][share-home]") {
  World world;
  const auto home = world.laptop.home();
  auto& laptop = world.laptop;
  const auto id = holder::identity::uuid_v4();
  laptop.use([&] {
    holder::home::note_device_being_added(laptop.git, home, id, "Pixel", kNow);
  });
  const auto left = laptop.use([&] {
    return holder::home::list_home_devices(home);
  });
  REQUIRE(left.size() == 1);
  CHECK_FALSE(left[0].joined_at);
  laptop.use([&] {
    CHECK(holder::home::remove_home_device(laptop.git, home, id, kNow));
    CHECK_FALSE(holder::home::remove_home_device(laptop.git, home, id, kNow));
    CHECK(holder::home::list_home_devices(home).empty());
    // The device itself, with a note of who it is.
    holder::home::remember_this_device(home, id);
    holder::home::name_this_device(laptop.root, {"Pixel", ""});
    auto synced = home;
    synced.git_remote_url = "https://git.example.com/home.git";
    holder::git::GitRepo repo;
    repo.open_or_init(home.root_path);
    const auto latest = repo.head_oid();
    holder::home::list_this_device(laptop.git, synced, laptop.root, kNow + 1);
    CHECK(repo.head_oid() == latest);
    CHECK(holder::home::list_home_devices(home).empty());
  });
}

TEST_CASE("Two copies of one device don't rename each other for ever", "[home][share-home]") {
  World world;
  auto& laptop = world.laptop;
  auto home = laptop.home();
  home.git_remote_url = "https://git.example.com/home.git";
  const auto note = [&](const char* name) {
    return fs::path(home.root_path) / ".git" / name;
  };
  const auto said = note("holder-this-device-said");
  const auto list = [&](const std::string& name) {
    laptop.use([&] {
      holder::home::name_this_device(laptop.root, {name, ""});
      holder::home::list_this_device(laptop.git, home, laptop.root, kNow);
    });
    holder::git::GitRepo repo;
    repo.open_or_init(home.root_path);
    return repo.head_oid();
  };
  const auto called = [&] {
    return laptop.use([&] {
      return holder::home::list_home_devices(home).at(0).name;
    });
  };
  list("old");
  const auto old_said = holder::core::RealFs().read_file(said);
  // The new computer starts with a copy of everything, and says its own name.
  list("new");
  CHECK(called() == "new");
  const auto new_said = holder::core::RealFs().read_file(said);
  // Then they sync by turns, each with its own notes.
  const auto settled = list("new");
  holder::core::RealFs().write_file(said, old_said);
  CHECK(list("old") == settled);
  holder::core::RealFs().write_file(said, new_said);
  CHECK(list("new") == settled);
  CHECK(called() == "new");
  // One that really gets another name still says so.
  CHECK(list("newer") != settled);
  CHECK(called() == "newer");
}

TEST_CASE("Wrong numbers give a new device nothing", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  const auto number = world.meet(*invitation, joining);
  const std::string wrong = number == "000000" ? "000001" : "000000";
  CHECK(world.confirm(*invitation, "12") == DeviceInvitation::Typed::NotANumber);
  CHECK(world.confirm(*invitation, wrong) == DeviceInvitation::Typed::Wrong);
  CHECK(world.confirm(*invitation, wrong) == DeviceInvitation::Typed::Wrong);
  CHECK(world.confirm(*invitation, wrong) == DeviceInvitation::Typed::Ended);
  CHECK(world.confirm(*invitation, number) == DeviceInvitation::Typed::Ended);
  CHECK(world.check(*invitation) == Step::Ended);
  CHECK(world.laptop.devices().empty());
  CHECK_FALSE(world.receive(joining));

  CHECK(world.has_messages());
  world.laptop.use([&] {
    invitation->cancel();
  });
  CHECK_FALSE(world.has_messages());
  CHECK(invitation->code().empty());
}

TEST_CASE("A right number is good until the device can be noted", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  const auto number = world.meet(*invitation, joining);

  // Another program is using Home's repository.
  const auto lock = fs::path(world.laptop.home().root_path) / ".git" / "index.lock";
  std::ofstream(lock) << "";
  CHECK_THROWS(world.confirm(*invitation, number));
  CHECK_THROWS(world.check(*invitation));
  CHECK_FALSE(world.receive(joining));
  fs::remove(lock);
  CHECK(world.check(*invitation) == Step::Sent);
  CHECK(world.laptop.devices().size() == 1);
  CHECK(world.receive(joining));
}

TEST_CASE("A device that never got Home's key doesn't stay on the list", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  const auto number = world.meet(*invitation, joining);
  const auto stop = [&] {
    world.laptop.use([&] {
      invitation->cancel();
    });
  };

  SECTION("Home couldn't sync first") {
    world.network->cant_push = true;
    CHECK_THROWS(world.confirm(*invitation, number));
    REQUIRE(world.laptop.devices().size() == 1);
    CHECK_FALSE(invitation->is_sending());
    world.network->cant_push = false;
    stop();
    CHECK(world.laptop.devices().empty());
    CHECK_FALSE(world.receive(joining));
  }
  SECTION("the key may have got there") {
    world.network->cant_send_home = true;
    CHECK_THROWS(world.confirm(*invitation, number));
    CHECK(invitation->is_sending());
    world.network->cant_send_home = false;
    stop();
    CHECK(world.laptop.devices().size() == 1);
  }
}

TEST_CASE("Two devices with the same code both get nothing", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  HomeJoining stranger(invitation->code());
  const auto number = world.meet(*invitation, joining);
  world.ask(stranger);
  CHECK(world.check(*invitation) == Step::Ended);
  CHECK(invitation->reason() == DeviceInvitation::Reason::TwoDevices);
  CHECK(world.confirm(*invitation, number) == DeviceInvitation::Typed::Ended);
  CHECK(world.laptop.devices().empty());
}

TEST_CASE("Other devices list a new one before it has Home's key", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  const auto number = world.meet(*invitation, joining);
  // A tablet changed Home meanwhile, so the laptop has to pull before it can push.
  world.push_as_another_device();
  const auto on_server = [&] {
    return World::head_of(world.root / "servers/home.git");
  };
  const auto before = on_server();
  world.network->cant_send_home = true;
  CHECK_THROWS(world.confirm(*invitation, number));
  CHECK(on_server() != before);
  CHECK(on_server() == World::head_of(world.laptop.home().root_path));
  CHECK(world.laptop.devices().size() == 1);
  CHECK_FALSE(world.receive(joining));
  world.network->cant_send_home = false;
  CHECK(world.check(*invitation) == Step::Sent);
  CHECK(world.receive(joining));
}

TEST_CASE("Only a Home that has synced can be shared", "[home][share-home]") {
  World world;
  CHECK_THROWS_AS(world.invite(), holder::model::ConflictError);
  world.sync_laptop();
  CHECK_NOTHROW(world.invite());
  world.network->off = true;
  CHECK_THROWS(world.invite());
  world.network->off = false;
  holder::project::ProjectRepo(world.laptop.db)
      .update_git_remote(world.laptop.home().project_id, "http://git.example.com/home.git", kNow);
  CHECK_THROWS_AS(world.invite(), holder::model::ConflictError);
}

TEST_CASE("A new device trusts Home's SSH server by the code", "[home][share-home]") {
  World world("git@git.example.com:");
  world.laptop.use([&] {
    holder::git::trust_server(world.laptop.known_servers(), {"git.example.com", 22, kServerKey});
  });
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  CHECK(joining.home().server_keys == std::vector<std::string>{kServerKey});
  const auto known = [&] {
    return holder::git::known_keys(world.phone.known_servers(), "git.example.com", 22);
  };
  const std::string other =
      "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAABAgMEBQYHCAkKCwwNDg8QERITFBUWFxgZGhscHR4f";

  SECTION("the one the other device knows") {
    world.ask(joining);
    CHECK(known() == std::vector<std::string>{kServerKey});
    CHECK(world.network->known_when_probed.empty());
    CHECK(world.check(*invitation) == Step::WaitingForDevice);
    CHECK(world.number(joining));
  }
  SECTION("another one") {
    world.network->server_keys = {other};
    CHECK_THROWS_AS(world.ask(joining), holder::model::ConflictError);
    CHECK(known().empty());
    CHECK(world.check(*invitation) == Step::WaitingForDevice);
  }
  SECTION("another kind of key, which the other device can't vouch for") {
    world.network->server_keys = {kEcdsaKey};
    CHECK_THROWS_AS(world.ask(joining), holder::model::ConflictError);
    CHECK(known().empty());
  }
  SECTION("it shows this device another kind of key first") {
    world.network->server_keys = {kEcdsaKey, kServerKey};
    world.ask(joining);
    CHECK(known() == std::vector<std::string>{kServerKey});
    CHECK(world.check(*invitation) == Step::WaitingForDevice);
  }
  SECTION("another server's, behind another kind of key") {
    world.network->server_keys = {kEcdsaKey, other};
    CHECK_THROWS_AS(world.ask(joining), holder::model::ConflictError);
    CHECK(known().empty());
  }
  SECTION("not when it never showed a key, whatever went wrong") {
    world.network->says = holder::git::RemoteProbeStatus::AuthFailed;
    world.ask(joining);
    CHECK(known().empty());
  }
  SECTION("nothing is trusted while the server can't be reached") {
    world.network->off = true;
    CHECK_THROWS(world.ask(joining));
    CHECK(known().empty());
    world.network->off = false;
    world.ask(joining);
    CHECK(known() == std::vector<std::string>{kServerKey});
    CHECK(world.check(*invitation) == Step::WaitingForDevice);
  }
  SECTION("a server this device has a key for keeps it") {
    world.phone.use([&] {
      holder::git::trust_server(world.phone.known_servers(), {"git.example.com", 22, other});
    });
    world.ask(joining);
    CHECK(world.network->probes == 0);
    CHECK(known() == std::vector{other});
  }
}

TEST_CASE("The server has to let a new device in first", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  // What Forgejo 11 and libgit2 say, and GitLab and GitHub.
  const auto [said, means] = GENERATE(table<std::string, std::string>({
      {"Failed to authenticate SSH session: Username/PublicKey combination invalid", "know"},
      {"Forgejo: User: 2:bob with Key: 2:phone is not authorized to write to alice/home.", "change"
      },
      {"Forgejo: Deploy Key: 3:ro is not authorized to write to alice/home.", "change"},
      {"ERROR: This deploy key does not have write access to this project.", "change"},
      {"ERROR: Permission to alice/home.git denied to bob.", "change"},
      {"ERROR: The key you are authenticating with has been marked as read only.", "change"},
      {"Forgejo: Cannot find repository alice/home", "no such repository"},
      {"Forgejo: Push to create is not enabled for users.", "no such repository"},
  }));
  INFO(said);
  world.network->refuses = said;
  CHECK_THROWS_MATCHES(
      world.ask(joining),
      holder::model::AccessDeniedError,
      Catch::Matchers::MessageMatches(Catch::Matchers::ContainsSubstring(means))
  );
  world.network->refuses = "failed to connect to git.example.com: Connection refused";
  CHECK_THROWS_WITH(world.ask(joining), Catch::Matchers::ContainsSubstring("Connection refused"));
  // The person let it in, and the same code goes on.
  world.network->refuses.clear();
  world.ask(joining);
  CHECK(world.check(*invitation) == Step::WaitingForDevice);
  world.meet(*invitation, joining);
}

TEST_CASE("No code brings a key for GitHub", "[home][share-home]") {
  World world;
  for (const std::string address :
       {"git@github.com:alice/home.git", "ssh://git@ssh.github.com:443/alice/home.git"}) {
    HomeJoining joining(DeviceInvitation({address, {kServerKey}}, kNow).code());
    world.network->off = true; // It would go to the real one.
    CHECK_THROWS(world.ask(joining));
    CHECK(world.network->probes == 0);
    CHECK_FALSE(fs::exists(world.phone.known_servers()));
  }
}

TEST_CASE("Only an RSA key goes in the code if the server has no other", "[home][share-home]") {
  World world("git@git.example.com:");
  const std::string rsa =
      "ssh-rsa AAAAB3NzaC1yc2EAAAADAQABAAABAQCk3tEp1nMRaeysrsCTATpW7RSyXxJ3R/c2Zp9dXh9mkfAq8"
      "xavGO1QzD9OYrkoKrQOE/JX79J+dsvQmfgJEHVUneOpR3AkGs24+jKdZ5+bOjKDVRqvGVLEkOvNOw9soH7s6g"
      "VmNBRIlKUSXi+6hr5tD+UtGONeWN5Zp7dto1W8FEwYweBhfHwXd230+5YhYMQusg0GEpH0+Qocat0HRWYQaMB"
      "q3182sBeZfyEHIBI8doYgyvDifFMrpq6k2CgvNoUok9bheuWqjLljRvHWEHYdgss0d3zJ9SL/YXI96jkFhXXs"
      "Beh9GTjBOAr2XUGS0ewTW8hzHwl5xCK19na2qcdJ";
  const bool has_another = GENERATE(false, true);
  world.laptop.use([&] {
    std::vector<std::string> keys{rsa};
    if (has_another) keys.emplace_back(kServerKey);
    holder::git::trust_new_server(world.laptop.known_servers(), "git.example.com", 22, keys);
  });
  world.sync_laptop();
  CHECK(
      HomeJoining(world.invite()->code()).home().server_keys ==
      std::vector<std::string>{has_another ? kServerKey : rsa}
  );
}

TEST_CASE("Asking again can use another way to sign in", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  world.network->off = true;
  CHECK_THROWS(world.ask(joining));
  world.network->off = false;
  const auto chosen = std::make_shared<holder::git::SshAgentAndFileCredentialProvider>();
  world.phone.use([&] {
    joining.ask({chosen}, world.root / "again", "Alice's Pixel", kNow);
  });
  CHECK(world.network->used == chosen);
  CHECK(world.check(*invitation) == Step::WaitingForDevice);
  // The same request, so it isn't another device.
  world.meet(*invitation, joining);
}

TEST_CASE("An app joins Home, and is stopped before its cards are here", "[home][share-home]") {
  World world;
  auto& phone = world.phone;
  world.sync_laptop();
  const auto home = world.laptop.home();
  const auto own = phone.home().project_id;
  const auto invitation = world.invite();
  const auto code = invitation->code();
  const auto check = [&](bool confirmed = false) {
    return phone.use([&] {
      return contract::check_joining_home(phone.context, confirmed);
    });
  };
  const auto ask = [&] {
    phone.use([&] {
      contract::ask_to_join_home(phone.context, code, "Alice's Pixel");
    });
  };
  const auto start = [&] {
    phone.use([&] {
      return contract::ensure_home_project(phone.context);
    });
  };

  phone.use([&] {
    const auto leads_to = contract::read_home_code(phone.context, code);
    CHECK(leads_to.address == "https://git.example.com/home.git");
    CHECK(leads_to.server == "git.example.com");
  });
  CHECK_THROWS_AS(check(), contract::Conflict);

  // What an app that was killed left behind.
  fs::create_directories(phone.context.data_dir / "joining-home" / "old");
  world.network->off = true;
  CHECK_THROWS(ask());
  world.network->off = false;
  ask();
  ask(); // The same request, or the laptop would take it for a second device.
  CHECK_FALSE(fs::exists(phone.context.data_dir / "joining-home" / "old"));
  CHECK_FALSE(check().number);
  CHECK(world.check(*invitation) == Step::WaitingForDevice);
  const auto shown = check();
  REQUIRE(shown.number);
  CHECK_FALSE(shown.project);
  CHECK(world.check(*invitation) == Step::WaitingForNumber);

  CHECK(world.confirm(*invitation, *shown.number) == DeviceInvitation::Typed::Right);
  const auto joined = check();
  REQUIRE(joined.project);
  CHECK(joined.project->project_id == home.project_id);
  CHECK_FALSE(phone.context.home_joining);
  CHECK_THROWS_AS(check(), contract::Conflict);

  // Without its cards, it can't be Home yet.
  start();
  CHECK(phone.home().project_id == own);
  phone.sync(home.project_id);
  CHECK(phone.home().project_id == own);
  start();
  CHECK(phone.home().project_id == home.project_id);
  CHECK_FALSE(fs::exists(fs::path(phone.home().root_path) / holder::home::kJoinedHomePath));
  CHECK_FALSE(holder::project::ProjectRepo(phone.db).get(own));
}

TEST_CASE("A device with something of its own asks before it joins Home", "[home][share-home]") {
  World world;
  auto& phone = world.phone;
  world.sync_laptop();
  const bool other_project = GENERATE(true, false);
  if (other_project) {
    phone.use([&] {
      contract::create_project(phone.context, {.name = "Recipes"});
    });
  } else {
    phone.use([&] {
      contract::create_card(phone.context, phone.home().project_id, {.title = "Mine"});
    });
  }
  const auto had = holder::project::ProjectRepo(phone.db).list().size();
  const auto invitation = world.invite();
  const auto check = [&](bool confirmed) {
    return phone.use([&] {
      return contract::check_joining_home(phone.context, confirmed);
    });
  };
  phone.use([&] {
    contract::ask_to_join_home(phone.context, invitation->code(), "Alice's Pixel");
  });
  CHECK(world.check(*invitation) == Step::WaitingForDevice);
  // Saying so early changes nothing.
  const auto shown = check(true);
  REQUIRE(shown.number);
  CHECK_FALSE(shown.needs_confirming);
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
  CHECK(world.confirm(*invitation, *shown.number) == DeviceInvitation::Typed::Right);

  for (int i = 0; i < 2; ++i) {
    const auto asked = check(false);
    CHECK(asked.needs_confirming);
    CHECK_FALSE(asked.project);
    CHECK(holder::project::ProjectRepo(phone.db).list().size() == had);
  }
  // Nor does a lost connection now, as everything has come.
  world.network->off = true;
  const auto joined = check(true);
  CHECK_FALSE(joined.needs_confirming);
  REQUIRE(joined.project);
  CHECK(joined.project->project_id == world.laptop.home().project_id);
}

TEST_CASE("Joining Home is only given up before the other devices are told", "[home][share-home]") {
  World world;
  auto& phone = world.phone;
  auto& laptop = world.laptop;
  world.sync_laptop();
  const auto home = laptop.home().project_id;
  const auto own = phone.home().project_id;
  git_repository* made = nullptr;
  REQUIRE(
      git_repository_init(&made, (world.root / "servers/mine.git").generic_string().c_str(), 1) == 0
  );
  git_repository_free(made);
  holder::project::ProjectRepo(phone.db)
      .update_git_remote(own, "https://git.example.com/mine.git", kNow);
  phone.use([&] {
    contract::create_card(phone.context, own, {.title = "Played with it"});
  });
  phone.sync(own);

  const auto invitation = world.invite();
  const auto code = invitation->code();
  const auto check = [&](bool confirmed) {
    return phone.use([&] {
      return contract::check_joining_home(phone.context, confirmed);
    });
  };
  phone.use([&] {
    CHECK(contract::read_home_code(phone.context, code).server == "git.example.com");
    contract::ask_to_join_home(phone.context, code, "Alice's Pixel");
  });
  CHECK(world.check(*invitation) == Step::WaitingForDevice);
  const auto shown = check(false);
  REQUIRE(shown.number);
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
  CHECK(world.confirm(*invitation, *shown.number) == DeviceInvitation::Typed::Right);
  CHECK(check(false).needs_confirming);
  REQUIRE(check(true).project);
  phone.sync(home);

  const auto use = [&] {
    phone.use([&] {
      contract::use_project_as_home(phone.context, home);
    });
  };
  const auto remove = [&] {
    phone.use([&] {
      contract::delete_project(phone.context, home);
    });
  };
  // Both Homes are sent first, then what tells the other devices.
  const auto upload = GENERATE(1, 2, 3);
  world.network->arrives = GENERATE(false, true);
  CAPTURE(upload, world.network->arrives);
  world.network->lost_at = upload;
  CHECK_THROWS(use());
  REQUIRE(world.network->off);
  CHECK(phone.home().project_id == own);
  if (upload < 3) {
    remove();
    world.network->off = false;
    for (int round = 0; round < 3; ++round)
      phone.sync(own);
    CHECK(phone.home().project_id == own);
    CHECK_FALSE(holder::project::ProjectRepo(phone.db).get(home));
    return;
  }
  CHECK_THROWS_AS(remove(), contract::Conflict);
  REQUIRE(holder::project::ProjectRepo(phone.db).get(home));
  world.network->off = false;
  use();
  CHECK(phone.home().project_id == home);
}

TEST_CASE("A device whose own Home syncs already can join another", "[home][share-home]") {
  World world;
  auto& phone = world.phone;
  auto& laptop = world.laptop;
  world.sync_laptop();
  const auto home = laptop.home().project_id;
  const auto own = phone.home().project_id;
  git_repository* made = nullptr;
  REQUIRE(
      git_repository_init(&made, (world.root / "servers/mine.git").generic_string().c_str(), 1) == 0
  );
  git_repository_free(made);
  holder::project::ProjectRepo(phone.db)
      .update_git_remote(own, "https://git.example.com/mine.git", kNow);
  phone.use([&] {
    contract::create_card(phone.context, own, {.title = "Played with it"});
  });
  phone.sync(own);

  const auto invitation = world.invite();
  const auto code = invitation->code();
  const auto check = [&](bool confirmed) {
    return phone.use([&] {
      return contract::check_joining_home(phone.context, confirmed);
    });
  };
  phone.use([&] {
    CHECK(contract::read_home_code(phone.context, code).server == "git.example.com");
    contract::ask_to_join_home(phone.context, code, "Alice's Pixel");
  });
  CHECK(world.check(*invitation) == Step::WaitingForDevice);
  const auto shown = check(false);
  REQUIRE(shown.number);
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
  CHECK(world.confirm(*invitation, *shown.number) == DeviceInvitation::Typed::Right);
  CHECK(check(false).needs_confirming);
  REQUIRE(check(true).project);
  phone.sync(home);

  // Without the network, its other devices can't be told: nothing changes, and it isn't a refusal.
  const auto use = [&] {
    phone.use([&] {
      contract::use_project_as_home(phone.context, home);
    });
  };
  world.network->off = true;
  try {
    use();
    FAIL("it went on without the network");
  } catch (const contract::Conflict& error) {
    FAIL(error.what());
  } catch (const std::runtime_error& error) {
    CHECK_THAT(error.what(), Catch::Matchers::ContainsSubstring("have to sync"));
  }
  CHECK(phone.home().project_id == own);
  // Nor does the next start finish it, which doesn't wait for the network.
  phone.use([&] {
    contract::ensure_home_project(phone.context);
  });
  CHECK(phone.home().project_id == own);
  world.network->off = false;
  use();
  CHECK(phone.home().project_id == home);
  CHECK_FALSE(holder::project::ProjectRepo(phone.db).get(own));
  phone.sync(home);
  laptop.sync(home);
  const auto cards = holder::card::CardRepo(laptop.db).list_all(home);
  CHECK(std::ranges::count(cards, "Played with it", &holder::model::Card::title) == 1);
}

TEST_CASE("An app hears early that it can't join Home", "[home][share-home]") {
  World world;
  auto& phone = world.phone;
  world.sync_laptop();
  const auto code = world.invite()->code();
  phone.use([&] {
    CHECK_THROWS_AS(
        contract::read_home_code(phone.context, "https://example.com"),
        contract::InvalidArgument
    );
    CHECK_THROWS_AS(
        contract::ask_to_join_home(phone.context, "https://example.com", ""),
        contract::InvalidArgument
    );
  });

  phone.use([&] {
    contract::ask_to_join_home(phone.context, code, "");
    contract::stop_joining_home(phone.context);
    CHECK_THROWS_AS(contract::check_joining_home(phone.context, false), contract::Conflict);
  });

  // As when somebody scans a second code, not sure that the first one worked.
  holder::project::ProjectRepo(phone.db)
      .update_git_remote(phone.home().project_id, "https://git.example.com/home.git", kNow);
  phone.use([&] {
    CHECK_THROWS_WITH(
        contract::read_home_code(phone.context, code),
        Catch::Matchers::ContainsSubstring("already has this Home")
    );
  });
}

namespace {

// Whoever made the code the phone scanned, who can send it anything.
struct Stranger {
  World& world;
  const std::string address = "https://git.example.com/home.git";
  DeviceInvitation invitation{{address, {}}, kNow};
  DeviceMessages messages{world.root / "stranger", address, invitation.id(), {}};
  std::string request;

  void send(HomeJoining& joining, const nlohmann::json& home) {
    world.ask(joining);
    const auto asked = messages.asked();
    REQUIRE(asked.size() == 1);
    request = asked[0].request;
    std::string answer;
    REQUIRE(
        invitation.receive_request(request, answer, kNow) == DeviceInvitation::Request::Answered
    );
    messages.send(request, DeviceMessages::Kind::Answer, answer, kNow);
    const auto number = world.number(joining).value();
    REQUIRE(
        invitation.receive_value(messages.asked()[0].value.value(), kNow) ==
        DeviceInvitation::Request::Answered
    );
    std::string message;
    REQUIRE(
        invitation.confirm(number, home.dump(), message, kNow) == DeviceInvitation::Typed::Right
    );
    messages.send(request, DeviceMessages::Kind::Home, message, kNow);
  }
};

} // namespace

TEST_CASE("No code replaces a key this device has", "[home][share-home]") {
  World world;
  auto& phone = world.phone;
  const auto here = phone.home();
  const auto key_of = [](Device& device) {
    const auto home = device.home();
    return device.use([&] {
      return holder::privacy::export_project_key(home.project_id, *home.project_key_id);
    });
  };
  const auto own = key_of(phone);
  const auto theirs = key_of(world.laptop);
  // Anybody can read a project's two IDs in its repository.
  nlohmann::json home{
      {"project_id", here.project_id},
      {"project_key_id", *here.project_key_id},
      {"key", theirs},
      {"id_scheme", holder::model::to_string(here.id_scheme)},
      {"name", "Home"},
      {"device_id", "00000000-0000-4000-8000-000000000000"},
  };
  Stranger stranger{world};
  HomeJoining joining(stranger.invitation.code());
  const auto projects = holder::project::ProjectRepo(phone.db).list().size();
  const auto refused = [&] {
    stranger.send(joining, home);
    CHECK_THROWS_AS(world.receive(joining), holder::model::ConflictError);
    CHECK_THROWS_AS(world.receive(joining), holder::model::ConflictError);
    CHECK(holder::project::ProjectRepo(phone.db).list().size() == projects);
  };

  SECTION("for a project that is here") { refused(); }
  SECTION("nor gives one to a project that lost its own") {
    fs::remove_all(phone.root / "keys");
    fs::create_directories(phone.root / "keys");
    refused();
    CHECK(fs::is_empty(phone.root / "keys"));
    return;
  }
  SECTION("nor joins a project that is here, though those who share it have its key") {
    home["key"] = own;
    const auto [address, joining_already] = GENERATE(
        std::pair{"https://git.example.com/shared.git", false},
        std::pair{"https://git.example.com/shared.git", true},
        std::pair{"https://git.example.com/home.git", false}
    );
    REQUIRE(joining.home().address == "https://git.example.com/home.git");
    holder::project::ProjectRepo(phone.db).update_git_remote(here.project_id, address, kNow);
    const auto note = fs::path(here.root_path) / holder::home::kJoinedHomePath;
    if (joining_already) std::ofstream(note).flush();
    refused();
    CHECK(fs::exists(note) == joining_already);
  }
  SECTION("but goes on with the one it was joining when Holder was stopped") {
    home["key"] = own;
    holder::project::ProjectRepo(phone.db)
        .update_git_remote(here.project_id, joining.home().address, kNow);
    std::ofstream(fs::path(here.root_path) / holder::home::kJoinedHomePath).flush();
    stranger.send(joining, home);
    CHECK(world.receive(joining).value().project_id == here.project_id);
  }
  SECTION("for a project that has gone") {
    home["project_id"] = "11111111-1111-4111-8111-111111111111";
    phone.use([&] {
      holder::privacy::import_project_key(home["project_id"], *here.project_key_id, own);
    });
    refused();
    CHECK(phone.use([&] {
      return holder::privacy::export_project_key(home["project_id"], *here.project_key_id);
    }) == own);
  }
  SECTION("and what isn't a Home stores nothing") {
    const auto* const field = GENERATE("project_id", "project_key_id", "device_id");
    home["project_id"] = "11111111-1111-4111-8111-111111111111";
    home[field] = "../../elsewhere";
    refused();
  }
  SECTION("and a very long name is cut short") {
    home["project_id"] = "11111111-1111-4111-8111-111111111111";
    home["project_key_id"] = "22222222-2222-4222-8222-222222222222";
    home["name"] = std::string(5000, 'x');
    stranger.send(joining, home);
    CHECK(world.receive(joining).value().name.size() == 200);
  }
  CHECK(key_of(phone) == own);
}

TEST_CASE("The key this device already has is no reason to refuse", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto home = world.laptop.home();
  world.phone.use([&] {
    const auto key = world.laptop.use([&] {
      return holder::privacy::export_project_key(home.project_id, *home.project_key_id);
    });
    const holder::test::EnvGuard keys(
        "HOLDER_TEST_KEYSTORE_DIR",
        (world.phone.root / "keys").string()
    );
    holder::privacy::import_project_key(home.project_id, *home.project_key_id, key);
  });
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  world.confirm(*invitation, world.meet(*invitation, joining));
  CHECK(world.receive(joining));
}

TEST_CASE("A stranger's code doesn't keep the real one out", "[home][share-home]") {
  World world;
  auto& phone = world.phone;
  world.sync_laptop();
  const auto home = world.laptop.home();
  const auto key_of = [&](Device& device) {
    return device.use([&] {
      return holder::privacy::export_project_key(home.project_id, *home.project_key_id);
    });
  };
  const auto real = key_of(world.laptop);
  // Somebody who can write to Home's repository knows all but its key.
  nlohmann::json sent{
      {"project_id", home.project_id},
      {"project_key_id", *home.project_key_id},
      {"key", std::string(43, 'A') + "="},
      {"id_scheme", holder::model::to_string(home.id_scheme)},
      {"name", "Home"},
      {"device_id", "00000000-0000-4000-8000-000000000000"},
  };
  const auto join = [&] {
    const auto invitation = world.invite();
    HomeJoining joining(invitation->code());
    world.confirm(*invitation, world.meet(*invitation, joining));
    return world.receive(joining);
  };
  const auto remove = [&] {
    phone.use([&] {
      return contract::delete_project(phone.context, home.project_id);
    });
  };

  SECTION("which brings a key of its own") {
    Stranger stranger{world};
    HomeJoining joining(stranger.invitation.code());
    stranger.send(joining, sent);
    const auto planted = world.receive(joining).value();
    CHECK(key_of(phone) == sent["key"].get<std::string>());
    CHECK(holder::home::key_is_unproven(planted));
    const bool synced = phone.use([&] {
      return holder::sync::run_project_sync(
                 phone.db,
                 &phone.fts,
                 phone.git,
                 home.project_id,
                 {.pull = true, .push = true, .branch = "", .now = kNow}
      )
          .succeeded();
    });
    CHECK_FALSE(synced);
    if (GENERATE(true, false)) {
      remove();
      CHECK_THROWS_AS(key_of(phone), holder::privacy::PrivacyError);
    }
    REQUIRE(join());
    CHECK(key_of(phone) == real);
    phone.sync(home.project_id);
  }
  SECTION("nor does being stopped before the key is stored") {
    REQUIRE(join());
    fs::remove(phone.root / "keys" / (*home.project_key_id + ".key"));
    REQUIRE(join());
    CHECK(key_of(phone) == real);
  }
  SECTION("but no code replaces a key that has opened Home") {
    const auto joined = join().value();
    phone.sync(home.project_id);
    CHECK_FALSE(holder::home::key_is_unproven(joined));
    Stranger stranger{world};
    HomeJoining joining(stranger.invitation.code());
    stranger.send(joining, sent);
    CHECK_THROWS_AS(world.receive(joining), holder::model::ConflictError);
    CHECK(key_of(phone) == real);
    // A stranger's key can open cards of the stranger's own, so it goes too. A new code brings it
    // back.
    SECTION("until the person gives up joining") {
      remove();
      CHECK_THROWS_AS(key_of(phone), holder::privacy::PrivacyError);
      REQUIRE(join());
      CHECK(key_of(phone) == real);
    }
    SECTION("and it stays with this device's Home") {
      phone.use([&] {
        contract::ensure_home_project(phone.context);
      });
      REQUIRE(phone.home().project_id == home.project_id);
      CHECK_THROWS_AS(remove(), contract::Conflict);
      CHECK(key_of(phone) == real);
    }
  }
}

TEST_CASE("Home's key is only read for the right number", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  const auto number = world.meet(*invitation, joining);
  fs::rename(world.laptop.root / "keys", world.laptop.root / "away");
  CHECK(
      world.confirm(*invitation, number == "000000" ? "111111" : "000000") ==
      DeviceInvitation::Typed::Wrong
  );
  CHECK_THROWS_AS(world.confirm(*invitation, number), holder::privacy::PrivacyError);
  fs::rename(world.laptop.root / "away", world.laptop.root / "keys");
  CHECK(world.confirm(*invitation, number) == DeviceInvitation::Typed::Right);
}

TEST_CASE("A Home with a very long name can be joined", "[home][share-home]") {
  World world;
  world.sync_laptop();
  holder::project::ProjectRepo(world.laptop.db)
      .update_name(world.laptop.home().project_id, std::string(9000, 'x'), kNow);
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  CHECK(
      world.confirm(*invitation, world.meet(*invitation, joining)) == DeviceInvitation::Typed::Right
  );
  CHECK(world.receive(joining).value().name.size() == 200);
}
