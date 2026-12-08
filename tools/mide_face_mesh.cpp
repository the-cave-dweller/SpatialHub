/* mide_face_mesh.cpp — (3.1.2) replays a head record with pictures (`spatialhub-panel --head-probe --eyes`, headrecord.h)
   through the tracker at the camera's own pace, with the face mesh (face_mesh.h) or with YuNet's five points, and says per
   phase of the probe how many frames had angles, their medians and their jitter, the irises' height, and what it cost.
     scratch=$(mktemp -d)
     g++ -std=c++17 -O2 -pthread -Isrc -I/usr/include/opencv5 tools/mide_face_mesh.cpp src/track.cpp src/calib.cpp src/util.cpp src/idioma.cpp \
       -lopencv_objdetect -lopencv_dnn -lopencv_geometry -lopencv_calib -lopencv_imgcodecs -lopencv_imgproc -lopencv_photo \
       -lopencv_core -o "$scratch/mide_face_mesh"      (OpenCV 4: -I/usr/include/opencv4 and -lopencv_calib3d)
     "$scratch/mide_face_mesh" ~/.local/state/odysseyvk modelos/face_detection_yunet_2023mar.onnx [mesh|yunet]
   The record is pictures of the face: they stay where they are, nothing is copied. */
#include "calib.h"
#include "track.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

static double number(const std::string &line, const char *key) {
  const std::string k = std::string("\"") + key + "\":";
  const size_t at = line.find(k);
  return at == std::string::npos ? NAN : std::atof(line.c_str() + at + k.size());
}
static std::string text(const std::string &line, const char *key) {
  const std::string k = std::string("\"") + key + "\":\"";
  const size_t at = line.find(k);
  if (at == std::string::npos) return {};
  const size_t end = line.find('"', at + k.size());
  return line.substr(at + k.size(), end - at - k.size());
}
static double median(std::vector<double> v) {
  if (v.empty()) return NAN;
  std::nth_element(v.begin(), v.begin() + (long)v.size() / 2, v.end());
  return v[v.size() / 2];
}
/* frame-to-frame noise: the robust spread of the differences, over sqrt(2) */
static double jitter(const std::vector<double> &v) {
  if (v.size() < 5) return NAN;
  std::vector<double> d;
  for (size_t i = 1; i < v.size(); ++i) d.push_back(v[i] - v[i - 1]);
  const double m = median(d);
  for (double &x : d) x = std::fabs(x - m);
  return 1.4826 * median(d) / std::sqrt(2.0);
}
static double cpuMs(clockid_t c) {
  timespec t{};
  clock_gettime(c, &t);
  return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

int main(int argc, char **argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: mide_face_mesh STATE_DIR YUNET_MODEL [mesh|yunet]\n");
    return 2;
  }
  const std::string dir = argv[1];
  const bool mesh = argc < 4 || std::strcmp(argv[3], "yunet") != 0;
  std::vector<double> times;
  std::vector<std::string> phases;
  {
    std::ifstream f(dir + "/headrecord.jsonl");
    for (std::string line; std::getline(f, line);) times.push_back(number(line, "t")), phases.push_back(text(line, "phase"));
  }
  if (times.empty()) return std::fprintf(stderr, "no record in %s\n", dir.c_str()), 1;
  CameraCalibration calib;
  TrackerTransform xform;
  std::string err;
  if (!loadFactoryCalib("", &calib, &xform, &err)) return std::fprintf(stderr, "calibration: %s\n", err.c_str()), 1;
  TrackSettings set;
  set.model = argv[2];
  set.sampleHeadAngles = true;
  set.faceMesh = mesh;
  HeadTracker tracker;
  if (!tracker.init(calib, xform, set, &err)) return std::fprintf(stderr, "tracker: %s\n", err.c_str()), 1;

  struct Phase {
    int frames = 0, valid = 0, measured = 0;
    std::vector<double> yaw, pitch, iris;
  };
  std::map<std::string, Phase> by;
  std::map<std::string, double> startOf;
  std::vector<double> latency, meshCpu;
  const auto wall0 = std::chrono::steady_clock::now();
  const double process0 = cpuMs(CLOCK_PROCESS_CPUTIME_ID);
  double decodeMs = 0.0;
  for (size_t n = 0; n < times.size(); ++n) {
    /* the camera's pace: each frame when it came */
    std::this_thread::sleep_until(wall0 + std::chrono::microseconds((long)((times[n] - times[0]) * 1e6)));
    char name[64];
    std::snprintf(name, sizeof name, "/headrecord-eyes/frame-%06zu.jpg", n);
    std::ifstream fc(dir + name, std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(fc)), std::istreambuf_iterator<char>());
    std::vector<uint8_t> left, right;
    int vw = 0, vh = 0;
    const double d0 = cpuMs(CLOCK_THREAD_CPUTIME_ID);
    if (bytes.empty() || !HeadTracker::decodeFrame(bytes.data(), bytes.size(), 1280, 480, true, left, right, vw, vh, &err)) continue;
    decodeMs += cpuMs(CLOCK_THREAD_CPUTIME_ID) - d0;
    TrackSample s;
    tracker.process(left.data(), right.data(), vw, vh, s, &err);
    latency.push_back(s.latencyMs);
    if (s.meshCpuMs > 0.0) meshCpu.push_back(s.meshCpuMs);
    const std::string &ph = phases[n];
    if (!startOf.count(ph)) startOf[ph] = times[n];
    Phase &p = by[ph];
    p.frames++;
    if (s.headAnglesValid) p.valid++;
    if (s.meshCpuMs > 0.0) p.measured++;
    /* the first second of a phase: the head travels */
    if (s.headAnglesValid && times[n] - startOf[ph] >= 1.0) p.yaw.push_back(s.yawDegrees), p.pitch.push_back(s.pitchDegrees);
    if (s.irisValid && times[n] - startOf[ph] >= 1.0) p.iris.push_back(s.irisAcross);
  }
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall0).count();
  const double processMs = cpuMs(CLOCK_PROCESS_CPUTIME_ID) - process0;
  std::printf("%s: %zu frames in %.1f s\n", mesh ? "face mesh" : "YuNet's five points", times.size(), seconds);
  std::printf("%-13s %9s %8s %8s %8s %8s %8s %9s\n", "phase", "angles", "measured", "yaw", "pitch", "jit yaw", "jit pit", "iris");
  for (const char *ph : {"ready", "centre", "top", "bottom", "left", "right", "centre-again"}) {
    if (!by.count(ph)) continue;
    const Phase &p = by[ph];
    std::printf("%-13s %4d/%-4d %8d %+8.1f %+8.1f %8.2f %8.2f %+9.4f\n", ph, p.valid, p.frames, p.measured, median(p.yaw), median(p.pitch), jitter(p.yaw),
                jitter(p.pitch), median(p.iris));
  }
  std::printf("CPU of the whole replay %.1f %% of one core (decoding the JPEGs %.1f %% of it); mesh %.2f ms per measured frame, "
              "%zu frames measured; tracker latency median %.2f ms\n",
              processMs / (seconds * 10.0), decodeMs / (seconds * 10.0), median(meshCpu), meshCpu.size(), median(latency));
  return 0;
}
