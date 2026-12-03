/* Gaze detection and calibration with synthetic grayscale eyes.
   scratch=$(mktemp -d)
   env -i PATH=/usr/bin:/bin HOME="$scratch" TMPDIR="$scratch" \
     g++ -std=c++17 -O1 -Isrc tools/prueba_gaze.cpp -o "$scratch/prueba_gaze"
   env -i PATH=/usr/bin:/bin HOME="$scratch" TMPDIR="$scratch" "$scratch/prueba_gaze"
*/
#include "gaze.h"

#include <vector>

namespace {
using gaze::Point;

constexpr int kWidth = 176, kHeight = 120;
constexpr double kSeparation = 64.0;
constexpr Point kLeft{44, 44}, kRight{108, 44}, kNose{76, 64};
int failures = 0;

void check(bool ok, const char *label) {
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", label);
  failures += !ok;
}

bool near(Point actual, Point expected) {
  return std::abs(actual.x - expected.x) < 1e-8 && std::abs(actual.y - expected.y) < 1e-8;
}

void darken(std::vector<uint8_t> &gray, Point at, int rx, int ry, bool round, uint8_t shade) {
  const int cx = static_cast<int>(at.x), cy = static_cast<int>(at.y);
  for (int y = -ry; y <= ry; ++y)
    for (int x = -rx; x <= rx; ++x)
      if (!round || x * x + y * y <= rx * rx)
        gray[(cy + y) * kWidth + (cx + x)] = shade;
}

enum class Eye { Pupil, Closed, Flat };

bool measure(Point shift, Point translation, Point &relative, Eye rightEye = Eye::Pupil, uint8_t shade = 25) {
  std::vector<uint8_t> gray(kWidth * kHeight, 195);
  const Point left = kLeft + translation, right = kRight + translation;
  darken(gray, left + shift, 3, 3, true, shade);
  if (rightEye == Eye::Pupil) darken(gray, right + shift, 3, 3, true, shade);
  if (rightEye == Eye::Closed) darken(gray, right, 7, 0, false, shade);
  return gaze::relativePupils(gray.data(), kWidth, kHeight, left, right, kNose + translation, relative);
}
}

int main() {
  Point neutral;
  const bool hasNeutral = measure({}, {}, neutral);
  check(hasNeutral && near(neutral, {0.0, (kLeft.y - kNose.y) / kSeparation}),
        "centered pupils give the expected normalized pupil-to-nose offset");
  const struct {
    Point shift;
    const char *label;
  } moves[] = {{{-4, 0}, "pupils move left under fixed landmarks"},
               {{4, 0}, "pupils move right under fixed landmarks"},
               {{0, -3}, "pupils move up under fixed landmarks"},
               {{0, 3}, "pupils move down under fixed landmarks"}};
  for (const auto &move : moves) {
    Point relative;
    check(hasNeutral && measure(move.shift, {}, relative) &&
              near(relative - neutral, move.shift * (1.0 / kSeparation)),
          move.label);
  }

  Point atOrigin, translated;
  const Point diagonal{4, -3};
  check(measure(diagonal, {}, atOrigin) && measure(diagonal, {17, 13}, translated) && near(atOrigin, translated),
        "translating both eyes and the nose preserves the nonzero gaze offset");
  Point rejected;
  check(!measure({}, {}, rejected, Eye::Closed), "a closed eye with a dark horizontal lid rejects the gaze");
  check(!measure({}, {}, rejected, Eye::Flat), "a flat eye crop rejects the gaze");
  Point lowContrast;
  check(measure(diagonal, {}, lowContrast, Eye::Pupil, 185) && near(atOrigin, lowContrast),
        "low-contrast pupils retain the same direction");
  check(!measure({}, {}, rejected, Eye::Pupil, 190), "contrast below the noise floor rejects the gaze");

  const Point center{0.04, -0.30}, horizontal{0.08, 0.02}, vertical{-0.03, 0.07};
  const std::string valid = " 0.04 -0.30 -0.04 -0.32 0.12 -0.28 0.07 -0.37 0.01 -0.23 \n";
  gaze::Calibration calibration;
  check(calibration.read(valid), "parse five calibration landmarks with surrounding whitespace");
  check(near(calibration.direction(center), {}), "calibration maps center to neutral");
  check(near(calibration.direction(center - horizontal), {-1, 0}), "calibrated left maps to (-1, 0)");
  check(near(calibration.direction(center + horizontal), {1, 0}), "calibrated right maps to (1, 0)");
  check(near(calibration.direction(center - vertical), {0, -1}), "calibrated up maps to (0, -1)");
  check(near(calibration.direction(center + vertical), {0, 1}), "calibrated down maps to (0, 1)");
  check(near(calibration.direction(center + horizontal * 0.12 - vertical * 0.14), {}),
        "both axes have a neutral dead zone");
  check(near(calibration.direction(center + horizontal * 0.575 - vertical * 0.575), {0.5, -0.5}),
        "diagonal motion is softened independently on coupled calibration axes");
  check(near(calibration.direction(center - horizontal * 1.5 + vertical * 2.0), {-1, 1}),
        "out-of-range diagonal motion is clamped to the signed limits");

  const struct {
    const char *text;
    const char *label;
  } badCalibrations[] = {
      {"", "empty calibration clears a previously valid mapping"},
      {"0 0 -0.1 0 0.1 0 -0.2 0 0.2 0", "parallel axes are rejected and clear the mapping"},
      {"0 0 -0.001 0 0.001 0 0 -0.1 0 0.1", "an undersized axis is rejected and clears the mapping"},
      {"0 0 -0.1 0 0.1 0 0 -0.1", "truncated calibration is rejected and clears the mapping"},
      {"0 0 -0.1 0 0.1 0 0 -0.1 0 0.1 garbage", "trailing garbage is rejected and clears the mapping"},
      {"nan 0 -0.1 0 0.1 0 0 -0.1 0 0.1", "a non-finite point is rejected and clears the mapping"},
  };
  for (const auto &bad : badCalibrations)
    check(calibration.read(valid) && !calibration.read(bad.text) &&
              near(calibration.direction(center + horizontal), {}),
          bad.label);

  std::puts(failures ? "FAILED" : "all ok");
  return failures != 0;
}
