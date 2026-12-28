#pragma once

#include "ai/AssistantTools.h"
#include "api/support/CloudConfig.h"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::api::support {

struct CloudResponseParse {
  std::optional<std::string> text;
  std::string error_code;
  std::string error_message;
  // Why the service stopped before the reply was finished: "length", "filtered" or "other".
  // "declined" means that the text is the model's complete explanation for not answering.
  std::string cut_short;
};

// What a cloud call reports besides its text.
struct CloudCallInfo {
  long long input_tokens = 0;
  std::string cut_short; // As in CloudResponseParse.
  std::string error_code;
  // The error in Holder's own words. The service's can name the account or part of the key, so
  // only this one may be saved in a project, which others can read.
  std::string error_reason;
};

// Usage in the rolling quota windows, including any earlier calls in this run.
struct CloudLookupUsage {
  long long minute_requests = 0;
  long long minute_tokens = 0;
  long long day_requests = 0;
};

using RecordLookupUsage = std::function<CloudLookupUsage(long long sent, long long received)>;
inline constexpr long long kCloudResponseReserve = 512;

using CloudModelRunnerOverride = std::function<std::optional<std::string>(
    const CloudProviderConfig& provider,
    const CloudModelConfig& model,
    const std::string& api_key,
    const std::string& prompt_with_context,
    std::string* error
)>;
using CloudTransportPostOverride = std::function<bool(
    const std::string& base_url,
    const std::string& target_path_and_query,
    const std::vector<std::pair<std::string, std::string>>& headers,
    const std::string& request_body,
    int* out_status,
    std::string* out_body,
    std::string* error
)>;

long long estimate_tokens_from_text(const std::string& text);
std::string compact_context_tail(
    const std::string& context_json,
    long long allowed_context_tokens,
    bool* compacted
);
CloudResponseParse parse_cloud_response(
    const std::string& provider_kind,
    int status,
    const std::string& response_body
);
std::optional<std::string> run_cloud_model(
    const CloudProviderConfig& provider,
    const CloudModelConfig& model,
    const std::string& api_key,
    const std::string& prompt_with_context,
    std::string* error, // A sentence for the person who sent the prompt.
    CloudCallInfo* info = nullptr,
    const holder::ai::AssistantTools* tools = nullptr,
    CloudLookupUsage usage = {},
    const RecordLookupUsage& record_usage = {}
);
// Whether the service refused the key or its account, so that no model of it would answer.
bool cloud_error_is_for_account(const std::string& error_code);
// Whether the same request could succeed later without anyone changing anything.
bool cloud_error_may_pass(const std::string& error_code);
// Whether this model cannot take the request, such as a prompt that is too long for it, although
// another model might.
bool cloud_error_is_for_model(const std::string& error_code);
void set_run_cloud_model_override_for_tests(CloudModelRunnerOverride fn);
void clear_run_cloud_model_override_for_tests();
void set_cloud_transport_post_override_for_tests(CloudTransportPostOverride fn);
void clear_cloud_transport_post_override_for_tests();

} // namespace holder::api::support
