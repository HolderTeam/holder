#include "github/GitHubTransport.h"

#include "platform/TrustedCertificates.h"

#include <boost/asio/io_context.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>
#include <openssl/ssl.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

namespace holder::github {
namespace {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using tcp = asio::ip::tcp;

constexpr const char* kApiHost = "api.github.com";
constexpr const char* kSignInHost = "github.com";
constexpr std::uint64_t kMaxResponseBytes = 16ULL * 1024 * 1024;

// GitHub's limits start afresh every hour, so a longer wait means one of the clocks is wrong.
constexpr long long kMaxLimitResetSeconds = 3600;

// A header's whole number, or nothing.
std::optional<long long> number_in(std::string_view text) {
  long long number = 0;
  const auto* end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, number);
  if (parsed.ec != std::errc{} || parsed.ptr != end || number < 0) return std::nullopt;
  return number;
}

std::optional<int> retry_after(const http::response<http::string_body>& response) {
  constexpr long long kMaxSeconds = 24LL * 60 * 60;
  if (const auto seconds = number_in(response[http::field::retry_after]))
    return static_cast<int>(std::min(*seconds, kMaxSeconds));
  if (response["X-RateLimit-Remaining"] != "0") return std::nullopt;
  const auto reset = number_in(response["X-RateLimit-Reset"]);
  if (!reset) return std::nullopt;
  using namespace std::chrono;
  const auto now = duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
  return static_cast<int>(std::clamp<long long>(*reset - now + 1, 0, kMaxLimitResetSeconds));
}

// Runs one asynchronous step to its end. Beast's timeouts only apply to asynchronous calls.
template <class Start> void run_step(asio::io_context& ioc, Start start) {
  beast::error_code result = asio::error::operation_aborted;
  start([&result](const beast::error_code& error, const auto&...) {
    result = error;
  });
  ioc.restart();
  ioc.run();
  if (result) throw beast::system_error(result);
}

HttpResponse send_request(
    const HttpsOptions& options,
    const std::string& host,
    http::request<http::string_body> request
) {
  request.set(http::field::host, host);
  request.set(http::field::user_agent, "holder");
  request.set(http::field::connection, "close");
  request.prepare_payload();

  asio::io_context ioc;
  asio::ssl::context tls(asio::ssl::context::tls_client);
  holder::platform::trust_system_certificates(tls);
  tcp::resolver resolver(ioc);
  const auto endpoints =
      options.endpoint ? tcp::resolver::results_type::create(*options.endpoint, host, "443")
                       : resolver.resolve(host, "443"); // LCOV_EXCL_LINE: needs the real service

  beast::ssl_stream<beast::tcp_stream> stream(ioc, tls);
  if (!SSL_set_tlsext_host_name(stream.native_handle(), host.c_str())) // LCOV_EXCL_LINE
    throw std::runtime_error("couldn't set the TLS host name"); // LCOV_EXCL_LINE
  stream.set_verify_mode(asio::ssl::verify_peer);
  stream.set_verify_callback(asio::ssl::host_name_verification(host));

  auto& connection = beast::get_lowest_layer(stream);
  connection.expires_after(options.timeout);
  run_step(ioc, [&](auto done) {
    connection.async_connect(endpoints, done);
  });
  run_step(ioc, [&](auto done) {
    stream.async_handshake(asio::ssl::stream_base::client, done);
  });
  run_step(ioc, [&](auto done) {
    http::async_write(stream, request, done);
  });
  beast::flat_buffer buffer;
  http::response_parser<http::string_body> parser;
  parser.body_limit(kMaxResponseBytes);
  run_step(ioc, [&](auto done) {
    http::async_read(stream, buffer, parser, done);
  });

  const auto& response = parser.get();
  HttpResponse out;
  out.status = static_cast<int>(response.result_int());
  out.body = response.body();
  out.rate_limit_used_up = response["X-RateLimit-Remaining"] == "0";
  out.location = response[http::field::location];
  out.retry_after_seconds = retry_after(response);
  return out;
}

// Any failure to get an answer, as the TransportError callers expect.
template <class Send> HttpResponse or_transport_error(Send send) {
  try {
    return send();
  } catch (const std::exception& error) {
    throw TransportError(std::string("couldn't reach GitHub: ") + error.what());
  }
}

} // namespace

Transport https_transport(HttpsOptions options) {
  return [options = std::move(options)](const HttpRequest& in, const std::string& access_token) {
    http::request<http::string_body> request{http::string_to_verb(in.method), in.target, 11};
    request.set(http::field::accept, "application/vnd.github+json");
    request.set("X-GitHub-Api-Version", "2022-11-28");
    request.set(http::field::authorization, "Bearer " + access_token);
    if (!in.body.empty()) {
      request.set(http::field::content_type, "application/json; charset=utf-8");
      request.body() = in.body;
    }
    return or_transport_error([&] {
      return send_request(options, kApiHost, std::move(request));
    });
  };
}

SignInTransport https_sign_in_transport(HttpsOptions options) {
  return [options = std::move(options)](const std::string& path, const std::string& form) {
    http::request<http::string_body> request{http::verb::post, path, 11};
    // Without this, GitHub answers with a form instead of JSON.
    request.set(http::field::accept, "application/json");
    request.set(http::field::content_type, "application/x-www-form-urlencoded");
    request.body() = form;
    return or_transport_error([&] {
      return send_request(options, kSignInHost, std::move(request));
    });
  };
}

} // namespace holder::github
