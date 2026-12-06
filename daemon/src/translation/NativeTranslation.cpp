#include "translation/NativeTranslation.h"

#include <absl/types/span.h>
#include <ctranslate2/translator.h>
#include <nlohmann/json.hpp>
#include <sentencepiece_processor.h>
#include <unicode/brkiter.h>

#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>

namespace holder::translation {
namespace {

using Tokens = std::vector<std::string>;
constexpr std::size_t sentence_token_limit = 150;

template <typename Tokenizer>
bool decode_tokens(const Tokenizer& tokenizer, const Tokens& tokens, std::string& text) {
  // SentencePiece 0.2.2 added the span overload and deprecated the vector overload.
  if constexpr (requires { tokenizer.Decode(absl::MakeConstSpan(tokens), &text); }) {
    return tokenizer.Decode(absl::MakeConstSpan(tokens), &text).ok();
  } else {
    return tokenizer.Decode(tokens, &text).ok();
  }
}

class NativeModel {
 public:
  explicit NativeModel(const std::filesystem::path& package) {
    std::ifstream manifest(package / "metadata.json");
    const auto metadata = nlohmann::json::parse(manifest);
    source_ = metadata.at("from_code").get<std::string>();
    target_ = metadata.at("to_code").get<std::string>();
    const auto version = metadata.at("package_version").get<std::string>();
    if (source_.empty() || target_.empty() || version.empty())
      throw std::runtime_error("Incomplete Argos model metadata");
    provenance_.processor = "ctranslate2";
    provenance_.processor_version = HOLDER_CTRANSLATE2_VERSION;
    provenance_.model = "argos:" + source_ + "-" + target_ + "@" + version;
    if (!tokenizer_.Load((package / "sentencepiece.model").string()).ok())
      throw std::runtime_error("Could not load the translation tokenizer");
    ctranslate2::models::ModelLoader loader((package / "model").string());
    loader.device = ctranslate2::Device::CPU;
    loader.compute_type = ctranslate2::ComputeType::FLOAT32;
    ctranslate2::ReplicaPoolConfig pool;
    pool.num_threads_per_replica = 1;
    translator_ = std::make_unique<ctranslate2::Translator>(loader, pool);
  }

  EngineResult translate(
      std::span<const std::string_view> segments,
      std::string_view source,
      std::string_view target
  ) {
    if (source != source_ || target != target_)
      throw std::runtime_error("The installed model is for a different language pair");
    UErrorCode status = U_ZERO_ERROR;
    std::unique_ptr<icu::BreakIterator> boundaries(
        icu::BreakIterator::createSentenceInstance(icu::Locale(source_.c_str()), status)
    );
    if (U_FAILURE(status) || !boundaries)
      throw std::runtime_error("Could not find sentence boundaries");
    EngineResult result{{}, provenance_};
    result.text.reserve(segments.size());
    for (const auto segment : segments)
      result.text.push_back(translate_segment(segment, *boundaries));
    return result;
  }

 private:
  std::string translate_segment(std::string_view text, icu::BreakIterator& boundaries) {
    if (text.size() > static_cast<std::size_t>(std::numeric_limits<int32_t>::max()))
      throw std::runtime_error("A page is too large for translation");
    const auto unicode = icu::UnicodeString::fromUTF8(
        icu::StringPiece(text.data(), static_cast<int32_t>(text.size()))
    );
    boundaries.setText(unicode);
    std::vector<Tokens> batch;
    std::vector<std::string> whitespace(1);
    auto start = boundaries.first();
    for (auto end = boundaries.next(); end != icu::BreakIterator::DONE;
         start = end, end = boundaries.next()) {
      auto first = start;
      auto last = end;
      while (first < last && unicode.charAt(first) <= u' ')
        ++first;
      while (last > first && unicode.charAt(last - 1) <= u' ')
        --last;
      unicode.tempSubStringBetween(start, first).toUTF8String(whitespace.back());
      if (first == last) continue;
      std::string sentence;
      unicode.tempSubStringBetween(first, last).toUTF8String(sentence);
      auto& tokens = batch.emplace_back();
      if (!tokenizer_.Encode(sentence, &tokens).ok() || tokens.empty() ||
          tokens.size() > sentence_token_limit)
        throw std::runtime_error("Could not encode a sentence within the model token limit");
      unicode.tempSubStringBetween(last, end).toUTF8String(whitespace.emplace_back());
    }
    if (batch.empty()) return {};

    ctranslate2::TranslationOptions options;
    options.beam_size = 4;
    options.length_penalty = 0.2F;
    options.replace_unknowns = true;
    options.max_input_length = 0;
    const auto results =
        translator_->translate_batch(batch, options, 32, ctranslate2::BatchType::Tokens);
    if (results.size() != batch.size()) throw std::runtime_error("Incomplete translation batch");
    std::string output = std::move(whitespace.front());
    for (std::size_t index = 0; index < results.size(); ++index) {
      const auto& tokens = results[index].hypotheses.at(0);
      std::string sentence;
      if (tokens.empty() || tokens.size() >= options.max_decoding_length ||
          !decode_tokens(tokenizer_, tokens, sentence))
        throw std::runtime_error("Could not decode a complete translation");
      auto decoded = icu::UnicodeString::fromUTF8(sentence);
      decoded.findAndReplace(icu::UnicodeString(u"\u2581"), icu::UnicodeString(u" "));
      decoded.trim();
      if (decoded.isEmpty()) throw std::runtime_error("Empty translated sentence");
      decoded.toUTF8String(output);
      output += whitespace[index + 1];
    }
    return output;
  }

  std::string source_;
  std::string target_;
  holder::contract::TranslationProvenance provenance_;
  sentencepiece::SentencePieceProcessor tokenizer_;
  std::unique_ptr<ctranslate2::Translator> translator_;
};

} // namespace

TranslateSegments make_native_translation_engine(std::filesystem::path package) {
  auto model = std::make_shared<std::optional<NativeModel>>();
  return [package = std::move(package), model = std::move(model)](
             std::span<const std::string_view> segments,
             std::string_view source,
             std::string_view target
         ) {
    if (!*model) model->emplace(package);
    return (*model)->translate(segments, source, target);
  };
}

} // namespace holder::translation
