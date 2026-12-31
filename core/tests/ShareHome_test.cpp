#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "home/ShareHome.h"

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "core_test_helpers.h"
#include "git/KnownServers.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "home/Home.h"
#include "home/HomeDevices.h"
#include "home/UseHome.h"
#include "model/ConflictError.h"
#include "project/ProjectRepo.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>

#include <algorithm>
#include <fstream>
#include <memory>

namespace fs = std::filesystem;
namespace contract = holder::contract;
using holder::home::DeviceInvitation;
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
  std::vector<std::string> server_keys{kServerKey};
  std::shared_ptr<holder::git::GitCredentialProvider> used;
  int probes = 0;

  std::optional<std::string> fetch(const holder::git::RemoteTransfer& transfer) override {
    if (off) throw std::runtime_error("no network");
    return git_->fetch(transfer);
  }
  holder::git::PushResult push(
      const holder::git::RemoteTransfer& transfer,
      const std::string& branch
  ) override {
    if (off) throw std::runtime_error("no network");
    used = transfer.access.credentials;
    return git_->push(transfer, branch);
  }
  holder::git::RemoteProbeResult probe(const std::string&, const holder::git::RemoteAccess&)
      override {
    ++probes;
    holder::git::RemoteProbeResult out;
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
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
  CHECK(invitation->device_name() == "Alice's Pixel");
  const auto number = world.number(joining);
  REQUIRE(number);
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
  world.network->off = false;
  CHECK_FALSE(world.receive(joining));
  CHECK(world.check(*invitation) == Step::Sent);
  CHECK(world.check(*invitation) == Step::Sent);
  world.sync_laptop();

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

TEST_CASE("Wrong numbers give a new device nothing", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  world.ask(joining);
  REQUIRE(world.check(*invitation) == Step::WaitingForNumber);
  const auto number = world.number(joining).value();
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
  world.ask(joining);
  REQUIRE(world.check(*invitation) == Step::WaitingForNumber);
  const auto number = world.number(joining).value();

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

TEST_CASE("Two devices with the same code both get nothing", "[home][share-home]") {
  World world;
  world.sync_laptop();
  const auto invitation = world.invite();
  HomeJoining joining(invitation->code());
  HomeJoining stranger(invitation->code());
  world.ask(joining);
  REQUIRE(world.check(*invitation) == Step::WaitingForNumber);
  const auto number = world.number(joining).value();
  world.ask(stranger);
  CHECK(world.check(*invitation) == Step::Ended);
  CHECK(world.confirm(*invitation, number) == DeviceInvitation::Typed::Ended);
  CHECK(world.laptop.devices().empty());
}

TEST_CASE("Only a Home that has synced can be shared", "[home][share-home]") {
  World world;
  CHECK_THROWS_AS(world.invite(), holder::model::ConflictError);
  world.sync_laptop();
  CHECK_NOTHROW(world.invite());
  world.network->off = true;
  CHECK_THROWS(world.invite());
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
    CHECK(world.check(*invitation) == Step::WaitingForNumber);
  }
  SECTION("another one") {
    world.network->server_keys = {other};
    CHECK_THROWS_AS(world.ask(joining), holder::model::ConflictError);
    CHECK(known().empty());
    CHECK(world.check(*invitation) == Step::WaitingForDevice);
  }
  SECTION("one of several, though the server would show a new device another") {
    world.network->server_keys = {kEcdsaKey, kServerKey};
    world.ask(joining);
    CHECK(known() == std::vector<std::string>{kServerKey});
  }
  SECTION("nothing is trusted while the server can't be reached") {
    world.network->off = true;
    CHECK_THROWS(world.ask(joining));
    CHECK(known().empty());
    world.network->off = false;
    world.ask(joining);
    CHECK(known() == std::vector<std::string>{kServerKey});
    CHECK(world.check(*invitation) == Step::WaitingForNumber);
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
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
  // The same request, so it isn't another device.
  world.ask(joining);
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
}

TEST_CASE("An app joins Home, and is stopped before its cards are here", "[home][share-home]") {
  World world;
  auto& phone = world.phone;
  world.sync_laptop();
  const auto home = world.laptop.home();
  const auto own = phone.home().project_id;
  const auto invitation = world.invite();
  const auto code = invitation->code();
  const auto check = [&] {
    return phone.use([&] {
      return contract::check_joining_home(phone.context);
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
  CHECK(world.check(*invitation) == Step::WaitingForNumber);
  const auto shown = check();
  REQUIRE(shown.number);
  CHECK_FALSE(shown.project);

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
    CHECK_THROWS_AS(contract::check_joining_home(phone.context), contract::Conflict);
  });

  holder::project::ProjectRepo(phone.db)
      .update_git_remote(phone.home().project_id, "https://git.example.com/mine.git", kNow);
  phone.use([&] {
    CHECK_THROWS_AS(contract::read_home_code(phone.context, code), contract::Conflict);
    CHECK_THROWS_AS(contract::ask_to_join_home(phone.context, code, ""), contract::Conflict);
  });
}
