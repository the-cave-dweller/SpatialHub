#pragma once

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits>
#ifndef _WIN32   /* Windows: no channel between viewers yet (inheritedChannel answers none, the rest stays off as off Linux) */
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace panelhandoff {

class Fd {
public:
  explicit Fd(int fd = -1) : fd_(fd) {}
  Fd(const Fd &) = delete;
  Fd &operator=(const Fd &) = delete;
  ~Fd() { reset(); }

  int get() const { return fd_; }
  int release() { const int fd = fd_; fd_ = -1; return fd; }
  void reset(int fd = -1) {
    if (fd_ >= 0) ::close(fd_);
    fd_ = fd;
  }

private:
  int fd_;
};

inline constexpr const char *kChannel = "ODYSSEYVK_PANEL_HANDOFF_FD";

inline int inheritedChannel() {
#ifdef _WIN32
  return -1;
#endif
  const char *value = std::getenv(kChannel);
  if (!value) return -1;
  char *end = nullptr;
  const long fd = std::strtol(value, &end, 10);
  const bool valid = !*end && fd >= 3 && fd <= std::numeric_limits<int>::max();
  ::unsetenv(kChannel);
  if (!valid) return -1;
  const int handle = static_cast<int>(fd);
#ifndef _WIN32
  if (::fcntl(handle, F_SETFD, FD_CLOEXEC) < 0) return -1;
#endif
  return handle;
}

inline bool create(int (&channel)[2]) {
#ifdef __linux__
  return ::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, channel) == 0;
#else
  (void)channel;
  return false;
#endif
}

enum class Control : unsigned char {
  None, ExitVideo = 'E', EnterDesktop = 'D', WaitForVideoFrame = 'W', VideoFrameSubmitted = 'V', VideoCoverReady = 'R',
  GameOverlayPlaced = 'G'
};

inline bool notify(int channel, Control control) {
#ifdef __linux__
  return channel >= 0 && control != Control::None && ::send(channel, &control, sizeof(control), MSG_DONTWAIT | MSG_NOSIGNAL) == sizeof(control);
#else
  (void)channel; (void)control;
  return false;
#endif
}

inline Control takeControl(int channel) {
#ifdef __linux__
  Control control = Control::None;
  if (channel >= 0 && ::recv(channel, &control, sizeof(control), MSG_DONTWAIT | MSG_PEEK) == sizeof(control) &&
      (control == Control::ExitVideo || control == Control::EnterDesktop || control == Control::WaitForVideoFrame ||
       control == Control::VideoFrameSubmitted || control == Control::VideoCoverReady || control == Control::GameOverlayPlaced) &&
      ::recv(channel, &control, sizeof(control), MSG_DONTWAIT) == sizeof(control)) return control;
#else
  (void)channel;
#endif
  return Control::None;
}

// The socket keeps the device handles alive between the two viewer processes.
inline bool send(int channel, int lens, int scaler) {
#ifdef __linux__
  if (channel < 0 || lens < 0) return false;
  unsigned char count = scaler < 0 ? 1 : 2;
  iovec part{&count, sizeof(count)};
  alignas(cmsghdr) unsigned char control[CMSG_SPACE(2 * sizeof(int))]{};
  msghdr msg{};
  msg.msg_iov = &part;
  msg.msg_iovlen = 1;
  msg.msg_control = control;
  msg.msg_controllen = CMSG_SPACE(count * sizeof(int));
  cmsghdr *header = CMSG_FIRSTHDR(&msg);
  header->cmsg_level = SOL_SOCKET;
  header->cmsg_type = SCM_RIGHTS;
  header->cmsg_len = CMSG_LEN(count * sizeof(int));
  const int devices[] = {lens, scaler};
  std::memcpy(CMSG_DATA(header), devices, count * sizeof(int));
  return ::sendmsg(channel, &msg, MSG_DONTWAIT | MSG_NOSIGNAL) == sizeof(count);
#else
  (void)channel; (void)lens; (void)scaler;
  return false;
#endif
}

inline bool receive(int channel, bool needsScaler, Fd &lens, Fd &scaler) {
#ifdef __linux__
  if (channel < 0) return false;
  unsigned char count = 0;
  iovec part{&count, sizeof(count)};
  alignas(cmsghdr) unsigned char control[CMSG_SPACE(2 * sizeof(int))]{};
  msghdr msg{};
  msg.msg_iov = &part;
  msg.msg_iovlen = 1;
  msg.msg_control = control;
  msg.msg_controllen = sizeof(control);
  ssize_t read;
  do {
    read = ::recvmsg(channel, &msg, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
  } while (read < 0 && errno == EINTR);
  if (read != sizeof(count)) return false;
  const cmsghdr *header = CMSG_FIRSTHDR(&msg);
  if (!header || header->cmsg_level != SOL_SOCKET || header->cmsg_type != SCM_RIGHTS ||
      header->cmsg_len < CMSG_LEN(sizeof(int)) || header->cmsg_len > CMSG_LEN(2 * sizeof(int))) return false;
  const size_t handles = (header->cmsg_len - CMSG_LEN(0)) / sizeof(int);
  int devices[2]{-1, -1};
  std::memcpy(devices, CMSG_DATA(header), handles * sizeof(int));
  lens.reset(devices[0]);
  scaler.reset(devices[1]);
  return !(msg.msg_flags & MSG_CTRUNC) && handles == count && count == (needsScaler ? 2 : 1);
#else
  (void)channel; (void)needsScaler; (void)lens; (void)scaler;
  return false;
#endif
}

}  // namespace panelhandoff
