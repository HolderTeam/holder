#include <ctranslate2/translator.h>
#include <sentencepiece_processor.h>
#include <unicode/brkiter.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
using Tokens = std::vector<std::string>;
constexpr std::size_t sentence_token_limit = 150;
constexpr std::size_t warm_runs = 5;

std::vector<std::string> split_sentences(const std::string& text, const char* locale) {
  UErrorCode error = U_ZERO_ERROR;
  std::unique_ptr<icu::BreakIterator> boundaries(
      icu::BreakIterator::createSentenceInstance(icu::Locale(locale), error)
  );
  if (U_FAILURE(error)) throw std::runtime_error(u_errorName(error));

  const auto unicode = icu::UnicodeString::fromUTF8(text);
  boundaries->setText(unicode);
  std::vector<std::string> sentences;
  auto start = boundaries->first();
  for (auto end = boundaries->next(); end != icu::BreakIterator::DONE;
       start = end, end = boundaries->next()) {
    auto sentence = unicode.tempSubStringBetween(start, end);
    sentence.trim();
    if (!sentence.isEmpty()) sentence.toUTF8String(sentences.emplace_back());
  }
  return sentences;
}

double milliseconds(Clock::duration duration) {
  return std::chrono::duration<double, std::milli>(duration).count();
}

} // namespace

int main(int argc, char** argv) {
  try {
    if (argc != 4) {
      std::cerr << "Usage: native_translation LOCALE MODEL_PACKAGE_DIRECTORY TEXT_FILE\n"
                   "       native_translation --boundaries LOCALE TEXT_FILE\n";
      return 2;
    }
    const auto started = Clock::now();
    std::ifstream input(argv[3], std::ios::binary);
    if (!input) throw std::runtime_error("Could not open input file");
    const std::string page((std::istreambuf_iterator<char>(input)), {});
    if (std::string_view(argv[1]) == "--boundaries") {
      for (const auto& sentence : split_sentences(page, argv[2]))
        std::cout << sentence << '\n';
      return 0;
    }
    const std::filesystem::path package = argv[2];
    sentencepiece::SentencePieceProcessor tokenizer;
    const auto loaded = tokenizer.Load((package / "sentencepiece.model").string());
    if (!loaded.ok()) throw std::runtime_error(loaded.ToString());

    ctranslate2::models::ModelLoader loader((package / "model").string());
    loader.device = ctranslate2::Device::CPU;
    loader.compute_type = ctranslate2::ComputeType::FLOAT32;
    ctranslate2::ReplicaPoolConfig pool;
    pool.num_threads_per_replica = 1;
    ctranslate2::Translator translator(loader, pool);
    ctranslate2::TranslationOptions options;
    options.beam_size = 4;
    options.length_penalty = 0.2F;
    options.replace_unknowns = true;
    options.max_input_length = 0;
    const auto ready = Clock::now();

    std::size_t input_tokens = 0;
    const auto translate = [&]() {
      std::vector<Tokens> batch;
      input_tokens = 0;
      for (const auto& sentence : split_sentences(page, argv[1])) {
        Tokens tokens;
        const auto encoded = tokenizer.Encode(sentence, &tokens);
        if (!encoded.ok()) throw std::runtime_error(encoded.ToString());
        if (tokens.size() > sentence_token_limit) {
          throw std::runtime_error("A sentence exceeds the spike's 150-token limit");
        }
        input_tokens += tokens.size();
        batch.push_back(std::move(tokens));
      }
      if (batch.empty()) throw std::runtime_error("Input contains no sentences");

      const auto results =
          translator.translate_batch(batch, options, 32, ctranslate2::BatchType::Tokens);
      std::vector<std::string> sentences;
      for (const auto& result : results) {
        const auto& tokens = result.hypotheses.at(0);
        if (tokens.empty() || tokens.size() >= options.max_decoding_length) {
          throw std::runtime_error("Translation is empty or reached the output token limit");
        }
        std::string sentence;
        const auto decoded = tokenizer.Decode(tokens, &sentence);
        if (!decoded.ok()) throw std::runtime_error(decoded.ToString());
        // Some Argos packages leave SentencePiece space markers in decoded text.
        auto unicode = icu::UnicodeString::fromUTF8(sentence);
        unicode.findAndReplace(icu::UnicodeString(u"\u2581"), icu::UnicodeString(u" "));
        unicode.trim();
        sentence.clear();
        unicode.toUTF8String(sentence);
        sentences.push_back(std::move(sentence));
      }
      return sentences;
    };

    const auto output = translate();
    const auto first_result = Clock::now();
    std::vector<double> warm_ms;
    for (std::size_t run = 0; run < warm_runs; ++run) {
      const auto start = Clock::now();
      const auto repeated = translate();
      warm_ms.push_back(milliseconds(Clock::now() - start));
      if (repeated != output) throw std::runtime_error("Repeated translation changed");
    }
    std::sort(warm_ms.begin(), warm_ms.end());
    for (const auto& sentence : output)
      std::cout << sentence << '\n';
    std::cerr << "sentences=" << output.size() << " input_tokens=" << input_tokens
              << " setup_ms=" << milliseconds(ready - started)
              << " first_result_ms=" << milliseconds(first_result - started)
              << " warm_median_ms=" << warm_ms[warm_ms.size() / 2] << '\n';
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
