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

inline bool orientation(Landmarks observed, const CameraCalibration &calib, cv::Matx33d &rotation,
                        double height = kDefaultHeight) {
  if (!calib.valid || calib.leftIntrinsics[0] <= 0.0 || calib.leftIntrinsics[1] <= 0.0) return false;
  for (const cv::Point2d &p : observed)
    if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
  if (observed[0].x > observed[1].x) std::swap(observed[0], observed[1]);
  if (observed[3].x > observed[4].x) std::swap(observed[3], observed[4]);
  const double separation = cv::norm(observed[1] - observed[0]);
  const cv::Point2d middle = (observed[0] + observed[1]) * 0.5;
  const double faceHeight = cv::norm((observed[3] + observed[4]) * 0.5 - middle);
  if (separation < 18.0 || faceHeight < separation * 0.34 ||
      faceHeight > separation * std::max(1.35, 1.6 * height / kEyeSeparation)) return false;

  const auto &k = calib.leftIntrinsics;
  const cv::Matx33d camera(k[0], 0, k[2], 0, k[1], k[3], 0, 0, 1);
  cv::Vec<double, 8> distortion;
  std::copy_n(calib.leftDistortion, 8, distortion.val);
  const std::vector<cv::Point2d> image(observed.begin(), observed.end());
  const auto model = faceModel(height);
  cv::Vec3d rotationVector, translation;
  try {
    if (!cv::solvePnP(model, image, camera, distortion, rotationVector, translation,
                      false, cv::SOLVEPNP_SQPNP) || !(translation[2] > 180.0 && translation[2] < 1800.0))
      return false;
    cv::Matx33d solved;
    cv::Rodrigues(rotationVector, solved);
    if (!(solved(2, 2) > 0.60)) return false;
    std::vector<cv::Point2d> projected;
    cv::projectPoints(model, rotationVector, translation, camera, distortion, projected);
    if (projected.size() != image.size()) return false;
    double error = 0.0;
    for (size_t i = 0; i < projected.size(); ++i)
      error += (image[i] - projected[i]).dot(image[i] - projected[i]);
    if (!(std::sqrt(error / image.size()) <= std::max(2.3, separation * 0.065))) return false;
    rotation = solved;
    return true;
  } catch (const cv::Exception &) {
    return false;
  }
}

}  // namespace headpose
