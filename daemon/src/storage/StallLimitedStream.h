#pragma once

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/socket_base.hpp>
#include <boost/beast/core/error.hpp>
#include <boost/beast/core/tcp_stream.hpp>

#include <chrono>
#include <cstddef>

namespace holder::storage {

// How long a transfer may go without moving any data.
inline constexpr std::chrono::milliseconds kStallLimit = std::chrono::minutes(1);

// A connection for blocking reads and writes that fails once nothing has moved for a while. There
// is no limit on the whole transfer, so a large file on a slow connection still finishes. Its
// io_context must have no other work.
class StallLimitedStream {
 public:
  using tcp = boost::asio::ip::tcp;
  using lowest_layer_type = tcp::socket::lowest_layer_type;
  using executor_type = boost::beast::tcp_stream::executor_type;

  StallLimitedStream(boost::asio::io_context& context, std::chrono::milliseconds limit)
      : context_(context),
        stream_(context),
        limit_(limit) {}

  executor_type get_executor() noexcept { return stream_.get_executor(); }
  lowest_layer_type& lowest_layer() { return stream_.socket().lowest_layer(); }
  const lowest_layer_type& lowest_layer() const { return stream_.socket().lowest_layer(); }
  void set_limit(std::chrono::milliseconds limit) { limit_ = limit; }

  void connect(const tcp::resolver::results_type& endpoints) {
    boost::beast::error_code error;
    run(
        [&](auto done) {
          stream_.async_connect(
              endpoints,
              [done](boost::beast::error_code ec, const tcp::endpoint&) {
                done(ec, 0);
              }
          );
        },
        error
    );
    if (error) throw boost::beast::system_error(error);
    // What the system has buffered counts as sent, so a large buffer on a slow connection would
    // look like a stall while it empties.
    boost::beast::error_code ignored;
    (void)stream_.socket().set_option(
        boost::asio::socket_base::send_buffer_size(256 * 1024),
        ignored
    );
  }

  template <class Buffers>
  std::size_t read_some(const Buffers& buffers, boost::beast::error_code& error) {
    return run(
        [&](auto done) {
          stream_.async_read_some(buffers, done);
        },
        error
    );
  }
  template <class Buffers> std::size_t read_some(const Buffers& buffers) {
    boost::beast::error_code error;
    const auto count = read_some(buffers, error);
    if (error) throw boost::beast::system_error(error);
    return count;
  }
  template <class Buffers>
  std::size_t write_some(const Buffers& buffers, boost::beast::error_code& error) {
    return run(
        [&](auto done) {
          stream_.async_write_some(buffers, done);
        },
        error
    );
  }
  template <class Buffers> std::size_t write_some(const Buffers& buffers) {
    boost::beast::error_code error;
    const auto count = write_some(buffers, error);
    if (error) throw boost::beast::system_error(error);
    return count;
  }

 private:
  template <class Start> std::size_t run(Start start, boost::beast::error_code& error) {
    std::size_t count = 0;
    error = boost::asio::error::operation_aborted;
    context_.restart();
    stream_.expires_after(limit_);
    start([&error, &count](boost::beast::error_code ec, std::size_t moved) {
      error = ec;
      count = moved;
    });
    context_.run();
    return count;
  }

  boost::asio::io_context& context_;
  boost::beast::tcp_stream stream_;
  std::chrono::milliseconds limit_;
};

} // namespace holder::storage
