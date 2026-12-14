#include "calib.h"
#include "idioma.h"
#include "util.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include "plataforma.h"
#else
#include <unistd.h>
#endif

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

std::vector<std::string> defaultCalibDirs() {
  if (const char *only = entornoOdyssey("ODYSSEYVK_DEFAULT_CALIB"); only && *only) return {only};
  std::vector<std::string> dirs;
#ifdef _WIN32
  std::string exe = plat::rutaEjecutable();   /* Windows: the folders beside the program */
  for (char &c : exe)
    if (c == '\\') c = '/';
  if (!exe.empty()) {
#else
  char buf[4096];
  const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
  if (n > 0) {
    const std::string exe(buf, (size_t)n);
#endif
    const std::string folder = exe.substr(0, exe.rfind('/'));
    for (const char *d : {"/../share/odysseyvk/calib", "/calib", "/../calib"}) dirs.push_back(folder + d);
  }
  dirs.push_back("/usr/share/odysseyvk/calib");
  dirs.push_back("/usr/local/share/odysseyvk/calib");
  return dirs;
}

bool isDefaultCalib(const std::string &dir) {
  for (const std::string &d : defaultCalibDirs())
    if (d == dir) return true;
  return false;
}

std::vector<std::string> calibDirs(const std::string &dir) {
  std::vector<std::string> dirs;
  if (!dir.empty()) dirs.push_back(dir);
  for (const std::string &d : unitCalibDirs()) dirs.push_back(d);
  for (const std::string &d : defaultCalibDirs()) dirs.push_back(d);
  return dirs;
}

bool loadFactoryCalib(const std::string &dir, CameraCalibration *cam, TrackerTransform *track,
                      std::string *err) {
  if (err) err->clear();
  const std::vector<std::string> dirs = calibDirs(dir);
  static bool said = false;   /* the log says it once */
  for (const std::string &d : dirs) {
    if (!loadPair(d, cam, track)) continue;
    if (!said && isDefaultCalib(d))
      std::fprintf(stderr, "[calib] the camera's default calibration, %s (another unit's): `spatialhub ctl calib` reads this "
                           "monitor's own\n", d.c_str());
    said = true;
    return true;
  }
  *cam = CameraCalibration{};
  *track = TrackerTransform{};
  if (err) *err = idioma::tr("falta la calibración de la cámara: léela una vez con «spatialhub ctl calib»");
  /* the notice ends up in the panel and the pill; where it was looked for goes to the log */
  if (!said) {
    said = true;
    std::string where;
    for (const std::string &d : dirs) {
      if (!where.empty()) where += ", ";
      where += d;
      if (fileExists(d + "/SR+CALCAM.bin") || fileExists(d + "/SR+CALET.bin")) where += " (incomplete)";
    }
    std::fprintf(stderr, "[calib] no SR+CALCAM.bin and SR+CALET.bin in: %s\n", where.c_str());
  }
  return false;
}

std::string cameraCalibDir(const std::string &dir) {
  CameraCalibration cam;
  TrackerTransform track;
  for (const std::string &d : calibDirs(dir))
    if (loadPair(d, &cam, &track)) return d;
  return {};
}

int calibOfThisBoard(const std::string &dir, const std::vector<uint8_t> &chip) {
  std::vector<uint8_t> saved;
  if (chip.empty() || !readBinaryFile(dir + "/chip.bin", saved) || saved.empty()) return -1;
  return saved == chip ? 1 : 0;
}
