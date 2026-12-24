#include "auth/LoopbackListener.h"

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>

#include <optional>
#include <string>

namespace holder::auth::oauth {
namespace {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = boost::beast::http;
using tcp = asio::ip::tcp;
using namespace std::chrono_literals;

} // namespace

struct LoopbackListener::State {
  asio::io_context context;
  tcp::acceptor acceptor{context};
  asio::steady_timer deadline{context};
  std::optional<beast::tcp_stream> stream;
  beast::flat_buffer buffer;
  std::optional<http::request_parser<http::empty_body>> parser;
  http::response<http::string_body> response;
  Handler handler;

  State() {
    acceptor.open(tcp::v4());
#ifdef _WIN32
    const int exclusive = 1;
    if (::setsockopt(
            acceptor.native_handle(),
            SOL_SOCKET,
            SO_EXCLUSIVEADDRUSE,
            reinterpret_cast<const char*>(&exclusive),
            sizeof(exclusive)
        ) == SOCKET_ERROR) {
      throw boost::system::system_error(::WSAGetLastError(), asio::error::get_system_category());
    }
#endif
    acceptor.bind({asio::ip::address_v4::loopback(), 0});
    acceptor.listen();
  }

  void accept() {
    acceptor.async_accept([this](const boost::system::error_code& error, tcp::socket socket) {
      if (error) {
        context.stop();
        return;
      }
      stream.emplace(std::move(socket));
      buffer.consume(buffer.size());
      parser.emplace();
      parser->header_limit(8192);
      parser->body_limit(0);
      stream->expires_after(3s);
      http::async_read(*stream, buffer, *parser, [this](const auto& read_error, std::size_t) {
        if (read_error) {
          stream.reset();
          accept();
          return;
        }
        const auto& request = parser->get();
        const auto expected_host = "127.0.0.1:" + std::to_string(acceptor.local_endpoint().port());
        auto reply = CallbackReply{400, "Invalid sign-in callback.", false};
        if (request.method() == http::verb::get && request[http::field::host] == expected_host) {
          const auto target = request.target();
          reply = handler(std::string_view(target.data(), target.size()));
        }
        write_reply(reply);
      });
    });
  }

  void write_reply(CallbackReply reply) {
    response = {static_cast<http::status>(reply.status), 11};
    response.set(http::field::content_type, "text/plain; charset=utf-8");
    response.set(http::field::cache_control, "no-store");
    response.set("Referrer-Policy", "no-referrer");
    response.set("X-Content-Type-Options", "nosniff");
    response.body() = reply.message;
    response.keep_alive(false);
    response.prepare_payload();
    stream->expires_after(3s);
    http::async_write(
        *stream,
        response,
        [this, complete = reply.complete](const auto&, std::size_t) {
          stream.reset();
          if (complete) {
            context.stop();
          } else {
            accept();
          }
        }
    );
  }
};

LoopbackListener::LoopbackListener()
    : state_(std::make_unique<State>()) {}
LoopbackListener::~LoopbackListener() = default;

std::uint16_t LoopbackListener::port() const { return state_->acceptor.local_endpoint().port(); }

void LoopbackListener::run(std::stop_token stop, std::chrono::seconds lifetime, Handler handler) {
  state_->handler = std::move(handler);
  state_->deadline.expires_after(lifetime);
  state_->deadline.async_wait([this](const auto& error) {
    if (!error) state_->context.stop();
  });
  state_->accept();
  std::stop_callback cancel(stop, [this] {
    state_->context.stop();
  });
  state_->context.run();
}

} // namespace holder::auth::oauth
