/* lens.h — control of the Samsung Odyssey 3D's "SR Lens Switch Board".
   It is a USB CDC-ACM serial device (its id, in supported_monitors.h) that speaks an ASCII "SR+" protocol terminated with CR. The
   lenticular lens is gated by an SR+AUTH challenge (HMAC-SHA3-256); the authenticated state lasts until the monitor is
   turned off. */
#ifndef ODYSSEY_LENS_H
#define ODYSSEY_LENS_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace supported {
struct Monitor;
}

class Lens {
public:
  Lens() = default;
  ~Lens();

  /* Returns the port's path (/dev/ttyACM0), looked up by its USB id in sysfs. Finding it is the only part of the lens that
     belongs to each platform (src/linux/lens_puerto.cpp); the rest is POSIX (src/posix/lens.cpp).
     findPort(m): the board of that monitor. findPort(): that of the first monitor of the table whose 3D may be used, so a
     candidate's only if the user asked to try it. findAnyPort: that of any of them and whose it is, only to look at it
     (SR+INFO, SR+LENS) or to turn it off. usbOf: the USB id behind a port, empty if it has none.
     `sysTty`: another /sys/class/tty, to test it */
  static std::string findPort(const supported::Monitor &m, const std::string &sysTty = "/sys/class/tty");
  static std::string findPort(const std::string &sysTty = "/sys/class/tty");
  static std::string findAnyPort(const supported::Monitor **whose = nullptr, const std::string &sysTty = "/sys/class/tty");
  static std::string usbOf(const std::string &port, const std::string &sysTty = "/sys/class/tty");

  /* It refuses a port whose USB id is a generic one that may be any gadget's (supported::neverALens) */
  bool open(const std::string &port);
  void close();
  int deviceFd() const { return fd_; }
  void adoptDeviceFd(int fd) { close(); fd_ = fd; }
  bool isOpen() const { return fd_ >= 0; }

  std::map<std::string, std::string> info();
  bool authenticated();
  bool state();
  bool on();
  bool off();
  bool authenticate();

  /* Fixed-size binary answer: after the command the board sends "\r\n" + data + "\r\nOK\r\n". Used with SR+CHIP,
     SR+CALCAM, SR+CALET and SR+CAL3D. */
  bool readFixed(const std::string &command, size_t payloadSize, int wait_ms,
                 std::vector<uint8_t> &out);

  std::string lastError() const { return last_error_; }

private:
  std::string cmd(const std::string &c, int wait_ms = 1000);
  static std::string value(const std::string &resp);

  int fd_ = -1;
  std::string port_;
  std::string last_error_;
};

#endif
