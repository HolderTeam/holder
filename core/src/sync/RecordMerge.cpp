#include "sync/RecordMerge.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>

namespace holder::sync {
namespace {

using nlohmann::json;

// The name of the ID that tells a list's items apart; null for a list that is one value.
const char* item_key(const std::string& field) {
  if (field == "assets") return "asset_id";
  if (field == "placements") return "placement_id";
  return nullptr;
}

// An object whose fields only make sense together, such as a storage address and its bucket.
bool is_one_value(const std::string& field) { return field == "configuration"; }

// No value at all, which is not the same as a null one.
json missing() { return json(json::value_t::discarded); }

bool same(const json* a, const json* b) { return a == nullptr || b == nullptr ? a == b : *a == *b; }

// Text worth showing someone: a whole document in a notice would be no use.
std::optional<std::string> short_text(const json* value) {
  constexpr std::size_t kLongest = 200;
  if (value == nullptr) return std::nullopt;
  if (value->is_array() && value->size() == 1) return short_text(&value->front());
  if (!value->is_string() || value->get_ref<const std::string&>().size() > kLongest)
    return std::nullopt;
  return value->get<std::string>();
}

const json* member(const json* object, const std::string& key) {
  if (object == nullptr || !object->is_object()) return nullptr;
  const auto found = object->find(key);
  return found == object->end() ? nullptr : &*found;
}

std::string join(const std::string& path, const std::string& key) {
  return path.empty() ? key : path + "." + key;
}

class Merge {
 public:
  explicit Merge(std::vector<RecordClash>& clashes)
      : clashes_(clashes) {}

  // Each side is null where it lacks the value; the result is then missing().
  json value(
      const json* base,
      const json* local,
      const json* remote,
      const std::string& path,
      const std::string& name
  ) {
    if (same(local, remote) || same(local, base)) return copy(remote);
    if (same(remote, base)) return copy(local);
    if (local == nullptr || remote == nullptr) {
      // One side removed it and the other edited it.
      const bool keep_local = remote == nullptr;
      clashes_.push_back({path, keep_local, std::nullopt});
      return copy(keep_local ? local : remote);
    }
    if (name == "updated_at" && local->is_number() && remote->is_number())
      return std::max(*local, *remote);
    if (local->is_object() && remote->is_object() && !is_one_value(name))
      return object(base, *local, *remote, path);
    if (const auto* key = item_key(name)) {
      if (auto merged = items(base, *local, *remote, path, key); !merged.is_discarded())
        return merged;
    }
    return clash(local, remote, path);
  }

  json object(const json* base, const json& local, const json& remote, const std::string& path) {
    std::set<std::string> keys;
    for (const auto* side : {&local, &remote}) {
      for (const auto& [key, ignored] : side->items())
        keys.insert(key);
    }
    json out = json::object();
    for (const auto& key : keys) {
      auto merged =
          value(member(base, key), member(&local, key), member(&remote, key), join(path, key), key);
      if (!merged.is_discarded()) out[key] = std::move(merged);
    }
    return out;
  }

 private:
  static json copy(const json* value) { return value == nullptr ? missing() : *value; }

  json clash(const json* local, const json* remote, const std::string& path) {
    clashes_.push_back({path, false, short_text(local)});
    return *remote;
  }

  // A version whose items can't be told apart can't be combined item by item.
  static bool index(const json* list, const char* key, std::map<std::string, const json*>& out) {
    if (list == nullptr) return true;
    if (!list->is_array()) return false;
    for (const auto& item : *list) {
      const auto* id = member(&item, key);
      if (id == nullptr || !id->is_string() || !out.emplace(id->get<std::string>(), &item).second)
        return false;
    }
    return true;
  }

  // The remote's order, then the items only this device has.
  json items(
      const json* base,
      const json& local,
      const json& remote,
      const std::string& path,
      const char* key
  ) {
    std::map<std::string, const json*> base_items, local_items, remote_items;
    if (!index(base, key, base_items) || !index(&local, key, local_items) ||
        !index(&remote, key, remote_items))
      return missing();
    const auto find = [](const auto& from, const std::string& id) -> const json* {
      const auto found = from.find(id);
      return found == from.end() ? nullptr : found->second;
    };
    json out = json::array();
    std::set<std::string> done;
    for (const auto* side : {&remote, &local}) {
      for (const auto& entry : *side) {
        const auto id = entry.at(key).template get<std::string>();
        if (!done.insert(id).second) continue;
        auto merged = item(
            find(base_items, id),
            find(local_items, id),
            find(remote_items, id),
            join(path, id)
        );
        if (!merged.is_discarded()) out.push_back(std::move(merged));
      }
    }
    return out;
  }

  json item(const json* base, const json* local, const json* remote, const std::string& path) {
    if (same(local, remote) || same(local, base) || same(remote, base) || local == nullptr ||
        remote == nullptr)
      return value(base, local, remote, path, "");
    const auto own_fields = [](const json* from) {
      if (from == nullptr) return missing();
      auto out = *from;
      out.erase("placements");
      out.erase("updated_at");
      return out;
    };
    const auto base_own = own_fields(base);
    const auto local_own = own_fields(local);
    const auto remote_own = own_fields(remote);
    const bool take_local = base != nullptr && remote_own == base_own;
    if (!take_local && local_own != remote_own && (base == nullptr || local_own != base_own))
      return clash(local, remote, path);
    json out = take_local ? *local : *remote;
    for (const std::string name : {"placements", "updated_at"}) {
      out.erase(name);
      auto merged = value(
          member(base, name),
          member(local, name),
          member(remote, name),
          join(path, name),
          name
      );
      if (!merged.is_discarded()) out[name] = std::move(merged);
    }
    return out;
  }

  std::vector<RecordClash>& clashes_;
};

} // namespace

json merge_records(
    const json* base,
    const json& local,
    const json& remote,
    std::vector<RecordClash>& clashes
) {
  return Merge(clashes).object(base, local, remote, "");
}

} // namespace holder::sync
