#pragma once

#include <string_view>
#include <vector>

namespace holder::extraction {

// Load the verified model bytes for a managed language, if locally installed.
std::vector<char> load_managed_ocr_data(std::string_view language);

} // namespace holder::extraction
