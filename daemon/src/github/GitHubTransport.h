#pragma once

#include <boost/asio/ip/tcp.hpp>

#include <chrono>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>

namespace holder::github {

struct HttpRequest {
  std::string method;
  std::string target; // the path and query, already encoded
  std::string body; // JSON, or empty for none
};

struct HttpResponse {
  int status = 0;
  std::string body;
  // When to try again, if GitHub said: as a wait, or as when a used-up limit starts afresh.
  std::optional<int> retry_after_seconds;
  bool rate_limit_used_up = false;
  std::string location; // where a redirect points
};

// GitHub couldn't be reached, or didn't answer in time. Whether it acted on the request is unknown.
struct TransportError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// Sends one request to GitHub's API as the bearer of a token. Throws TransportError.
using Transport = std::function<HttpResponse(const HttpRequest&, const std::string& access_token)>;

struct HttpsOptions {
  std::chrono::milliseconds timeout = std::chrono::seconds(30);
  // Tests redirect the connection to loopback; TLS still verifies GitHub's name.
  std::optional<boost::asio::ip::tcp::endpoint> endpoint = std::nullopt;
};

// The real transport: verified TLS to api.github.com, one connection per request.
Transport https_transport(HttpsOptions options = {});

// Sends a form to one of github.com's sign-in endpoints and gives its JSON answer. Throws
// TransportError.
using SignInTransport =
    std::function<HttpResponse(const std::string& path, const std::string& form)>;

SignInTransport https_sign_in_transport(HttpsOptions options = {});

} // namespace holder::github
