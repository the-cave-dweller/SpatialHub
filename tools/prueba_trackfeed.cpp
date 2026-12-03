/* TrackFeed camera routing with simulated devices and head poses.
   scratch=$(mktemp -d)
   env -i PATH=/usr/bin:/bin HOME="$scratch" TMPDIR="$scratch" \
     g++ -std=c++17 -O1 -pthread -Isrc tools/prueba_trackfeed.cpp src/trackfeed.cpp -o "$scratch/prueba_trackfeed"
   env -i PATH=/usr/bin:/bin HOME="$scratch" TMPDIR="$scratch" "$scratch/prueba_trackfeed"
*/
#include "trackfeed.h"
#include "util.h"

#include <cerrno>
#include <chrono>
#include <cstdio>

namespace {
constexpr char kStereo[] = "fake:monitor-stereo";
constexpr char kWebcam[] = "fake:saved-webcam";
constexpr char kDefaultWebcam[] = "fake:default-webcam";
constexpr char kModel[] = "fake:face-model";

enum class Stereo { Available, Missing, OpenBusy, FormatBusy, StreamBusy, StreamFails, NoCalibration };

Stereo stereo = Stereo::Available;
std::atomic<bool> stereoLost{false};
// Read the trace after stop() joins the tracking thread.
std::vector<std::string> opens;
int monitorLookups = 0, webcamLookups = 0;
int failures = 0;

bool cameraFailure(int &code, int value, std::string *err, const char *message) {
  code = value;
  if (err) *err = message;
  return false;
}

void resetTrial(Stereo mode) {
  stereo = mode;
  stereoLost = false;
  opens.clear();
  monitorLookups = webcamLookups = 0;
}

void check(bool ok, const char *label, const TrackFeedState &state, const std::string &err) {
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", label);
  if (ok) return;
  ++failures;
  std::printf("      source=%s mono=%d pose=%d restarts=%d monitor lookups=%d webcam lookups=%d error=%s note=%s\n",
              state.camera.c_str(), state.mono, state.seen, state.restarts, monitorLookups, webcamLookups,
              err.c_str(), state.note.c_str());
  std::printf("      open attempts:");
  for (const auto &device : opens) std::printf(" %s", device.c_str());
  std::puts("");
}

bool waitForPose(const TrackFeed &feed, const std::string &device, std::chrono::seconds timeout) {
  using namespace std::chrono_literals;
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  do {
    const auto state = feed.state();
    const bool mono = device != kStereo;
    if (state.camera == device && state.esMonitor == !mono && state.mono == mono &&
        state.seen && state.sample.accepted && state.sample.mono == mono)
      return true;
    std::this_thread::sleep_for(5ms);
  } while (std::chrono::steady_clock::now() < deadline);
  return false;
}

void checkStartup(Stereo mode, const TrackFeedOptions &options, const char *selected,
                  const std::vector<std::string> &expectedOpens, const char *label) {
  using namespace std::chrono_literals;
  resetTrial(mode);
  TrackFeed feed;
  std::string err;
  const bool started = feed.start(options, &err);
  const bool outcome = selected ? started && waitForPose(feed, selected, 2s) : !started && !err.empty();
  const bool expectsWebcam = selected && std::string(selected) != kStereo;
  feed.stop();
  check(outcome && opens == expectedOpens && monitorLookups == (options.webcamOnly ? 0 : 1) &&
        webcamLookups == (expectsWebcam ? 1 : 0), label, feed.state(), err);
}
}

std::string Camera::monitorDevice(const std::string &) {
  ++monitorLookups;
  return stereo == Stereo::Missing ? "" : kStereo;
}

std::string Camera::webcamDevice(const std::string &preferred) {
  ++webcamLookups;
  return preferred == kWebcam ? kWebcam : kDefaultWebcam;
}

std::string Camera::deviceName(const std::string &device) { return device; }

bool Camera::open(const std::string &device, std::string *err) {
  close();
  opens.push_back(device);
  errorCode_ = 0;
  if (device == kStereo && stereo == Stereo::OpenBusy)
    return cameraFailure(errorCode_, EBUSY, err, "simulated busy open");
  if (device == kStereo && (stereo == Stereo::Missing || stereoLost))
    return cameraFailure(errorCode_, ENODEV, err, "simulated removal");
  path_ = device;
  return true;
}

void Camera::close() {
  stop();
  path_.clear();
  w_ = h_ = 0;
  mjpeg_ = false;
  // As in the production Camera, closing preserves the error code from the last operation.
}

bool Camera::setFormat(int width, int height, const std::string &fourcc, int, std::string *err) {
  errorCode_ = 0;
  if (path_ == kStereo && stereo == Stereo::FormatBusy)
    return cameraFailure(errorCode_, EBUSY, err, "simulated busy format");
  w_ = width;
  h_ = height;
  mjpeg_ = fourcc == "MJPG";
  return true;
}

bool Camera::start(std::string *err) {
  errorCode_ = 0;
  if (path_ == kStereo && stereo == Stereo::StreamBusy)
    return cameraFailure(errorCode_, EBUSY, err, "simulated busy stream");
  if (path_ == kStereo && stereo == Stereo::StreamFails)
    return cameraFailure(errorCode_, EIO, err, "simulated stream failure");
  return running_ = true;
}

void Camera::stop() { running_ = false; }

bool Camera::read(const uint8_t **data, size_t *size, int, std::string *err) {
  using namespace std::chrono_literals;
  std::this_thread::sleep_for(1ms);
  if (!running_ || (path_ == kStereo && stereoLost))
    return cameraFailure(errorCode_, ENODEV, err, "simulated frame loss");
  static thread_local uint64_t frame = 0;
  ++frame;
  *data = reinterpret_cast<const uint8_t *>(&frame);
  *size = sizeof frame;
  return true;
}

void Camera::release() {}

bool fileExists(const std::string &path) { return path == kModel; }

bool loadFactoryCalib(const std::string &, CameraCalibration *calib, TrackerTransform *transform, std::string *err) {
  if (stereo == Stereo::NoCalibration) {
    if (err) *err = "simulated missing calibration";
    return false;
  }
  calib->valid = transform->valid = true;
  return true;
}

bool HeadTracker::init(const CameraCalibration &calib, const TrackerTransform &transform,
                       const TrackSettings &settings, std::string *) {
  set_ = settings;
  return set_.mono || (calib.valid && transform.valid);
}

bool HeadTracker::decodeMono(const uint8_t *, size_t, int, int, bool, std::vector<uint8_t> &gray, std::string *) {
  gray.assign(1, 0);
  return true;
}

bool HeadTracker::decodeFrame(const uint8_t *, size_t, int width, int height, bool, std::vector<uint8_t> &left,
                              std::vector<uint8_t> &right, int &viewW, int &viewH, std::string *) {
  left.assign(1, 0);
  right.assign(1, 0);
  viewW = width / 2;
  viewH = height;
  return true;
}

bool HeadTracker::process(const uint8_t *, const uint8_t *, int, int, TrackSample &sample, std::string *) {
  return sample.detected = sample.accepted = !set_.mono;
}

bool HeadTracker::processMono(const uint8_t *, int, int, TrackSample &sample, std::string *) {
  sample.mono = true;
  return sample.detected = sample.accepted = set_.mono;
}

int main() {
  using namespace std::chrono_literals;
  TrackFeedOptions options;
  options.device = kWebcam;
  options.model = options.set.model = kModel;
  checkStartup(Stereo::Available, options, kStereo, {kStereo}, "detected stereo takes priority over a saved webcam");
  checkStartup(Stereo::Missing, options, kWebcam, {kWebcam}, "missing stereo uses the saved webcam in mono");
  checkStartup(Stereo::OpenBusy, options, nullptr, {kStereo}, "busy stereo at open does not try the webcam");
  checkStartup(Stereo::FormatBusy, options, nullptr, {kStereo}, "busy stereo at format does not try the webcam");
  checkStartup(Stereo::StreamBusy, options, nullptr, {kStereo}, "busy stereo at stream start does not try the webcam");
  checkStartup(Stereo::StreamFails, options, kWebcam, {kStereo, kWebcam}, "stereo stream failure falls back to the webcam");
  checkStartup(Stereo::NoCalibration, options, kWebcam, {kWebcam}, "missing calibration selects the webcam before opening stereo");

  auto monitorOnly = options;
  monitorOnly.monitorOnly = true;
  checkStartup(Stereo::Missing, monitorOnly, nullptr, {}, "monitor-only mode requires stereo");
  auto webcamOnly = options;
  webcamOnly.webcamOnly = true;
  checkStartup(Stereo::Available, webcamOnly, kWebcam, {kWebcam}, "explicit webcam mode bypasses stereo");

  resetTrial(Stereo::Available);
  TrackFeed feed;
  std::string err;
  const bool hasStereoPose = feed.start(options, &err) && waitForPose(feed, kStereo, 2s);
  stereoLost = true;
  const bool hasWebcamPose = hasStereoPose && waitForPose(feed, kWebcam, 12s);
  feed.stop();
  const auto state = feed.state();
  check(hasWebcamPose && state.restarts > 0 && webcamLookups == 1 &&
        opens == std::vector<std::string>{kStereo, kStereo, kStereo, kWebcam},
        "permanent stereo loss retries stereo twice and resumes tracking on the webcam", state, err);

  std::puts(failures ? "FAILED" : "all ok");
  return failures != 0;
}
