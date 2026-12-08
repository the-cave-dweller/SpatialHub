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
  auto project = [&](const cv::Vec3d &rotation, const cv::Vec3d &position, double height = headpose::kDefaultHeight) {
    std::vector<cv::Point2d> image;
    cv::projectPoints(headpose::faceModel(height), rotation, position, camera, distortion, image);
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
  for (double height : {42.0, 57.0}) {
    const cv::Vec3d rotationVector(0.10, -0.12, 0.06), position(20, -110, 760);
    cv::Matx33d expected;
    cv::Rodrigues(rotationVector, expected);
    const auto model = headpose::faceModel(height);
    const auto place = [&](int i) {
      return expected * cv::Vec3d(model[i].x, model[i].y, model[i].z) * 1.08 + position;
    };
    const std::array<cv::Vec3d, 4> measured{place(0), place(1), place(3), place(4)};
    const double fitted = headpose::stereoHeight(measured);
    check(std::abs(fitted - height) < 1e-5, "stereo estimates the face proportion regardless of seat height and tilt");
    check(headpose::orientation(project(rotationVector, position, height), calib, rotation, fitted) &&
          cv::norm(rotation - expected) < 1e-4, "the same vertical tilt is recovered with different face proportions");
  }
  const std::array<cv::Vec3d, 4> inconsistent{{{-30, 0, 700}, {30, 0, 700}, {-4, 2, 700}, {4, 2, 700}}};
  check(headpose::stereoHeight(inconsistent) == 0.0, "an implausible mouth measurement leaves the default fit available");

  {   /* (3.0.56) a webcam (one view, a pinhole of 65°, 1280 wide) and a usual face: 62 mm from eyes to mouth corners, the nose 20 mm
         out, 71 cm away and 7 cm to one side, turned 18° down towards the panel's middle. With the model's 45 mm it does not fit
         (the reprojection error is over the limit: on Rodolfo's HP 320 nine poses in ten had no angles); fitted, it does */
    CameraCalibration webcam;
    webcam.valid = true;
    const double f = 640.0 / std::tan(32.5 * CV_PI / 180.0);
    webcam.leftIntrinsics[0] = webcam.leftIntrinsics[1] = f, webcam.leftIntrinsics[2] = 640.0, webcam.leftIntrinsics[3] = 360.0;
    const std::vector<cv::Point3d> face = {{-31.5, 0, 0}, {31.5, 0, 0}, {0, 31, -20}, {-25, 62, -6}, {25, 62, -6}};
    const double down = 18.0 * CV_PI / 180.0;
    const cv::Matx33d tilt(1, 0, 0, 0, std::cos(down), std::sin(down), 0, -std::sin(down), std::cos(down));
    cv::Vec3d tiltVector;
    cv::Rodrigues(tilt, tiltVector);
    std::vector<cv::Point2d> image;
    cv::projectPoints(face, tiltVector, cv::Vec3d(-70, -26, 710), cv::Matx33d(f, 0, 640, 0, f, 360, 0, 0, 1), cv::noArray(), image);
    headpose::Landmarks seen;
    for (int k = 0; k < 5; ++k) seen[k] = image[k];
    cv::Matx33d rotation;
    double rms = -1.0;
    check(!headpose::orientation(seen, webcam, rotation, headpose::kDefaultHeight, &rms) && rms > 4.0,
          "a usual face does not fit the 45 mm model on a webcam");
    bool passes = false;
    const double height = headpose::bestHeight(seen, webcam, rotation, &passes);
    check(passes && height >= 55.0 && height <= 65.0, "the fitted height is near the face's own");
    const double yaw = std::atan2(rotation(0, 2), rotation(2, 2)) * 180.0 / CV_PI;
    check(std::fabs(yaw) < 3.0, "and the head looking ahead has no sideways bias");
  }

  {   /* (3.1.2) the stereo camera (its left view: 474 px of focal length, 640x480) with Rodolfo's face 71 cm away and 12 cm below
         it, as in his probe of 7 Dec. A face that is not the model's (the nose 30 mm out instead of 23) and YuNet's eye points
         2 px above the pupils' centre, turned to the screen's edges and beyond: the earlier gates refused most of these (the
         error limit, and «facing the camera» within 53°), the new ones keep them, and a landmark 57 px off is still refused */
    CameraCalibration stereo;
    stereo.valid = true;
    stereo.leftIntrinsics[0] = 474.3, stereo.leftIntrinsics[1] = 474.4, stereo.leftIntrinsics[2] = 322.2, stereo.leftIntrinsics[3] = 242.1;
    auto face = headpose::faceModel(55.0);
    face[2].z = -30.0;
    int kept = 0, total = 0;
    for (double yawDeg : {-50.0, -35.0, -20.0, 0.0, 20.0, 35.0, 50.0}) {
      const double a = yawDeg * CV_PI / 180.0, up = 9.0 * CV_PI / 180.0;   /* facing the panel, below the camera */
      const cv::Matx33d turn(std::cos(a), 0, std::sin(a), 0, 1, 0, -std::sin(a), 0, std::cos(a));
      const cv::Matx33d tilt(1, 0, 0, 0, std::cos(up), -std::sin(up), 0, std::sin(up), std::cos(up));
      cv::Vec3d r;
      cv::Rodrigues(turn * tilt, r);
      std::vector<cv::Point2d> image;
      cv::projectPoints(std::vector<cv::Point3d>(face.begin(), face.end()), r, cv::Vec3d(-2, 117, 712),
                        cv::Matx33d(474.3, 0, 322.2, 0, 474.4, 242.1, 0, 0, 1), cv::noArray(), image);
      headpose::Landmarks seen;
      for (int k = 0; k < 5; ++k) seen[k] = image[k];
      seen[0].y -= 2.0, seen[1].y -= 2.0;   /* the eye points off the pupils */
      seen[0].x += 1.0, seen[3].y += 1.0;   /* and a pixel of jitter */
      cv::Matx33d rotation;
      kept += headpose::orientation(seen, stereo, rotation, 55.0);
      total++;
      auto wrong = seen;
      wrong[2] += cv::Point2d(45, -35);
      check(!headpose::orientation(wrong, stereo, rotation, 55.0), "the stereo view: a nose landmark 57 px off is refused");
    }
    check(kept == total, "the stereo view: a face that is not the model's keeps its angles from -50° to +50°");
  }

  gaze::HeadDirection direction;
  const gaze::Angles resting{4.0, -6.0, 7.0};
  for (size_t i = 0; i < gaze::HeadDirection::kNeutralSamples; ++i)
    direction.update(i < 8 ? gaze::Angles{30.0, -1.0, 4.0} : resting);
  const auto neutral = direction.update(resting);
  check(neutral.x == 0.0 && neutral.y == 0.0, "a brief look aside at startup does not become the neutral posture");
  const auto left = direction.update({-1.0, -6.0, 7.0});
  const auto right = direction.update({9.0, -6.0, 7.0});
  check(left.x < -0.20 && left.x == -right.x, "the same small turn has equal reach to the left and right");
  const auto up = direction.update({4.0, -9.0, 7.0});
  const auto down = direction.update({4.0, -3.0, 7.0});
  check(up.y < -0.34 && up.x == 0.0, "three degrees up move the vertical axis on its own");
  check(down.y > 0.34 && down.x == 0.0, "three degrees down move the vertical axis on its own");
  check(direction.update({4.0, -7.8, 7.0}).y < -0.12, "a small chin lift is visible above the resting zone");
  check(direction.update({4.0, 8.0, 7.0}).y == 1.0, "larger tilts keep the vertical limit");
  check(direction.update({4.0, -6.0, 14.0}).x > 0.20, "a small sideways lean also moves horizontally");
  const auto jitter = direction.update({4.7, -5.5, 7.0});
  check(jitter.x == 0.0 && jitter.y == 0.0, "subdegree jitter stays within the neutral zone");
  return errors != 0;
}
