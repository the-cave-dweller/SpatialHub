/* prueba_headrecord.cpp — (3.1.2) the head record (src/headrecord.h) without a camera: the request through its file, the line of a
   frame, the eye strip only when asked for, and the end when the request goes stale or is removed.
     scratch=$(mktemp -d)
     g++ -std=c++17 -O1 -Isrc tools/prueba_headrecord.cpp -o "$scratch/prueba_headrecord"
     env -i PATH=/usr/bin:/bin HOME="$scratch" "$scratch/prueba_headrecord" */
#include "headrecord.h"

#include <fstream>
#include <sstream>
#include <vector>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

static std::string slurp(const std::string &path) {
  std::ifstream f(path);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

int main() {
  headrecord::stop();
  headrecord::Recorder rec;
  check(!rec.wanted(10.0), "nobody asked: no record");

  TrackSample s;
  s.detected = s.accepted = true, s.predicted = true, s.fino = false;
  s.headAnglesValid = false, s.headAngleRms = 4.71, s.headAngleWhy = "fit error";
  s.reason = "rastreo fino sin medida: se aguanta la pose";
  s.landmarksValid = true;
  const double lm[5][2] = {{40, 30}, {60, 30}, {50, 40}, {43, 50}, {57, 50}};
  for (int i = 0; i < 5; ++i) s.landmarksPx[i][0] = lm[i][0], s.landmarksPx[i][1] = lm[i][1];
  std::vector<uint8_t> left(100 * 80, 128);

  check(headrecord::ask("top", false), "the probe asks for a record of the phase «top»");
  check(rec.wanted(11.0), "the tracker sees it");
  rec.frame(s, 11.1, left.data(), 100, 80);
  s.headAnglesValid = true, s.headAngleWhy = nullptr, s.yawDegrees = 21.5, s.pitchDegrees = -4.0, s.predicted = false;
  rec.frame(s, 11.2, left.data(), 100, 80);
  headrecord::stop();
  check(rec.wanted(11.3), "looked at twice a second: still on right after");
  check(!rec.wanted(11.8), "the request removed: it stops");
  const std::string text = slurp(headrecord::statePath("headrecord.jsonl"));
  check(std::count(text.begin(), text.end(), '\n') == 2, "one line per frame");
  check(text.find("\"phase\":\"top\"") != std::string::npos && text.find("\"refused\":\"fit error\"") != std::string::npos &&
            text.find("\"fit_px\":4.71") != std::string::npos && text.find("\"held\":1") != std::string::npos,
        "the first: its phase, why it had no angles, the fit error, a held position");
  check(text.find("\"angles\":1,\"yaw\":21.50") != std::string::npos && text.find("\"landmarks_px\":[[40.00,30.00]") != std::string::npos,
        "the second: its angles and the five landmarks");
  struct stat st {};
  check(::stat(headrecord::statePath("headrecord-eyes").c_str(), &st) != 0, "no pictures unless asked for");

  check(headrecord::ask("-", true), "a record with the eye strips");
  check(rec.wanted(20.0), "seen");
  const uint8_t jpeg[4] = {0xFF, 0xD8, 0xFF, 0xD9};
  check(rec.pictures(), "it keeps pictures");
  rec.frame(s, 20.1, left.data(), 100, 80, jpeg, sizeof jpeg);
  check(slurp(headrecord::statePath("headrecord-eyes/frame-000000.jpg")).size() == 4, "the camera's frame as it came");
  const std::string pgm = slurp(headrecord::statePath("headrecord-eyes/frame-000000.pgm"));
  check(pgm.rfind("P5\n", 0) == 0 && pgm.find("\n44 18\n255\n") != std::string::npos && pgm.size() > 44 * 18,
        "the strip around the eyes: 2.2 eye separations by 0.9");
  headrecord::stop();
  rec.wanted(20.6);
  check(headrecord::ask("-", false) && rec.wanted(30.0) && ::stat(headrecord::statePath("headrecord-eyes").c_str(), &st) != 0,
        "the next record removes the pictures of the last one");
  headrecord::stop();
  rec.wanted(30.6);
  check(headrecord::quoted("say \"hi\"\\") == "\"say \\\"hi\\\"\\\\\"", "quotes and backslashes escaped");

  std::printf("%s\n", bad ? "FAILED" : "all ok");
  return bad != 0;
}
