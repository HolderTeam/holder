#include <ctranslate2/translator.h>

#include <exception>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: ctranslate2_smoke GERMAN_TO_ENGLISH_MODEL_DIRECTORY\n";
    return 2;
  }
  try {
    using Tokens = std::vector<std::string>;
    const Tokens german{
        u8"▁Die",
        u8"▁Bibliothek",
        u8"▁öffnet",
        u8"▁am",
        u8"▁Montag",
        u8"▁um",
        u8"▁neun",
        u8"▁Uhr",
        "."
    };
    const Tokens english{
        u8"▁The",
        u8"▁library",
        u8"▁open",
        "s",
        u8"▁on",
        u8"▁Monday",
        u8"▁at",
        u8"▁nine",
        u8"▁o",
        "'",
        "c",
        "lock",
        "."
    };
    ctranslate2::models::ModelLoader loader(argv[1]);
    loader.device = ctranslate2::Device::CPU;
    loader.compute_type = ctranslate2::ComputeType::FLOAT32;
    ctranslate2::ReplicaPoolConfig pool;
    pool.num_threads_per_replica = 1;
    ctranslate2::Translator translator(loader, pool);
    ctranslate2::TranslationOptions options;
    options.beam_size = 4;
    options.length_penalty = 0.2F;
    options.replace_unknowns = true;
    const auto output = translator.translate_batch({german}, options);
    if (output.at(0).hypotheses.at(0) != english) {
      std::cerr << "Unexpected translation:";
      for (const auto& token : output.at(0).hypotheses.at(0))
        std::cerr << ' ' << token;
      std::cerr << '\n';
      return 1;
    }
    std::cout << "CTranslate2 produced the expected German-to-English tokens.\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
