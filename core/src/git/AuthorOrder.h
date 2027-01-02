#pragma once

#include <git2.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::git {

// A topological walk has to discover the graph even to return its first page.
// Keep a bounded window of the resulting order across requests. Never retain a
// repository handle, author details, claims or a decision about project access.
class AuthorOrder {
 public:
  using Ids = std::vector<git_oid>;
  static constexpr std::size_t window_size = 131'072;

  // [count] includes the extra ID used to tell whether another page follows.
  // A miss (including a cursor from another process) always does a real walk.
  template <class Read>
  Ids page(
      const std::string& repo,
      const git_oid& head,
      const std::optional<std::string>& after,
      std::size_t count,
      Read read
  ) {
    if (count > window_size) return read(count);
    {
      const std::lock_guard lock(mutex_);
      for (auto it = windows_.begin(); it != windows_.end(); ++it) {
        if (it->repo != repo || !git_oid_equal(&it->head, &head)) continue;
        const auto start = it->position(after);
        if (!start) continue;
        if (it->ids.size() == window_size && *start + count > window_size) continue;
        windows_.splice(windows_.begin(), windows_, it);
        return it->slice(*start, count);
      }
    }

    // Other projects can still serve pages while Git is reading this one.
    Window window{repo, head, after, read(window_size)};
    auto result = window.slice(0, count);
    const std::lock_guard lock(mutex_);
    windows_.push_front(std::move(window));
    if (windows_.size() > 4) windows_.pop_back();
    return result;
  }

 private:
  struct Window {
    std::string repo;
    git_oid head;
    std::optional<std::string> first_after;
    Ids ids;
    // Remember a few page boundaries so interleaved readers and retries can
    // resume in constant time. Match the exact OID, even if the limit changed.
    std::array<std::size_t, 8> recent{};
    std::size_t next = 0;

    std::optional<std::size_t> position(const std::optional<std::string>& after) const {
      if (after == first_after) return 0;
      if (after) {
        for (const auto pos : recent)
          if (pos && *after == git_oid_tostr_s(&ids[pos - 1])) return pos;
      }
      return std::nullopt;
    }

    Ids slice(std::size_t start, std::size_t count) {
      if (start == ids.size()) return {};
      const auto end = std::min(start + count, ids.size());
      if (end == start + count && count > 1) recent[next++ % recent.size()] = end - 1;
      return {ids.data() + start, ids.data() + end};
    }
  };

  std::mutex mutex_;
  std::list<Window> windows_;
};

} // namespace holder::git
