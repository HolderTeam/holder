#include "commands/HttpStream.h"

#include <boost/asio.hpp>
#include <boost/beast/core.hpp>

#include <array>
#include <limits>
#include <utility>

namespace holder::cli {

void http_stream_response(
    const DaemonConnection& connection,
    boost::beast::http::request<boost::beast::http::string_body> request,
    std::chrono::seconds timeout,
    const std::string& failure_code,
    const std::function<void(const boost::beast::http::response_header<>&)>& on_header,
    const std::function<bool(std::string_view)>& on_body
) try {
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;
  boost::asio::io_context context;
  tcp::resolver resolver(context);
  boost::beast::tcp_stream stream(context);
  // Beast deadlines apply to asynchronous operations. This context belongs only to this
  // request; it is never a daemon/shared I/O context.
  auto perform = [&](auto initiate) {
    context.restart();
    stream.expires_after(timeout);
    boost::system::error_code result = boost::asio::error::operation_aborted;
    initiate([&](boost::system::error_code error, auto...) {
      result = error;
    });
    context.run();
    return result;
  };
  auto checked = [&](auto initiate) {
    const auto error = perform(std::move(initiate));
    if (error) throw boost::system::system_error(error);
  };
  const auto endpoints = resolver.resolve(connection.bind, std::to_string(connection.port));
  checked([&](auto handler) {
    stream.async_connect(endpoints, std::move(handler));
  });
  request.set(http::field::host, connection.bind);
  request.set(http::field::user_agent, "holderctl");
  request.set(http::field::authorization, "Bearer " + connection.token);
  request.keep_alive(false);
  checked([&](auto handler) {
    http::async_write(stream, request, std::move(handler));
  });

  boost::beast::flat_buffer buffer;
  http::response_parser<http::buffer_body> parser;
  parser.body_limit((std::numeric_limits<std::uint64_t>::max)());
  checked([&](auto handler) {
    http::async_read_header(stream, buffer, parser, std::move(handler));
  });
  const bool success = parser.get().result() == http::status::ok;
  if (success) on_header(parser.get().base());
  std::string error_body;
  std::array<char, 64 * 1024> bytes{};
  while (!parser.is_done()) {
    parser.get().body().data = bytes.data();
    parser.get().body().size = bytes.size();
    const auto error = perform([&](auto handler) {
      http::async_read_some(stream, buffer, parser, std::move(handler));
    });
    const auto count = bytes.size() - parser.get().body().size;
    if (success && count > 0) {
      if (!on_body(std::string_view(bytes.data(), count))) return;
    } else if (!success && count > 0) {
      if (error_body.size() + count > 1024 * 1024) {
        throw CliError(failure_code, "Server error response exceeds 1 MiB.");
      }
      error_body.append(bytes.data(), count);
    }
    if (error && error != http::error::need_buffer) {
      throw CliError(failure_code, "Incomplete daemon response: " + error.message());
    }
  }
  boost::system::error_code ignored;
  stream.socket().shutdown(tcp::socket::shutdown_both, ignored);
  if (!success) {
    const auto payload = nlohmann::json::parse(error_body, nullptr, false);
    std::string code = failure_code;
    std::string message = "HTTP " + std::to_string(parser.get().result_int());
    nlohmann::json details = {{"http_status", parser.get().result_int()}};
    if (payload.is_object() && payload.contains("error") && payload.at("error").is_object()) {
      const auto& error = payload.at("error");
      code = json_string(error, "code", code);
      message = json_string(error, "message", message);
      if (error.contains("details")) details = error.at("details");
    }
    throw CliError(code, message, std::move(details), message);
  }
} catch (const boost::system::system_error& error) {
  throw CliError(failure_code, "Daemon request failed: " + std::string(error.what()));
}

} // namespace holder::cli
