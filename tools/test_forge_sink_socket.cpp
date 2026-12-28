// CPU-only check of the finished-frame socket (src/forge_sink_path.h, src/forge_sink_socket.h): descriptor passing and its
// limits without leaks, EOF and EAGAIN, the outbox under a full socket, the listener's directory and node rules, and the peer
// check. Uses socketpair, memfd_create and a mkdtemp directory under $TMPDIR (or /tmp); no GPU.
//   c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_socket.cpp src/forge_sink_socket.cpp -o /tmp/test_forge_sink_socket && /tmp/test_forge_sink_socket
// A peer of another user cannot be made without root: that refusal (acceptPeer → Refused) is untested here.
// Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
// code is used.
#include "../src/forge_sink_path.h"
#include "../src/forge_sink_socket.h"

#include <dirent.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace forgesink;

namespace {
int checks = 0;
void require(bool ok, const std::string &message) {
  checks++;
  if (!ok) throw std::runtime_error(message);
}

int openFds() {
  int n = 0;
  DIR *d = opendir("/proc/self/fd");
  if (!d) return -1;
  while (dirent *e = readdir(d))
    if (e->d_name[0] != '.') n++;
  closedir(d);
  return n - 1;  // the directory's own descriptor
}

int memfd(const char *name) {
  const int fd = memfd_create(name, MFD_CLOEXEC);
  require(fd >= 0, "memfd_create");
  return fd;
}

std::pair<UniqueFd, UniqueFd> pair() {
  int sv[2];
  require(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, sv) == 0, "socketpair");
  return {UniqueFd(sv[0]), UniqueFd(sv[1])};
}

// sendmsg with any number of descriptors, past the protocol's three
bool rawSend(int fd, const std::string &bytes, const std::vector<int> &fds) {
  iovec iov{const_cast<char *>(bytes.data()), bytes.size()};
  msghdr msg{};
  msg.msg_iov = &iov, msg.msg_iovlen = 1;
  std::vector<char> control(CMSG_SPACE(fds.size() * sizeof(int)) + 16, 0);
  if (!fds.empty()) {
    msg.msg_control = control.data(), msg.msg_controllen = CMSG_SPACE(fds.size() * sizeof(int));
    cmsghdr *c = CMSG_FIRSTHDR(&msg);
    c->cmsg_level = SOL_SOCKET, c->cmsg_type = SCM_RIGHTS, c->cmsg_len = CMSG_LEN(fds.size() * sizeof(int));
    std::memcpy(CMSG_DATA(c), fds.data(), fds.size() * sizeof(int));
  }
  return sendmsg(fd, &msg, MSG_NOSIGNAL) == (ssize_t)bytes.size();
}

std::string tempBase() {
  const char *t = std::getenv("TMPDIR");
  std::string base = (t && t[0] == '/' && std::strlen(t) < 40) ? t : "/tmp";
  std::string tmpl = base + "/fss.XXXXXX";
  std::vector<char> buf(tmpl.begin(), tmpl.end());
  buf.push_back('\0');
  require(mkdtemp(buf.data()) != nullptr, "mkdtemp");
  return buf.data();
}

unsigned modeOf(const std::string &p) {
  struct stat st {};
  require(lstat(p.c_str(), &st) == 0, "lstat " + p);
  return st.st_mode & 07777;
}
bool exists(const std::string &p) {
  struct stat st {};
  return lstat(p.c_str(), &st) == 0;
}

// A socket bound at `path` whose fd is closed without unlinking: a stale node.
void staleSocket(const std::string &path) {
  const int fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  std::strcpy(a.sun_path, path.c_str());
  require(bind(fd, (sockaddr *)&a, sizeof a) == 0, "bind the stale socket");
  close(fd);
}

void removeTree(const std::string &path) {
  std::string cmd = "rm -rf '" + path + "'";
  if (std::system(cmd.c_str()) != 0) std::fprintf(stderr, "could not remove %s\n", path.c_str());
}
}  // namespace

int main() {
  const std::string base = tempBase();
  try {
    const int baseline = openFds();
    std::string why;

    // round trip of 0..3 descriptors
    for (size_t count = 0; count <= 3; count++) {
      auto [a, b] = pair();
      std::vector<int> fds;
      for (size_t k = 0; k < count; k++) fds.push_back(memfd("fss"));
      const std::string bytes = "packet with " + std::to_string(count);
      require(sendPacketFds(a.get(), bytes, fds.data(), fds.size(), why) == Send::Sent, "send with descriptors");
      for (int f : fds) close(f);
      Received r;
      require(receive(b.get(), r, why) == Recv::Packet && r.bytes == bytes && r.fds.size() == count, "receive " + std::to_string(count));
      for (auto &f : r.fds) require(f.valid() && (fcntl(f.get(), F_GETFD) & FD_CLOEXEC), "received descriptors are close-on-exec");
    }
    require(openFds() == baseline, "no leak after the round trips");

    // four descriptors: truncated control data
    {
      auto [a, b] = pair();
      std::vector<int> fds = {memfd("a"), memfd("b"), memfd("c"), memfd("d")};
      require(rawSend(a.get(), "four", fds), "send four descriptors");
      for (int f : fds) close(f);
      Received r;
      require(receive(b.get(), r, why) == Recv::Error && r.fds.empty(), "four descriptors refused: " + why);
    }
    // five: the control buffer itself overflows (MSG_CTRUNC)
    {
      auto [a, b] = pair();
      std::vector<int> fds;
      for (int k = 0; k < 5; k++) fds.push_back(memfd("e"));
      require(rawSend(a.get(), "five", fds), "send five descriptors");
      for (int f : fds) close(f);
      Received r;
      require(receive(b.get(), r, why) == Recv::Error && r.fds.empty() && why == "truncated descriptors", "five descriptors: " + why);
    }
    require(openFds() == baseline, "no leak after four descriptors");

    // 20000 bytes: truncated packet, with a descriptor riding along
    {
      auto [a, b] = pair();
      int f = memfd("big");
      require(rawSend(a.get(), std::string(20000, 'x'), {f}), "send 20000 bytes");
      close(f);
      Received r;
      require(receive(b.get(), r, why) == Recv::Error && r.fds.empty(), "a 20000-byte packet refused: " + why);
    }
    require(openFds() == baseline, "no leak after a truncated packet");
    {
      auto [a, b] = pair();
      require(sendPacket(a.get(), std::string(16385, 'x'), why) == Send::Error, "the viewer never sends over 16 KiB");
    }

    // EOF and an empty socket
    {
      auto [a, b] = pair();
      Received r;
      require(receive(b.get(), r, why) == Recv::Again, "drained socket: Again");
      a.reset();
      require(receive(b.get(), r, why) == Recv::Closed, "EOF: Closed");
      require(sendPacket(b.get(), "x", why) == Send::Closed, "send to a closed peer: Closed");
    }

    // the outbox under a full socket keeps order
    {
      auto [a, b] = pair();
      int small = 4096;
      setsockopt(a.get(), SOL_SOCKET, SO_SNDBUF, &small, sizeof small);
      const std::string filler(900, 'f');
      int sent = 0;
      while (sendPacket(a.get(), filler, why) == Send::Sent) {
        sent++;
        require(sent < 100000, "the socket never filled");
      }
      Outbox out;
      for (int k = 0; k < 10; k++) require(out.push("queued " + std::to_string(k)), "push");
      require(out.flush(a.get(), why) == Send::Again && out.size() == 10, "a full socket keeps the queue");
      std::vector<std::string> got;
      for (int round = 0; round < 1000 && (out.size() || got.size() < 10); round++) {
        Received r;
        while (receive(b.get(), r, why) == Recv::Packet)
          if (r.bytes != filler) got.push_back(r.bytes);
        out.flush(a.get(), why);
      }
      require(got.size() == 10 && out.size() == 0, "everything queued was delivered");
      for (int k = 0; k < 10; k++) require(got[k] == "queued " + std::to_string(k), "in order");
      Outbox full;
      for (size_t k = 0; k < Outbox::kMax; k++) require(full.push("x"), "32 fit");
      require(!full.push("x"), "the 33rd is an overflow");
    }

    // the listener's directory and node
    {
      const std::string deep = base + "/a/b";
      const std::string path = deep + "/viewer.sock";
      Listener l;
      require(l.open(path, why), "listen in missing directories: " + why);
      require(modeOf(base + "/a") == 0700 && modeOf(deep) == 0700, "made 0700");
      require(modeOf(path) == 0600, "the socket node is 0600");
      struct stat st {};
      require(lstat(path.c_str(), &st) == 0 && S_ISSOCK(st.st_mode), "a socket at the path");

      // a live listener holds the path
      Listener other;
      require(!other.open(path, why) && why.find("another viewer") != std::string::npos, "a live listener refuses a second: " + why);

      // a same-process client is accepted with our pid
      UniqueFd client(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
      sockaddr_un a{};
      a.sun_family = AF_UNIX;
      std::strcpy(a.sun_path, path.c_str());
      require(connect(client.get(), (sockaddr *)&a, sizeof a) == 0, "connect");
      // the probe of `other.open` queued a connection before ours (and closed it): the last one accepted is the client
      UniqueFd conn;
      Peer peer;
      int accepted = 0;
      for (int k = 0; k < 4; k++) {
        UniqueFd next;
        Peer p;
        if (acceptPeer(l, next, p, why) != AcceptResult::Accepted) break;
        accepted++, conn = std::move(next), peer = p;
      }
      require(accepted >= 1 && peer.pid == getpid() && peer.uid == geteuid(), "the peer is us");
      require(conn.valid() && (fcntl(conn.get(), F_GETFL) & O_NONBLOCK) && (fcntl(conn.get(), F_GETFD) & FD_CLOEXEC),
              "accepted nonblocking and close-on-exec");
      UniqueFd none;
      require(acceptPeer(l, none, peer, why) == AcceptResult::None, "nothing more to accept");
      require(sendPacket(client.get(), "hi", why) == Send::Sent, "client sends");
      Received r;
      require(receive(conn.get(), r, why) == Recv::Packet && r.bytes == "hi", "the connection carries packets");

      l.close();
      require(!exists(path), "close unlinks its own node");
    }
    {
      const std::string dir = base + "/stale";
      require(mkdir(dir.c_str(), 0700) == 0, "mkdir");
      const std::string path = dir + "/viewer.sock";
      staleSocket(path);
      Listener l;
      require(l.open(path, why), "a stale socket is unlinked and bound again: " + why);
      // replaced after open: close leaves the new node alone
      require(unlink(path.c_str()) == 0, "unlink");
      FILE *f = fopen(path.c_str(), "w");
      require(f != nullptr, "a file in its place");
      fclose(f);
      l.close();
      require(exists(path), "close does not unlink a node that replaced ours");
      // a regular file at the path is refused and left
      Listener l2;
      require(!l2.open(path, why) && exists(path), "a regular file is refused and kept: " + why);
      unlink(path.c_str());
      // a symlink at the socket path
      require(symlink("/tmp", path.c_str()) == 0, "symlink at the path");
      require(!l2.open(path, why) && exists(path), "a symlink at the path is refused: " + why);
      unlink(path.c_str());
    }
    {
      const std::string open = base + "/open";
      require(mkdir(open.c_str(), 0700) == 0 && chmod(open.c_str(), 0755) == 0, "a 0755 directory");
      Listener l;
      require(!l.open(open + "/viewer.sock", why) && why.find("open to others") != std::string::npos, "a 0755 directory is refused: " + why);
      require(modeOf(open) == 0755, "and never chmod'ed");
      const std::string real = base + "/real", link = base + "/link";
      require(mkdir(real.c_str(), 0700) == 0 && symlink(real.c_str(), link.c_str()) == 0, "a symlinked directory");
      require(!l.open(link + "/viewer.sock", why), "a symlinked directory is refused: " + why);
      require(!l.open("relative/viewer.sock", why), "a relative path is refused");
      const std::string longPath = base + "/" + std::string(108 - base.size() - 1, 'x');
      require(longPath.size() == 108 && !l.open(longPath, why), "a 108-byte path is refused");
      require(pathFits("/" + std::string(106, 'y')) && !pathFits("/" + std::string(107, 'y')), "107 bytes fit, 108 do not");
      require(!pathFits(std::string("/a\0b", 4)), "no NUL inside");
    }

    // the path helpers
    {
      unsetenv(kSocketOverrideEnv);
      require(socketPath() == "/tmp/spatialhub-forge-" + std::to_string(geteuid()) + "/viewer.sock", "the default path");
      setenv(kSocketOverrideEnv, "relative.sock", 1);
      require(socketPath().compare(0, 22, "/tmp/spatialhub-forge-") == 0, "a relative override is ignored");
      setenv(kSocketOverrideEnv, "/run/x/y.sock", 1);
      require(socketPath() == "/run/x/y.sock", "an absolute override");
      unsetenv(kSocketOverrideEnv);
      require(parentOf("/a/b/c.sock") == "/a/b" && parentOf("/c.sock") == "/", "parentOf");
    }

    require(openFds() == baseline, "no descriptor leaked over the whole run");
    removeTree(base);
    std::printf("PASS forge sink socket (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    removeTree(base);
    return 1;
  }
}
