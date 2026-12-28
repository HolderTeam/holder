#include "translation/NativeTranslation.h"

#include "platform/DeviceConfigStore.h"
#include "translation/MosesBpe.h"

#include <absl/types/span.h>
#include <ctranslate2/translator.h>
#include <nlohmann/json.hpp>
#include <sentencepiece_processor.h>
#include <spdlog/spdlog.h>
#include <unicode/brkiter.h>

#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace holder::translation {
namespace {

using Tokens = std::vector<std::string>;
constexpr std::size_t sentence_token_limit = 150;
constexpr std::size_t batch_token_budget = 32;

void check_stop(const std::atomic<bool>& stop) {
  if (stop.load()) throw std::runtime_error("Translation cancelled");
}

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
  NativeModel(
      const std::filesystem::path& package, const std::string& archive_sha256, bool use_gpu
  ) {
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
    // Argos uses private codes for these variants. Retain the archive's
    // own identifier above, but use language tags for ICU and Holder.
    if (source_ == "zt") source_ = "zh-Hant";
    if (source_ == "pb") source_ = "pt-BR";
    if (!archive_sha256.empty()) *provenance_.model += "#sha256=" + archive_sha256;
    const bool sentencepiece = std::filesystem::exists(package / "sentencepiece.model");
    if (sentencepiece == std::filesystem::exists(package / "bpe.model"))
      throw std::runtime_error("Expected exactly one translation tokenizer");
    if (sentencepiece) {
      if (!tokenizer_.Load((package / "sentencepiece.model").string()).ok())
        throw std::runtime_error("Could not load the translation tokenizer");
    } else {
      if (target_ != "en") throw std::runtime_error("BPE requires an English target");
      std::ifstream merges(package / "bpe.model");
      bpe_.emplace(merges, source_);
    }
    ctranslate2::models::ModelLoader loader((package / "model").string());
    loader.device = use_gpu ? ctranslate2::Device::MPS : ctranslate2::Device::CPU;
    loader.compute_type =
        use_gpu ? ctranslate2::ComputeType::FLOAT16 : ctranslate2::ComputeType::FLOAT32;
    ctranslate2::ReplicaPoolConfig pool;
    pool.num_threads_per_replica = 1;
    translator_ = std::make_unique<ctranslate2::Translator>(loader, pool);
  }

  EngineResult translate(
      std::span<const TranslationSegment> segments,
      std::string_view source,
      std::string_view target,
      const std::atomic<bool>& stop
  ) {
    if (model_language(source) != model_language(source_) || target != target_)
      throw std::runtime_error("The installed model is for a different language pair");
    EngineResult result{{}, provenance_};
    result.text.reserve(segments.size());
    for (const auto segment : segments) {
      try {
        result.text.push_back(translate_segment(segment, stop));
      } catch (const SentenceTooLong&) {
        // Tokenization checks the entire page before inference. If a join
        // exceeded the budget, keep the original breaks on just this page.
        if (segment.original_text.empty()) throw;
        result.text.push_back(
            translate_segment({segment.source_page_number, segment.original_text}, stop)
        );
      }
    }
    return result;
  }

 private:
  std::string translate_segment(TranslationSegment segment, const std::atomic<bool>& stop) {
    check_stop(stop);
    const auto text = segment.text;
    if (text.size() > static_cast<std::size_t>(std::numeric_limits<int32_t>::max()))
      throw std::runtime_error("A page is too large for translation");
    const auto unicode = icu::UnicodeString::fromUTF8(
        icu::StringPiece(text.data(), static_cast<int32_t>(text.size()))
    );
    UErrorCode status = U_ZERO_ERROR;
    // ICU keeps a reference to unicode. Destroy the iterator before its input.
    std::unique_ptr<icu::BreakIterator> boundaries(
        icu::BreakIterator::createSentenceInstance(icu::Locale(source_.c_str()), status)
    );
    if (U_FAILURE(status) || !boundaries)
      throw std::runtime_error("Could not find sentence boundaries");
    boundaries->setText(unicode);
    std::vector<Tokens> sentences;
    std::vector<std::string> whitespace(1);
    auto start = boundaries->first();
    for (auto end = boundaries->next(); end != icu::BreakIterator::DONE; end = boundaries->next()) {
      check_stop(stop);
      auto first = start;
      auto last = end;
      while (first < last && unicode.charAt(first) <= u' ')
        ++first;
      while (last > first && unicode.charAt(last - 1) <= u' ')
        --last;
      // ICU can split titles such as "Dra. Pérez" across two sentences.
      // Keep the next fragment with the abbreviation, but never join lines.
      if (bpe_ && end < unicode.length() && last > first && unicode.charAt(last - 1) == '.' &&
          unicode.indexOf(u'\n', last, end - last) < 0 &&
          unicode.indexOf(u'\r', last, end - last) < 0) {
        auto word = last;
        while (word > first && unicode.charAt(word - 1) > u' ')
          --word;
        std::string prefix;
        unicode.tempSubStringBetween(word, last).toUTF8String(prefix);
        if (bpe_->abbreviation(prefix)) continue;
      }
      unicode.tempSubStringBetween(start, first).toUTF8String(whitespace.back());
      start = end;
      if (first == last) continue;
      std::string sentence;
      unicode.tempSubStringBetween(first, last).toUTF8String(sentence);
      auto& tokens = sentences.emplace_back();
      if (bpe_) {
        try {
          tokens = bpe_->encode(sentence, sentence_token_limit);
        } catch (const std::length_error&) {
          throw SentenceTooLong(segment.source_page_number, sentence_token_limit);
        }
      } else if (!tokenizer_.Encode(sentence, &tokens).ok()) {
        throw std::runtime_error("Could not encode a sentence");
      }
      if (tokens.empty()) throw std::runtime_error("Empty token sequence");
      if (tokens.size() > sentence_token_limit)
        throw SentenceTooLong(segment.source_page_number, sentence_token_limit);
      unicode.tempSubStringBetween(last, end).toUTF8String(whitespace.emplace_back());
    }
    if (sentences.empty()) return {};

    ctranslate2::TranslationOptions options;
    options.beam_size = 4;
    options.length_penalty = 0.2F;
    options.replace_unknowns = true;
    options.max_input_length = 0;
    std::string output = std::move(whitespace.front());
    for (std::size_t next = 0; next < sentences.size();) {
      check_stop(stop);
      const auto first = next;
      std::size_t token_count = sentences[next].size();
      std::vector<Tokens> batch;
      batch.push_back(std::move(sentences[next++]));
      while (next < sentences.size() && token_count + sentences[next].size() <= batch_token_budget
      ) {
        token_count += sentences[next].size();
        batch.push_back(std::move(sentences[next++]));
      }
      const auto results = translator_->translate_batch(batch, options);
      check_stop(stop);
      if (results.size() != batch.size()) throw std::runtime_error("Incomplete translation batch");
      for (std::size_t index = 0; index < results.size(); ++index) {
        const auto& tokens = results[index].hypotheses.at(0);
        std::string sentence;
        if (tokens.empty() || tokens.size() >= options.max_decoding_length)
          throw std::runtime_error("Could not decode a complete translation");
        if (bpe_) {
          sentence = MosesBpe::decode(tokens);
        } else if (!decode_tokens(tokenizer_, tokens, sentence)) {
          throw std::runtime_error("Could not decode a sentence");
        }
        auto decoded = icu::UnicodeString::fromUTF8(sentence);
        if (!bpe_) decoded.findAndReplace(icu::UnicodeString(u"\u2581"), icu::UnicodeString(u" "));
        decoded.trim();
        if (decoded.isEmpty()) throw std::runtime_error("Empty translated sentence");
        decoded.toUTF8String(output);
        output += whitespace[first + index + 1];
      }
    }
    return output;
  }

  std::string source_;
  std::string target_;
  holder::contract::TranslationProvenance provenance_;
  sentencepiece::SentencePieceProcessor tokenizer_;
  std::optional<MosesBpe> bpe_;
  std::unique_ptr<ctranslate2::Translator> translator_;
};

} // namespace

bool native_translation_gpu_available() {
#if defined(__APPLE__) && defined(__aarch64__)
  static const bool available = [] {
    try {
      return ctranslate2::get_device_count(ctranslate2::Device::MPS) > 0;
    } catch (const std::exception&) {
      return false;
    }
  }();
  return available;
#else
  return false;
#endif
}

TranslateSegments make_native_translation_engine(
    std::filesystem::path package,
    std::string archive_sha256,
    std::shared_ptr<ModelPublication> publication
) {
  struct Cache {
    std::optional<NativeModel> model;
    std::size_t generation = 0;
    bool using_gpu = false;
  };
  auto cache = std::make_shared<Cache>();
  return [package = std::move(package),
          archive_sha256 = std::move(archive_sha256),
          publication = std::move(publication),
          cache = std::move(cache
          )](std::span<const TranslationSegment> segments,
             std::string_view source,
             std::string_view target,
             const std::atomic<bool>& stop) {
    check_stop(stop);
    const bool prefer_gpu = holder::core::translation_gpu_enabled() &&
                            native_translation_gpu_available();
    const auto translate = [&](bool using_gpu) {
      {
        std::unique_lock<std::mutex> lock;
        if (publication) lock = std::unique_lock(publication->mutex);
        check_stop(stop);
        const auto generation = publication ? publication->generation : 0;
        if (cache->generation != generation) {
          cache->model.reset();
          cache->generation = generation;
        }
        if (!cache->model || cache->using_gpu != using_gpu) {
          cache->model.emplace(package, archive_sha256, using_gpu);
          cache->using_gpu = using_gpu;
        }
      }
      return cache->model->translate(segments, source, target, stop);
    };
    if (!prefer_gpu) return translate(false);
    try {
      return translate(true);
    } catch (const SentenceTooLong&) {
      // The input exceeds Holder's limit on either device.
      throw;
    } catch (const std::exception&) {
      if (stop.load()) throw;
      // Retry the whole request so it cannot return a mixture of GPU and CPU pages.
      cache->model.reset();
      spdlog::warn("Metal translation failed. Retrying on CPU.");
      return translate(false);
    }
  };
}

} // namespace holder::translation
