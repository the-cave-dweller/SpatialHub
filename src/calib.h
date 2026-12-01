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

/* ~/.config/spatialhub/calib: where `ctl calib` leaves what it reads from the board, and the first place looked in. */
std::string ownCalibDir();

/* The folders where this installation's own data can be, best first. The camera's calibration and the panel's correction
   maps are from the factory PER UNIT, so the user's folders come before the default ones. */
std::vector<std::string> unitCalibDirs();

/* The folders of what comes with the program, for whoever has not read their own: the calibration of the unit it is made
   with (Rodolfo: «pon mis valores de calibracion como la default, es incomodo pedir a gente que calibre si no saben»). Beside
   the program or installed with it, never the current folder. ODYSSEYVK_DEFAULT_CALIB=DIR (workshop): that one only. */
std::vector<std::string> defaultCalibDirs();
bool isDefaultCalib(const std::string &dir);

/* All of them in order: DIR if it is given, the installation's own, the default ones. */
std::vector<std::string> calibDirs(const std::string &dir = {});

/* Loads SR+CALCAM.bin and SR+CALET.bin, both from the same folder: the first of calibDirs(DIR) that has the two. Half of
   one unit and half of another, or one without the other (the camera would count as being in the middle of the panel), is
   worse than no tracking. Without the pair it returns false and leaves in `err` the notice for the user. */
bool loadFactoryCalib(const std::string &dir, CameraCalibration *cam, TrackerTransform *track,
                      std::string *err);

/* The folder loadFactoryCalib would take the pair from. Empty if none has it. */
std::string cameraCalibDir(const std::string &dir = {});

/* Whether the calibration in DIR was read from the board that is connected: its chip.bin, which is what the board answered
   to SR+CHIP, against what it answers now. 1 = yes, 0 = it is another board's, -1 = not known (one of the two is missing). */
int calibOfThisBoard(const std::string &dir, const std::vector<uint8_t> &chip);

#endif
