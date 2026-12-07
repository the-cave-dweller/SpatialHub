/* V4L2 capture for the monitor's stereo IR camera (its USB id, in supported_monitors.h) or any normal webcam. It only moves bytes: the JPEG decoding
   and the detection are in track.cpp. The Odyssey's camera delivers a single frame with the two views side by side
   (1280x480 = left | right). */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

class Camera {
public:
  ~Camera() { close(); }

  bool open(const std::string &device, std::string *err = nullptr);
  void close();

  /* fourcc for example "MJPG" or "YUYV". fps is passed as VIDIOC_S_PARM so that the driver chooses the bandwidth (the UVC
     alternate setting). */
  bool setFormat(int width, int height, const std::string &fourcc, int fps, std::string *err);
  bool start(std::string *err = nullptr);
  void stop();

  /* returns the frame in the driver's own buffer; release() must be called before the next read. */
  bool read(const uint8_t **data, size_t *size, int timeout_ms, std::string *err = nullptr);
  void release();
  /* (v1.64) when the picture last read was taken, by the camera's driver, in the steady clock's seconds; -1 if it does not say */
  double capturedAt() const { return captured_; }

  int width() const { return w_; }
  int height() const { return h_; }
  bool mjpeg() const { return mjpeg_; }
  bool streaming() const { return running_; }
  const std::string &path() const { return path_; }
  const std::string &lastError() const { return err_; }
  int lastErrorCode() const { return errorCode_; }
  const std::string &lastNote() const { return note_; }

  /* four characters -> integer fourcc ("MJPG" -> 0x474A4D4D) */
  static uint32_t fourccCode(const std::string &fourcc);

  /* sysfs folder of the USB device a /dev/videoN node belongs to (e.g. .../usb5/5-1/5-1.4/5-1.4.2/5-1.4.2.3). Returns
     false if the node does not hang from a UVC interface. */
  static bool usbSysfs(const std::string &device, std::string *dir);

  /* write "on" to the camera's power/control: without it the kernel suspends it after two seconds and on waking up the
     streaming interface stops answering UVC controls (in dmesg: "Failed to set UVC probe control : -110"). Without root it
     only leaves the note; the udev rule covers that on plugging in. */
  static bool keepAwake(const std::string &device, std::string *nota);

  /* "control=auto estado=suspended" for diagnostics. */
  static std::string powerState(const std::string &device);

  // The preferred path only wins among cameras of the requested kind.
  static std::string monitorDevice(const std::string &preferred);
  static std::string webcamDevice(const std::string &preferred);
  static std::string deviceName(const std::string &device);
  /* (3.0.22) the webcams plugged in, by sysfs alone: nothing is opened, and the monitor's camera (by its name or USB id) is
     never among them. `name` is what the driver calls it, the key the panel keeps per monitor */
  struct Webcam {
    std::string device, name;
  };
  static std::vector<Webcam> webcams();
  /* the node of the webcam called `name`; empty `name` or none by that name: the first webcam; none: empty */
  static std::string webcamByName(const std::string &name);

  /* True if the node is the monitor's stereo camera (04e8:20d7 in the Odyssey): it delivers a single frame with the two views side by
     side and is factory calibrated. Any other webcam is ONE single view, and there the tracking cannot triangulate: it has
     to go by the face (HeadTracker::processMono). */
  static bool esEstereoDelMonitor(const std::string &device);

  /* formats the device itself announces (sizes and intervals). */
  struct Mode {
    std::string fourcc;
    int width, height, fps;
  };
  static std::vector<Mode> modes(const std::string &device);

  /* "04e8:20d7" with the USB id of the device behind the node, going up from the interface to the device. False if the
     node does not hang from a USB device. */
  static bool usbIds(const std::string &device, std::string *id);

  /* What is behind a /dev/videoN, without opening it: that way the settings window can show the list of cameras (the name
     the driver announces and whether it is the monitor's stereo one) without taking the camera from the viewer. */
  struct Info {
    std::string path;        /* /dev/video0 */
    std::string nombre;      /* "3D Stereo WebCam" */
    std::string usb;         /* "04e8:20d7", empty if it does not hang from a USB device */
    bool esMonitor = false;  /* the Odyssey's built-in stereo one (what we call 3D Studio) */
    bool ocupada = false;    /* someone else has the device open */
    std::vector<Mode> modos;
    int fpsMejor = 0;        /* the highest rate it announces, in any mode */
  };
  static bool describe(const std::string &device, Info *out);
  static std::vector<Info> listar();   /* every /dev/videoN that announces modes */

private:
  void freeBuffers();

  int fd_ = -1, w_ = 0, h_ = 0, held_ = -1, errorCode_ = 0;
  bool mjpeg_ = false, running_ = false;
  double captured_ = -1.0;
  std::string err_, note_, path_;
  std::vector<void *> maps_;
  std::vector<size_t> sizes_;
};
