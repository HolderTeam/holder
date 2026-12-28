#pragma once

#include "ai/AssistantTools.h"

#include <utility>
#include <vector>

namespace holder::ai {

// Keep the provider's original calls, reasoning and order. Only the payload of a
// tool result may be replaced, and only in the most recent turn.
class LookupBatch {
 public:
  std::string call(
      const AssistantTools& tools,
      std::string_view name,
      const nlohmann::json& arguments
  ) {
    auto result = tools.call(name, arguments);
    entries_.push_back({std::move(result.message), std::move(result.skipped)});
    return std::move(result.output);
  }

  std::size_t size() const { return entries_.size(); }

  // Removing the largest encoded result saves the most space per card lost.
  // Prefer earlier results on ties. Never drop a compact answer to insert a
  // larger error. Repeated calls therefore always shrink the request.
  bool omit_largest(const auto& payload) {
    using Json = nlohmann::json;
    if (entries_.empty()) return false;
    const auto marker = payload(0).is_string() ? Json(kOmittedLookup) : Json::parse(kOmittedLookup);
    auto largest = marker.dump().size();
    std::size_t index = size();
    for (auto i = size(); i > 0; --i) {
      if (entries_[i - 1].omitted) continue;
      const auto bytes = payload(i - 1).dump().size();
      if (bytes > largest) {
        largest = bytes;
        index = i - 1;
      }
    }
    if (index == size()) return false;
    payload(index) = marker;
    entries_[index].omitted = true;
    return true;
  }

  // Ollama can still reject a request after our byte estimate. Defer "Read"
  // until the final selection is known, even when we retry without tools.
  void report(const AssistantTools& tools, bool discard = false) {
    for (const auto& entry : entries_) {
      const auto& text = discard || entry.omitted ? entry.skipped : entry.message;
      if (!text.empty()) tools.progress(text);
    }
    if (!entries_.empty() && tools.exhausted())
      tools.progress("Lookup limit reached. Answering from the results so far.");
    entries_.clear();
  }

 private:
  struct Entry {
    std::string message;
    std::string skipped;
    bool omitted = false;
  };
  std::vector<Entry> entries_;
};

} // namespace holder::ai
