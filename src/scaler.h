/* scaler.h — 3D flag of the panel's MediaTek scaler, through vendor SCSI (SG_IO).
   The monitor exposes a generic SCSI disk (/dev/sgN) with vendor "GCREADER". */
#ifndef ODYSSEY_SCALER_H
#define ODYSSEY_SCALER_H

#include <string>

class Scaler {
public:
  ~Scaler();
  static std::string findDevice(); /* /dev/sgN with vendor GCREADER, or empty */
  bool open(const std::string &dev);
  void close();
  int deviceFd() const { return fd_; }
  void adoptDeviceFd(int fd) { close(); fd_ = fd; }
  /* Turns the scaler's 3D mode on (1) or off (0). */
  bool set3d(bool on, int *status = nullptr, int *host_status = nullptr);
  std::string lastError() const { return last_error_; }
  /* (v1.16) the bytes the monitor did not take in the last order (sg_io_hdr.resid): they are logged to see whether it is
     ever non-zero before treating that as a failure */
  int ultimoResid() const { return resid_; }

private:
  int fd_ = -1;
  int resid_ = 0;
  std::string last_error_;
};

#endif
