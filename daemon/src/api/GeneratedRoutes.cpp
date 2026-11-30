#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

#include "api/GeneratedRoutes.h"

#include "api/CoreErrors.h"
#include "api/RecoverySnapshots.h"

#include "api/AiRuntime.h"
#include "api/generated/AiRoutes.h"
#include "api/generated/ContractRoutes.h"
#include "api/generated/DaemonRoutes.h"
#include "api/support/HttpResponses.h"
#include "api/support/StreamServer.h"
#include "capi/Context.h"
#include "index/FtsIndexer.h"
#include "platform/Paths.h"
#include "privacy/SecretStore.h"

#include <boost/beast/http.hpp>
#include <nlohmann/json.hpp>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace holder::api {
namespace {

namespace http = boost::beast::http;

GeneratedFileResponse prepare_recovery_download(
    holder_context& core,
    const std::string& id,
    const std::function<std::string()>& uuid_v4
) {
  // The spool contains plaintext. Remove its directory entry before capturing on POSIX
  // and let Windows delete it on close. In both cases the response owns the open handle.
  boost::beast::file temporary;
#ifdef _WIN32
  const auto path = std::filesystem::temp_directory_path() / ("holder-recovery-" + uuid_v4());
  const auto handle = CreateFileW(
      path.c_str(),
      GENERIC_READ | GENERIC_WRITE | DELETE,
      0,
      nullptr,
      CREATE_NEW,
      FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE,
      nullptr
  );
  if (handle == INVALID_HANDLE_VALUE)
    throw std::system_error(
        static_cast<int>(GetLastError()),
        std::system_category(),
        "create recovery snapshot spool"
    );
  temporary.native_handle(handle);
#else
  (void)uuid_v4;
  auto path = (std::filesystem::temp_directory_path() / "holder-recovery-XXXXXX").string();
#ifdef __linux__
  const auto fd = ::mkostemp(path.data(), O_CLOEXEC);
#else
  const auto fd = ::mkstemp(path.data());
#endif
  if (fd < 0)
    throw std::system_error(errno, std::generic_category(), "create recovery snapshot spool");
  temporary.native_handle(fd);
  if (::unlink(path.c_str()) != 0)
    throw std::system_error(errno, std::generic_category(), "unlink recovery snapshot spool");
#ifndef __linux__
  if (::fcntl(fd, F_SETFD, FD_CLOEXEC) != 0)
    throw std::system_error(errno, std::generic_category(), "secure recovery snapshot spool");
#endif
#endif
  const auto write_all = [&](std::string_view bytes) {
    while (!bytes.empty()) {
      boost::system::error_code error;
      const auto count = temporary.write(bytes.data(), bytes.size(), error);
      if (error) throw boost::system::system_error(error, "write recovery snapshot spool");
      if (count == 0) throw std::runtime_error("could not write recovery snapshot spool");
      bytes.remove_prefix(count);
    }
  };
  holder::contract::write_recovery_snapshot(core, id, [&](std::string_view line) {
    write_all(line);
    write_all("\n");
  });
  boost::system::error_code error;
  temporary.seek(0, error);
  if (error) throw boost::system::system_error(error, "rewind recovery snapshot spool");

  GeneratedFileResponse response{http::status::ok, 11};
  response.body().reset(std::move(temporary), error);
  if (error) throw boost::system::system_error(error, "open recovery snapshot spool for transfer");
  response.set(http::field::content_type, "application/octet-stream");
  response.set(http::field::cache_control, "no-store");
  response.keep_alive(false);
  response.prepare_payload();
  return response;
}

struct Context {
  holder::platform::Db& db;
  holder::llm::RunnerRegistry* registry;
  holder::index::FtsIndexer* fts;
  holder::privacy::SecretStore* secret_store;
  holder::git::GitOps* git_ops;
  std::function<std::string()> uuid_v4;
  std::chrono::steady_clock::time_point started_at;
  holder::card::CardStore* card_store;
  holder::api::support::EventService* events;
  // The request's Host header: where the caller reached this daemon.
  std::optional<std::string> host;
  // The request's connection, for a route that streams as it runs.
  support::RequestSocket* socket;
};

std::string error_code(int status) {
  switch (status) {
  case 400:
    return "bad_request";
  case 404:
    return "not_found";
  case 405:
    return "method_not_allowed";
  case 409:
    return "conflict";
  default:
    return "error";
  }
}

// A failure's message, as UTF-8 a JSON body can carry: a message can quote a request's bytes, such
// as the parser's for a body that is not JSON.
std::string utf8_message(const char* what) {
  return nlohmann::json::parse(
             nlohmann::json(what).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace)
  )
      .get<std::string>();
}

} // namespace

ErrorResponse api_error_body(
    std::type_identity<ErrorResponse>,
    int status,
    const std::exception& error
) {
  return {false, {error_code(status), utf8_message(error.what())}};
}

ErrorResponse api_error_body(
    std::type_identity<ErrorResponse>,
    int,
    const holder::privacy::PrivacyError& error
) {
  return {
      false,
      {holder::privacy::privacy_error_code_name(error.code()), utf8_message(error.what())}
  };
}

ErrorResponse api_error_body(std::type_identity<ErrorResponse>, int, const CodedError& error) {
  return {false, {error.code, utf8_message(error.what())}};
}

namespace {

// Daemon-only contract routes use the same URL and JSON checks as core-backed routes.
// Their implementations need daemon services or a live socket, so they are dispatched here.
// Methods declared by the contract or served directly by the daemon, for a 405's Allow header.
std::string allowed_methods(const std::string& path) {
  std::set<std::string> methods;
  for (const auto method : contract_http::allowed_methods(path))
    methods.emplace(method);
  std::string allow;
  for (const auto& method : methods)
    allow += (allow.empty() ? "" : ", ") + method;
  return allow;
}

} // namespace

api_runtime::host_value download_recovery_snapshot(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    const std::function<std::string()>& uuid_v4,
    std::string project_id,
    bool stream
) {
  std::optional<holder::index::FtsIndexer> own_fts;
  holder_context core(db, fts != nullptr ? *fts : own_fts.emplace(db), git_ops);
  core.secret_store = secret_store;

  return holder::contract::with_contract_errors([&]() -> api_runtime::host_value {
    if (stream) {
      return {
          200,
          std::make_shared<GeneratedFileResponse>(
              prepare_recovery_download(core, project_id, uuid_v4)
          )
      };
    }
    constexpr std::size_t max_snapshot_bytes = 2 * 1024 * 1024;
    auto snapshot =
        holder::contract::capture_recovery_snapshot(core, project_id, max_snapshot_bytes);
    GeneratedResponse response{http::status::ok, 11};
    response.body() = std::move(snapshot);
    response.set(http::field::content_type, "application/octet-stream");
    response.set(http::field::cache_control, "no-store");
    response.keep_alive(false);
    response.prepare_payload();
    return {200, std::move(response)};
  });
}

bool is_public_generated_route(const GeneratedRequest& req) {
  const auto target = req.target();
  const std::string method(req.method_string());
  const std::string path(target.data(), target.size());
  return contract_http::is_public(method, path);
}

bool dispatch_generated_routes(
    const GeneratedRequest& req,
    GeneratedResponse& res,
    holder::platform::Db& db,
    holder::llm::RunnerRegistry* registry,
    holder::index::FtsIndexer* fts,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    std::function<std::string()> uuid_v4,
    std::chrono::steady_clock::time_point started_at,
    holder::card::CardStore* card_store,
    holder::api::support::EventService* events,
    support::StreamServer* stream,
    boost::asio::ip::tcp::socket* socket,
    std::optional<GeneratedFileResponse>* file
) {
  const auto target = req.target();
  std::optional<support::RequestSocket> request_socket;
  if (socket != nullptr) request_socket.emplace(support::RequestSocket{*socket});
  Context context{
      db,
      registry,
      fts,
      secret_store,
      git_ops,
      std::move(uuid_v4),
      started_at,
      card_store,
      events,
      req.count(http::field::host) > 0
          ? std::optional<std::string>(std::string(req[http::field::host]))
          : std::nullopt,
      request_socket ? &*request_socket : nullptr
  };
  const std::string method(req.method_string());
  const std::string path(target.data(), target.size());
  try {
    const auto header = [&req](std::string_view name) -> std::optional<std::string> {
      const auto field = req.find(boost::beast::string_view(name.data(), name.size()));
      if (field == req.end()) return std::nullopt;
      return std::string(field->value());
    };
    if (auto answered = ::daemon_http::dispatch(method, path, req.body(), context, header)) {
      if (auto* download = std::any_cast<std::shared_ptr<GeneratedFileResponse>>(&answered->hosted
          )) {
        if (file == nullptr) throw std::logic_error("no one to serve a file response");
        file->emplace(std::move(**download));
      } else if (auto* buffered = std::any_cast<GeneratedResponse>(&answered->hosted)) {
        res = std::move(*buffered);
      } else if (answered->hosted.has_value()) {
        if (stream == nullptr) throw std::logic_error("no one to serve a host-written response");
        *stream = std::any_cast<support::StreamServer>(std::move(answered->hosted));
      } else if (answered->status == 204) {
        res = support::stream_finished_response();
      } else if (answered->text) {
        res = {static_cast<http::status>(answered->status), 11};
        res.set(http::field::content_type, answered->text->media_type);
        res.keep_alive(false);
        res.body() = std::move(answered->text->value);
        res.prepare_payload();
      } else {
        res = support::json_response(static_cast<http::status>(answered->status), answered->body);
      }
      return true;
    }
    // AI handlers use the Python contract's generated daemon dispatcher and codec. Core backed
    // operations use the generated core dispatcher.
    auto generated = ai_http::dispatch(method, path, req.body(), context, header);
    if (!generated) {
      // The contract's operations run in core with this worker's services. An indexer only
      // refers to its database, so a caller without one gets one on the same database.
      std::optional<holder::index::FtsIndexer> own_fts;
      holder_context core(db, fts != nullptr ? *fts : own_fts.emplace(db), git_ops);
      core.secret_store = secret_store;
      const auto paths = holder::core::Paths::resolve("holder");
      core.projects_root = holder::core::default_projects_root();
      core.registry_path = paths.project_registry_path();
      if (const auto answered = contract_http::dispatch(method, path, req.body(), core)) {
        res = support::json_response(static_cast<http::status>(answered->status), answered->body);
        return true;
      }
    }
    if (!generated) {
      // A path only the contract serves, with another method.
      const auto allow = allowed_methods(path);
      if (allow.empty()) return false;
      res = support::json_response(
          http::status::method_not_allowed,
          ai_json::encode(api_error_body(
              std::type_identity<ErrorResponse>{},
              405,
              std::runtime_error("method not allowed")
          ))
      );
      res.set(http::field::allow, allow);
      return true;
    }
    if (generated->host.has_value()) {
      // A host-value route: the session serves the body with the route's StreamServer.
      auto server = std::any_cast<support::StreamServer>(std::move(generated->host));
      if (stream == nullptr) throw std::logic_error("no one to serve a host-written response");
      *stream = std::move(server);
      return true;
    }
    if (generated->status == 204) {
      res = support::stream_finished_response();
      return true;
    }
    res = support::json_response(static_cast<http::status>(generated->status), generated->body);
  } catch (const std::exception& error) {
    // Operations' own failures are already 500s from the generated dispatcher.
    // This only keeps a failure outside them from escaping to the worker.
    res = support::json_response(
        http::status::internal_server_error,
        ai_json::encode(api_error_body(std::type_identity<ErrorResponse>{}, 500, error))
    );
  }
  return true;
}

} // namespace holder::api
