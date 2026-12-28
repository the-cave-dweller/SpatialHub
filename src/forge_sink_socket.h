#pragma once
/* forge_sink_socket.h — (3.5.6) the viewer's listener for Neural Forge's finished frames, and the packet I/O on the
   connection: AF_UNIX SOCK_SEQPACKET, nonblocking and close-on-exec everywhere, one packet of at most 16 KiB with at most
   three SCM_RIGHTS descriptors per message.

   Listener::open binds the path from forge_sink_path.h in a private directory: a node there that is not our own socket is
   refused and left alone; our own socket is probed (a live listener means another viewer has it; ECONNREFUSED means it is
   stale and it is unlinked); the new node is chmod'ed 0600 before listen. close() unlinks only the node it bound (same device
   and inode), never one that replaced it.

   acceptPeer checks SO_PEERCRED: a peer of another user is closed before anything is exchanged. The pid it reports is the
   host's pid, as the kernel translates it across pid namespaces (pressure-vessel).

   receive takes one message: descriptors land in UniqueFd at once, so every error path closes them; truncated bytes or
   descriptors and any other ancillary message are errors. Outbox keeps what the socket could not take yet, in order.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used.

   Test (CPU):
     c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_socket.cpp src/forge_sink_socket.cpp \
       -o /tmp/test_forge_sink_socket && /tmp/test_forge_sink_socket */
#include <sys/types.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace forgesink {

class UniqueFd {
 public:
  UniqueFd() = default;
  explicit UniqueFd(int fd) : fd_(fd) {}
  ~UniqueFd() { reset(); }
  UniqueFd(const UniqueFd &) = delete;
  UniqueFd &operator=(const UniqueFd &) = delete;
  UniqueFd(UniqueFd &&o) noexcept : fd_(o.release()) {}
  UniqueFd &operator=(UniqueFd &&o) noexcept {
    if (this != &o) reset(o.release());
    return *this;
  }
  int get() const { return fd_; }
  bool valid() const { return fd_ >= 0; }
  // Gives the descriptor away (to the driver, after a successful import).
  int release() {
    const int f = fd_;
    fd_ = -1;
    return f;
  }
  void reset(int fd = -1) {
    if (fd_ >= 0) ::close(fd_);
    fd_ = fd;
  }

 private:
  int fd_ = -1;
};

class Listener {
 public:
  Listener() = default;
  ~Listener() { close(); }
  Listener(const Listener &) = delete;
  Listener &operator=(const Listener &) = delete;
  bool open(const std::string &path, std::string &why);
  int fd() const { return fd_.get(); }
  bool listening() const { return fd_.valid(); }
  const std::string &path() const { return path_; }
  void close();

 private:
  UniqueFd fd_;
  std::string path_;
  dev_t dev_ = 0;
  ino_t ino_ = 0;
};

struct Peer {
  pid_t pid = 0;
  uid_t uid = 0;
};

enum class AcceptResult { None, Accepted, Refused, Error };
AcceptResult acceptPeer(const Listener &listener, UniqueFd &conn, Peer &peer, std::string &why);

struct Received {
  std::string bytes;
  std::vector<UniqueFd> fds;
};

enum class Recv { Packet, Again, Closed, Error };
Recv receive(int fd, Received &out, std::string &why);

enum class Send { Sent, Again, Closed, Error };
// One packet with no descriptors (everything the viewer sends).
Send sendPacket(int fd, const std::string &bytes, std::string &why);
// One packet with descriptors: the bench producer and the tests (the viewer never sends any).
Send sendPacketFds(int fd, const std::string &bytes, const int *fds, size_t count, std::string &why);

// Packets the socket could not take yet, sent in order. With at most one READY or RETIRED per generation it never holds more
// than a handful; more than 32 is a broken connection ("consumer outbox overflow").
class Outbox {
 public:
  static constexpr size_t kMax = 32;
  bool push(std::string bytes);
  Send flush(int fd, std::string &why);
  size_t size() const { return queue_.size(); }
  void clear() { queue_.clear(); }

 private:
  std::deque<std::string> queue_;
};

}  // namespace forgesink
