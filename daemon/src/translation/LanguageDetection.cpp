#include "translation/LanguageDetection.h"

#include <utf8proc.h>

#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
#include "platform/DetachedProcess.h"

#ifdef _WIN32
#include <textcat.h>
#else
#include <libexttextcat/textcat.h>
#endif

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>
#endif

namespace holder::translation {
#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
namespace {

constexpr std::size_t sample_bytes = 768;
constexpr auto undetermined = "Could not determine the source language. Choose it explicitly.";

bool continuation(char byte) { return (static_cast<unsigned char>(byte) & 0xc0U) == 0x80U; }

std::string_view sample(std::string_view text, std::size_t start) {
  while (start < text.size() && continuation(text[start]))
    ++start;
  auto end = std::min(text.size(), start + sample_bytes);
  while (end < text.size() && continuation(text[end]))
    --end;
  return text.substr(start, end - start);
}

// [text] composed (NFC), as libexttextcat's fingerprints are: it recognises no decomposed Korean.
// Text utf8proc can't normalise is returned as it is.
std::string composed(std::string_view text) {
  utf8proc_uint8_t* normalized = nullptr;
  const auto length = utf8proc_map(
      reinterpret_cast<const utf8proc_uint8_t*>(text.data()),
      static_cast<utf8proc_ssize_t>(text.size()),
      &normalized,
      static_cast<utf8proc_option_t>(UTF8PROC_STABLE | UTF8PROC_COMPOSE)
  );
  if (length < 0) return std::string(text);
  std::string out(reinterpret_cast<const char*>(normalized), static_cast<std::size_t>(length));
  std::free(normalized);
  return out;
}

// The UTF-8 bytes of [text]'s letters (categories L*). libexttextcat scores byte sequences, so a
// Chinese letter counts about three times a Latin one, much as the classifier weighs them; digits
// and punctuation count nothing. Measured against other gates on #853.
std::size_t letter_bytes(std::string_view text) {
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  std::size_t count = 0;
  std::size_t offset = 0;
  while (offset < text.size()) {
    utf8proc_int32_t code = 0;
    const auto length = utf8proc_iterate(
        bytes + offset,
        static_cast<utf8proc_ssize_t>(text.size() - offset),
        &code
    );
    if (length <= 0) {
      ++offset;
      continue;
    }
    const auto category = utf8proc_category(code);
    if (category >= UTF8PROC_CATEGORY_LU && category <= UTF8PROC_CATEGORY_LO)
      count += static_cast<std::size_t>(length);
    offset += static_cast<std::size_t>(length);
  }
  return count;
}

std::optional<std::string> classify(
    void* classifier,
    std::string_view sample_text,
    InconclusiveWindows inconclusive,
    HanAlone han_alone
) {
  // Older libexttextcat builds expect a NUL-terminated input even when given a length.
  const std::string input(sample_text);
  const auto* output = textcat_Classify(classifier, input.c_str(), input.size());
  if (auto language = language_from_answer(output ? output : "", inconclusive)) return language;
  // libexttextcat rarely recognises Chinese and often not Japanese: its fingerprints of them are
  // too small for scripts of thousands of characters (#878).
  return script_language(sample_text, han_alone);
}

std::filesystem::path fingerprint_directory() {
#ifdef _WIN32
  const auto* configured = _wgetenv(L"HOLDER_LANGUAGE_FINGERPRINTS_DIR");
#else
  const auto* configured = std::getenv("HOLDER_LANGUAGE_FINGERPRINTS_DIR");
#endif
  if (configured && *configured) return configured;

  const auto executable = holder::platform::current_executable_path();
  if (!executable.empty()) {
    const auto bin = executable.parent_path();
#ifdef _WIN32
    const std::array candidates{
        bin / "language-fingerprints",
        bin.parent_path() / "language-fingerprints"
    };
#else
    const std::array candidates{bin.parent_path() / "share/holder-daemon/language-fingerprints"};
#endif
    for (const auto& bundled : candidates) {
      std::error_code error;
      if (std::filesystem::is_regular_file(bundled / "fpdb.conf", error)) return bundled;
    }
  }
  return HOLDER_LANGUAGE_FINGERPRINTS_DIR;
}

} // namespace
#endif

std::optional<std::string> language_from_answer(
    std::string_view answer,
    InconclusiveWindows inconclusive
) {
  // The catalog commonly ranks English first with Scots as its only alternate.
  // Preserve those English pages in automatic translation instead of guessing the
  // rest of the document's language for them.
  if (inconclusive == InconclusiveWindows::SkipWithEnglishPreference &&
      answer == "[en--utf8][sco--utf8]")
    return "en";
  // Hindi is often ranked first with Bhojpuri, which shares its script, as the only alternate.
  if (answer == "[hi--utf8][bho--utf8]") return "hi";
  if (!answer.starts_with('[') || !answer.ends_with(']') ||
      answer.find('[', 1) != std::string_view::npos)
    return std::nullopt;

  const auto label = answer.substr(1, answer.size() - 2);
  if (label.starts_with("zh-TW-")) return "zh-Hant";
  const auto code = label.substr(0, label.find('-'));
  if (code.size() < 2 || code.size() > 3 ||
      code.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string_view::npos)
    return std::nullopt;
  return std::string(code);
}

namespace {

// Characters that differ between Simplified and Traditional Chinese, in pairs, the most frequent
// in sampled Chinese text first. Pairs ICU's Hans-Hant and Hant-Hans transliterators map one to
// one, leaving out characters both forms use, such as 后 and 于.
constexpr std::string_view simplified_characters =
    "语国为尔学机罗铁开华场亚顿会总员号陆种与长时对议个运协权业发"
    "马区际报张导设将湾传党现顺领该东镇团这担纳务兰离职结从点终动"
    "进术经鱼类乐乡县计级创门镶汉驻刚纪称义讲争获间积约论认别项温"
    "达体专车来说爱库联调组红统属伦书记萨内戏玛欧颗条应产续极实数"
    "们辩较许济战综猪孙宁韩阳辖连广货单电腊当关闭蜡师硕缅旧网绝赎"
    "悬错蓝带栈历飞让医视编银纬颂纯竞赛胜赏暂弃换财听众织础儿劳层"
    "针过处万迁强两标观响压无选择诚侧润绿资亿图迈诺鲂辐鳍纲鲉宾规"
    "辑沟壮试办输线气顾摇滚鲁扬绰搁丽祯艺毕简辅络奥冈节维欢龙莱译"
    "圆弹伞闻写误声队遗满转厢边帜肃亲严状胁黄执钟题乔热击树桧继围"
    "盖滨拥销赞户释岁谥筹备败杀卫阁亩宝苏梦养轻馆参晓宫饰险虏顶纽"
    "绕则识径郸";
constexpr std::string_view traditional_characters =
    "語國為爾學機羅鐵開華場亞頓會總員號陸種與長時對議個運協權業發"
    "馬區際報張導設將灣傳黨現順領該東鎮團這擔納務蘭離職結從點終動"
    "進術經魚類樂鄉縣計級創門鑲漢駐剛紀稱義講爭獲間積約論認別項溫"
    "達體專車來說愛庫聯調組紅統屬倫書記薩內戲瑪歐顆條應產續極實數"
    "們辯較許濟戰綜豬孫寧韓陽轄連廣貨單電臘當關閉蠟師碩緬舊網絕贖"
    "懸錯藍帶棧歷飛讓醫視編銀緯頌純競賽勝賞暫棄換財聽眾織礎兒勞層"
    "針過處萬遷強兩標觀響壓無選擇誠側潤綠資億圖邁諾魴輻鰭綱鮋賓規"
    "輯溝壯試辦輸線氣顧搖滾魯揚綽擱麗禎藝畢簡輔絡奧岡節維歡龍萊譯"
    "圓彈傘聞寫誤聲隊遺滿轉廂邊幟肅親嚴狀脅黃執鐘題喬熱擊樹檜繼圍"
    "蓋濱擁銷贊戶釋歲謚籌備敗殺衛閣畝寶蘇夢養輕館參曉宮飾險虜頂紐"
    "繞則識徑鄲";

bool between(utf8proc_int32_t code, utf8proc_int32_t first, utf8proc_int32_t last) {
  return code >= first && code <= last;
}

} // namespace

std::optional<std::string> script_language(std::string_view text, HanAlone han_alone) {
  std::size_t han = 0, kana = 0, hangul = 0, other = 0, simplified = 0, traditional = 0;
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  std::size_t offset = 0;
  while (offset < text.size()) {
    utf8proc_int32_t code = 0;
    const auto length = utf8proc_iterate(
        bytes + offset,
        static_cast<utf8proc_ssize_t>(text.size() - offset),
        &code
    );
    if (length <= 0) {
      ++offset;
      continue;
    }
    const auto character = text.substr(offset, static_cast<std::size_t>(length));
    offset += static_cast<std::size_t>(length);
    const auto category = utf8proc_category(code);
    if (category < UTF8PROC_CATEGORY_LU || category > UTF8PROC_CATEGORY_LO) continue;
    if (between(code, 0xAC00, 0xD7AF) || between(code, 0x1100, 0x11FF) ||
        between(code, 0x3130, 0x318F) || between(code, 0xA960, 0xA97F) ||
        between(code, 0xD7B0, 0xD7FF))
      ++hangul;
    else if (between(code, 0x3040, 0x30FF) || between(code, 0x31F0, 0x31FF) ||
             between(code, 0xFF66, 0xFF9F))
      ++kana;
    else if (between(code, 0x3400, 0x4DBF) || between(code, 0x4E00, 0x9FFF) ||
             between(code, 0xF900, 0xFAFF) || between(code, 0x20000, 0x323AF)) {
      ++han;
      // UTF-8 lead bytes never match continuation bytes, so a match is a whole character.
      if (simplified_characters.find(character) != std::string_view::npos) ++simplified;
      if (traditional_characters.find(character) != std::string_view::npos) ++traditional;
    } else
      ++other;
  }
  if (han + kana + hangul <= other) return std::nullopt;
  if (hangul > han + kana) return "ko";
  // Japanese is mostly kana; Chinese may quote a Japanese name in it.
  if (kana * 4 >= han + kana) return "ja";
  // Short text in Han alone may be Japanese, such as 国立国会図書館関西館, whose 国 and 会 are
  // Simplified Chinese too. Longer Japanese is rarely so short of kana.
  if (han_alone == HanAlone::Undecided || han < 20) return std::nullopt;
  if (traditional == simplified) return std::string(either_chinese);
  return traditional > simplified ? "zh-Hant" : "zh";
}

bool source_language_detection_enabled() {
#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
  return true;
#else
  return false;
#endif
}

std::string detect_source_language(
    std::span<const holder::contract::ExtractionPage> pages,
    InconclusiveWindows inconclusive,
    LanguageDetectionEvidence& evidence
) {
  return SourceLanguageDetector{}.detect(pages, inconclusive, evidence);
}

SourceLanguageDetector::SourceLanguageDetector()
    : classifier_(nullptr, [](void* classifier) {
#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
        textcat_Done(classifier);
#else
        (void)classifier;
#endif
      }) {
}

std::string SourceLanguageDetector::detect(
    std::span<const holder::contract::ExtractionPage> pages,
    InconclusiveWindows inconclusive,
    LanguageDetectionEvidence& evidence,
    std::size_t minimum_letter_bytes,
    HanAlone han_alone
) {
  evidence = {};
#ifdef HOLDER_LANGUAGE_FINGERPRINTS_DIR
  struct Sample {
    int page;
    std::array<std::string, 3> windows;
  };
  std::vector<Sample> samples;
  for (const auto& page : pages) {
    std::array<std::string_view, 3> cuts{sample(page.text, 0), {}, {}};
    if (page.text.size() > sample_bytes) {
      if (page.text.size() >= 2 * sample_bytes)
        cuts[1] = sample(page.text, (page.text.size() - sample_bytes) / 2);
      cuts[2] = sample(page.text, page.text.size() - sample_bytes);
    }
    std::array<std::string, 3> windows;
    for (std::size_t i = 0; i < cuts.size(); ++i)
      if (!cuts[i].empty()) {
        windows[i] = composed(cuts[i]);
        if (letter_bytes(windows[i]) < minimum_letter_bytes) windows[i].clear();
      }
    if (std::ranges::any_of(windows, [](const auto& window) {
          return !window.empty();
        }))
      samples.push_back({page.page_number, std::move(windows)});
  }
  if (samples.empty()) throw InconclusiveSourceLanguage(undetermined);

  if (!classifier_) {
    const auto directory = fingerprint_directory();
    if (!directory.empty()) {
      const auto config = (directory / "fpdb.conf").u8string();
      const auto prefix = (directory / "").u8string();
      classifier_.reset(special_textcat_Init(
          reinterpret_cast<const char*>(config.c_str()),
          reinterpret_cast<const char*>(prefix.c_str())
      ));
    }
    if (!classifier_)
      throw SourceLanguageError("Language detection data is unavailable. Choose a source language."
      );
  }

  // Whether [guess] agrees with the language so far: Chinese of either form agrees with both,
  // taking whichever form another window shows.
  const auto chinese = [](std::string_view code) {
    return code == "zh" || code == "zh-Hant" || code == either_chinese;
  };
  const auto agrees = [&](std::string& language, std::string guess) {
    if (language.empty() || (language == either_chinese && chinese(guess))) {
      language = std::move(guess);
      return true;
    }
    return guess == language || (guess == either_chinese && chinese(language));
  };

  // Check all windows on up to three representative pages.
  std::string language;
  std::size_t conclusive_pages = 0;
  const std::array<std::size_t, 3> positions{0, samples.size() / 2, samples.size() - 1};
  std::size_t previous = samples.size();
  for (const auto position : positions) {
    if (position == previous) continue;
    evidence.examined_pages.push_back(samples[position].page);
    bool conclusive = false;
    for (const auto& window : samples[position].windows) {
      if (window.empty()) continue;
      auto guess = classify(classifier_.get(), window, inconclusive, han_alone);
      if (!guess) {
        ++evidence.inconclusive_windows;
        continue;
      }
      conclusive = true;
      if (!agrees(language, std::move(*guess)))
        throw ConflictingSourceLanguage(
            "Could not determine the source language because samples disagree. Choose it explicitly."
        );
    }
    if (conclusive) ++conclusive_pages;
    previous = position;
  }
  // Pages, not windows, count: one long page has three windows.
  if (language.empty() || (inconclusive == InconclusiveWindows::SkipMinority &&
                           2 * conclusive_pages < evidence.examined_pages.size()))
    throw InconclusiveSourceLanguage(undetermined);
  // Chinese whose form nothing showed is most likely Simplified.
  return language == either_chinese ? "zh" : language;
#else
  (void)pages;
  (void)inconclusive;
  (void)minimum_letter_bytes;
  (void)han_alone;
  throw SourceLanguageError(
      "Language detection is unavailable on this daemon. Choose a source language."
  );
#endif
}

std::optional<std::string> detect_title_language(const std::string& title) {
  const holder::contract::ExtractionPage sample{1, title};
  LanguageDetectionEvidence evidence;
  try {
    return SourceLanguageDetector{}.detect(
        {&sample, 1},
        InconclusiveWindows::SkipWithEnglishPreference,
        evidence,
        24,
        HanAlone::Undecided
    );
  } catch (const SourceLanguageError&) {
    return std::nullopt;
  }
}

} // namespace holder::translation
