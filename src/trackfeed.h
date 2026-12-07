/* trackfeed.h — a thread that looks at the monitor's infrared camera and keeps the latest head position ready. Looking at
   the face takes tens of milliseconds and the panel runs at 120 fps, so the tracking runs apart from the drawing loop: the
   drawing asks and uses the latest that arrived. */
#pragma once

#include "camera.h"
#include "track.h"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct TrackFeedOptions {
  std::string device;    // Preferred camera within the detected kind.
  std::string model;     /* YuNet's .onnx */
  std::string calibDir;  /* empty = look for the factory calibration */
  bool monitorOnly = false;  // The legacy mode needs calibrated stereo.
  bool webcamOnly = false;   // Explicit single-view diagnostic.
  TrackSettings set;
};

struct TrackFeedState {
  bool seen = false;             /* there has been a valid pose at some point */
  TrackSample sample;            /* last pose delivered (measured or held) */
  double age = -1.0;             /* seconds since that pose (-1 = never) */
  /* (v1.64) the same, for the anticipation: with the pose dated by the camera's own clock plus the usual delay, so that a picture that
     took longer to be worked out than the others is not read as the head's movement */
  double sampleAge = -1.0;
  double latencyMs = -1.0, latencyWorstMs = -1.0;   /* from the picture to its pose: the usual one, and the longest of the last second */
  long long frames = 0;          /* frames read from the camera */
  long long good = 0;            /* frames with an accepted pose */
  long long finos = 0;           /* of those, the ones that came from the fine tracking (v0.74) */
  long long relocks = 0;         /* held poses replaced, including frames the renderer did not read */
  double cameraFps = 0.0;        /* frames per second read */
  std::string camera;            /* device in use (/dev/videoN) */
  std::string nombre;            /* what the driver announces: "3D Stereo WebCam" */
  bool esMonitor = false;        /* the Odyssey's built-in stereo one (what we call 3D Studio) */
  bool cara = false;             /* there was a face in the last frame, accepted or not */
  bool jpeg = false;             /* the last frame arrives as JPEG: it can be shown */
  bool mono = false;             /* it goes by the face in a single view (normal webcam) */
  std::string mode;              /* camera mode, e.g. MJPG 1280x480 @ 60 */
  std::string note;              /* last problem: no face, no camera... */
  bool uncalibrated = false;     /* the monitor's camera, and no calibration of its own: it was not even opened */
  int restarts = 0;              /* (v1.49) times it started over by itself, and why the last one */
  std::string restartWhy;
  /* (3.0.22) a webcam standing in for the monitor's camera, which did not answer: what it said (empty: no stand-in) */
  std::string standInFor;
};

class TrackFeed {
public:
  ~TrackFeed() { stop(); }

  // On a busy monitor, callers with another attempt pending can wait for stereo.
  // A one-shot caller such as headstream can use the webcam on its only attempt.
  enum class Attempt { CanRetry, Final };
  bool start(const TrackFeedOptions &opts, std::string *err = nullptr, Attempt attempt = Attempt::Final);
  /* The same as start(), on a thread of its own. Opening the monitor's camera (VIDIOC_S_FMT/STREAMON over UVC) can take
     tens of seconds right after another process released it, and the viewer must not wait for it to show the first 3D
     frame: it calls this once and asks poll() every frame. */
  void startInBackground(const TrackFeedOptions &opts, Attempt attempt);
  enum class Opening { Idle, Busy, Ready, Failed };
  /* Never blocks. Ready or Failed are reported once (with the error in *err), then it goes back to Idle. */
  Opening poll(std::string *err = nullptr);
  bool opening() const { return opener_.joinable(); }
  void stop();
  bool running() const { return running_.load(); }
  /* (3.0.56) the open camera has given no frame for 3 s (the monitor turned off, or its camera hung): it is being looked for */
  bool searching() const { return searching_.load(); }
  void sampleGaze(bool on) { gazeRequested_ = on; }
  void sampleHeadAngles(bool on) { headAnglesRequested_ = on; }

  /* Short copy of the latest state; it can be called every frame. */
  TrackFeedState state() const;

  /* Copies the last frame as the camera delivered it (raw JPEG) and clears the flag. False if there is none or if the
     camera does not send MJPG. The viewer uses it to dump a preview to ~/.local/state/odysseyvk/camara.jpg so that the
     settings window can show it without opening the camera itself (which would be busy). */
  bool ultimoCuadro(std::vector<uint8_t> *out);

private:
  enum class Startup { Ready, Busy, Failed };
  Startup openDevice(const std::string &device, bool mono, std::string *err);
  Startup openWebcam(std::string *err);
  void run();
  bool readCamera();  // Returns true when a new camera is streaming and needs its own tracker.
  bool open(Attempt attempt, std::string *err);  // start() without resetting stop_: it is what the opener thread runs.
  void note(const std::string &text);
  /* Reopens the device with the last mode that worked. The only decent way to revive a camera that stops sending frames:
     a USB reset is NEVER sent, as it leaves the monitor's 04e8:20d7 dead until the monitor is power cycled. */
  bool reabrirCamara(std::string *err);

  TrackFeedOptions opts_;
  Camera cam_;
  std::thread th_;
  mutable std::mutex mu_;
  TrackFeedState st_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> gazeRequested_{false};
  std::atomic<bool> headAnglesRequested_{false};
  std::atomic<bool> running_{false};
  std::atomic<bool> searching_{false};
  std::thread opener_;
  std::atomic<bool> openerDone_{false};
  bool openerOk_ = false;      /* written by the opener before openerDone_, read after it */
  std::string openerError_;
  double startedAt_ = 0.0, acceptedAt_ = -1.0;
  double sampleAt_ = -1.0, usualLatency_ = -1.0, worstLatency_ = 0.0, worstSince_ = 0.0;
  bool mono_ = false;
  CameraCalibration calib_;   /* start() loads them before opening the camera */
  TrackerTransform xform_;
  int modoW_ = 0, modoH_ = 0, modoFps_ = 0;   /* the mode start() chose */
  std::string modoCuatro_;
  std::vector<uint8_t> ultimo_;              /* last raw frame (MJPG), for the preview */
  bool ultimoNuevo_ = false;
};
