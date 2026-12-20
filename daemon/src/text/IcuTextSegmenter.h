#pragma once

#include "api/Contract.h"

#include <memory>

namespace holder::text {

/// Words and sentences by ICU's rules and dictionaries, so Chinese, Japanese and Thai divide into
/// words. Registered with core at startup; spans are UTF-8 byte offsets.
std::shared_ptr<holder::contract::TextSegmenter> make_icu_text_segmenter();

} // namespace holder::text
