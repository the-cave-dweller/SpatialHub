/* prueba_face_mesh.cpp — (3.1.2) the face mesh's parts (src/face_mesh.h) without a face: the pose from the canonical points
   at known angles, the gates, the crops, the irises, the CPU budget's stride, and the thread with the real model on pictures
   that have no face (it must say so, skip a frame posted while busy and keep to one thread).
     scratch=$(mktemp -d)
     g++ -std=c++17 -O1 -pthread -Isrc -I/usr/include/opencv5 tools/prueba_face_mesh.cpp -lopencv_dnn -lopencv_geometry \
       -lopencv_calib -lopencv_imgproc -lopencv_core -o "$scratch/prueba_face_mesh"   (OpenCV 4: opencv4 and -lopencv_calib3d)
     env -i PATH=/usr/bin:/bin HOME="$scratch" "$scratch/prueba_face_mesh" modelos/face_landmarks_detector.tflite */
#include "face_mesh.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <thread>

static int bad = 0;
static void check(bool ok, const char *what, double a = NAN, double b = NAN) {
  if (std::isnan(a)) std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  else if (std::isnan(b)) std::printf("%s %s (%.3f)\n", ok ? "ok  " : "BAD ", what, a);
  else std::printf("%s %s (%.3f, %.3f)\n", ok ? "ok  " : "BAD ", what, a, b);
  bad += !ok;
}

/* a pinhole camera like the stereo camera's left view: 640x480, no distortion */
static CameraCalibration camera() {
  CameraCalibration c;
  c.leftIntrinsics[0] = c.leftIntrinsics[1] = 480.0, c.leftIntrinsics[2] = 320.0, c.leftIntrinsics[3] = 240.0;
  c.valid = true;
  return c;
}

/* the canonical points seen from a face turned `yaw` (to the image's right, about y) and `pitch` (down, about x) at z mm */
static facemesh::Points project(double yaw, double pitch, double z, double noise = 0.0, unsigned seed = 1) {
  const cv::Matx33d ry(std::cos(yaw), 0, std::sin(yaw), 0, 1, 0, -std::sin(yaw), 0, std::cos(yaw));
  const cv::Matx33d rx(1, 0, 0, 0, std::cos(pitch), -std::sin(pitch), 0, std::sin(pitch), std::cos(pitch));
  const cv::Matx33d r = ry * rx;
  std::mt19937 rng(seed);
  std::normal_distribution<double> n(0.0, noise > 0.0 ? noise : 1e-9);
  facemesh::Points pts{};
  const CameraCalibration c = camera();
  for (const auto &p : facemesh::posePoints()) {
    const cv::Vec3d q = r * cv::Vec3d(p.x, p.y, p.z) + cv::Vec3d(0, 0, z);
    pts[(size_t)p.index] = {(float)(c.leftIntrinsics[0] * q[0] / q[2] + c.leftIntrinsics[2] + n(rng)),
                            (float)(c.leftIntrinsics[1] * q[1] / q[2] + c.leftIntrinsics[3] + n(rng))};
  }
  return pts;
}

static double angleBetween(const cv::Matx33d &a, const cv::Matx33d &b) {
  const cv::Matx33d d = a.t() * b;
  return std::acos(std::clamp((d(0, 0) + d(1, 1) + d(2, 2) - 1.0) * 0.5, -1.0, 1.0)) * 57.29577951308232;
}

int main(int argc, char **argv) {
  const CameraCalibration cal = camera();
  /* 1. the pose from the canonical points: exact without noise, close with a pixel of it */
  for (double yaw : {-30.0, 0.0, 25.0})
    for (double pitch : {-12.0, 0.0, 8.0}) {
      const double y = yaw / 57.29577951308232, p = pitch / 57.29577951308232;
      const cv::Matx33d ry(std::cos(y), 0, std::sin(y), 0, 1, 0, -std::sin(y), 0, std::cos(y));
      const cv::Matx33d rx(1, 0, 0, 0, std::cos(p), -std::sin(p), 0, std::sin(p), std::cos(p));
      facemesh::Result r;
      cv::Vec3d rv, tv;
      const bool ok = facemesh::solvePose(project(y, p, 720.0), cal, rv, tv, false, r);
      if (!ok || angleBetween(r.rotation, ry * rx) > 0.05 || r.rmsPx > 0.05) {
        check(false, "the pose of a turned face, exact", yaw, pitch);
      }
    }
  check(bad == 0, "the pose of faces turned -30..25° and pitched -12..8°: within 0.05°, error under 0.05 px");
  {
    facemesh::Result r;
    cv::Vec3d rv, tv;
    const bool ok = facemesh::solvePose(project(0.2, -0.15, 720.0, 1.0, 3), cal, rv, tv, false, r);
    check(ok && r.rmsPx < 1.5, "a pixel of noise on each point: the pose stands (fit px)", r.rmsPx);
    const double yaw = std::atan2(r.rotation(0, 2), r.rotation(2, 2)) * 57.29577951308232;
    check(std::fabs(yaw - 0.2 * 57.29577951308232) < 2.0, "and its yaw is within 2° (degrees)", yaw);
  }
  {
    facemesh::Points pts = project(0.0, 0.0, 720.0);
    pts[1] += cv::Point2f(0.0f, 40.0f), pts[4] += cv::Point2f(0.0f, 40.0f), pts[5] += cv::Point2f(0.0f, 40.0f);   /* the nose 40 px off */
    facemesh::Result r;
    cv::Vec3d rv, tv;
    const bool ok = facemesh::solvePose(pts, cal, rv, tv, false, r);
    check(!ok && r.why && std::string(r.why) == "mesh fit error", "points that are not a face: refused for the fit (px)", r.rmsPx);
  }
  {
    facemesh::Result r;
    cv::Vec3d rv, tv;
    check(!facemesh::solvePose(project(0.0, 0.0, 720.0), CameraCalibration{}, rv, tv, false, r) && std::string(r.why) == "no calibration",
          "without a calibration: no pose");
  }

  /* 2. the crops */
  {
    headpose::Landmarks l{{{300, 200}, {340, 210}, {320, 230}, {305, 250}, {335, 255}}};
    const facemesh::Roi r = facemesh::roiFromLandmarks(l);
    check(r.valid && std::fabs(r.angle - std::atan2(10.0, 40.0)) < 1e-4 && std::fabs(r.size - 3.4 * std::hypot(40.0, 10.0)) < 0.01,
          "a crop from YuNet's points: turned like the eye line, 3.4 eye separations (px)", r.size);
    std::swap(l[0], l[1]);
    check(std::fabs(facemesh::roiFromLandmarks(l).angle - r.angle) < 1e-4, "the same with the eyes the other way round");
    const cv::Point2f square[4] = {{0, 0}, {100, 0}, {100, 50}, {0, 50}};
    const facemesh::Roi s = facemesh::roiFromPoints(square, 4, square[0], square[1], 1.5f);
    check(s.valid && std::fabs(s.size - 150.0f) < 1e-3 && std::fabs(s.centre.x - 50.0f) < 1e-3 && std::fabs(s.centre.y - 25.0f) < 1e-3,
          "a crop from points: their middle, 1.5 times their longer side (px)", s.size);
  }

  /* 3. the irises: both a tenth of an eye width below the corners' middle */
  {
    facemesh::Points pts{};
    pts[33] = {100, 100}, pts[133] = {120, 100}, pts[468] = {110, 102};
    pts[362] = {140, 100}, pts[263] = {160, 100}, pts[473] = {151, 102};
    facemesh::Result r;
    facemesh::irises(pts, r);
    check(r.irisValid && std::fabs(r.irisAcross - 0.1) < 1e-6 && std::fabs(r.irisAlong - 0.025) < 1e-6,
          "irises lower and to the right: down + and right +", r.irisAcross, r.irisAlong);
  }

  /* 4. the budget: one frame in N so that a measurement stays within kMostCoreShare of a core */
  check(facemesh::strideFor(3.5, 16.8) == 1, "3.5 ms at 59.5 frames a second: every frame");
  check(facemesh::strideFor(8.0, 16.8) == 2, "8 ms: one in two");
  check(facemesh::strideFor(30.0, 16.8) == 6, "30 ms: one in six");
  check(facemesh::strideFor(0.0, 16.8) == 1 && facemesh::strideFor(5.0, 0.0) == 1, "nothing measured yet: every frame");

  /* 5. the thread with the real model, on pictures without a face */
  if (argc > 1) {
    facemesh::Worker w;
    std::string err;
    if (!w.start(argv[1], cal, &err)) {
      check(false, ("the model loads: " + err).c_str());
    } else {
      cv::Mat noise(480, 640, CV_8UC1);
      cv::randu(noise, 0, 255);
      facemesh::Result r;
      check(w.post(noise.data, 640, 480, 1, 1.0, nullptr), "a frame is taken");
      check(w.take(1, 1.0, 2000.0, r) && !r.valid && r.why && std::string(r.why) == "no face to follow",
            "with no face of its own and no YuNet points: nothing to follow");
      headpose::Landmarks l{{{300, 200}, {340, 200}, {320, 225}, {305, 250}, {335, 250}}};
      check(w.post(noise.data, 640, 480, 2, 1.0167, &l), "a frame with YuNet's points");
      const bool second = w.post(noise.data, 640, 480, 3, 1.0334, &l);
      check(!second, "another frame while the last is measured: skipped");
      check(w.take(2, 1.0334, 2000.0, r) && r.frame == 2 && !r.valid && r.score < facemesh::kMinScore,
            "noise where YuNet said a face was: the mesh does not see one (score)", r.score);
      check(r.cpuMs > 0.0 && r.cpuMs < 200.0, "and it measured its CPU time (ms)", r.cpuMs);
      facemesh::Result stale;
      check(w.take(3, 1.0334 + 0.01, 0.0, stale) && stale.frame == 2, "a skipped frame within kStale: the last measurement stands");
      check(!w.take(9, 1.0334 + 0.2, 0.0, stale), "and none after kStale");
    }
  }
  std::printf("%s\n", bad ? "FAILED" : "all ok");
  return bad != 0;
}
