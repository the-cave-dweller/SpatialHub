/* lens.h — control of the Samsung Odyssey 3D's "SR Lens Switch Board".
   It is a USB CDC-ACM serial device (VID 354B / PID 0116) that speaks an ASCII "SR+" protocol terminated with CR. The
   lenticular lens is gated by an SR+AUTH challenge (HMAC-SHA3-256); the authenticated state lasts until the monitor is
   turned off. */
#ifndef ODYSSEY_LENS_H
#define ODYSSEY_LENS_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

class Lens {
public:
  Lens() = default;
  ~Lens();

  /* Returns the port's path (/dev/ttyACM0), looked up by VID/PID in sysfs. It is the only part of the lens that belongs to
     each platform (src/linux/lens_puerto.cpp); the rest is POSIX (src/posix/lens.cpp). */
  static std::string findPort();

  /* The board's USB serial number, from sysfs (nothing is asked of the board). Empty if it is not connected. */
  static std::string boardSerial();

  bool open(const std::string &port);
  void close();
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
