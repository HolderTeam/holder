#pragma once

#include <cstddef>
#include <istream>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace holder::translation {

// Argos BPE 0.2 packages use Moses tokenization before segmentation and
// English detokenization after joining subwords.
class MosesBpe {
 public:
  MosesBpe(std::istream& merges, std::string language);
  std::vector<std::string> encode(std::string_view sentence, std::size_t limit) const;
  static std::string decode(std::span<const std::string> pieces);
  bool abbreviation(std::string_view word) const;

 private:
  void segment(const std::string& word, std::vector<std::string>& output, std::size_t limit) const;
  std::string language_;
  std::unordered_map<std::string, std::size_t> ranks_;
  std::size_t max_piece_bytes_ = 4;
};

} // namespace holder::translation
