#pragma once

#include "api/Contract.h"

#include <unicode/brkiter.h>
#include <unicode/locid.h>
#include <unicode/utext.h>

#include <memory>

namespace holder::text {

/// Words and sentences by ICU's rules and dictionaries, so Chinese, Japanese and Thai divide into
/// words. Registered with core at startup; spans are UTF-8 byte offsets.
std::shared_ptr<holder::contract::TextSegmenter> make_icu_text_segmenter();

namespace detail {

using BreakIteratorFactory = icu::BreakIterator* (*)(const icu::Locale&, UErrorCode&);

/// A break iterator from [create] over [text]; throws when ICU reports an error or creates none.
std::unique_ptr<icu::BreakIterator> break_iterator(
    BreakIteratorFactory create,
    const icu::Locale& where,
    UText* text
);

} // namespace detail

} // namespace holder::text
