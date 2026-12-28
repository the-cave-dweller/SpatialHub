/* forge_sink_socket.cpp — see forge_sink_socket.h.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used. */
#include "forge_sink_socket.h"

#include "forge_sink_path.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace forgesink {

namespace {

constexpr size_t kPacketBytes = 16384;
constexpr size_t kFds = 3;

bool fail(std::string &why, const std::string &what) {
  why = what;
  return false;
}

bool addressOf(const std::string &path, sockaddr_un &addr) {
  if (!pathFits(path)) return false;
  std::memset(&addr, 0, sizeof addr);
  addr.sun_family = AF_UNIX;
  std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
  return true;
}

}  // namespace

bool Listener::open(const std::string &path, std::string &why) {
  close();
  sockaddr_un addr{};
  if (!addressOf(path, addr)) return fail(why, "the socket path " + path + " is not absolute or is too long");
  if (!ensurePrivateDir(parentOf(path), why)) return false;
  struct stat st {};
  if (::lstat(path.c_str(), &st) == 0) {
    if (!S_ISSOCK(st.st_mode) || st.st_uid != geteuid()) return fail(why, path + " is in use by something that is not our socket");
    // our own socket: live (another viewer listens) or stale (nobody does)
    UniqueFd probe(::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
    if (!probe.valid()) return fail(why, std::string("socket: ") + std::strerror(errno));
    if (::connect(probe.get(), (const sockaddr *)&addr, sizeof addr) == 0) return fail(why, "another viewer listens at " + path);
    if (errno != ECONNREFUSED) return fail(why, "could not tell whether " + path + " is in use: " + std::strerror(errno));
    if (::unlink(path.c_str()) != 0 && errno != ENOENT)
      return fail(why, "could not remove the stale socket " + path + ": " + std::strerror(errno));
  } else if (errno != ENOENT) {
    return fail(why, path + ": " + std::strerror(errno));
  }
  UniqueFd fd(::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
  if (!fd.valid()) return fail(why, std::string("socket: ") + std::strerror(errno));
  if (::bind(fd.get(), (const sockaddr *)&addr, sizeof addr) != 0) return fail(why, "bind " + path + ": " + std::strerror(errno));
  struct stat bound {};
  if (::lstat(path.c_str(), &bound) != 0) return fail(why, "the bound socket " + path + " vanished: " + std::strerror(errno));
  auto undo = [&](const std::string &what) {
    struct stat now {};
    if (::lstat(path.c_str(), &now) == 0 && now.st_dev == bound.st_dev && now.st_ino == bound.st_ino) ::unlink(path.c_str());
    return fail(why, what);
  };
  if (::chmod(path.c_str(), 0600) != 0) return undo("chmod " + path + ": " + std::strerror(errno));
  if (::listen(fd.get(), 1) != 0) return undo("listen " + path + ": " + std::strerror(errno));
  fd_ = std::move(fd);
  path_ = path;
  dev_ = bound.st_dev, ino_ = bound.st_ino;
  return true;
}

void Listener::close() {
  if (!fd_.valid()) return;
  struct stat st {};
  if (::lstat(path_.c_str(), &st) == 0 && st.st_dev == dev_ && st.st_ino == ino_) ::unlink(path_.c_str());
  fd_.reset();
  path_.clear();
  dev_ = 0, ino_ = 0;
}

AcceptResult acceptPeer(const Listener &listener, UniqueFd &conn, Peer &peer, std::string &why) {
  if (!listener.listening()) {
    why = "not listening";
    return AcceptResult::Error;
  }
  UniqueFd fd(::accept4(listener.fd(), nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC));
  if (!fd.valid()) {
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == ECONNABORTED) return AcceptResult::None;
    why = std::string("accept: ") + std::strerror(errno);
    return AcceptResult::Error;
  }
  ucred cred{};
  socklen_t len = sizeof cred;
  if (::getsockopt(fd.get(), SOL_SOCKET, SO_PEERCRED, &cred, &len) != 0) {
    why = std::string("SO_PEERCRED: ") + std::strerror(errno);
    return AcceptResult::Refused;
  }
  peer.pid = cred.pid, peer.uid = cred.uid;
  if (cred.uid != geteuid()) {
    why = "a peer of user " + std::to_string((unsigned long)cred.uid) + " was refused";
    return AcceptResult::Refused;  // fd closes here, before anything is exchanged
  }
  conn = std::move(fd);
  return AcceptResult::Accepted;
}

Recv receive(int fd, Received &out, std::string &why) {
  out.bytes.clear();
  out.fds.clear();
  char buf[kPacketBytes];
  alignas(cmsghdr) char control[CMSG_SPACE(kFds * sizeof(int))];
  iovec iov{buf, sizeof buf};
  msghdr msg{};
  msg.msg_iov = &iov, msg.msg_iovlen = 1;
  msg.msg_control = control, msg.msg_controllen = sizeof control;
  const ssize_t n = ::recvmsg(fd, &msg, MSG_CMSG_CLOEXEC | MSG_DONTWAIT);
  if (n < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return Recv::Again;
    if (errno == ECONNRESET) return Recv::Closed;
    why = std::string("recvmsg: ") + std::strerror(errno);
    return Recv::Error;
  }
  // every descriptor that arrived is owned before anything else is looked at
  bool foreign = false;
  for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
    if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
      const size_t count = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
      for (size_t k = 0; k < count; k++) {
        int got = -1;
        std::memcpy(&got, CMSG_DATA(c) + k * sizeof(int), sizeof got);
        out.fds.emplace_back(got);
      }
    } else {
      foreign = true;
    }
  }
  // CMSG_SPACE rounds up, so a fourth descriptor can fit in the buffer without MSG_CTRUNC: the count is checked too
  if (foreign || (msg.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) || out.fds.size() > kFds) {
    why = foreign                            ? "unexpected ancillary data"
          : (msg.msg_flags & MSG_TRUNC)      ? "truncated packet"
          : (msg.msg_flags & MSG_CTRUNC)     ? "truncated descriptors"
                                             : "more than three descriptors";
    out.fds.clear();
    return Recv::Error;
  }
  if (n == 0) {
    out.fds.clear();
    return Recv::Closed;
  }
  out.bytes.assign(buf, (size_t)n);
  return Recv::Packet;
}

Send sendPacketFds(int fd, const std::string &bytes, const int *fds, size_t count, std::string &why) {
  if (bytes.empty() || bytes.size() > kPacketBytes || count > kFds) {
    why = "a packet out of bounds";
    return Send::Error;
  }
  iovec iov{const_cast<char *>(bytes.data()), bytes.size()};
  msghdr msg{};
  msg.msg_iov = &iov, msg.msg_iovlen = 1;
  alignas(cmsghdr) char control[CMSG_SPACE(kFds * sizeof(int))];
  if (count) {
    std::memset(control, 0, sizeof control);
    msg.msg_control = control, msg.msg_controllen = CMSG_SPACE(count * sizeof(int));
    cmsghdr *c = CMSG_FIRSTHDR(&msg);
    c->cmsg_level = SOL_SOCKET, c->cmsg_type = SCM_RIGHTS, c->cmsg_len = CMSG_LEN(count * sizeof(int));
    std::memcpy(CMSG_DATA(c), fds, count * sizeof(int));
  }
  const ssize_t n = ::sendmsg(fd, &msg, MSG_NOSIGNAL | MSG_DONTWAIT);
  if (n < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return Send::Again;
    if (errno == EPIPE || errno == ECONNRESET || errno == ENOTCONN) return Send::Closed;
    why = std::string("sendmsg: ") + std::strerror(errno);
    return Send::Error;
  }
  if ((size_t)n != bytes.size()) {
    why = "a short send";
    return Send::Error;
  }
  return Send::Sent;
}

Send sendPacket(int fd, const std::string &bytes, std::string &why) { return sendPacketFds(fd, bytes, nullptr, 0, why); }

bool Outbox::push(std::string bytes) {
  if (queue_.size() >= kMax) return false;
  queue_.push_back(std::move(bytes));
  return true;
}

Send Outbox::flush(int fd, std::string &why) {
  while (!queue_.empty()) {
    const Send s = sendPacket(fd, queue_.front(), why);
    if (s != Send::Sent) return s;
    queue_.pop_front();
  }
  return Send::Sent;
}

}  // namespace forgesink
