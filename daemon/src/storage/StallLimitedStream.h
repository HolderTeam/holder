#pragma once

#include "resource/StorageProvider.h"

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/socket_base.hpp>
#include <boost/beast/core/error.hpp>
#include <boost/beast/core/tcp_stream.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <exception>
#include <string>
#include <utility>

namespace holder::storage {

// How long a transfer may go without moving any data.
inline constexpr std::chrono::milliseconds kStallLimit = std::chrono::minutes(1);
// How long to wait for each of a server's addresses.
inline constexpr std::chrono::milliseconds kConnectLimit = std::chrono::seconds(15);

// The store went silent until the time limit, rather than refusing something or hanging up.
struct StoreNotAnswering : holder::resource::StorageError {
  explicit StoreNotAnswering(const std::string& message)
      : StorageError(holder::resource::StorageErrorCode::Unavailable, message) {}
};

// Reports a request that failed with `error`.
[[noreturn]] inline void throw_unavailable(const std::exception& error, const std::string& what) {
  const auto message = what + ": " + error.what();
  const auto* failed = dynamic_cast<const boost::beast::system_error*>(&error);
  if (failed != nullptr && failed->code() == boost::beast::error::timeout)
    throw StoreNotAnswering(message);
  throw holder::resource::StorageError(holder::resource::StorageErrorCode::Unavailable, message);
}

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

  // Tries each address in turn. One that never answers must not use up the time of the others.
  void connect(const tcp::resolver::results_type& endpoints) {
    boost::beast::error_code error = boost::asio::error::host_not_found;
    const auto limit = std::min(limit_, kConnectLimit);
    for (const auto& entry : endpoints) {
      run(
          [&](auto done) {
            stream_.async_connect(entry.endpoint(), [done](boost::beast::error_code ec) {
              done(ec, 0);
            });
          },
          error,
          limit
      );
      if (!error) break;
      stream_.close();
    }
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
    return run(std::move(start), error, limit_);
  }
  template <class Start>
  std::size_t run(Start start, boost::beast::error_code& error, std::chrono::milliseconds limit) {
    std::size_t count = 0;
    error = boost::asio::error::operation_aborted;
    context_.restart();
    stream_.expires_after(limit);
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
