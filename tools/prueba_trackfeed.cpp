/* TrackFeed camera routing with simulated devices and head poses.
   scratch=$(mktemp -d)
   env -i PATH=/usr/bin:/bin HOME="$scratch" TMPDIR="$scratch" \
     g++ -std=c++17 -O1 -pthread -Isrc tools/prueba_trackfeed.cpp src/trackfeed.cpp src/idioma.cpp -o "$scratch/prueba_trackfeed"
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
bool webcamAvailable = true;
bool webcamOpenFails = false;
std::atomic<bool> stereoLost{false};
std::atomic<int> missingStereoFrames{0};
// Read the trace after stop() joins the tracking thread.
std::vector<std::string> opens;
int monitorLookups = 0, webcamLookups = 0;
int trackerInitializations = 0;
int failures = 0;

bool cameraFailure(int &code, int value, std::string *err, const char *message) {
  code = value;
  if (err) *err = message;
  return false;
}

void resetTrial(Stereo mode) {
  stereo = mode;
  webcamAvailable = true;
  webcamOpenFails = false;
  stereoLost = false;
  missingStereoFrames = 0;
  opens.clear();
  monitorLookups = webcamLookups = 0;
  trackerInitializations = 0;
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

bool waitForPose(const TrackFeed &feed, const std::string &device, std::chrono::seconds timeout,
                 long long previousGood = 0) {
  using namespace std::chrono_literals;
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  do {
    const auto state = feed.state();
    const bool mono = device != kStereo;
    if (state.camera == device && state.esMonitor == !mono && state.mono == mono &&
        state.seen && state.good > previousGood && state.sample.accepted && state.sample.mono == mono)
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

void checkBusyRetries(Stereo busy, Stereo last, const TrackFeedOptions &options, const char *selected,
                      const char *label, bool hasWebcam = true) {
  using namespace std::chrono_literals;
  resetTrial(busy);
  webcamAvailable = hasWebcam;
  TrackFeed feed;
  std::string err;
  constexpr int earlyAttempts = 6;  // The viewer's first attempt and five retries.
  for (int i = 0; i < earlyAttempts; ++i) {
    if (feed.start(options, &err, TrackFeed::Attempt::CanRetry)) {
      feed.stop();
      check(false, label, feed.state(), err);
      return;
    }
  }
  const bool waited = webcamLookups == 0 && opens == std::vector<std::string>(earlyAttempts, kStereo);
  stereo = last;
  const bool started = feed.start(options, &err, TrackFeed::Attempt::Final);
  const bool outcome = selected ? started && waitForPose(feed, selected, 2s) : !started && !err.empty();
  feed.stop();
  std::vector<std::string> expected(earlyAttempts + 1, kStereo);
  if (selected && std::string(selected) != kStereo) expected.emplace_back(selected);
  const bool lookup = last != Stereo::Available && !options.monitorOnly;
  check(waited && outcome && opens == expected && monitorLookups == earlyAttempts + 1 && webcamLookups == int(lookup),
        label, feed.state(), err);
}

void checkStereoRecovery(const TrackFeedOptions &options, bool hasWebcam, const char *label) {
  using namespace std::chrono_literals;
  resetTrial(Stereo::Available);
  webcamAvailable = hasWebcam;
  webcamOpenFails = true;
  TrackFeed feed;
  std::string err;
  const bool tracking = feed.start(options, &err) && waitForPose(feed, kStereo, 2s);
  const auto initial = feed.state();
  const auto lostAt = std::chrono::steady_clock::now();
  missingStereoFrames = 40;  // Two failed recoveries and a fallback decision before frames resume.
  while (tracking && missingStereoFrames > 0 && std::chrono::steady_clock::now() - lostAt < 4s)
    std::this_thread::sleep_for(5ms);
  const bool recovered = tracking && missingStereoFrames == 0 && waitForPose(feed, kStereo, 2s, feed.state().good);
  feed.stop();
  const auto state = feed.state();
  std::vector<std::string> expected{kStereo, kStereo, kStereo};
  if (hasWebcam && !options.monitorOnly) expected.push_back(kWebcam);
  expected.push_back(kStereo);
  check(recovered && opens == expected && webcamLookups == (options.monitorOnly ? 0 : 1) &&
        trackerInitializations == 1 && state.mode == initial.mode && state.good > initial.good &&
        std::chrono::steady_clock::now() - lostAt >= 1s, label, state, err);
}
}

std::string Camera::monitorDevice(const std::string &) {
  ++monitorLookups;
  return stereo == Stereo::Missing ? "" : kStereo;
}

std::string Camera::webcamDevice(const std::string &preferred) {
  ++webcamLookups;
  if (!webcamAvailable) return {};
  return preferred == kWebcam ? kWebcam : kDefaultWebcam;
}

std::string Camera::deviceName(const std::string &device) { return device; }

bool Camera::open(const std::string &device, std::string *err) {
  close();
  opens.push_back(device);
  errorCode_ = 0;
  if (device != kStereo && webcamOpenFails)
    return cameraFailure(errorCode_, EBUSY, err, "simulated busy webcam");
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
  if (path_ == kStereo && missingStereoFrames > 0) {
    --missingStereoFrames;
    return cameraFailure(errorCode_, EIO, err, "simulated frame gap");
  }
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
  ++trackerInitializations;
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
  auto oneShot = options;
  oneShot.device.clear();  // headstream has one attempt and no preferred device.
  checkStartup(Stereo::OpenBusy, oneShot, kDefaultWebcam, {kStereo, kDefaultWebcam}, "one-shot tracking uses an available webcam when stereo is busy");
  checkBusyRetries(Stereo::OpenBusy, Stereo::OpenBusy, options, kWebcam, "persistently busy stereo falls back to the saved webcam on the final retry");
  checkBusyRetries(Stereo::FormatBusy, Stereo::FormatBusy, oneShot, kDefaultWebcam, "persistently busy format falls back to an available webcam");
  checkBusyRetries(Stereo::StreamBusy, Stereo::Available, options, kStereo, "stereo becoming usable on the final retry takes priority");
  checkBusyRetries(Stereo::StreamBusy, Stereo::StreamBusy, options, nullptr, "a final busy retry reports failure when there is no webcam", false);
  checkStartup(Stereo::StreamFails, options, kWebcam, {kStereo, kWebcam}, "stereo stream failure falls back to the webcam");
  checkStartup(Stereo::NoCalibration, options, kWebcam, {kWebcam}, "missing calibration selects the webcam before opening stereo");

  auto monitorOnly = options;
  monitorOnly.monitorOnly = true;
  checkStartup(Stereo::Missing, monitorOnly, nullptr, {}, "monitor-only mode requires stereo");
  checkBusyRetries(Stereo::OpenBusy, Stereo::OpenBusy, monitorOnly, nullptr, "monitor-only mode keeps the final retry stereo-only");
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

  checkStereoRecovery(options, false, "stereo resumes after a frame gap with no webcam");
  checkStereoRecovery(options, true, "stereo resumes after the fallback webcam fails to open");
  checkStereoRecovery(monitorOnly, true, "monitor-only tracking recovers without looking for a webcam");

  std::puts(failures ? "FAILED" : "all ok");
  return failures != 0;
}
