/* calib.h — factory calibration of the monitor's 3D subsystem.
   The lens board (SR Lens Switch Board) stores two blobs readable through the SR+ protocol: SR+CALCAM with the stereo
   calibration of the IR camera and SR+CALET with the transform between the camera and the centre of the panel.
   The numbers are little-endian doubles, with a {size, version} header. */
#ifndef ODYSSEY_CALIB_H
#define ODYSSEY_CALIB_H

#include <cstdint>
#include <string>
#include <vector>

/* SR+CALCAM: 248 bytes. Intrinsics fx, fy, cx, cy per view; eight-term distortion; rotation vector and translation of
   the right camera. */
struct CameraCalibration {
  double leftIntrinsics[4]{};
  double rightIntrinsics[4]{};
  double leftDistortion[8]{};
  double rightDistortion[8]{};
  double rotationVector[3]{};
  double translation[3]{};
  bool valid = false;

  bool fromBlob(const std::vector<uint8_t> &blob);
};

/* SR+CALET: 56 bytes. Offset in cm and rotation in degrees of the camera with respect to the panel's coordinate system
   (the one the weave uses). */
struct TrackerTransform {
  double translationCentimetres[3]{};
  double rotationDegrees[3]{};
  bool valid = false;

  bool fromBlob(const std::vector<uint8_t> &blob);
};

/* Loads SR+CALCAM.bin and SR+CALET.bin from DIR. Skips whatever is missing. */
bool loadFactoryCalib(const std::string &dir, CameraCalibration *cam, TrackerTransform *track,
                      std::string *err);

/* Path of the calibration folder (looks in the executable's tree and in /usr/share/odysseyvk/calib). Empty if there is
   nothing. */
std::string defaultCalibDir();

#endif
