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

// The eye line, nose tip, and mouth corners form a nonplanar face model.
// The resting orientation is measured for each viewer to remove the model's bias.
inline const std::vector<cv::Point3d> &faceModel() {
  static const std::vector<cv::Point3d> model{
      {-31.5, 0.0, 0.0}, {31.5, 0.0, 0.0}, {0.0, 23.0, -23.0},
      {-24.0, 45.0, -6.0}, {24.0, 45.0, -6.0}};
  return model;
}

inline bool orientation(Landmarks observed, const CameraCalibration &calib, cv::Matx33d &rotation) {
  if (!calib.valid || calib.leftIntrinsics[0] <= 0.0 || calib.leftIntrinsics[1] <= 0.0) return false;
  for (const cv::Point2d &p : observed)
    if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
  if (observed[0].x > observed[1].x) std::swap(observed[0], observed[1]);
  if (observed[3].x > observed[4].x) std::swap(observed[3], observed[4]);
  const double separation = cv::norm(observed[1] - observed[0]);
  const cv::Point2d middle = (observed[0] + observed[1]) * 0.5;
  const double faceHeight = cv::norm((observed[3] + observed[4]) * 0.5 - middle);
  if (separation < 18.0 || faceHeight < separation * 0.34 || faceHeight > separation * 1.35) return false;

  const auto &k = calib.leftIntrinsics;
  const cv::Matx33d camera(k[0], 0, k[2], 0, k[1], k[3], 0, 0, 1);
  cv::Vec<double, 8> distortion;
  std::copy_n(calib.leftDistortion, 8, distortion.val);
  const std::vector<cv::Point2d> image(observed.begin(), observed.end());
  cv::Vec3d rotationVector, translation;
  try {
    if (!cv::solvePnP(faceModel(), image, camera, distortion, rotationVector, translation,
                      false, cv::SOLVEPNP_SQPNP) || !(translation[2] > 180.0 && translation[2] < 1800.0))
      return false;
    cv::Matx33d solved;
    cv::Rodrigues(rotationVector, solved);
    if (!(solved(2, 2) > 0.60)) return false;
    std::vector<cv::Point2d> projected;
    cv::projectPoints(faceModel(), rotationVector, translation, camera, distortion, projected);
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
