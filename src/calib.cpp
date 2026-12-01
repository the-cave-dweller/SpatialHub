#include "calib.h"
#include "idioma.h"
#include "util.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static uint32_t leWord(const std::vector<uint8_t> &b, size_t off) {
  return (uint32_t)b[off] | ((uint32_t)b[off + 1] << 8) | ((uint32_t)b[off + 2] << 16) |
         ((uint32_t)b[off + 3] << 24);
}

static double leDouble(const std::vector<uint8_t> &b, size_t off) {
  uint64_t bits = 0;
  for (int i = 7; i >= 0; i--) bits = (bits << 8) | b[off + (size_t)i];
  double v = 0;
  std::memcpy(&v, &bits, sizeof v);
  return v;
}

static void readDoubles(const std::vector<uint8_t> &b, size_t off, size_t count, double *dst) {
  for (size_t i = 0; i < count; i++) dst[i] = leDouble(b, off + i * 8);
}

static bool allFinite(const double *v, size_t count) {
  for (size_t i = 0; i < count; i++)
    if (!std::isfinite(v[i])) return false;
  return true;
}

bool CameraCalibration::fromBlob(const std::vector<uint8_t> &blob) {
  valid = false;
  if (blob.size() < 248) return false;
  if (leWord(blob, 0) != 248 || leWord(blob, 4) != 1) return false;
  readDoubles(blob, 8, 4, leftIntrinsics);
  readDoubles(blob, 40, 4, rightIntrinsics);
  readDoubles(blob, 72, 8, leftDistortion);
  readDoubles(blob, 136, 8, rightDistortion);
  readDoubles(blob, 200, 3, rotationVector);
  readDoubles(blob, 224, 3, translation);
  valid = allFinite(leftIntrinsics, 4) && allFinite(rightIntrinsics, 4) &&
          allFinite(leftDistortion, 8) && allFinite(rightDistortion, 8) &&
          allFinite(rotationVector, 3) && allFinite(translation, 3);
  return valid;
}

bool TrackerTransform::fromBlob(const std::vector<uint8_t> &blob) {
  valid = false;
  if (blob.size() < 56) return false;
  if (leWord(blob, 0) != 56 || leWord(blob, 4) != 1) return false;
  readDoubles(blob, 8, 3, translationCentimetres);
  readDoubles(blob, 32, 3, rotationDegrees);
  valid = allFinite(translationCentimetres, 3) && allFinite(rotationDegrees, 3);
  return valid;
}

std::string ownCalibDir() { return rutaConfigOdyssey("calib"); }

std::vector<std::string> unitCalibDirs() {
  std::vector<std::string> dirs{ownCalibDir()};
  if (const char *h = std::getenv("HOME"); h && *h) {
    dirs.push_back(std::string(h) + "/.config/odyssey3d/calib");
    /* `ctl calib` used to write in ./calib and the service, whose current folder is the home, read it from there */
    dirs.push_back(std::string(h) + "/calib");
  }
  return dirs;
}

static bool loadPair(const std::string &dir, CameraCalibration *cam, TrackerTransform *track) {
  std::vector<uint8_t> camBlob, trackBlob;
  return readBinaryFile(dir + "/SR+CALCAM.bin", camBlob) && cam->fromBlob(camBlob) &&
         readBinaryFile(dir + "/SR+CALET.bin", trackBlob) && track->fromBlob(trackBlob);
}

static std::vector<std::string> cameraDirs(const std::string &dir) {
  std::vector<std::string> dirs;
  if (!dir.empty()) dirs.push_back(dir);
  for (const std::string &d : unitCalibDirs()) dirs.push_back(d);
  return dirs;
}

bool loadFactoryCalib(const std::string &dir, CameraCalibration *cam, TrackerTransform *track,
                      std::string *err) {
  if (err) err->clear();
  const std::vector<std::string> dirs = cameraDirs(dir);
  for (const std::string &d : dirs)
    if (loadPair(d, cam, track)) return true;
  *cam = CameraCalibration{};
  *track = TrackerTransform{};
  if (err) *err = idioma::tr("falta la calibración de la cámara: léela una vez con «odysseyvk ctl calib»");
  /* the notice ends up in the panel and the pill; where it was looked for goes to the log, once */
  static bool said = false;
  if (!said) {
    said = true;
    std::string where;
    for (const std::string &d : dirs) {
      if (!where.empty()) where += ", ";
      where += d;
      if (fileExists(d + "/SR+CALCAM.bin") || fileExists(d + "/SR+CALET.bin")) where += " (incomplete)";
    }
    std::fprintf(stderr, "[calib] no SR+CALCAM.bin and SR+CALET.bin of this board in: %s\n", where.c_str());
  }
  return false;
}

std::string cameraCalibDir(const std::string &dir) {
  CameraCalibration cam;
  TrackerTransform track;
  for (const std::string &d : cameraDirs(dir))
    if (loadPair(d, &cam, &track)) return d;
  return {};
}

int calibOfThisBoard(const std::string &dir, const std::string &boardSerial) {
  std::string chip;
  if (boardSerial.empty() || !readSmallFile(dir + "/chip.bin", chip)) return -1;
  return strLower(strTrim(chip)) == strLower(boardSerial) ? 1 : 0;
}
