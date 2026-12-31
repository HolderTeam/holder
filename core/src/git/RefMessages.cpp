#include "git/RefMessages.h"

#include "git/GitErrors.h"

#include <git2.h>

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace holder::git {
namespace {

constexpr const char* kFile = "message";
constexpr const char* kOutgoing = "refs/heads/outgoing";

template <class T> using Owned = std::unique_ptr<T, void (*)(T*)>;

void check(int rc, const char* what) {
  if (rc != 0) throw git_err(std::string(what) + " failed", rc);
}

std::string utf8(const std::filesystem::path& path) {
  const auto text = path.generic_u8string();
  return {text.begin(), text.end()};
}

Owned<git_repository> open(const std::filesystem::path& folder) {
  git_repository* repo = nullptr;
  check(git_repository_open(&repo, utf8(folder).c_str()), "git_repository_open");
  return {repo, git_repository_free};
}

// Nothing for one that isn't of this type or is too long, found out before it's read into memory: a
// gigabyte of zeros takes a megabyte to send.
Owned<git_object> short_object(git_repository* repo, const git_oid& id, git_object_t type) {
  Owned<git_object> none(nullptr, git_object_free);
  git_odb* opened = nullptr;
  check(git_repository_odb(&opened, repo), "git_repository_odb");
  const Owned<git_odb> objects(opened, git_odb_free);
  std::size_t size = 0;
  git_object_t found_type = GIT_OBJECT_INVALID;
  if (git_odb_read_header(&size, &found_type, opened, &id) != 0 || found_type != type ||
      size > RefMessages::kLongest)
    return none;
  git_object* found = nullptr;
  if (git_object_lookup(&found, repo, &id, type) != 0) return none;
  return {found, git_object_free};
}

std::optional<RefMessages::Message> message_at(git_repository* repo, const git_oid& sent) {
  const auto object = short_object(repo, sent, GIT_OBJECT_COMMIT);
  if (!object) return std::nullopt;
  const auto* commit = reinterpret_cast<const git_commit*>(object.get());
  const auto tree = short_object(repo, *git_commit_tree_id(commit), GIT_OBJECT_TREE);
  if (!tree) return std::nullopt;
  const auto* entry = git_tree_entry_byname(reinterpret_cast<const git_tree*>(tree.get()), kFile);
  if (entry == nullptr) return std::nullopt;
  const auto file = short_object(repo, *git_tree_entry_id(entry), GIT_OBJECT_BLOB);
  if (!file) return std::nullopt;
  const auto* blob = reinterpret_cast<const git_blob*>(file.get());
  return RefMessages::Message{
      std::string(static_cast<const char*>(git_blob_rawcontent(blob)), git_blob_rawsize(blob)),
      git_commit_time(commit)
  };
}

// Another device, or an earlier exchange here, can remove a message between Git's listing it and
// asking for it. Windows also refuses a file for a moment while it's being removed.
template <typename Look> void try_again(const Look& look) {
  for (int tries = 1;; ++tries) {
    try {
      look();
      return;
    } catch (const TransferStoppedError&) {
      throw;
    } catch (const TransferTooBigError&) {
      throw;
    } catch (const std::runtime_error& error) {
      const auto why = classify_remote_probe_error(error.what());
      if (tries == 3 || why == RemoteProbeStatus::NetworkError ||
          why == RemoteProbeStatus::AuthFailed)
        throw;
    }
  }
}

} // namespace

RefMessages::RefMessages(
    std::filesystem::path folder,
    const std::string& address,
    std::string prefix,
    RemoteAccess access
)
    : folder_(std::move(folder)),
      address_(address),
      prefix_(std::move(prefix)),
      access_(std::move(access)),
      remote_git_(default_remote_git()) {
  if (std::filesystem::exists(folder_))
    throw std::invalid_argument("the folder for messages is already in use");
  git_libgit2_init();
  try {
    git_repository* made = nullptr;
    check(git_repository_init(&made, utf8(folder_).c_str(), 1), "git_repository_init");
    const Owned<git_repository> repo(made, git_repository_free);
    git_remote* remote = nullptr;
    const int rc = git_remote_create(&remote, repo.get(), "origin", address.c_str());
    git_remote_free(remote);
    check(rc, "git_remote_create");
  } catch (...) {
    std::error_code ignored;
    std::filesystem::remove_all(folder_, ignored);
    git_libgit2_shutdown();
    throw;
  }
}

RefMessages::~RefMessages() {
  std::error_code ignored;
  std::filesystem::remove_all(folder_, ignored);
  git_libgit2_shutdown();
}

RemoteTransfer RefMessages::transfer(std::vector<std::string> refspecs) const {
  return {
      .git_directory = utf8(folder_),
      .remote = "origin",
      .access = access_,
      .refspecs = std::move(refspecs),
      .most_bytes = kMostBytes,
  };
}

void RefMessages::send(const std::string& name, const std::string& text, long long now) {
  if (text.size() > kLongest) throw std::invalid_argument("too long for a message");
  const auto ref = prefix_ + "/" + name;
  {
    const auto repo = open(folder_);
    git_oid file{};
    check(
        git_blob_create_from_buffer(&file, repo.get(), text.data(), text.size()),
        "git_blob_create_from_buffer"
    );
    git_treebuilder* builder = nullptr;
    check(git_treebuilder_new(&builder, repo.get(), nullptr), "git_treebuilder_new");
    const Owned<git_treebuilder> building(builder, git_treebuilder_free);
    check(
        git_treebuilder_insert(nullptr, builder, kFile, &file, GIT_FILEMODE_BLOB),
        "git_treebuilder_insert"
    );
    git_oid tree_id{};
    check(git_treebuilder_write(&tree_id, builder), "git_treebuilder_write");
    git_tree* tree = nullptr;
    check(git_tree_lookup(&tree, repo.get(), &tree_id), "git_tree_lookup");
    const Owned<git_tree> tree_guard(tree, git_tree_free);
    // It names nobody, and has no parent to say what came before it.
    git_signature* author = nullptr;
    check(git_signature_new(&author, "Holder", "holder@localhost", now, 0), "git_signature_new");
    const Owned<git_signature> author_guard(author, git_signature_free);
    git_oid commit{};
    check(
        git_commit_create(
            &commit,
            repo.get(),
            nullptr,
            author,
            author,
            nullptr,
            "Message",
            tree,
            0,
            nullptr
        ),
        "git_commit_create"
    );
    git_reference* made = nullptr;
    const int rc = git_reference_create(&made, repo.get(), kOutgoing, &commit, 1, nullptr);
    git_reference_free(made);
    check(rc, "git_reference_create");
  }
  const auto pushed = remote_git_->push(transfer({std::string("+") + kOutgoing + ":" + ref}), "");
  if (pushed.status != PushStatus::Pushed && pushed.status != PushStatus::UpToDate)
    throw std::runtime_error(pushed.error_message);
}

std::map<std::string, git_oid> RefMessages::fetch(const std::string& part) {
  // Into no refs of this repository, only the list that Git makes of what it fetched: as files, two
  // names that differ only in case would be one on a Mac or Windows.
  const auto wanted = transfer({prefix_ + "/" + (part.empty() ? "" : part + "/") + "*"});
  try_again([&] {
    std::filesystem::remove(folder_ / "FETCH_HEAD");
    remote_git_->fetch(wanted);
  });
  struct Found {
    const std::string prefix;
    std::map<std::string, git_oid> names;
  } found{prefix_ + "/", {}};
  if (!std::filesystem::exists(folder_ / "FETCH_HEAD")) return {};
  const auto repo = open(folder_);
  const int rc = git_repository_fetchhead_foreach(
      repo.get(),
      [](const char* ref, const char*, const git_oid* id, unsigned int, void* into) {
        auto& [prefix, names] = *static_cast<Found*>(into);
        const std::string name = ref == nullptr ? "" : ref;
        if (name.starts_with(prefix)) names.emplace(name.substr(prefix.size()), *id);
        return 0;
      },
      &found
  );
  check(rc, "git_repository_fetchhead_foreach");
  return std::move(found.names);
}

std::map<std::string, std::optional<RefMessages::Message>> RefMessages::read_all(
    const std::string& part
) {
  const auto found = fetch(part);
  const auto repo = open(folder_);
  std::map<std::string, std::optional<Message>> out;
  for (const auto& [name, id] : found)
    out.emplace(name, message_at(repo.get(), id));
  return out;
}

std::map<std::string, RefMessages::Message> RefMessages::read(const std::string& part) {
  std::map<std::string, Message> out;
  for (auto& [name, message] : read_all(part))
    if (message) out.emplace(name, std::move(*message));
  return out;
}

std::vector<std::string> RefMessages::names() {
  std::vector<std::string> out;
  try_again([&] {
    out = remote_git_->list(transfer({}), prefix_ + "/");
  });
  for (auto& name : out)
    name.erase(0, prefix_.size() + 1);
  return out;
}

void RefMessages::remove_all() {
  // A thousand at a time, and not for ever if somebody keeps adding more.
  for (int i = 0; i < 100; ++i) {
    const auto there = names();
    if (there.empty()) return;
    remove(there);
  }
  throw std::runtime_error("more messages keep coming");
}

void RefMessages::remove(const std::vector<std::string>& names) {
  if (names.empty()) return;
  std::vector<std::string> refspecs;
  for (const auto& name : names)
    refspecs.push_back(":" + prefix_ + "/" + name);
  // From a repository without them: libgit2 loads the commits it has of what it removes, however
  // big.
  const RefMessages empty(folder_ / "removing", address_, prefix_, access_);
  const auto pushed = remote_git_->push(empty.transfer(std::move(refspecs)), "");
  if (pushed.status == PushStatus::Pushed || pushed.status == PushStatus::UpToDate) return;
  // Servers differ in what they say about one that isn't there.
  const auto left = this->names();
  if (std::ranges::any_of(names, [&](const std::string& name) {
        return std::ranges::find(left, name) != left.end();
      }))
    throw std::runtime_error(pushed.error_message);
}

} // namespace holder::git
