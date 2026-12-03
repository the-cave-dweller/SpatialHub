/* Run without a camera using the OpenCV pkg-config package for this distro:
   mkdir -p /tmp/odyssey-head-pose-test
   env -i HOME=/tmp/odyssey-head-pose-test PATH=/usr/bin:/bin sh -c '
       c++ -std=c++17 -Isrc tools/prueba_head_pose.cpp $(pkg-config --cflags --libs opencv5) -o "$HOME/check"
       "$HOME/check"
   '
*/
#include "gaze.h"
#include "head_pose.h"

#include <cstdio>

int main() {
  int errors = 0;
  auto check = [&](bool pass, const char *label) {
    std::printf("%s  %s\n", pass ? "ok  " : "FAIL", label);
    errors += !pass;
  };
  CameraCalibration calib;
  calib.valid = true;
  calib.leftIntrinsics[0] = 575.0;
  calib.leftIntrinsics[1] = 570.0;
  calib.leftIntrinsics[2] = 320.0;
  calib.leftIntrinsics[3] = 240.0;
  calib.leftDistortion[0] = -0.09;
  calib.leftDistortion[1] = 0.02;
  const cv::Matx33d camera(575, 0, 320, 0, 570, 240, 0, 0, 1);
  const cv::Vec<double, 8> distortion(-0.09, 0.02, 0, 0, 0, 0, 0, 0);
  auto project = [&](const cv::Vec3d &rotation, const cv::Vec3d &position) {
    std::vector<cv::Point2d> image;
    cv::projectPoints(headpose::faceModel(), rotation, position, camera, distortion, image);
    headpose::Landmarks points{};
    std::copy(image.begin(), image.end(), points.begin());
    return points;
  };
  auto solve = [&](const cv::Vec3d &rotation, const cv::Vec3d &position) {
    cv::Matx33d actual, expected;
    cv::Rodrigues(rotation, expected);
    return headpose::orientation(project(rotation, position), calib, actual) && cv::norm(actual - expected) < 1e-4;
  };
  check(solve({0, 0, 0}, {0, 0, 690}), "straight head points forward");
  check(solve({0, 0, 0}, {-95, 60, 740}), "translation alone leaves the orientation unchanged");
  check(solve({0.11, -0.14, 0.08}, {0, 0, 690}), "small yaw, pitch and roll are recovered at the same position");
  check(solve({0.11, -0.14, 0.08}, {85, -70, 640}), "the same angles hold after translating the face");
  auto displaced = project({0.10, 0, 0}, {0, 0, 690});
  displaced[2] += cv::Point2d(45, -35);
  cv::Matx33d rotation;
  check(!headpose::orientation(displaced, calib, rotation), "an inconsistent landmark is rejected");

  gaze::HeadDirection direction;
  const gaze::Angles resting{4.0, -6.0, 7.0};
  for (int i = 0; i < 8; ++i) direction.update(resting);
  const auto neutral = direction.update(resting);
  check(neutral.x == 0.0 && neutral.y == 0.0, "the user's natural tilt is neutral");
  check(direction.update({9.0, -6.0, 7.0}).x > 0.20, "a small turn moves horizontally without a position input");
  const auto up = direction.update({4.0, -9.0, 7.0});
  const auto down = direction.update({4.0, -3.0, 7.0});
  check(up.y < -0.34 && up.x == 0.0, "three degrees up move the vertical axis on its own");
  check(down.y > 0.34 && down.x == 0.0, "three degrees down move the vertical axis on its own");
  check(direction.update({4.0, 8.0, 7.0}).y == 1.0, "larger tilts keep the vertical limit");
  check(direction.update({4.0, -6.0, 14.0}).x > 0.20, "a small sideways lean also moves horizontally");
  const auto jitter = direction.update({4.7, -5.5, 7.0});
  check(jitter.x == 0.0 && jitter.y == 0.0, "subdegree jitter stays within the neutral zone");
  return errors != 0;
}
