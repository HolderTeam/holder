#include "commands/AiRun.h"
#include "commands/HttpStream.h"
#include "commands/Support.h"

#include <iostream>
#include <string_view>
#include <utility>

namespace holder::cli {
namespace {

namespace http = boost::beast::http;
using Json = nlohmann::json;
using namespace std::chrono_literals;

constexpr auto usage = "Usage: holderctl ai run --provider <provider> --auth <plan|api_key> "
                       "[--model <model>] [--project <id>] [--json] [--] <prompt>";
constexpr std::size_t max_event_bytes = 8 * 1024 * 1024;

void append_bounded(std::string& target, std::string_view text) {
  if (text.size() > max_event_bytes - target.size()) {
    throw CliError("invalid_run_stream", "A run event exceeds 8 MiB.");
  }
  target.append(text);
}

class RunOutput {
 public:
  explicit RunOutput(bool as_json)
      : as_json_(as_json) {}

  bool read(std::string_view bytes) {
    while (!bytes.empty()) {
      const auto newline = bytes.find('\n');
      append_bounded(line_, bytes.substr(0, newline));
      if (newline == std::string_view::npos) return true;
      bytes.remove_prefix(newline + 1);
      if (line_.ends_with('\r')) line_.pop_back();
      if (line_.empty()) {
        if (!data_.empty()) dispatch();
        if (finished_) return false;
        event_.clear();
        id_.clear();
        data_.clear();
      } else {
        const auto colon = line_.find(':');
        const auto field = std::string_view(line_).substr(0, colon);
        auto value = colon == std::string::npos ? std::string_view{}
                                                : std::string_view(line_).substr(colon + 1);
        if (value.starts_with(' ')) value.remove_prefix(1);
        if (field == "event") event_ = value;
        if (field == "id") id_ = value;
        if (field == "data") {
          append_bounded(data_, value);
          append_bounded(data_, "\n");
        }
      }
      line_.clear();
    }
    return true;
  }

  void require_finished() const {
    if (!finished_) {
      throw CliError("run_stream_interrupted", "The daemon stream ended before the run finished.");
    }
  }

 private:
  void dispatch() {
    const auto data = Json::parse(data_, nullptr, false);
    if (!data.is_object()) {
      throw CliError("invalid_run_stream", "The daemon sent an invalid run event.");
    }
    if (as_json_) {
      Json frame = {{"event", event_.empty() ? "message" : event_}, {"data", data}};
      if (!id_.empty()) frame["id"] = id_;
      std::cout << frame.dump() << '\n' << std::flush;
    } else if (event_ == "progress" && !data.contains("provider") && !data.contains("model")) {
      const auto message = json_string(data, "message");
      if (!message.empty()) std::cerr << message << '\n';
    } else if (event_ == "chunk") {
      std::cout << json_string(data, "delta") << std::flush;
    }
    if (!std::cout) throw CliError("output_failed", "Could not write the run output.");
    if (event_ == "failed") {
      throw CliError(
          json_string(data, "error_code", "ai_run_failed"),
          json_string(data, "error", "The AI run failed."),
          {{"run_id", json_string(data, "run_id")}}
      );
    }
    finished_ = event_ == "done";
    const auto cut_short = json_string(data, "cut_short");
    if (finished_ && !as_json_ && cut_short == "declined") {
      std::cerr << "\nNote: the model declined this request.\n";
    } else if (finished_ && !as_json_ && !cut_short.empty()) {
      std::cerr << "\nWarning: this reply was cut short: " << cut_short_reason(cut_short) << '\n';
    }
  }

  static std::string_view cut_short_reason(std::string_view reason) {
    if (reason == "length") return "it reached the length limit.";
    if (reason == "filtered") return "the service's content filter stopped it.";
    return "the service stopped before finishing it.";
  }

  const bool as_json_;
  bool finished_ = false;
  std::string line_;
  std::string event_;
  std::string id_;
  std::string data_;
};

[[noreturn]] void invalid_usage() { throw CliError("invalid_usage", usage, {}, "", 2); }

void require_plan_support(const DaemonConnection& connection, const std::string& provider) {
  // Older daemons ignore unknown run fields, including the plan billing selector.
  // Confirm the provider supports plan sign-in before sending a billable request.
  const auto target = "/ai/providers/" + url_encode_component(provider) + "/accounts";
  std::string response;
  try {
    http_stream_response(
        connection,
        {http::verb::get, target, 11},
        40s,
        "provider_plan_unavailable",
        [](const auto&) {
        },
        [&](std::string_view bytes) {
          append_bounded(response, bytes);
          return true;
        }
    );
  } catch (const CliError& error) {
    const auto& details = error.details();
    if (error.code() != "not_found" &&
        (!details.is_object() || details.value("http_status", 0) != 404)) {
      throw;
    }
    throw CliError(
        "provider_plan_unavailable",
        "The local daemon or selected provider does not support plan runs."
    );
  }
  const auto accounts = Json::parse(response, nullptr, false);
  if (!accounts.is_object() || !accounts.contains("ok") || accounts["ok"] != true ||
      !accounts.contains("data") || !accounts["data"].is_array()) {
    throw CliError("provider_plan_unavailable", "Could not confirm plan support with the daemon.");
  }
}

} // namespace

int command_ai_run(const holder::core::Paths& paths, int argc, char* argv[]) {
  if (argc == 4 && std::string_view(argv[3]) == "--help") {
    std::cout << usage
              << "\nStream answer text to stdout. --json emits one JSON object per event.\n"
                 "With --project the selected provider can receive relevant card contents, "
                 "names, meetings, promises, milestones, attachment names and the dates and "
                 "types of card changes from that project. "
                 "Lookups are read-only and may use additional requests.\n";
    return 0;
  }
  Json input = Json::object();
  bool as_json = false;
  bool positional_only = false;
  for (int index = 3; index < argc; ++index) {
    const std::string_view argument = argv[index];
    if (!positional_only && argument == "--") {
      positional_only = true;
      continue;
    }
    if (!positional_only && argument == "--json") {
      as_json = true;
      continue;
    }
    if (!positional_only && argument.starts_with('-')) {
      if (argument != "--provider" && argument != "--auth" && argument != "--model" &&
          argument != "--project")
        invalid_usage();
      const auto key = argument == "--auth"      ? std::string_view("cloud_auth")
                       : argument == "--project" ? std::string_view("project_id")
                                                 : argument.substr(2);
      if (input.contains(key) || ++index >= argc) invalid_usage();
      const std::string_view value = argv[index];
      if (value.empty() || value.starts_with("--")) invalid_usage();
      input[key] = value;
    } else {
      if (input.contains("prompt") || argument.find_first_not_of(" \t\r\n") == argument.npos)
        invalid_usage();
      input["prompt"] = argument;
    }
  }
  if (!input.contains("provider") || !input.contains("prompt") ||
      (input.value("cloud_auth", "") != "plan" && input.value("cloud_auth", "") != "api_key")) {
    invalid_usage();
  }

  const auto connection = read_secure_daemon_connection(paths);
  if (input.at("cloud_auth") == "plan") {
    require_plan_support(connection, input.at("provider").get<std::string>());
  }
  http::request<http::string_body> request{http::verb::post, "/ai/runs", 11};
  request.set(http::field::content_type, "application/json");
  request.set(http::field::accept, "text/event-stream, application/json");
  request.body() = input.dump();
  request.prepare_payload();

  RunOutput output(as_json);
  http_stream_response(
      connection,
      std::move(request),
      4min,
      "run_stream_interrupted",
      [](const auto& header) {
        const auto content_type = header[http::field::content_type];
        if (content_type != "text/event-stream" && !content_type.starts_with("text/event-stream;"))
          throw CliError("invalid_run_stream", "The daemon did not return a run event stream.");
      },
      [&](std::string_view bytes) {
        return output.read(bytes);
      }
  );
  output.require_finished();
  return 0;
}

} // namespace holder::cli
