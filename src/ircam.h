/* ircam.h — control of the IR stereo camera "3D Stereo WebCam" (its USB id, in supported_monitors.h).
   The IR illuminator is not a standard V4L2 control: it is a UVC Extension Unit (unit 3, selector 2, 1 byte). It is used
   for eye/head tracking. */
#ifndef ODYSSEY_IRCAM_H
#define ODYSSEY_IRCAM_H

#include <cstdint>
#include <string>
#include <vector>

class IrCam {
public:
  ~IrCam();

  /* /dev/videoN of the camera of the monitors whose 3D may be used, the confirmed ones first (there may be two nodes).
     `sysVideo`: another /sys/class/video4linux, to test it */
  static std::vector<std::string> findDevices(const std::string &sysVideo = "/sys/class/video4linux");

  bool open(const std::string &dev);
  void close();

  bool getCur(int unit, int selector, std::vector<uint8_t> &out);
  bool setCur(int unit, int selector, const std::vector<uint8_t> &payload);

  bool irOn() { return setCur(3, 2, {0x01}); }
  bool irOff() { return setCur(3, 2, {0x00}); }

  std::string lastError() const { return last_error_; }

private:
  int fd_ = -1;
  std::string last_error_;
};

#endif
