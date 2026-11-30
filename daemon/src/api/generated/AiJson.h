// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, git, history,
// links, locations, maintenance, milestones, pagination, projects, recovery, resources, runtime,
// search, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
//
// The daemon AI JSON codec, generated from contract/interface/ai/models.py.
#pragma once
#include "api/AiRuntime.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace ai_json {
using json = nlohmann::json;
template <typename T> struct codec;

// The number of characters in text, or nothing when it is not well-formed UTF-8.
inline std::optional<std::size_t> utf8_length(std::string_view text) {
  std::size_t count = 0;
  for (std::size_t i = 0; i < text.size(); ++count) {
    const unsigned int lead = static_cast<unsigned char>(text[i]);
    std::size_t size = 1;
    std::uint32_t point = lead;
    if (lead >= 0xC2 && lead <= 0xDF) {
      size = 2, point = lead & 0x1FU;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
      size = 3, point = lead & 0x0FU;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
      size = 4, point = lead & 0x07U;
    } else if (lead >= 0x80) {
      return std::nullopt;
    }
    if (text.size() - i < size) return std::nullopt;
    for (std::size_t k = 1; k < size; ++k) {
      const unsigned int next = static_cast<unsigned char>(text[i + k]);
      if ((next & 0xC0U) != 0x80) return std::nullopt;
      point = (point << 6U) | (next & 0x3FU);
    }
    if ((size == 3 && (point < 0x800 || (point >= 0xD800 && point <= 0xDFFF))) ||
        (size == 4 && (point < 0x10000 || point > 0x10FFFF)))
      return std::nullopt;
    i += size;
  }
  return count;
}

// Text the contract accepts: UTF-8 without U+0000, its length in characters within bounds.
inline void validate_text(
    std::string_view value,
    const char* name,
    std::size_t minimum,
    std::size_t maximum
) {
  const auto length = utf8_length(value);
  if (!length) throw std::invalid_argument(std::string(name) + " must be UTF-8");
  if (value.find('\0') != std::string_view::npos)
    throw std::invalid_argument(std::string(name) + " must not contain U+0000");
  if (*length < minimum)
    throw std::invalid_argument(
        std::string(name) + (minimum == 1
                                 ? " must not be empty"
                                 : " must be at least " + std::to_string(minimum) + " characters")
    );
  if (*length > maximum)
    throw std::invalid_argument(
        std::string(name) + " must be at most " + std::to_string(maximum) + " characters"
    );
}

inline std::string check_text(
    std::string value,
    const char* name,
    std::size_t minimum,
    std::size_t maximum
) {
  validate_text(value, name, minimum, maximum);
  return value;
}

// Lists and maps of text: every item, key and value is text the contract accepts, of any length.
inline std::vector<std::string> check_text_items(std::vector<std::string> items, const char* name) {
  for (const auto& text : items)
    validate_text(text, name, 0, std::numeric_limits<std::size_t>::max());
  return items;
}

inline std::map<std::string, std::string> check_text_entries(
    std::map<std::string, std::string> entries,
    const char* name
) {
  const auto key_name = std::string(name) + " key";
  for (const auto& [key, text] : entries) {
    validate_text(key, key_name.c_str(), 0, std::numeric_limits<std::size_t>::max());
    validate_text(text, name, 0, std::numeric_limits<std::size_t>::max());
  }
  return entries;
}

inline std::map<std::string, std::vector<std::string>> check_text_entries(
    std::map<std::string, std::vector<std::string>> entries,
    const char* name
) {
  const auto key_name = std::string(name) + " key";
  for (const auto& [key, values] : entries) {
    validate_text(key, key_name.c_str(), 0, std::numeric_limits<std::size_t>::max());
    for (const auto& text : values)
      validate_text(text, name, 0, std::numeric_limits<std::size_t>::max());
  }
  return entries;
}

template <typename T> T check_range(T value, const char* name, T minimum, T maximum) {
  if (value < minimum || value > maximum)
    throw std::invalid_argument(
        std::string(name) + " must be from " + std::to_string(minimum) + " to " +
        std::to_string(maximum)
    );
  return value;
}

inline double check_finite(double value, const char* name) {
  if (!std::isfinite(value))
    throw std::invalid_argument(std::string(name) + " must be a finite number");
  return value;
}

// A field's value, with the field's name on any complaint about it.
template <typename T> T decode_field(const json& value, const char* name) {
  try {
    return codec<T>::decode(value);
  } catch (const std::invalid_argument& error) {
    throw std::invalid_argument(std::string(name) + " " + error.what());
  }
}

// An integer of type T. JSON has one kind of number, so an integer may be written with a fraction
// or an exponent, such as 691.0 or 1e3, as JSON Schema allows; it must be whole and in range.
template <typename T> T decode_integer(const json& value) {
  constexpr auto minimum = std::numeric_limits<T>::min();
  constexpr auto maximum = std::numeric_limits<T>::max();
  if (value.is_number_unsigned()) {
    if (value.get<std::uint64_t>() > static_cast<std::uint64_t>(maximum))
      throw std::invalid_argument("is out of range");
    return static_cast<T>(value.get<std::uint64_t>());
  }
  if (value.is_number_integer()) {
    const auto number = value.get<std::int64_t>();
    if (number < minimum || number > maximum) throw std::invalid_argument("is out of range");
    return static_cast<T>(number);
  }
  if (!value.is_number_float() || std::trunc(value.get<double>()) != value.get<double>())
    throw std::invalid_argument("must be an integer");
  // -minimum, a power of two, is the first double past maximum.
  const auto number = value.get<double>();
  if (number < static_cast<double>(minimum) || number >= -static_cast<double>(minimum))
    throw std::invalid_argument("is out of range");
  return static_cast<T>(number);
}

template <> struct codec<std::int32_t> {
  static json encode(std::int32_t value) { return value; }
  static std::int32_t decode(const json& value) { return decode_integer<std::int32_t>(value); }
};
template <> struct codec<bool> {
  static json encode(bool value) { return value; }
  static bool decode(const json& value) {
    if (!value.is_boolean()) throw std::invalid_argument("must be a boolean");
    return value.get<bool>();
  }
};
template <> struct codec<long long> {
  static json encode(long long value) { return value; }
  static long long decode(const json& value) { return decode_integer<long long>(value); }
};
template <> struct codec<double> {
  static json encode(double value) { return value; }
  static double decode(const json& value) {
    if (!value.is_number()) throw std::invalid_argument("must be a number");
    const double number = value.get<double>();
    if (!std::isfinite(number)) throw std::invalid_argument("must be a finite number");
    return number;
  }
};
template <> struct codec<std::string> {
  static json encode(const std::string& value) { return value; }
  static std::string decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    return value.get<std::string>();
  }
};
template <typename T> struct codec<std::vector<T>> {
  static json encode(const std::vector<T>& value) {
    json result = json::array();
    for (const auto& item : value)
      result.push_back(codec<T>::encode(item));
    return result;
  }
  static std::vector<T> decode(const json& value) {
    if (!value.is_array()) throw std::invalid_argument("must be an array");
    std::vector<T> result;
    for (const auto& item : value)
      result.push_back(codec<T>::decode(item));
    return result;
  }
};
// A map is a JSON object; JSON names its keys, so each is text and appears once.
template <typename T> struct codec<std::map<std::string, T>> {
  static json encode(const std::map<std::string, T>& value) {
    json result = json::object();
    for (const auto& [key, item] : value)
      result[key] = codec<T>::encode(item);
    return result;
  }
  static std::map<std::string, T> decode(const json& value) {
    if (!value.is_object()) throw std::invalid_argument("must be an object");
    std::map<std::string, T> result;
    for (auto it = value.begin(); it != value.end(); ++it) {
      try {
        result.emplace(it.key(), codec<T>::decode(it.value()));
      } catch (const std::invalid_argument& error) {
        throw std::invalid_argument("has " + it.key() + ", which " + error.what());
      }
    }
    return result;
  }
};
template <> struct codec<json> {
  static json encode(const json& value) { return value; }
  static json decode(const json& value) { return value; }
};
template <typename T> struct codec<std::optional<T>> {
  static json encode(const std::optional<T>& value) {
    return value ? codec<T>::encode(*value) : json(nullptr);
  }
  static std::optional<T> decode(const json& value) {
    return value.is_null() ? std::nullopt : std::optional<T>(codec<T>::decode(value));
  }
};
template <typename T> struct is_optional : std::false_type {};
template <typename T> struct is_optional<std::optional<T>> : std::true_type {};
template <typename T> T decode_optional_nullable(const json& value) {
  if constexpr (is_optional<typename T::value_type>::value) {
    if (value.is_null()) return T{std::in_place, typename T::value_type{}};
  }
  return codec<T>::decode(value);
}

template <typename... Ts> struct codec<std::variant<Ts...>> {
  static json encode(const std::variant<Ts...>& value) {
    return std::visit(
        [](const auto& item) {
          return codec<std::decay_t<decltype(item)>>::encode(item);
        },
        value
    );
  }
};

template <> struct codec<holder::api::Error> {
  static json encode(const holder::api::Error& value) {
    return {{"code", value.code}, {"message", value.message}};
  }
};
template <> struct codec<holder::api::ErrorResponse> {
  static json encode(const holder::api::ErrorResponse& value) {
    return {{"ok", value.ok}, {"error", codec<holder::api::Error>::encode(value.error)}};
  }
};

template <> struct codec<holder::api::CardLinkDeleteRequest> {
  static json encode(const holder::api::CardLinkDeleteRequest& value);
  static holder::api::CardLinkDeleteRequest decode(const json& value);
};
template <> struct codec<holder::api::AiRunEventData> {
  static json encode(const holder::api::AiRunEventData& value);
  static holder::api::AiRunEventData decode(const json& value);
};
template <> struct codec<holder::api::AiRunCreateRequest> {
  static json encode(const holder::api::AiRunCreateRequest& value);
  static holder::api::AiRunCreateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiThread> {
  static json encode(const holder::api::AiThread& value);
  static holder::api::AiThread decode(const json& value);
};
template <> struct codec<holder::api::AiMessage> {
  static json encode(const holder::api::AiMessage& value);
  static holder::api::AiMessage decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCreateResponseData> {
  static json encode(const holder::api::AiMessageCreateResponseData& value);
  static holder::api::AiMessageCreateResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCreateRequest> {
  static json encode(const holder::api::AiMessageCreateRequest& value);
  static holder::api::AiMessageCreateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiMessageUpdateResponseData> {
  static json encode(const holder::api::AiMessageUpdateResponseData& value);
  static holder::api::AiMessageUpdateResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiMessageUpdateRequest> {
  static json encode(const holder::api::AiMessageUpdateRequest& value);
  static holder::api::AiMessageUpdateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCaptureResponseData> {
  static json encode(const holder::api::AiMessageCaptureResponseData& value);
  static holder::api::AiMessageCaptureResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCaptureRequest> {
  static json encode(const holder::api::AiMessageCaptureRequest& value);
  static holder::api::AiMessageCaptureRequest decode(const json& value);
};
template <> struct codec<holder::api::AiRunItem> {
  static json encode(const holder::api::AiRunItem& value);
  static holder::api::AiRunItem decode(const json& value);
};
template <> struct codec<holder::api::AiThreadCreateResponseData> {
  static json encode(const holder::api::AiThreadCreateResponseData& value);
  static holder::api::AiThreadCreateResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiThreadCreateRequest> {
  static json encode(const holder::api::AiThreadCreateRequest& value);
  static holder::api::AiThreadCreateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiThreadPatchResponseData> {
  static json encode(const holder::api::AiThreadPatchResponseData& value);
  static holder::api::AiThreadPatchResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiThreadUpdateRequest> {
  static json encode(const holder::api::AiThreadUpdateRequest& value);
  static holder::api::AiThreadUpdateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiStreamResyncData> {
  static json encode(const holder::api::AiStreamResyncData& value);
  static holder::api::AiStreamResyncData decode(const json& value);
};
template <> struct codec<holder::api::routes::CardLink> {
  static json encode(const holder::api::routes::CardLink& value);
  static holder::api::routes::CardLink decode(const json& value);
};
template <> struct codec<holder::api::routes::CardLinkCreateRequest> {
  static json encode(const holder::api::routes::CardLinkCreateRequest& value);
  static holder::api::routes::CardLinkCreateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiMessageListResponse> {
  static json encode(const holder::api::AiMessageListResponse& value);
  static holder::api::AiMessageListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiMessageGetResponse> {
  static json encode(const holder::api::AiMessageGetResponse& value);
  static holder::api::AiMessageGetResponse decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCreateResponse> {
  static json encode(const holder::api::AiMessageCreateResponse& value);
  static holder::api::AiMessageCreateResponse decode(const json& value);
};
template <> struct codec<holder::api::AiMessageUpdateResponse> {
  static json encode(const holder::api::AiMessageUpdateResponse& value);
  static holder::api::AiMessageUpdateResponse decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCaptureResponse> {
  static json encode(const holder::api::AiMessageCaptureResponse& value);
  static holder::api::AiMessageCaptureResponse decode(const json& value);
};
template <> struct codec<holder::api::AiRunListResponse> {
  static json encode(const holder::api::AiRunListResponse& value);
  static holder::api::AiRunListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiRunGetResponse> {
  static json encode(const holder::api::AiRunGetResponse& value);
  static holder::api::AiRunGetResponse decode(const json& value);
};
template <> struct codec<holder::api::AiThreadListResponse> {
  static json encode(const holder::api::AiThreadListResponse& value);
  static holder::api::AiThreadListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiThreadGetResponse> {
  static json encode(const holder::api::AiThreadGetResponse& value);
  static holder::api::AiThreadGetResponse decode(const json& value);
};
template <> struct codec<holder::api::AiThreadCreateResponse> {
  static json encode(const holder::api::AiThreadCreateResponse& value);
  static holder::api::AiThreadCreateResponse decode(const json& value);
};
template <> struct codec<holder::api::AiThreadPatchResponse> {
  static json encode(const holder::api::AiThreadPatchResponse& value);
  static holder::api::AiThreadPatchResponse decode(const json& value);
};
template <> struct codec<holder::api::routes::CardLinkListResponse> {
  static json encode(const holder::api::routes::CardLinkListResponse& value);
  static holder::api::routes::CardLinkListResponse decode(const json& value);
};
template <> struct codec<holder::api::routes::CardLinkCreateResponse> {
  static json encode(const holder::api::routes::CardLinkCreateResponse& value);
  static holder::api::routes::CardLinkCreateResponse decode(const json& value);
};

inline json codec<holder::api::CardLinkDeleteRequest>::encode(
    const holder::api::CardLinkDeleteRequest& value
) {
  json result = json::object();
  if (value.to_card_id)
    result["to_card_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::CardLinkDeleteRequest>()
                                               .to_card_id)>>::encode(value.to_card_id);
  if (value.target_project_id)
    result["target_project_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::CardLinkDeleteRequest>()
                                               .target_project_id)>>::encode(value.target_project_id
        );
  if (value.to_type)
    result["to_type"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::CardLinkDeleteRequest>().to_type)>>::encode(value.to_type
    );
  if (value.kind)
    result["kind"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::CardLinkDeleteRequest>().kind)>>::encode(value.kind);
  return result;
}
inline holder::api::CardLinkDeleteRequest codec<holder::api::CardLinkDeleteRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected CardLinkDeleteRequest");
  holder::api::CardLinkDeleteRequest out{};
  if (value.contains("to_card_id"))
    out.to_card_id = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::CardLinkDeleteRequest>().to_card_id)>>(
        value.at("to_card_id")
    );
  if (value.contains("target_project_id"))
    out.target_project_id = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::CardLinkDeleteRequest>().target_project_id)>>(
        value.at("target_project_id")
    );
  if (value.contains("to_type"))
    out.to_type = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::CardLinkDeleteRequest>().to_type)>>(
        value.at("to_type")
    );
  if (value.contains("kind"))
    out.kind = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::CardLinkDeleteRequest>().kind)>>(
        value.at("kind")
    );
  return out;
}

inline json codec<holder::api::AiRunEventData>::encode(const holder::api::AiRunEventData& value) {
  json result = json::object();
  result["run_id"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiRunEventData>().run_id)>>::encode(value.run_id);
  if (value.status)
    result["status"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().status)>>::encode(value.status);
  if (value.created_at)
    result["created_at"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().created_at)>>::encode(value.created_at
    );
  if (value.delta)
    result["delta"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().delta)>>::encode(value.delta);
  if (value.message)
    result["message"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().message)>>::encode(value.message);
  if (value.error)
    result["error"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().error)>>::encode(value.error);
  if (value.runner_id)
    result["runner_id"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().runner_id)>>::encode(value.runner_id);
  if (value.model_ref)
    result["model_ref"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().model_ref)>>::encode(value.model_ref);
  if (value.model)
    result["model"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().model)>>::encode(value.model);
  if (value.provider)
    result["provider"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().provider)>>::encode(value.provider);
  if (value.context_compacted)
    result["context_compacted"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>()
                                               .context_compacted)>>::encode(value.context_compacted
        );
  if (value.cooldown_until)
    result["cooldown_until"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>()
                                               .cooldown_until)>>::encode(value.cooldown_until);
  if (value.router_model)
    result["router_model"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().router_model
        )>>::encode(value.router_model);
  if (value.ranked)
    result["ranked"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().ranked)>>::encode(value.ranked);
  if (value.partial)
    result["partial"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().partial)>>::encode(value.partial);
  return result;
}
inline holder::api::AiRunEventData codec<holder::api::AiRunEventData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected AiRunEventData");
  holder::api::AiRunEventData out{};
  if (!value.contains("run_id")) throw std::invalid_argument("missing run_id");
  out.run_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().run_id)>>::
          decode(value.at("run_id")),
      "run_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("run_id").is_null()) throw std::invalid_argument("run_id must not be null");
  if (value.contains("status"))
    out.status = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().status)>>(
        value.at("status")
    );
  if (value.contains("created_at"))
    out.created_at = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().created_at)>>(
        value.at("created_at")
    );
  if (value.contains("delta"))
    out.delta = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().delta)>>(
        value.at("delta")
    );
  if (value.contains("message"))
    out.message = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().message)>>(
        value.at("message")
    );
  if (value.contains("error"))
    out.error = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().error)>>(
        value.at("error")
    );
  if (value.contains("runner_id"))
    out.runner_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().runner_id)>>(
        value.at("runner_id")
    );
  if (value.contains("model_ref"))
    out.model_ref = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().model_ref)>>(
        value.at("model_ref")
    );
  if (value.contains("model"))
    out.model = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().model)>>(
        value.at("model")
    );
  if (value.contains("provider"))
    out.provider = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().provider)>>(
        value.at("provider")
    );
  if (value.contains("context_compacted"))
    out.context_compacted = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunEventData>().context_compacted)>>(
        value.at("context_compacted")
    );
  if (value.contains("cooldown_until"))
    out.cooldown_until = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().cooldown_until)>>(
        value.at("cooldown_until")
    );
  if (value.contains("router_model"))
    out.router_model = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().router_model)>>(
        value.at("router_model")
    );
  if (value.contains("ranked"))
    out.ranked = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().ranked)>>(
        value.at("ranked")
    );
  if (value.contains("partial"))
    out.partial = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunEventData>().partial)>>(
        value.at("partial")
    );
  return out;
}

inline json codec<holder::api::AiRunCreateRequest>::encode(
    const holder::api::AiRunCreateRequest& value
) {
  json result = json::object();
  result["prompt"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiRunCreateRequest>().prompt)>>::encode(value.prompt);
  if (value.mode)
    result["mode"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunCreateRequest>().mode)>>::encode(value.mode);
  if (value.model)
    result["model"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunCreateRequest>().model)>>::encode(value.model);
  if (value.provider)
    result["provider"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunCreateRequest>().provider)>>::encode(value.provider
    );
  if (value.project_id)
    result["project_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>()
                                               .project_id)>>::encode(value.project_id);
  if (value.thread_id)
    result["thread_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().thread_id
        )>>::encode(value.thread_id);
  if (value.context)
    result["context"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunCreateRequest>().context)>>::encode(value.context);
  if (value.runner_id)
    result["runner_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().runner_id
        )>>::encode(value.runner_id);
  return result;
}
inline holder::api::AiRunCreateRequest codec<holder::api::AiRunCreateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiRunCreateRequest");
  holder::api::AiRunCreateRequest out{};
  if (!value.contains("prompt")) throw std::invalid_argument("missing prompt");
  out.prompt = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().prompt)>>::
          decode(value.at("prompt")),
      "prompt",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("prompt").is_null()) throw std::invalid_argument("prompt must not be null");
  if (value.contains("mode"))
    out.mode = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().mode)>>(
        value.at("mode")
    );
  if (value.contains("model"))
    out.model = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().model)>>(
        value.at("model")
    );
  if (value.contains("provider"))
    out.provider = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().provider)>>(
        value.at("provider")
    );
  if (value.contains("project_id"))
    out.project_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().project_id)>>(
        value.at("project_id")
    );
  if (value.contains("thread_id"))
    out.thread_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().thread_id)>>(
        value.at("thread_id")
    );
  if (value.contains("context") && !value.at("context").is_null() &&
      !value.at("context").is_object())
    throw std::invalid_argument("context must be an object");
  if (value.contains("context"))
    out.context = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().context)>>(
        value.at("context")
    );
  if (value.contains("runner_id"))
    out.runner_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunCreateRequest>().runner_id)>>(
        value.at("runner_id")
    );
  return out;
}

inline json codec<holder::api::AiThread>::encode(const holder::api::AiThread& value) {
  json result = json::object();
  result["thread_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThread>().thread_id)>>::encode(
          value.thread_id
      );
  result["project_id"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThread>().project_id)>>::encode(value.project_id);
  if (value.card_id)
    result["card_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThread>().card_id)>>::encode(
            value.card_id
        );
  result["title"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThread>().title)>>::encode(
          value.title
      );
  result["created_at"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThread>().created_at)>>::encode(value.created_at);
  result["updated_at"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThread>().updated_at)>>::encode(value.updated_at);
  return result;
}
inline holder::api::AiThread codec<holder::api::AiThread>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected AiThread");
  holder::api::AiThread out{};
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  out.thread_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThread>().thread_id)>>::decode(
          value.at("thread_id")
      ),
      "thread_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("thread_id").is_null()) throw std::invalid_argument("thread_id must not be null");
  if (!value.contains("project_id")) throw std::invalid_argument("missing project_id");
  out.project_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThread>().project_id)>>::
          decode(value.at("project_id")),
      "project_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("project_id").is_null()) throw std::invalid_argument("project_id must not be null");
  if (value.contains("card_id"))
    out.card_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiThread>().card_id)>>(
        value.at("card_id")
    );
  if (!value.contains("title")) throw std::invalid_argument("missing title");
  out.title = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThread>().title)>>::decode(
          value.at("title")
      ),
      "title",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("title").is_null()) throw std::invalid_argument("title must not be null");
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  out.created_at = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThread>().created_at)>>::decode(value.at("created_at"));
  if (value.at("created_at").is_null()) throw std::invalid_argument("created_at must not be null");
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  out.updated_at = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThread>().updated_at)>>::decode(value.at("updated_at"));
  if (value.at("updated_at").is_null()) throw std::invalid_argument("updated_at must not be null");
  return out;
}

inline json codec<holder::api::AiMessage>::encode(const holder::api::AiMessage& value) {
  json result = json::object();
  result["message_id"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessage>().message_id)>>::encode(value.message_id);
  result["thread_id"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessage>().thread_id)>>::encode(value.thread_id);
  result["role"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().role)>>::encode(
          value.role
      );
  result["source"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().source)>>::encode(
          value.source
      );
  result["provider"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().provider)>>::encode(
          value.provider
      );
  result["model"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().model)>>::encode(
          value.model
      );
  result["content"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().content)>>::encode(
          value.content
      );
  result["created_at"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessage>().created_at)>>::encode(value.created_at);
  result["deleted_at"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessage>().deleted_at)>>::encode(value.deleted_at);
  result["prompt_hash"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessage>().prompt_hash)>>::encode(value.prompt_hash);
  result["meta_json"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessage>().meta_json)>>::encode(value.meta_json);
  return result;
}
inline holder::api::AiMessage codec<holder::api::AiMessage>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessage");
  holder::api::AiMessage out{};
  if (!value.contains("message_id")) throw std::invalid_argument("missing message_id");
  out.message_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().message_id)>>::
          decode(value.at("message_id")),
      "message_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("message_id").is_null()) throw std::invalid_argument("message_id must not be null");
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  out.thread_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().thread_id)>>::
          decode(value.at("thread_id")),
      "thread_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("thread_id").is_null()) throw std::invalid_argument("thread_id must not be null");
  if (!value.contains("role")) throw std::invalid_argument("missing role");
  out.role = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().role)>>::decode(
          value.at("role")
      ),
      "role",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("role").is_null()) throw std::invalid_argument("role must not be null");
  if (!value.contains("source")) throw std::invalid_argument("missing source");
  out.source = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().source)>>::decode(
          value.at("source")
      ),
      "source",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("source").is_null()) throw std::invalid_argument("source must not be null");
  if (!value.contains("provider")) throw std::invalid_argument("missing provider");
  out.provider =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().provider)>>::decode(
          value.at("provider")
      );
  if (!value.contains("model")) throw std::invalid_argument("missing model");
  out.model =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().model)>>::decode(
          value.at("model")
      );
  if (!value.contains("content")) throw std::invalid_argument("missing content");
  out.content = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().content)>>::decode(
          value.at("content")
      ),
      "content",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("content").is_null()) throw std::invalid_argument("content must not be null");
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  out.created_at = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessage>().created_at)>>::decode(value.at("created_at"));
  if (value.at("created_at").is_null()) throw std::invalid_argument("created_at must not be null");
  if (!value.contains("deleted_at")) throw std::invalid_argument("missing deleted_at");
  out.deleted_at = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessage>().deleted_at)>>::decode(value.at("deleted_at"));
  if (!value.contains("prompt_hash")) throw std::invalid_argument("missing prompt_hash");
  out.prompt_hash =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessage>().prompt_hash)>>::
          decode(value.at("prompt_hash"));
  if (!value.contains("meta_json")) throw std::invalid_argument("missing meta_json");
  out.meta_json = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessage>().meta_json)>>::decode(value.at("meta_json"));
  return out;
}

inline json codec<holder::api::AiMessageCreateResponseData>::encode(
    const holder::api::AiMessageCreateResponseData& value
) {
  json result = json::object();
  result["message_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateResponseData>()
                                             .message_id)>>::encode(value.message_id);
  return result;
}
inline holder::api::AiMessageCreateResponseData codec<
    holder::api::AiMessageCreateResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageCreateResponseData");
  holder::api::AiMessageCreateResponseData out{};
  if (!value.contains("message_id")) throw std::invalid_argument("missing message_id");
  out.message_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateResponseData>()
                                             .message_id)>>::decode(value.at("message_id")),
      "message_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("message_id").is_null()) throw std::invalid_argument("message_id must not be null");
  return out;
}

inline json codec<holder::api::AiMessageCreateRequest>::encode(
    const holder::api::AiMessageCreateRequest& value
) {
  json result = json::object();
  if (value.message_id)
    result["message_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>()
                                               .message_id)>>::encode(value.message_id);
  result["thread_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>()
                                             .thread_id)>>::encode(value.thread_id);
  result["role"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCreateRequest>().role)>>::encode(value.role);
  result["source"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCreateRequest>().source)>>::encode(value.source);
  if (value.provider)
    result["provider"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>()
                                               .provider)>>::encode(value.provider);
  if (value.model)
    result["model"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCreateRequest>().model)>>::encode(value.model);
  result["content"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCreateRequest>().content)>>::encode(value.content
  );
  if (value.created_at)
    result["created_at"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>()
                                               .created_at)>>::encode(value.created_at);
  if (value.prompt_hash)
    result["prompt_hash"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>()
                                               .prompt_hash)>>::encode(value.prompt_hash);
  if (value.meta_json)
    result["meta_json"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>()
                                               .meta_json)>>::encode(value.meta_json);
  return result;
}
inline holder::api::AiMessageCreateRequest codec<holder::api::AiMessageCreateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageCreateRequest");
  holder::api::AiMessageCreateRequest out{};
  if (value.contains("message_id"))
    out.message_id = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCreateRequest>().message_id)>>(
        value.at("message_id")
    );
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  out.thread_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>()
                                             .thread_id)>>::decode(value.at("thread_id")),
      "thread_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("thread_id").is_null()) throw std::invalid_argument("thread_id must not be null");
  if (!value.contains("role")) throw std::invalid_argument("missing role");
  out.role = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>().role
      )>>::decode(value.at("role")),
      "role",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("role").is_null()) throw std::invalid_argument("role must not be null");
  if (!value.contains("source")) throw std::invalid_argument("missing source");
  out.source = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>().source
      )>>::decode(value.at("source")),
      "source",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("source").is_null()) throw std::invalid_argument("source must not be null");
  if (value.contains("provider"))
    out.provider = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCreateRequest>().provider)>>(value.at("provider"
    ));
  if (value.contains("model"))
    out.model = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>().model)>>(
        value.at("model")
    );
  if (!value.contains("content")) throw std::invalid_argument("missing content");
  out.content = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCreateRequest>().content
      )>>::decode(value.at("content")),
      "content",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("content").is_null()) throw std::invalid_argument("content must not be null");
  if (value.contains("created_at"))
    out.created_at = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCreateRequest>().created_at)>>(
        value.at("created_at")
    );
  if (value.contains("prompt_hash"))
    out.prompt_hash = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCreateRequest>().prompt_hash)>>(
        value.at("prompt_hash")
    );
  if (value.contains("meta_json"))
    out.meta_json = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCreateRequest>().meta_json)>>(
        value.at("meta_json")
    );
  return out;
}

inline json codec<holder::api::AiMessageUpdateResponseData>::encode(
    const holder::api::AiMessageUpdateResponseData& value
) {
  json result = json::object();
  result["message_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateResponseData>()
                                             .message_id)>>::encode(value.message_id);
  return result;
}
inline holder::api::AiMessageUpdateResponseData codec<
    holder::api::AiMessageUpdateResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageUpdateResponseData");
  holder::api::AiMessageUpdateResponseData out{};
  if (!value.contains("message_id")) throw std::invalid_argument("missing message_id");
  out.message_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateResponseData>()
                                             .message_id)>>::decode(value.at("message_id")),
      "message_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("message_id").is_null()) throw std::invalid_argument("message_id must not be null");
  return out;
}

inline json codec<holder::api::AiMessageUpdateRequest>::encode(
    const holder::api::AiMessageUpdateRequest& value
) {
  json result = json::object();
  if (value.role)
    result["role"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageUpdateRequest>().role)>>::encode(value.role);
  if (value.source)
    result["source"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageUpdateRequest>().source)>>::encode(value.source
    );
  if (value.provider)
    result["provider"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateRequest>()
                                               .provider)>>::encode(value.provider);
  if (value.model)
    result["model"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageUpdateRequest>().model)>>::encode(value.model);
  if (value.content)
    result["content"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateRequest>()
                                               .content)>>::encode(value.content);
  if (value.created_at)
    result["created_at"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateRequest>()
                                               .created_at)>>::encode(value.created_at);
  if (value.prompt_hash)
    result["prompt_hash"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateRequest>()
                                               .prompt_hash)>>::encode(value.prompt_hash);
  if (value.meta_json)
    result["meta_json"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateRequest>()
                                               .meta_json)>>::encode(value.meta_json);
  return result;
}
inline holder::api::AiMessageUpdateRequest codec<holder::api::AiMessageUpdateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageUpdateRequest");
  holder::api::AiMessageUpdateRequest out{};
  if (value.contains("role"))
    out.role = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateRequest>().role)>>(
        value.at("role")
    );
  if (value.contains("source"))
    out.source = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateRequest>().source)>>(
        value.at("source")
    );
  if (value.contains("provider"))
    out.provider = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageUpdateRequest>().provider)>>(value.at("provider"
    ));
  if (value.contains("model"))
    out.model = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateRequest>().model)>>(
        value.at("model")
    );
  if (value.contains("content"))
    out.content = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageUpdateRequest>().content)>>(
        value.at("content")
    );
  if (value.contains("created_at"))
    out.created_at = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageUpdateRequest>().created_at)>>(
        value.at("created_at")
    );
  if (value.contains("prompt_hash"))
    out.prompt_hash = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageUpdateRequest>().prompt_hash)>>(
        value.at("prompt_hash")
    );
  if (value.contains("meta_json"))
    out.meta_json = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageUpdateRequest>().meta_json)>>(
        value.at("meta_json")
    );
  return out;
}

inline json codec<holder::api::AiMessageCaptureResponseData>::encode(
    const holder::api::AiMessageCaptureResponseData& value
) {
  json result = json::object();
  result["thread_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureResponseData>()
                                             .thread_id)>>::encode(value.thread_id);
  result["user_message_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureResponseData>()
                                             .user_message_id)>>::encode(value.user_message_id);
  result["assistant_message_id"] = codec<
      std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureResponseData>()
                                       .assistant_message_id)>>::encode(value.assistant_message_id);
  return result;
}
inline holder::api::AiMessageCaptureResponseData codec<
    holder::api::AiMessageCaptureResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageCaptureResponseData");
  holder::api::AiMessageCaptureResponseData out{};
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  out.thread_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureResponseData>()
                                             .thread_id)>>::decode(value.at("thread_id")),
      "thread_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("thread_id").is_null()) throw std::invalid_argument("thread_id must not be null");
  if (!value.contains("user_message_id")) throw std::invalid_argument("missing user_message_id");
  out.user_message_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureResponseData>()
                                             .user_message_id)>>::decode(value.at("user_message_id")
      ),
      "user_message_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("user_message_id").is_null())
    throw std::invalid_argument("user_message_id must not be null");
  if (!value.contains("assistant_message_id"))
    throw std::invalid_argument("missing assistant_message_id");
  out.assistant_message_id = ai_json::check_text(
      codec<std::remove_cvref_t<
          decltype(std::declval<holder::api::AiMessageCaptureResponseData>().assistant_message_id
          )>>::decode(value.at("assistant_message_id")),
      "assistant_message_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("assistant_message_id").is_null())
    throw std::invalid_argument("assistant_message_id must not be null");
  return out;
}

inline json codec<holder::api::AiMessageCaptureRequest>::encode(
    const holder::api::AiMessageCaptureRequest& value
) {
  json result = json::object();
  result["project_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>()
                                             .project_id)>>::encode(value.project_id);
  if (value.thread_id)
    result["thread_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>()
                                               .thread_id)>>::encode(value.thread_id);
  result["prompt"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCaptureRequest>().prompt)>>::encode(value.prompt);
  result["response"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>()
                                             .response)>>::encode(value.response);
  if (value.source)
    result["source"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCaptureRequest>().source)>>::encode(value.source
    );
  if (value.provider)
    result["provider"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>()
                                               .provider)>>::encode(value.provider);
  if (value.model)
    result["model"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCaptureRequest>().model)>>::encode(value.model);
  if (value.url)
    result["url"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCaptureRequest>().url)>>::encode(value.url);
  if (value.context)
    result["context"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>()
                                               .context)>>::encode(value.context);
  if (value.created_at)
    result["created_at"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>()
                                               .created_at)>>::encode(value.created_at);
  return result;
}
inline holder::api::AiMessageCaptureRequest codec<holder::api::AiMessageCaptureRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageCaptureRequest");
  holder::api::AiMessageCaptureRequest out{};
  if (!value.contains("project_id")) throw std::invalid_argument("missing project_id");
  out.project_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>()
                                             .project_id)>>::decode(value.at("project_id")),
      "project_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("project_id").is_null()) throw std::invalid_argument("project_id must not be null");
  if (value.contains("thread_id"))
    out.thread_id = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCaptureRequest>().thread_id)>>(
        value.at("thread_id")
    );
  if (!value.contains("prompt")) throw std::invalid_argument("missing prompt");
  out.prompt = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>().prompt
      )>>::decode(value.at("prompt")),
      "prompt",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("prompt").is_null()) throw std::invalid_argument("prompt must not be null");
  if (!value.contains("response")) throw std::invalid_argument("missing response");
  out.response = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>()
                                             .response)>>::decode(value.at("response")),
      "response",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("response").is_null()) throw std::invalid_argument("response must not be null");
  if (value.contains("source"))
    out.source = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>().source)>>(
        value.at("source")
    );
  if (value.contains("provider"))
    out.provider = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCaptureRequest>().provider)>>(
        value.at("provider")
    );
  if (value.contains("model"))
    out.model = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>().model)>>(
        value.at("model")
    );
  if (value.contains("url"))
    out.url = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureRequest>().url)>>(
        value.at("url")
    );
  if (value.contains("context") && !value.at("context").is_null() &&
      !value.at("context").is_object())
    throw std::invalid_argument("context must be an object");
  if (value.contains("context"))
    out.context = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCaptureRequest>().context)>>(value.at("context")
    );
  if (value.contains("created_at"))
    out.created_at = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiMessageCaptureRequest>().created_at)>>(
        value.at("created_at")
    );
  return out;
}

inline json codec<holder::api::AiRunItem>::encode(const holder::api::AiRunItem& value) {
  json result = json::object();
  result["run_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().run_id)>>::encode(
          value.run_id
      );
  if (value.project_id)
    result["project_id"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunItem>().project_id)>>::encode(value.project_id);
  if (value.thread_id)
    result["thread_id"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunItem>().thread_id)>>::encode(value.thread_id);
  if (value.message_id)
    result["message_id"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunItem>().message_id)>>::encode(value.message_id);
  result["mode"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().mode)>>::encode(
          value.mode
      );
  result["prompt"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().prompt)>>::encode(
          value.prompt
      );
  if (value.context_json)
    result["context_json"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunItem>().context_json)>>::encode(value.context_json);
  if (value.router_model)
    result["router_model"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunItem>().router_model)>>::encode(value.router_model);
  if (value.router_runner_id)
    result["router_runner_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().router_runner_id
        )>>::encode(value.router_runner_id);
  if (value.ranked_json)
    result["ranked_json"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunItem>().ranked_json)>>::encode(value.ranked_json);
  if (value.policy_trace_json)
    result["policy_trace_json"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().policy_trace_json
        )>>::encode(value.policy_trace_json);
  if (value.policy_trace)
    result["policy_trace"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunItem>().policy_trace)>>::encode(value.policy_trace);
  if (value.chosen_model)
    result["chosen_model"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiRunItem>().chosen_model)>>::encode(value.chosen_model);
  if (value.chosen_runner_id)
    result["chosen_runner_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().chosen_runner_id
        )>>::encode(value.chosen_runner_id);
  result["status"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().status)>>::encode(
          value.status
      );
  if (value.error)
    result["error"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().error)>>::encode(
            value.error
        );
  result["created_at"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiRunItem>().created_at)>>::encode(value.created_at);
  result["updated_at"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiRunItem>().updated_at)>>::encode(value.updated_at);
  return result;
}
inline holder::api::AiRunItem codec<holder::api::AiRunItem>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected AiRunItem");
  holder::api::AiRunItem out{};
  if (!value.contains("run_id")) throw std::invalid_argument("missing run_id");
  out.run_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().run_id)>>::decode(
          value.at("run_id")
      ),
      "run_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("run_id").is_null()) throw std::invalid_argument("run_id must not be null");
  if (value.contains("project_id"))
    out.project_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().project_id)>>(
        value.at("project_id")
    );
  if (value.contains("thread_id"))
    out.thread_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().thread_id)>>(
        value.at("thread_id")
    );
  if (value.contains("message_id"))
    out.message_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().message_id)>>(
        value.at("message_id")
    );
  if (!value.contains("mode")) throw std::invalid_argument("missing mode");
  out.mode = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().mode)>>::decode(
          value.at("mode")
      ),
      "mode",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("mode").is_null()) throw std::invalid_argument("mode must not be null");
  if (!value.contains("prompt")) throw std::invalid_argument("missing prompt");
  out.prompt = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().prompt)>>::decode(
          value.at("prompt")
      ),
      "prompt",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("prompt").is_null()) throw std::invalid_argument("prompt must not be null");
  if (value.contains("context_json"))
    out.context_json = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().context_json)>>(
        value.at("context_json")
    );
  if (value.contains("router_model"))
    out.router_model = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().router_model)>>(
        value.at("router_model")
    );
  if (value.contains("router_runner_id"))
    out.router_runner_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().router_runner_id)>>(
        value.at("router_runner_id")
    );
  if (value.contains("ranked_json"))
    out.ranked_json = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().ranked_json)>>(
        value.at("ranked_json")
    );
  if (value.contains("policy_trace_json"))
    out.policy_trace_json = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().policy_trace_json)>>(
        value.at("policy_trace_json")
    );
  if (value.contains("policy_trace") && !value.at("policy_trace").is_null() &&
      !value.at("policy_trace").is_object())
    throw std::invalid_argument("policy_trace must be an object");
  if (value.contains("policy_trace"))
    out.policy_trace = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().policy_trace)>>(
        value.at("policy_trace")
    );
  if (value.contains("chosen_model"))
    out.chosen_model = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().chosen_model)>>(
        value.at("chosen_model")
    );
  if (value.contains("chosen_runner_id"))
    out.chosen_runner_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().chosen_runner_id)>>(
        value.at("chosen_runner_id")
    );
  if (!value.contains("status")) throw std::invalid_argument("missing status");
  out.status = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().status)>>::decode(
          value.at("status")
      ),
      "status",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("status").is_null()) throw std::invalid_argument("status must not be null");
  if (value.contains("error"))
    out.error = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiRunItem>().error)>>(
        value.at("error")
    );
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  out.created_at = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiRunItem>().created_at)>>::decode(value.at("created_at"));
  if (value.at("created_at").is_null()) throw std::invalid_argument("created_at must not be null");
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  out.updated_at = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiRunItem>().updated_at)>>::decode(value.at("updated_at"));
  if (value.at("updated_at").is_null()) throw std::invalid_argument("updated_at must not be null");
  return out;
}

inline json codec<holder::api::AiThreadCreateResponseData>::encode(
    const holder::api::AiThreadCreateResponseData& value
) {
  json result = json::object();
  result["thread_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateResponseData>()
                                             .thread_id)>>::encode(value.thread_id);
  return result;
}
inline holder::api::AiThreadCreateResponseData codec<
    holder::api::AiThreadCreateResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected AiThreadCreateResponseData");
  holder::api::AiThreadCreateResponseData out{};
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  out.thread_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateResponseData>()
                                             .thread_id)>>::decode(value.at("thread_id")),
      "thread_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("thread_id").is_null()) throw std::invalid_argument("thread_id must not be null");
  return out;
}

inline json codec<holder::api::AiThreadCreateRequest>::encode(
    const holder::api::AiThreadCreateRequest& value
) {
  json result = json::object();
  if (value.thread_id)
    result["thread_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateRequest>()
                                               .thread_id)>>::encode(value.thread_id);
  result["project_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateRequest>()
                                             .project_id)>>::encode(value.project_id);
  result["title"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadCreateRequest>().title)>>::encode(value.title);
  if (value.card_id)
    result["card_id"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiThreadCreateRequest>().card_id)>>::encode(value.card_id
    );
  if (value.created_at)
    result["created_at"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateRequest>()
                                               .created_at)>>::encode(value.created_at);
  if (value.updated_at)
    result["updated_at"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateRequest>()
                                               .updated_at)>>::encode(value.updated_at);
  return result;
}
inline holder::api::AiThreadCreateRequest codec<holder::api::AiThreadCreateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiThreadCreateRequest");
  holder::api::AiThreadCreateRequest out{};
  if (value.contains("thread_id"))
    out.thread_id = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiThreadCreateRequest>().thread_id)>>(
        value.at("thread_id")
    );
  if (!value.contains("project_id")) throw std::invalid_argument("missing project_id");
  out.project_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateRequest>()
                                             .project_id)>>::decode(value.at("project_id")),
      "project_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("project_id").is_null()) throw std::invalid_argument("project_id must not be null");
  if (!value.contains("title")) throw std::invalid_argument("missing title");
  out.title = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateRequest>().title
      )>>::decode(value.at("title")),
      "title",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("title").is_null()) throw std::invalid_argument("title must not be null");
  if (value.contains("card_id"))
    out.card_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateRequest>().card_id)>>(
        value.at("card_id")
    );
  if (value.contains("created_at"))
    out.created_at = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiThreadCreateRequest>().created_at)>>(
        value.at("created_at")
    );
  if (value.contains("updated_at"))
    out.updated_at = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiThreadCreateRequest>().updated_at)>>(
        value.at("updated_at")
    );
  return out;
}

inline json codec<holder::api::AiThreadPatchResponseData>::encode(
    const holder::api::AiThreadPatchResponseData& value
) {
  json result = json::object();
  result["thread_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadPatchResponseData>()
                                             .thread_id)>>::encode(value.thread_id);
  return result;
}
inline holder::api::AiThreadPatchResponseData codec<holder::api::AiThreadPatchResponseData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiThreadPatchResponseData");
  holder::api::AiThreadPatchResponseData out{};
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  out.thread_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadPatchResponseData>()
                                             .thread_id)>>::decode(value.at("thread_id")),
      "thread_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("thread_id").is_null()) throw std::invalid_argument("thread_id must not be null");
  return out;
}

inline json codec<holder::api::AiThreadUpdateRequest>::encode(
    const holder::api::AiThreadUpdateRequest& value
) {
  json result = json::object();
  if (value.title)
    result["title"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiThreadUpdateRequest>().title)>>::encode(value.title);
  if (value.card_id)
    result["card_id"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::AiThreadUpdateRequest>().card_id)>>::encode(value.card_id
    );
  result["updated_at"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadUpdateRequest>()
                                             .updated_at)>>::encode(value.updated_at);
  return result;
}
inline holder::api::AiThreadUpdateRequest codec<holder::api::AiThreadUpdateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiThreadUpdateRequest");
  holder::api::AiThreadUpdateRequest out{};
  if (value.contains("title"))
    out.title = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadUpdateRequest>().title)>>(
        value.at("title")
    );
  if (value.contains("card_id"))
    out.card_id = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadUpdateRequest>().card_id)>>(
        value.at("card_id")
    );
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  out.updated_at =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadUpdateRequest>()
                                             .updated_at)>>::decode(value.at("updated_at"));
  if (value.at("updated_at").is_null()) throw std::invalid_argument("updated_at must not be null");
  return out;
}

inline json codec<holder::api::AiStreamResyncData>::encode(
    const holder::api::AiStreamResyncData& value
) {
  json result = json::object();
  result["reason"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiStreamResyncData>().reason)>>::encode(value.reason);
  return result;
}
inline holder::api::AiStreamResyncData codec<holder::api::AiStreamResyncData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiStreamResyncData");
  holder::api::AiStreamResyncData out{};
  if (!value.contains("reason")) throw std::invalid_argument("missing reason");
  out.reason = [&] {
    auto result =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiStreamResyncData>().reason
        )>>::decode(value.at("reason"));
    if (result != "history_unavailable") throw std::invalid_argument("invalid reason");
    return result;
  }();
  if (value.at("reason").is_null()) throw std::invalid_argument("reason must not be null");
  return out;
}

inline json codec<holder::api::routes::CardLink>::encode(const holder::api::routes::CardLink& value
) {
  json result = json::object();
  result["from_card_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLink>().from_card_id
      )>>::encode(value.from_card_id);
  result["to_card_id"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::routes::CardLink>().to_card_id)>>::encode(value.to_card_id
  );
  if (value.target_project_id)
    result["target_project_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLink>()
                                               .target_project_id)>>::encode(value.target_project_id
        );
  if (value.source_project_id)
    result["source_project_id"] =
        codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLink>()
                                               .source_project_id)>>::encode(value.source_project_id
        );
  result["to_type"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::routes::CardLink>().to_type)>>::encode(value.to_type);
  result["kind"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::routes::CardLink>().kind)>>::encode(value.kind);
  if (value.label)
    result["label"] = codec<std::remove_cvref_t<
        decltype(std::declval<holder::api::routes::CardLink>().label)>>::encode(value.label);
  result["created_at"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::routes::CardLink>().created_at)>>::encode(value.created_at
  );
  return result;
}
inline holder::api::routes::CardLink codec<holder::api::routes::CardLink>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected CardLink");
  holder::api::routes::CardLink out{};
  if (!value.contains("from_card_id")) throw std::invalid_argument("missing from_card_id");
  out.from_card_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLink>().from_card_id
      )>>::decode(value.at("from_card_id")),
      "from_card_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("from_card_id").is_null())
    throw std::invalid_argument("from_card_id must not be null");
  if (!value.contains("to_card_id")) throw std::invalid_argument("missing to_card_id");
  out.to_card_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLink>().to_card_id
      )>>::decode(value.at("to_card_id")),
      "to_card_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("to_card_id").is_null()) throw std::invalid_argument("to_card_id must not be null");
  if (value.contains("target_project_id"))
    out.target_project_id = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::routes::CardLink>().target_project_id)>>(
        value.at("target_project_id")
    );
  if (value.contains("source_project_id"))
    out.source_project_id = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::routes::CardLink>().source_project_id)>>(
        value.at("source_project_id")
    );
  if (!value.contains("to_type")) throw std::invalid_argument("missing to_type");
  out.to_type = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLink>().to_type)>>::
          decode(value.at("to_type")),
      "to_type",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("to_type").is_null()) throw std::invalid_argument("to_type must not be null");
  if (!value.contains("kind")) throw std::invalid_argument("missing kind");
  out.kind = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLink>().kind)>>::
          decode(value.at("kind")),
      "kind",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("kind").is_null()) throw std::invalid_argument("kind must not be null");
  if (value.contains("label"))
    out.label = decode_optional_nullable<
        std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLink>().label)>>(
        value.at("label")
    );
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  out.created_at =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLink>().created_at
      )>>::decode(value.at("created_at"));
  if (value.at("created_at").is_null()) throw std::invalid_argument("created_at must not be null");
  return out;
}

inline json codec<holder::api::routes::CardLinkCreateRequest>::encode(
    const holder::api::routes::CardLinkCreateRequest& value
) {
  json result = json::object();
  result["to_card_id"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateRequest>()
                                             .to_card_id)>>::encode(value.to_card_id);
  if (value.target_project_id)
    result["target_project_id"] = codec<
        std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateRequest>()
                                         .target_project_id)>>::encode(value.target_project_id);
  if (value.to_type)
    result["to_type"] = codec<
        std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateRequest>()
                                         .to_type)>>::encode(value.to_type);
  if (value.kind)
    result["kind"] = codec<
        std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateRequest>().kind
        )>>::encode(value.kind);
  if (value.label)
    result["label"] = codec<
        std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateRequest>()
                                         .label)>>::encode(value.label);
  if (value.created_at)
    result["created_at"] = codec<
        std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateRequest>()
                                         .created_at)>>::encode(value.created_at);
  return result;
}
inline holder::api::routes::CardLinkCreateRequest codec<
    holder::api::routes::CardLinkCreateRequest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected CardLinkCreateRequest");
  holder::api::routes::CardLinkCreateRequest out{};
  if (!value.contains("to_card_id")) throw std::invalid_argument("missing to_card_id");
  out.to_card_id = ai_json::check_text(
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateRequest>()
                                             .to_card_id)>>::decode(value.at("to_card_id")),
      "to_card_id",
      0,
      std::numeric_limits<std::size_t>::max()
  );
  if (value.at("to_card_id").is_null()) throw std::invalid_argument("to_card_id must not be null");
  if (value.contains("target_project_id"))
    out.target_project_id = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::routes::CardLinkCreateRequest>().target_project_id)>>(
        value.at("target_project_id")
    );
  if (value.contains("to_type"))
    out.to_type = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::routes::CardLinkCreateRequest>().to_type)>>(
        value.at("to_type")
    );
  if (value.contains("kind"))
    out.kind = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::routes::CardLinkCreateRequest>().kind)>>(value.at("kind")
    );
  if (value.contains("label"))
    out.label = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::routes::CardLinkCreateRequest>().label)>>(
        value.at("label")
    );
  if (value.contains("created_at"))
    out.created_at = decode_optional_nullable<std::remove_cvref_t<
        decltype(std::declval<holder::api::routes::CardLinkCreateRequest>().created_at)>>(
        value.at("created_at")
    );
  return out;
}

inline json codec<holder::api::AiMessageListResponse>::encode(
    const holder::api::AiMessageListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageListResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageListResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiMessageListResponse codec<holder::api::AiMessageListResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageListResponse");
  holder::api::AiMessageListResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageListResponse>().ok
  )>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageListResponse>().data)>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiMessageGetResponse>::encode(
    const holder::api::AiMessageGetResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageGetResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageGetResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiMessageGetResponse codec<holder::api::AiMessageGetResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageGetResponse");
  holder::api::AiMessageGetResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageGetResponse>().ok
  )>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageGetResponse>().data)>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiMessageCreateResponse>::encode(
    const holder::api::AiMessageCreateResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCreateResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCreateResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiMessageCreateResponse codec<holder::api::AiMessageCreateResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageCreateResponse");
  holder::api::AiMessageCreateResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCreateResponse>().ok)>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCreateResponse>().data)>>::decode(value.at("data")
  );
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiMessageUpdateResponse>::encode(
    const holder::api::AiMessageUpdateResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageUpdateResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageUpdateResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiMessageUpdateResponse codec<holder::api::AiMessageUpdateResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageUpdateResponse");
  holder::api::AiMessageUpdateResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageUpdateResponse>().ok)>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageUpdateResponse>().data)>>::decode(value.at("data")
  );
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiMessageCaptureResponse>::encode(
    const holder::api::AiMessageCaptureResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCaptureResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCaptureResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiMessageCaptureResponse codec<holder::api::AiMessageCaptureResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiMessageCaptureResponse");
  holder::api::AiMessageCaptureResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiMessageCaptureResponse>().ok)>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiMessageCaptureResponse>().data
      )>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiRunListResponse>::encode(
    const holder::api::AiRunListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiRunListResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiRunListResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiRunListResponse codec<holder::api::AiRunListResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiRunListResponse");
  holder::api::AiRunListResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunListResponse>().ok)>>::
      decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunListResponse>().data
  )>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiRunGetResponse>::encode(const holder::api::AiRunGetResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunGetResponse>().ok
  )>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiRunGetResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiRunGetResponse codec<holder::api::AiRunGetResponse>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiRunGetResponse");
  holder::api::AiRunGetResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunGetResponse>().ok)>>::
      decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiRunGetResponse>().data
  )>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiThreadListResponse>::encode(
    const holder::api::AiThreadListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadListResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadListResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiThreadListResponse codec<holder::api::AiThreadListResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiThreadListResponse");
  holder::api::AiThreadListResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadListResponse>().ok
  )>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadListResponse>().data)>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiThreadGetResponse>::encode(
    const holder::api::AiThreadGetResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadGetResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadGetResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiThreadGetResponse codec<holder::api::AiThreadGetResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiThreadGetResponse");
  holder::api::AiThreadGetResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadGetResponse>().ok
  )>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadGetResponse>().data)>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiThreadCreateResponse>::encode(
    const holder::api::AiThreadCreateResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadCreateResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadCreateResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiThreadCreateResponse codec<holder::api::AiThreadCreateResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiThreadCreateResponse");
  holder::api::AiThreadCreateResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadCreateResponse>().ok
  )>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadCreateResponse>().data)>>::decode(value.at("data")
  );
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::AiThreadPatchResponse>::encode(
    const holder::api::AiThreadPatchResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadPatchResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadPatchResponse>().data)>>::encode(value.data);
  return result;
}
inline holder::api::AiThreadPatchResponse codec<holder::api::AiThreadPatchResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected AiThreadPatchResponse");
  holder::api::AiThreadPatchResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<decltype(std::declval<holder::api::AiThreadPatchResponse>().ok
  )>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::AiThreadPatchResponse>().data)>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::routes::CardLinkListResponse>::encode(
    const holder::api::routes::CardLinkListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::routes::CardLinkListResponse>().ok)>>::encode(value.ok);
  result["data"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::routes::CardLinkListResponse>().data)>>::encode(value.data
  );
  return result;
}
inline holder::api::routes::CardLinkListResponse codec<
    holder::api::routes::CardLinkListResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected CardLinkListResponse");
  holder::api::routes::CardLinkListResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::routes::CardLinkListResponse>().ok)>>::decode(value.at("ok"
  ));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkListResponse>()
                                             .data)>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

inline json codec<holder::api::routes::CardLinkCreateResponse>::encode(
    const holder::api::routes::CardLinkCreateResponse& value
) {
  json result = json::object();
  result["ok"] = codec<std::remove_cvref_t<
      decltype(std::declval<holder::api::routes::CardLinkCreateResponse>().ok)>>::encode(value.ok);
  result["data"] =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateResponse>()
                                             .data)>>::encode(value.data);
  return result;
}
inline holder::api::routes::CardLinkCreateResponse codec<
    holder::api::routes::CardLinkCreateResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected CardLinkCreateResponse");
  holder::api::routes::CardLinkCreateResponse out{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  out.ok =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateResponse>()
                                             .ok)>>::decode(value.at("ok"));
  if (value.at("ok").is_null()) throw std::invalid_argument("ok must not be null");
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  out.data =
      codec<std::remove_cvref_t<decltype(std::declval<holder::api::routes::CardLinkCreateResponse>()
                                             .data)>>::decode(value.at("data"));
  if (value.at("data").is_null()) throw std::invalid_argument("data must not be null");
  return out;
}

template <typename T> json encode(const T& value) { return codec<T>::encode(value); }
template <typename T> T decode(const json& value) { return codec<T>::decode(value); }
} // namespace ai_json

namespace ai_events {
inline api_runtime::event<nlohmann::json> chunk(const holder::api::AiRunEventData& data) {
  return {"chunk", ai_json::encode(data)};
}
inline api_runtime::event<nlohmann::json> done(const holder::api::AiRunEventData& data) {
  return {"done", ai_json::encode(data)};
}
inline api_runtime::event<nlohmann::json> failed(const holder::api::AiRunEventData& data) {
  return {"failed", ai_json::encode(data)};
}
inline api_runtime::event<nlohmann::json> fallback(const holder::api::AiRunEventData& data) {
  return {"fallback", ai_json::encode(data)};
}
inline api_runtime::event<nlohmann::json> progress(const holder::api::AiRunEventData& data) {
  return {"progress", ai_json::encode(data)};
}
inline api_runtime::event<nlohmann::json> resync_required(
    const holder::api::AiStreamResyncData& data
) {
  return {"resync_required", ai_json::encode(data)};
}
inline api_runtime::event<nlohmann::json> router(const holder::api::AiRunEventData& data) {
  return {"router", ai_json::encode(data)};
}
inline api_runtime::event<nlohmann::json> router_result(const holder::api::AiRunEventData& data) {
  return {"router_result", ai_json::encode(data)};
}
inline api_runtime::event<nlohmann::json> run_started(const holder::api::AiRunEventData& data) {
  return {"run_started", ai_json::encode(data)};
}
} // namespace ai_events
