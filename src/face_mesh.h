/* face_mesh.h — (3.1.2) the head's angles from MediaPipe's face mesh (478 points with the irises) instead of YuNet's five.

   Rodolfo's guided probe with pictures (7 Dec, stereo camera, 59.5 fps, glasses, 1613 frames) replayed through both models
   (tools/mide_face_mesh.cpp):
     angles per phase     YuNet's five points          this mesh
     centre               109 of 243, yaw +18.4        243 of 243, yaw +1.2
     top edge              64 of 244 («fit error»)     244 of 244
     bottom edge          178 of 244                   244 of 244
     top minus bottom     pitch +2.0° (wrong way)      pitch -13.5° (d' 10)
     yaw jitter per frame 1.6–2.2°                     0.45–0.6°
   YuNet's five points bend as the eyes and lids move, so a five-point model of the face fits them badly looking up and
   gives a yaw biased by some +18°; the mesh's own fit is 1.5 px (95 % under 2.1). The irises' height in the eye measured
   0.4 px from the top edge to the bottom one at this camera's 0.67 px per mm, at the noise: the eyes alone cannot tell
   up from down here, the head's pitch can.

   Rodolfo's condition: «si no afecta rendimiento en juegos». So:
   - it runs in a thread of its own at the lowest priority (nice 19), never on the graphics card, and in one thread only
     (OpenCV's pool stays out of it: a one-item parallel_for_ makes the network's loops run in the calling thread);
   - on a 256x256 crop around the face, followed from the last frame's points (YuNet's five only start it): 3.5 ms of CPU
     per frame on a 9950X3D, some 21 % of one core at 60 frames a second;
   - a frame that arrives while the last one is still being measured is skipped, and if a measurement costs more than
     kMostCoreShare of a core at the camera's rate, only one frame in N is measured;
   - a frame whose measurement is not ready when the tracker asks keeps the last one up to kStale seconds, then has no angles
     (never YuNet's, which carry another bias: the neutral would jump).
   SPATIALHUB_FACE_MESH=0 goes back to YuNet's five points. Without the model file, or with an OpenCV whose DNN module
   cannot read TFLite, the same.

   The model: face_landmarks_detector.tflite from MediaPipe's face_landmarker.task (float16), Apache-2.0 (modelos/LEEME.txt).
   The pose points: MediaPipe's own Procrustes basis (geometry_pipeline_metadata_landmarks) plus the eye corners, the nose's
   ridge, the brows and the cheeks, from its canonical face (millimetres; x to the image's right, y down, z away from the
   camera, as head_pose.h's model). Only track.cpp includes this (it needs OpenCV). */
#pragma once

#include "calib.h"
#include "head_pose.h"

#include <opencv2/calib3d.hpp>
#include <opencv2/core.hpp>
#include <opencv2/core/utility.hpp>
#include <opencv2/dnn.hpp>
#include <opencv2/imgproc.hpp>

#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace facemesh {

constexpr int kInput = 256, kPoints = 478;
constexpr double kMostCoreShare = 0.30;   /* of one core, at the camera's rate */
constexpr double kStale = 0.05;           /* seconds a measurement stands in for a frame that had none */
constexpr double kMinScore = 0.5;
constexpr double kMinRmsPx = 2.5, kRmsShare = 0.035;   /* the fit's error: px, or this share of the outer eye corners' distance */

struct PosePoint {
  int index;
  double x, y, z;
};
inline const std::vector<PosePoint> &posePoints() {
  static const std::vector<PosePoint> points{
    {4, 0.000, 4.632, -75.866}, {6, 0.000, -24.733, -57.886}, {10, 0.000, -82.618, -44.815}, {33, -44.459, -26.640, -31.734},
    {54, -62.793, -66.154, -14.259}, {67, -35.240, -80.060, -37.292}, {117, -52.587, -9.458, -29.743},
    {119, -33.007, -8.616, -38.728}, {121, -18.207, -14.680, -42.241}, {127, -77.431, -23.650, 20.052},
    {129, -17.858, 9.783, -48.505}, {132, -72.709, 28.909, 22.525}, {133, -18.564, -25.852, -37.579},
    {136, -50.853, 71.786, -7.147}, {143, -64.076, -22.360, -15.608}, {147, -62.349, 19.444, -16.635},
    {198, -12.468, -2.303, -56.810}, {205, -38.329, 15.373, -41.377}, {263, 44.459, -26.640, -31.734},
    {284, 62.793, -66.154, -14.259}, {297, 35.240, -80.060, -37.292}, {346, 52.587, -9.458, -29.743},
    {348, 33.007, -8.616, -38.728}, {350, 18.207, -14.680, -42.241}, {356, 77.431, -23.650, 20.052},
    {358, 17.858, 9.783, -48.505}, {361, 72.709, 28.909, 22.525}, {362, 18.564, -25.852, -37.579}, {365, 50.853, 71.786, -7.147},
    {372, 64.076, -22.360, -15.608}, {376, 62.349, 19.444, -16.635}, {420, 12.468, -2.303, -56.810},
    {425, 38.329, 15.373, -41.377}, {1, 0.000, 11.269, -74.756}, {168, 0.000, -32.710, -52.360}, {197, 0.000, -17.284, -63.167},
    {195, 0.000, -10.594, -67.746}, {5, 0.000, -3.657, -72.429}, {70, -57.210, -42.546, -28.309},
    {300, 57.210, -42.546, -28.309}, {105, -39.866, -51.095, -44.663}, {334, 39.866, -51.095, -44.663},
    {234, -76.642, -6.731, 24.359}, {454, 76.642, -6.731, 24.359}};
  return points;
}

using Points = std::array<cv::Point2f, kPoints>;

struct Result {
  bool valid = false;
  uint64_t frame = 0;
  double at = -1.0;            /* the tracker's clock of the frame measured */
  float score = 0.0f;
  double rmsPx = -1.0;
  cv::Matx33d rotation = cv::Matx33d::eye();
  const char *why = nullptr;   /* what refused it (nullptr when valid) */
  /* each iris's centre against its eye's corners, in eye widths, the mean of both eyes: across the eye line (down is +) and
     along it (towards the image's right is +) */
  bool irisValid = false;
  double irisAcross = 0.0, irisAlong = 0.0;
  double cpuMs = 0.0;
};

/* the square crop the network sees: centre, side and the eye line's angle in the image */
struct Roi {
  cv::Point2f centre;
  float size = 0.0f, angle = 0.0f;
  bool valid = false;
};

/* the crop around points (the mesh's own, scaled 1.5 as MediaPipe does), turned so the eye line is level */
inline Roi roiFromPoints(const cv::Point2f *pts, int n, cv::Point2f eyeA, cv::Point2f eyeB, float scale) {
  Roi r;
  r.angle = std::atan2(eyeB.y - eyeA.y, eyeB.x - eyeA.x);
  const float c = std::cos(-r.angle), s = std::sin(-r.angle);
  float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
  for (int i = 0; i < n; ++i) {
    const float x = c * pts[i].x - s * pts[i].y, y = s * pts[i].x + c * pts[i].y;
    x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
  }
  const float cx = 0.5f * (x0 + x1), cy = 0.5f * (y0 + y1);
  r.centre = {std::cos(r.angle) * cx - std::sin(r.angle) * cy, std::sin(r.angle) * cx + std::cos(r.angle) * cy};
  r.size = std::max(x1 - x0, y1 - y0) * scale;
  r.valid = r.size > 16.0f && std::isfinite(r.size);
  return r;
}

/* the crop from YuNet's five points (right eye, left eye, nose, mouth right, mouth left): measured on the probe's frames, a
   face whose mesh then covers two thirds of the crop */
inline Roi roiFromLandmarks(const headpose::Landmarks &l) {
  Roi r;
  const cv::Point2f a((float)l[0].x, (float)l[0].y), b((float)l[1].x, (float)l[1].y);
  const cv::Point2f eyes = (a + b) * 0.5f, mouth((float)(0.5 * (l[3].x + l[4].x)), (float)(0.5 * (l[3].y + l[4].y)));
  const float sep = (float)cv::norm(b - a);
  const bool leftFirst = a.x <= b.x;
  r.angle = leftFirst ? std::atan2(b.y - a.y, b.x - a.x) : std::atan2(a.y - b.y, a.x - b.x);
  r.centre = eyes + (mouth - eyes) * 0.35f;
  r.size = 3.4f * sep;
  r.valid = sep > 8.0f && std::isfinite(sep);
  return r;
}

/* the head's rotation from the mesh's points in the left view: the canonical face fitted with solvePnP, as head_pose.h fits
   its five-point model (the same camera matrix and the same frame), and the fit's error. `guess`: last frame's pose */
inline bool solvePose(const Points &pts, const CameraCalibration &calib, cv::Vec3d &rvec, cv::Vec3d &tvec, bool guess,
                      Result &r) {
  const auto &k = calib.leftIntrinsics;
  if (!calib.valid || k[0] <= 0.0 || k[1] <= 0.0) return r.why = "no calibration", false;
  const cv::Matx33d camera(k[0], 0, k[2], 0, k[1], k[3], 0, 0, 1);
  cv::Vec<double, 8> distortion;
  std::copy_n(calib.leftDistortion, 8, distortion.val);
  std::vector<cv::Point3d> model;
  std::vector<cv::Point2d> image;
  for (const PosePoint &p : posePoints()) model.push_back({p.x, p.y, p.z}), image.push_back(pts[(size_t)p.index]);
  try {
    if (!cv::solvePnP(model, image, camera, distortion, rvec, tvec, guess, guess ? cv::SOLVEPNP_ITERATIVE : cv::SOLVEPNP_SQPNP) ||
        !(tvec[2] > 180.0 && tvec[2] < 1800.0))
      return r.why = "no solution", false;
    std::vector<cv::Point2d> back;
    cv::projectPoints(model, rvec, tvec, camera, distortion, back);
    double e = 0.0;
    for (size_t i = 0; i < back.size(); ++i) e += (back[i] - image[i]).dot(back[i] - image[i]);
    r.rmsPx = std::sqrt(e / (double)back.size());
    cv::Rodrigues(rvec, r.rotation);
  } catch (const cv::Exception &) {
    return r.why = "OpenCV", false;
  }
  const double corners = cv::norm(pts[33] - pts[263]);
  if (!(r.rotation(2, 2) > headpose::kMinFacing)) return r.why = "turned away", false;
  if (!(r.rmsPx <= std::max(kMinRmsPx, kRmsShare * corners))) return r.why = "mesh fit error", false;
  return true;
}

/* each iris against its eye: 468 is the iris by corners 33 (outer) and 133 (inner), the eye on the image's left; 473 the one
   by 263 and 362 */
inline void irises(const Points &pts, Result &r) {
  auto eye = [&](int a, int b, int iris, double &across, double &along) {
    const cv::Point2f left = pts[(size_t)(pts[(size_t)a].x <= pts[(size_t)b].x ? a : b)];
    const cv::Point2f right = pts[(size_t)(pts[(size_t)a].x <= pts[(size_t)b].x ? b : a)];
    const float w = (float)cv::norm(right - left);
    if (!(w > 2.0f)) return false;
    const cv::Point2f x = (right - left) / w, down(-x.y, x.x), d = pts[(size_t)iris] - (left + right) * 0.5f;
    across = d.dot(down) / w, along = d.dot(x) / w;
    return true;
  };
  double a1 = 0, b1 = 0, a2 = 0, b2 = 0;
  r.irisValid = eye(33, 133, 468, a1, b1) && eye(263, 362, 473, a2, b2);
  if (r.irisValid) r.irisAcross = 0.5 * (a1 + a2), r.irisAlong = 0.5 * (b1 + b2);
}

/* the network and the face it follows; one thread at a time */
class Mesh {
 public:
  bool load(const std::string &path, std::string *err) {
    try {
      net_ = cv::dnn::readNetFromTFLite(path);
      names_ = net_.getUnconnectedOutLayersNames();
    } catch (const cv::Exception &e) {
      if (err) *err = e.what();
      return false;
    }
    if (net_.empty() || names_.size() < 2) {
      if (err) *err = "the model has no outputs";
      return false;
    }
    return true;
  }
  void forget() { roi_.valid = false, havePose_ = false; }
  const Points &points() const { return pts_; }

  /* `gray`: the left view; `seed`: YuNet's points when the mesh has no face of its own (may be null) */
  bool run(const cv::Mat &gray, const headpose::Landmarks *seed, const CameraCalibration &calib, Result &r) {
    r = Result{};
    bool seeded = false;
    if (!roi_.valid && seed) roi_ = roiFromLandmarks(*seed), seeded = true, havePose_ = false;
    if (!roi_.valid) return r.why = "no face to follow", false;
    for (int pass = 0; pass < (seeded ? 2 : 1); ++pass)   /* a crop from YuNet is refined once from the mesh's own points */
      if (!infer(gray, r)) return roi_.valid = false, havePose_ = false, false;
    if (r.score < kMinScore) return roi_.valid = false, havePose_ = false, r.why = "the mesh lost the face", false;
    irises(pts_, r);
    r.valid = solvePose(pts_, calib, rvec_, tvec_, havePose_, r);
    havePose_ = r.valid;
    if (r.valid) r.why = nullptr;
    return r.valid;
  }

 private:
  bool infer(const cv::Mat &gray, Result &r) {
    const float scale = (float)kInput / roi_.size;
    cv::Mat a = cv::getRotationMatrix2D(roi_.centre, roi_.angle * 57.29577951308232, scale);
    a.at<double>(0, 2) += 0.5 * kInput - roi_.centre.x, a.at<double>(1, 2) += 0.5 * kInput - roi_.centre.y;
    cv::warpAffine(gray, crop_, a, cv::Size(kInput, kInput), cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0));
    cv::cvtColor(crop_, rgb_, cv::COLOR_GRAY2RGB);
    std::vector<cv::Mat> outs;
    try {
      cv::dnn::blobFromImage(rgb_, blob_, 1.0 / 255.0);
      net_.setInput(blob_);
      net_.forward(outs, names_);
    } catch (const cv::Exception &) {
      return r.why = "OpenCV", false;
    }
    if (outs.size() < 2 || outs[0].total() < (size_t)kPoints * 3 || outs[1].total() < 1) return r.why = "the model's outputs", false;
    const float *l = outs[0].ptr<float>();
    r.score = 1.0f / (1.0f + std::exp(-outs[1].ptr<float>()[0]));
    cv::Mat back;
    cv::invertAffineTransform(a, back);
    const double *m = back.ptr<double>();
    for (int i = 0; i < kPoints; ++i) {
      const double x = l[3 * i], y = l[3 * i + 1];
      pts_[(size_t)i] = {(float)(m[0] * x + m[1] * y + m[2]), (float)(m[3] * x + m[4] * y + m[5])};
    }
    roi_ = roiFromPoints(pts_.data(), 468, pts_[33], pts_[263], 1.5f);
    return true;
  }

  cv::dnn::Net net_;
  std::vector<cv::String> names_;
  cv::Mat crop_, rgb_, blob_;
  Points pts_{};
  Roi roi_;
  cv::Vec3d rvec_, tvec_;
  bool havePose_ = false;
};

/* how many frames to skip so the measurement stays within kMostCoreShare of a core: 1 = every frame */
inline int strideFor(double cpuMsPerRun, double framePeriodMs) {
  if (!(cpuMsPerRun > 0.0) || !(framePeriodMs > 0.0)) return 1;
  return std::clamp((int)std::ceil(cpuMsPerRun / (framePeriodMs * kMostCoreShare) - 1e-9), 1, 8);
}

/* the mesh in its own thread at the lowest priority: the tracker posts the left view of each frame and asks for its answer
   later in the same frame */
class Worker {
 public:
  using Clock = std::function<double()>;
  ~Worker() { stop(); }

  bool start(const std::string &modelPath, const CameraCalibration &calib, std::string *err) {
    if (!mesh_.load(modelPath, err)) return false;
    calib_ = calib;
    stop_ = false;
    thread_ = std::thread([this] { loop(); });
    return true;
  }
  void stop() {
    {
      std::lock_guard<std::mutex> g(mu_);
      stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
  }

  /* a frame for the mesh: false when it was skipped (the last one is still being measured, or the budget's stride) */
  bool post(const uint8_t *gray, int w, int h, uint64_t frame, double at, const headpose::Landmarks *seed) {
    std::lock_guard<std::mutex> g(mu_);
    if (lastPostAt_ >= 0.0 && at > lastPostAt_) period_ = period_ <= 0.0 ? at - lastPostAt_ : period_ + 0.05 * ((at - lastPostAt_) - period_);
    lastPostAt_ = at;
    posted_++;
    if (busy_) return skippedLate_++, false;
    if (++strideCount_ < stride_) return skippedBudget_++, false;
    strideCount_ = 0;
    image_.create(h, w, CV_8UC1);
    for (int y = 0; y < h; ++y) std::copy_n(gray + (size_t)y * (size_t)w, (size_t)w, image_.ptr<uint8_t>(y));
    haveSeed_ = seed != nullptr;
    if (seed) seed_ = *seed;
    jobFrame_ = frame, jobAt_ = at, busy_ = true;
    cv_.notify_all();
    return true;
  }

  /* the measurement of `frame`, waiting at most `waitMs` for it; else the last one if it is at most kStale old. False: none */
  bool take(uint64_t frame, double at, double waitMs, Result &out) {
    std::unique_lock<std::mutex> l(mu_);
    if (busy_ && jobFrame_ == frame)
      cv_.wait_for(l, std::chrono::microseconds((long)(waitMs * 1000.0)), [&] { return !busy_ || stop_; });
    if (last_.frame == frame && last_.at >= 0.0) return out = last_, true;
    if (last_.at >= 0.0 && at - last_.at <= kStale) return out = last_, true;
    out = last_;
    return false;
  }

  /* a line every half minute for the journal: how much it measured and what it cost */
  bool summary(double now, char *buf, size_t n) {
    std::lock_guard<std::mutex> g(mu_);
    if (summaryAt_ < 0.0) summaryAt_ = now;
    if (now - summaryAt_ < 30.0) return false;
    const double seconds = now - summaryAt_;
    std::snprintf(buf, n,
                  "[face mesh] %.0f s: %ld of %ld frames measured (%ld skipped as late, %ld for the budget), %.2f ms of CPU each, "
                  "%.1f %% of one core, one frame in %d, %ld without a face",
                  seconds, runs_, posted_, skippedLate_, skippedBudget_, runs_ ? cpuMs_ / (double)runs_ : 0.0,
                  cpuMs_ / (seconds * 10.0), stride_, misses_);
    summaryAt_ = now, runs_ = posted_ = skippedLate_ = skippedBudget_ = misses_ = 0, cpuMs_ = 0.0;
    return true;
  }

 private:
  void loop() {
    /* the lowest priority there is without privileges, for this thread only: a game's threads go first */
    ::setpriority(PRIO_PROCESS, (id_t)::syscall(SYS_gettid), 19);
    std::unique_lock<std::mutex> l(mu_);
    for (;;) {
      cv_.wait(l, [&] { return stop_ || (busy_ && !running_); });
      if (stop_) return;
      running_ = true;
      cv::Mat image = image_;   /* post() does not touch it while busy_ */
      const bool haveSeed = haveSeed_;
      const headpose::Landmarks seed = seed_;
      const uint64_t frame = jobFrame_;
      const double at = jobAt_;
      l.unlock();
      timespec c0{}, c1{};
      clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c0);
      Result r;
      /* one item: OpenCV runs it here, and the network's own loops inside it stay in this thread */
      cv::parallel_for_(cv::Range(0, 1), [&](const cv::Range &) { mesh_.run(image, haveSeed ? &seed : nullptr, calib_, r); });
      clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c1);
      r.cpuMs = (double)(c1.tv_sec - c0.tv_sec) * 1e3 + (double)(c1.tv_nsec - c0.tv_nsec) / 1e6;
      r.frame = frame, r.at = at;
      l.lock();
      last_ = r;
      runs_++, cpuMs_ += r.cpuMs;
      if (!r.valid && r.score < kMinScore) misses_++;
      cost_ = cost_ <= 0.0 ? r.cpuMs : cost_ + 0.05 * (r.cpuMs - cost_);
      stride_ = strideFor(cost_, period_ * 1000.0);
      busy_ = false, running_ = false;
      cv_.notify_all();
    }
  }

  Mesh mesh_;
  CameraCalibration calib_;
  std::thread thread_;
  std::mutex mu_;
  std::condition_variable cv_;
  bool stop_ = false, busy_ = false, running_ = false, haveSeed_ = false;
  cv::Mat image_;
  headpose::Landmarks seed_{};
  uint64_t jobFrame_ = 0;
  double jobAt_ = 0.0, lastPostAt_ = -1.0, period_ = 0.0, cost_ = 0.0, summaryAt_ = -1.0, cpuMs_ = 0.0;
  int stride_ = 1, strideCount_ = 0;
  long runs_ = 0, posted_ = 0, skippedLate_ = 0, skippedBudget_ = 0, misses_ = 0;
  Result last_;
};

}  // namespace facemesh
