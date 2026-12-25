#pragma once

#include "commands/Common.h"

#include <functional>
#include <string_view>

namespace holder::cli {

// Header and body callbacks receive HTTP 200 responses. Return false from on_body
// after a terminal record to close the connection. API failures retain typed errors.
void http_stream_response(
    const DaemonConnection& connection,
    boost::beast::http::request<boost::beast::http::string_body> request,
    std::chrono::seconds timeout,
    const std::string& failure_code,
    const std::function<void(const boost::beast::http::response_header<>&)>& on_header,
    const std::function<bool(std::string_view)>& on_body
);

} // namespace holder::cli
