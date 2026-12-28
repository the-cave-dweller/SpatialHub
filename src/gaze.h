#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "head_rest.h"

// Relative pupil displacement and screen direction. Neither is used as a lens position.
namespace gaze {

struct Point {
  double x = 0.0, y = 0.0;
  Point operator+(Point b) const { return {x + b.x, y + b.y}; }
  Point operator-(Point b) const { return {x - b.x, y - b.y}; }
  Point operator*(double s) const { return {x * s, y * s}; }
};

inline double dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }

struct Angles {
  double yaw = 0.0, pitch = 0.0, roll = 0.0;
};

// A brief series of camera samples establishes the user's resting orientation.
// Angles are in degrees. Position is deliberately absent from this calculation.
// With a time, the resting orientation then keeps following the head by itself (head_rest.h).
struct HeadDirection {
  static constexpr size_t kNeutralSamples = 31;
  Angles center;
  std::array<Angles, kNeutralSamples> resting{};
  size_t samples = 0;
  headrest::Rest rest;

  bool ready() const { return samples == resting.size(); }

  // `now` in seconds on a steady clock; negative keeps the first resting orientation as it is.
  Point update(Angles measured, double now = -1.0) {
    if (ready() && now >= 0.0) {
      if (!rest.started()) rest.start({center.yaw, center.pitch, center.roll}, now);
      const headrest::Pose r = rest.step({measured.yaw, measured.pitch, measured.roll}, now);
      center = {r.yaw, r.pitch, r.roll};
    }
    if (!ready()) {
      resting[samples++] = measured;
      if (ready()) {
        const auto median = [&](double Angles::*axis) {
          std::array<double, kNeutralSamples> values;
          for (size_t i = 0; i < values.size(); ++i) values[i] = resting[i].*axis;
          auto middle = values.begin() + values.size() / 2;
          std::nth_element(values.begin(), middle, values.end());
          return *middle;
        };
        center = {median(&Angles::yaw), median(&Angles::pitch), median(&Angles::roll)};
      }
      return {};
    }
    const auto soften = [](double angle, double limit) {
      const double u = std::clamp((std::abs(angle) - 1.0) / limit, 0.0, 1.0);
      return std::copysign(u * u * (3.0 - 2.0 * u), angle);
    };
    // A small chin tilt should register before the viewer has to lift or lower their head.
    return {soften(measured.yaw - center.yaw + 0.7 * (measured.roll - center.roll), 11.0),
            soften(measured.pitch - center.pitch, 3.5)};
  }
};

// A dark, roughly round pupil has contrast in both axes. Subtract each row and
// column's background so a dark lid, eyebrow, or shadow cannot vote by itself.
inline bool pupil(const uint8_t *gray, int width, int height, Point eye, double separation, Point &center) {
  const int rx = std::clamp((int)std::lround(separation * 0.17), 4, 18);
  const int ry = std::clamp((int)std::lround(separation * 0.105), 3, 12);
  const int cx = (int)std::lround(eye.x), cy = (int)std::lround(eye.y);
  if (cx < rx || cy < ry || cx + rx >= width || cy + ry >= height) return false;
  const int columns = 2 * rx + 1, rows = 2 * ry + 1;
  std::array<double, 37> rowBackground{}, columnBackground{};
  auto at = [&](int x, int y) { return static_cast<double>(gray[(cy - ry + y) * width + cx - rx + x]); };
  for (int y = 0; y < rows; ++y)
    rowBackground[y] = (at(0, y) + at(columns - 1, y)) * 0.5;
  for (int x = 0; x < columns; ++x)
    columnBackground[x] = (at(x, 0) + at(x, rows - 1)) * 0.5;
  double peak = 0.0, darkest = 255.0, lightest = 0.0;
  for (int y = 1; y < rows - 1; ++y) {
    for (int x = 1; x < columns - 1; ++x) {
      const double intensity = at(x, y);
      darkest = std::min(darkest, intensity);
      lightest = std::max(lightest, intensity);
      peak = std::max(peak, std::min(rowBackground[y], columnBackground[x]) - intensity);
    }
  }
  // Monitor IR exposures can have much less local contrast in one eye.
  // Measure prominence against that eye's own range, with a noise floor.
  if (peak < std::max(7.5, (lightest - darkest) * 0.17)) return false;
  const double threshold = std::max(3.5, peak * 0.53);
  double weight = 0.0, weightX = 0.0, weightY = 0.0, squareX = 0.0, squareY = 0.0;
  int pixels = 0;
  for (int y = 1; y < rows - 1; ++y) {
    for (int x = 1; x < columns - 1; ++x) {
      const double w = std::max(0.0, std::min(rowBackground[y], columnBackground[x]) - at(x, y) - threshold);
      pixels += w > 0.0;
      weight += w;
      weightX += w * x;
      weightY += w * y;
      squareX += w * x * x;
      squareY += w * y * y;
    }
  }
  if (pixels < 5 || weight < peak) return false;
  const double x = weightX / weight, y = weightY / weight;
  const double varianceX = squareX / weight - x * x, varianceY = squareY / weight - y * y;
  // A narrow lid cannot be distinguished from the top of an iris in one frame.
  if (std::min(varianceX, varianceY) < 0.30 || std::max(varianceX, varianceY) > 6.0 * std::min(varianceX, varianceY))
    return false;
  center = {cx - rx + x, cy - ry + y};
  return true;
}

inline bool relativePupils(const uint8_t *gray, int width, int height, Point first, Point second, Point nose,
                           Point &relative) {
  if (first.x > second.x) std::swap(first, second);
  const Point baseline = second - first;
  const double separation = std::hypot(baseline.x, baseline.y);
  if (!std::isfinite(separation) || separation < 22.0 || separation > 180.0 ||
      !std::isfinite(nose.x) || !std::isfinite(nose.y)) return false;
  Point left, right;
  if (!pupil(gray, width, height, first, separation, left) ||
      !pupil(gray, width, height, second, separation, right))
    return false;
  if (std::hypot((left.x - first.x) - (right.x - second.x), (left.y - first.y) - (right.y - second.y)) > separation * 0.16)
    return false;
  const Point across = baseline * (1.0 / separation), down{-across.y, across.x};
  const Point pupilToNose = ((left + right) * 0.5 - nose) * (1.0 / separation);
  relative = {dot(pupilToNose, across), dot(pupilToNose, down)};
  return true;
}

// The five points are the measured features at center, left, right, up and down.
// Normalize the coordinates against both axes, including cross-axis coupling.
struct Calibration {
  Point center, horizontal, vertical;
  double determinant = 0.0;

  bool set(const std::array<Point, 5> &points) {
    determinant = 0.0;
    for (Point p : points)
      if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
    const Point x = (points[2] - points[1]) * 0.5, y = (points[4] - points[3]) * 0.5;
    const double sizeX = std::hypot(x.x, x.y), sizeY = std::hypot(y.x, y.y);
    const double det = x.x * y.y - x.y * y.x;
    if (std::min(sizeX, sizeY) < 0.008 || std::abs(det) < sizeX * sizeY * 0.45) return false;
    center = points[0];
    horizontal = x;
    vertical = y;
    determinant = det;
    return true;
  }

  bool read(const std::string &text) {
    std::array<Point, 5> points{};
    int end = 0;
    if (std::sscanf(text.c_str(), "%lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %n", &points[0].x, &points[0].y,
                    &points[1].x, &points[1].y, &points[2].x, &points[2].y, &points[3].x, &points[3].y,
                    &points[4].x, &points[4].y, &end) != 10 || static_cast<size_t>(end) != text.size()) {
      determinant = 0.0;
      return false;
    }
    return set(points);
  }

  Point direction(Point measured) const {
    if (determinant == 0.0 || !std::isfinite(measured.x) || !std::isfinite(measured.y)) return {};
    const Point delta = measured - center;
    const double x = (delta.x * vertical.y - delta.y * vertical.x) / determinant;
    const double y = (horizontal.x * delta.y - horizontal.y * delta.x) / determinant;
    const auto softened = [](double raw) {
      const double magnitude = std::clamp((std::abs(raw) - 0.15) / 0.85, 0.0, 1.0);
      return std::copysign(magnitude, raw);
    };
    return {softened(x), softened(y)};
  }
};

}  // namespace gaze
