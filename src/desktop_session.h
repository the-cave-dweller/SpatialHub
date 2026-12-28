#pragma once

#include "console_login.h"
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

// One small control endpoint per compositor. No daemon, display changes or
// signal sent to an unrelated panel. Abstract addresses disappear on close.
namespace desktopsession {

enum class Request : char { Status = '?', Desktop = 'd', Console = 'c', Supersede = 's' };
enum class State : char { Desktop = 'D', Console = 'C', Waiting = 'W', Busy = 'B', Absent = '-', Error = '!' };

inline std::string scope() {
  const auto path = consolestart::requestPath();
  return path.empty() ? "" : "spatialhub-" + std::to_string(::getuid()) + "-" + path.substr(path.rfind('/') + 1);
}

struct Address {
  sockaddr_un addr{};
  socklen_t length = 0;

  explicit Address(const std::string &name = {}) {
    addr.sun_family = AF_UNIX;
    if (name.size() + 1 >= sizeof(addr.sun_path)) return;
    // An empty name asks Linux for a unique ephemeral reply address.
    length = offsetof(sockaddr_un, sun_path);
    if (!name.empty()) {
      std::memcpy(addr.sun_path + 1, name.data(), name.size());
      length += 1 + name.size();
    }
  }
  sockaddr *data() { return reinterpret_cast<sockaddr *>(&addr); }
};

class Channel {
  int fd_ = -1;

  bool send(Address &to, char byte) const {
    return ::sendto(fd_, &byte, 1, MSG_NOSIGNAL, to.data(), to.length) == 1;
  }

  bool receive(Address &from, char &byte) const {
    if (fd_ < 0) return false;
    alignas(cmsghdr) char credentials[CMSG_SPACE(sizeof(ucred))]{};
    iovec data{&byte, 1};
    msghdr msg{};
    msg.msg_name = from.data();
    msg.msg_namelen = sizeof(from.addr);
    msg.msg_iov = &data;
    msg.msg_iovlen = 1;
    msg.msg_control = credentials;
    msg.msg_controllen = sizeof(credentials);
    if (::recvmsg(fd_, &msg, 0) != 1 || (msg.msg_flags & (MSG_TRUNC | MSG_CTRUNC))) return false;
    from.length = msg.msg_namelen;
    if (from.length <= offsetof(sockaddr_un, sun_path) + 1 || from.addr.sun_path[0] != 0) return false;
    const auto *c = CMSG_FIRSTHDR(&msg);
    if (!c || c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_CREDENTIALS || c->cmsg_len != CMSG_LEN(sizeof(ucred))) return false;
    ucred peer{};
    std::memcpy(&peer, CMSG_DATA(c), sizeof peer);
    return peer.uid == ::getuid();
  }

public:
  Channel() = default;
  Channel(const Channel &) = delete;
  Channel &operator=(const Channel &) = delete;
  ~Channel() { if (fd_ >= 0) ::close(fd_); }

  bool open(const std::string &name) {
    if (fd_ >= 0) return false;
    Address address(name);
    const int on = 1;
    fd_ = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd_ < 0) return false;
    if (::setsockopt(fd_, SOL_SOCKET, SO_PASSCRED, &on, sizeof on) == 0 &&
        ::bind(fd_, address.data(), address.length) == 0) return true;
    ::close(fd_);
    fd_ = -1;
    return false;
  }

  // At most one nonblocking read per overlay dispatch. No filesystem work
  // or extra frame wakeups. Only a live client can request a mode change.
  template<class Decide>
  Request poll(Decide decide) const {
    Address client;
    char byte;
    if (!receive(client, byte)) return Request::Status;
    const auto request = static_cast<Request>(byte);
    if (request != Request::Status && request != Request::Console && request != Request::Desktop &&
        request != Request::Supersede) return Request::Status;
    const State answer = decide(request);
    if (!send(client, static_cast<char>(answer)) || answer == State::Busy) return Request::Status;
    return request;
  }

  static State ask(const std::string &name, Request request) {
    Channel reply;
    if (name.empty() || !reply.open("")) return State::Error;
    Address server(name);
    if (!reply.send(server, static_cast<char>(request)))
      return errno == ECONNREFUSED || errno == ENOENT ? State::Absent : State::Error;
    pollfd item{reply.fd_, POLLIN, 0};
    Address sender;
    char byte;
    if (::poll(&item, 1, 1200) != 1 || !reply.receive(sender, byte) || sender.length != server.length ||
        std::memcmp(sender.data(), server.data(), sender.length) != 0) return State::Error;
    return static_cast<State>(byte);
  }
};

} // namespace desktopsession
