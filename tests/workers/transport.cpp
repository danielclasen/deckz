#include "transport.h"
#include <netdb.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <cerrno>

static int options, sends;
static int set_option(int, int, int option, const void*, socklen_t) {
  ++options;
  return (option == SO_SNDTIMEO && host::fail == "timeout") ||
         (option == TCP_NODELAY && host::fail == "nodelay") ? -1 : 0;
}
static int open_stream(int, const sockaddr*, socklen_t) {
  assert(options == 2);
  return host::fail == "connect" ? -1 : 0;
}
static int send_chunk(int, const char* data, size_t size, int) {
  if (++sends == 1) { errno = EINTR; return -1; }
  if (host::fail == "send") { errno = EPIPE; return -1; }
  if (host::fail == "zero") return 0;
  size_t n = std::min<size_t>(size, 3);
  host::sent.append(data, n);
  return n;
}
static int read_chunk(int, char*, size_t, int flags) {
  assert(flags == MSG_DONTWAIT);
  if (host::fail == "eof") return 0;
  errno = host::fail == "again" ? EAGAIN : host::fail == "interrupt" ? EINTR : ECONNRESET;
  return -1;
}

// Use a real local descriptor, without connecting to a server.
#define setsockopt set_option
#define connect open_stream
#define send send_chunk
#define recv read_chunk
#include "../../components/deck_bridge/transport.cpp"
#undef setsockopt
#undef connect
#undef send
#undef recv

void check_transport() {
  deckwire::Endpoint endpoint;
  static esphome::deck_bridge::Transport stream;
  char buf[64];
  assert(endpoint.parse("127.0.0.1"));
  for (auto fault : {"timeout", "nodelay", "connect", ""}) {
    host::fail = fault;
    host::log.clear();
    options = 0;
    assert(stream.open(endpoint) == host::fail.empty());
    assert(stream.active() == host::fail.empty());
    assert(host::log.empty() == host::fail.empty());
  }
  assert(stream.write("partial write") && host::sent == "partial write");
  assert(host::log.empty());  // The interrupted send was retried.
  for (auto fault : {"send", "zero"}) {
    host::fail = fault;
    host::log.clear();
    assert(!stream.write("short"));
    assert(host::log.size() == 1);
    const auto expected = host::fail == "send" ? "TCP send failed (errno %d)" : "TCP send returned zero bytes";
    assert(host::log.back() == expected);
  }
  for (auto fault : {"again", "interrupt", "eof", "reset"}) {
    host::fail = fault;
    host::log.clear();
    const bool retry = host::fail == "again" || host::fail == "interrupt";
    assert(stream.read(buf, sizeof buf) == (retry ? 0 : -1));
    if (retry) assert(host::log.empty());
    else {
      assert(host::log.size() == 1);
      const auto expected = host::fail == "eof" ? "TCP peer closed connection" : "TCP receive failed (errno %d)";
      assert(host::log.back() == expected);
    }
  }
  stream.close();
  assert(endpoint.parse("ws://bridge.example.test/satellite"));
  for (auto fault : {"heap", "init", "register", "start"}) {
    host::fail = fault;
    host::log.clear();
    assert(!stream.open(endpoint) && !stream.active() && !host::client);
    assert(!host::log.empty());
  }
  host::fail.clear();
  assert(stream.open(endpoint));
  host::feed("ping", 9);
  assert(!stream.read(buf, sizeof buf));
  std::string prefix(128 * 1024 - 2, 'x');
  host::feed(prefix);
  assert(stream.read(prefix.data(), prefix.size()) == static_cast<int>(prefix.size()));
  host::feed("abc");
  host::feed("d", 0);
  assert(stream.read(buf, sizeof buf) == 2 && stream.read(buf + 2, 2) == 2);
  assert(std::string_view(buf, 4) == "abcd");
  host::feed(prefix);
  host::feed("overflow");
  assert(stream.read(buf, sizeof buf) < 0);
  stream.close();
  assert(stream.open(endpoint) && !stream.read(buf, sizeof buf));
  host::fail = "partial";
  assert(!stream.write("partial"));
  host::event(host::client, nullptr, WEBSOCKET_EVENT_CLOSED, nullptr);
  assert(stream.read(buf, sizeof buf) < 0);
  stream.close();
  host::fail.clear();
  host::sent.clear();
}
