#pragma once

#include "calib.h"

#include <opencv2/calib3d.hpp>
#include <opencv2/core.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace headpose {

using Landmarks = std::array<cv::Point2d, 5>;
constexpr double kEyeSeparation = 63.0, kDefaultHeight = 45.0;

// The eye line, nose tip, and mouth corners form a nonplanar face model.
inline std::array<cv::Point3d, 5> faceModel(double height = kDefaultHeight) {
  return {{{-kEyeSeparation * 0.5, 0.0, 0.0}, {kEyeSeparation * 0.5, 0.0, 0.0},
           {0.0, height * (23.0 / kDefaultHeight), -23.0},
           {-24.0, height, -6.0}, {24.0, height, -6.0}}};
}

// Scale the model using the eye-to-mouth distance relative to the eye line.
// This ratio is invariant under translation and rotation in 3D.
inline double stereoHeight(const std::array<cv::Vec3d, 4> &points) {
  const cv::Vec3d eyes = points[1] - points[0], mouth = points[3] - points[2];
  const double width = cv::norm(eyes), mouthWidth = cv::norm(mouth);
  if (!(width >= 43.0 && width <= 88.0 && mouthWidth / width >= 0.47 && mouthWidth / width <= 1.04)) return 0.0;
  const cv::Vec3d down = (points[2] + points[3] - points[0] - points[1]) * 0.5;
  const cv::Vec3d across = eyes / width;
  const double distance = cv::norm(down - across * down.dot(across)) * kEyeSeparation / width;
  const double height = std::sqrt(std::max(0.0, distance * distance - 36.0));
  return height >= 37.0 && height <= 65.0 ? height : 0.0;
}

// `rms` (if given): the fit's reprojection error in pixels, set once the pose is solved, also when it is then refused for it
// (-1 when it never got that far). The webcam path picks the face height with the smallest one (track.cpp, processMono).
/* (3.1.2) what refused a pose, for the log and `spatialhub headrecord` (nullptr when it passed) */
inline const char *&refusal() {
  static thread_local const char *why = nullptr;
  return why;
}

/* (3.1.2) the gates, measured on the stereo camera's geometry (its factory calibration, a face 71 cm away and 12 cm below the
   camera, tools/prueba_head_pose.cpp) with YuNet's jitter (1.5 px) and a face that is not the model's (the nose 30 mm out
   instead of 23, the eye points 2 px off when the eyes look up or down). Rodolfo's probe of 7 Dec (stereo camera, 59.5 fps):
   valid only near frontal poses, 108 samples of 269 without angles, one valid sample in four seconds looking at the top edge
   and two at each side. With the earlier gates the simulated face kept its angles 85–92 % of the time looking ahead and
   4–18 % turned 50°; the error limit of max(2.3, 6.5 % of the eye separation) was a single pixel above what YuNet's own
   jitter gives on a 42 px face, and «facing the camera» (the face's axis within 53° of the camera's) cut a 30° turn to the
   right with the face model's own +19° of bias. Now the error may be 7.5 % of the eye separation (3.2 px on that face; a
   landmark in the wrong place is 20 px and more off; at 8 % a webcam's face on the default 45 mm model, its angles tens of
   degrees off, would pass) and the face may be turned up to 70° from the camera. Simulated (YuNet's jitter 1.5 px, that face
   not the model's): 96–99 % of the poses keep their angles from -50° to +50°, 4–18 % at ±50° before */
constexpr double kMaxRmsShare = 0.075, kMinRmsPx = 3.0, kMinFacing = 0.34;

inline bool orientation(Landmarks observed, const CameraCalibration &calib, cv::Matx33d &rotation,
                        double height = kDefaultHeight, double *rms = nullptr) {
  if (rms) *rms = -1.0;
  refusal() = "no calibration";
  if (!calib.valid || calib.leftIntrinsics[0] <= 0.0 || calib.leftIntrinsics[1] <= 0.0) return false;
  refusal() = "landmarks not finite";
  for (const cv::Point2d &p : observed)
    if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
  if (observed[0].x > observed[1].x) std::swap(observed[0], observed[1]);
  if (observed[3].x > observed[4].x) std::swap(observed[3], observed[4]);
  const double separation = cv::norm(observed[1] - observed[0]);
  const cv::Point2d middle = (observed[0] + observed[1]) * 0.5;
  const double faceHeight = cv::norm((observed[3] + observed[4]) * 0.5 - middle);
  /* (3.1.2) a face turned 55° shows its eyes at 0.57 of their frontal separation while its height stays: the upper bound allows
     that turn (before, about 45°, and a turn to the screen's edge with the model's bias went past it) */
  refusal() = "face proportions";
  if (separation < 18.0 || faceHeight < separation * 0.34 ||
      faceHeight > separation * std::max(1.35, 1.6 * height / kEyeSeparation) / 0.57) return false;

  const auto &k = calib.leftIntrinsics;
  const cv::Matx33d camera(k[0], 0, k[2], 0, k[1], k[3], 0, 0, 1);
  cv::Vec<double, 8> distortion;
  std::copy_n(calib.leftDistortion, 8, distortion.val);
  const std::vector<cv::Point2d> image(observed.begin(), observed.end());
  const auto model = faceModel(height);
  cv::Vec3d rotationVector, translation;
  try {
    refusal() = "no solution";
    if (!cv::solvePnP(model, image, camera, distortion, rotationVector, translation,
                      false, cv::SOLVEPNP_SQPNP) || !(translation[2] > 180.0 && translation[2] < 1800.0))
      return false;
    cv::Matx33d solved;
    cv::Rodrigues(rotationVector, solved);
    std::vector<cv::Point2d> projected;
    cv::projectPoints(model, rotationVector, translation, camera, distortion, projected);
    if (projected.size() != image.size()) return false;
    double error = 0.0;
    for (size_t i = 0; i < projected.size(); ++i)
      error += (image[i] - projected[i]).dot(image[i] - projected[i]);
    if (rms) *rms = std::sqrt(error / image.size());
    refusal() = "turned away";
    if (!(solved(2, 2) > kMinFacing)) return false;
    refusal() = "fit error";
    if (!(std::sqrt(error / image.size()) <= std::max(kMinRmsPx, separation * kMaxRmsShare))) return false;
    rotation = solved;
    refusal() = nullptr;
    return true;
  } catch (const cv::Exception &) {
    refusal() = "OpenCV";
    return false;
  }
}

// (3.0.56) a single view cannot measure the face's height (eyes to mouth) as the stereo path does: the height whose model fits
// these landmarks best, from 40 to 70 mm. Returns it (0 when no height fits at all) and whether that fit passes `orientation`
inline double bestHeight(const Landmarks &observed, const CameraCalibration &calib, cv::Matx33d &rotation, bool *passes) {
  double bestRms = -1.0, best = 0.0;
  *passes = false;
  for (double height = 40.0; height <= 70.01; height += 2.5) {
    double rms = -1.0;
    cv::Matx33d r;
    const bool ok = orientation(observed, calib, r, height, &rms);
    if (rms >= 0.0 && (bestRms < 0.0 || rms < bestRms)) bestRms = rms, best = height, *passes = ok, rotation = r;
  }
  return best;
}

}  // namespace headpose
