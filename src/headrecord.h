/* headrecord.h — (3.1.2) a record of what the head tracker measures, frame by frame, for analysis away from the camera.

   Rodolfo's probe of 7 Dec (stereo camera): «no detecta bien ni hacia abajo ni los bordes». The probe reads only what the tracker
   shares ten times a second (headshare.h): the angles and whether they are valid, not WHY a pose had none, nor the five points
   the face model was fitted to, nor whether the eyes moved while the head did not. The camera belongs to the live viewer, so a
   recording is asked for through a file and the tracker writes it:

     ~/.local/state/odysseyvk/head-record      the request: «phase=TAG eyes=0|1», rewritten at least every two seconds by whoever
                                               asks (`spatialhub headrecord`, the head probe); older than that, recording stops
     ~/.local/state/odysseyvk/headrecord.jsonl one line per camera frame: the phase, the pose, the angles with their fit error and
                                               the refusal, the left view's landmarks, the eyes, the fine match
     ~/.local/state/odysseyvk/headrecord-eyes/ only with eyes=1 (`spatialhub headrecord --eyes`): the strip of the left view
                                               around the eyes, one small PGM per frame, and the camera's own JPEG of both views
                                               (as it sends them, 1280x480), so that a recording can be replayed through the
                                               tracker (`ctl track --photo`) or another face model away from the camera. These
                                               are pictures of the face: never written unless asked for, at most a minute of
                                               them, and removed when a new recording starts

   Nothing here opens the camera. Without OpenCV (the panel, the tests) it builds the same. */
#pragma once

#include "track.h"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <string>
#include <vector>

namespace headrecord {

inline std::string statePath(const char *name) {
  const char *x = std::getenv("XDG_STATE_HOME");
  const std::string base = x && *x ? x : std::string(std::getenv("HOME") ? std::getenv("HOME") : "/tmp") + "/.local/state";
  return base + "/odysseyvk/" + name;
}

/* the state folder, with its parents */
inline void makeStateDir() {
  std::string path = statePath("");
  for (size_t at = 1; (at = path.find('/', at)) != std::string::npos; ++at) ::mkdir(path.substr(0, at).c_str(), 0700);
}

constexpr double kFresh = 2.0;   /* seconds a request lasts without being rewritten */
constexpr int kMostEyePictures = 3000;   /* a minute at 50 a second: the eye strips stop there */

struct Request {
  bool on = false, eyes = false;
  std::string phase;
};

/* the asker's side: phase is a short word without spaces (the probe's «centre», «top»…; «-» for none) */
inline bool ask(const std::string &phase, bool eyes) {
  makeStateDir();
  const std::string path = statePath("head-record"), tmp = path + ".tmp";
  FILE *f = std::fopen(tmp.c_str(), "we");
  if (!f) return false;
  std::fprintf(f, "phase=%s eyes=%d\n", phase.empty() ? "-" : phase.c_str(), eyes ? 1 : 0);
  const bool ok = std::fclose(f) == 0;
  return ok && std::rename(tmp.c_str(), path.c_str()) == 0;
}
inline void stop() { std::remove(statePath("head-record").c_str()); }

inline Request read() {
  Request r;
  const std::string path = statePath("head-record");
  struct stat st {};
  if (::stat(path.c_str(), &st) != 0 || std::difftime(std::time(nullptr), st.st_mtime) > kFresh) return r;
  FILE *f = std::fopen(path.c_str(), "re");
  if (!f) return r;
  char phase[64] = "-";
  int eyes = 0;
  const int n = std::fscanf(f, "phase=%63s eyes=%d", phase, &eyes);
  std::fclose(f);
  if (n < 1) return r;
  r.on = true, r.eyes = n == 2 && eyes == 1, r.phase = phase;
  return r;
}

/* a JSON string of a C string the program wrote itself (refusals, reasons): quotes and backslashes escaped */
inline std::string quoted(const char *text) {
  std::string out = "\"";
  for (const char *p = text ? text : ""; *p; ++p) {
    if (*p == '"' || *p == '\\') out += '\\';
    if ((unsigned char)*p >= 0x20) out += *p;
  }
  return out + "\"";
}

/* one frame as a line (no trailing newline) */
inline std::string line(const TrackSample &s, double t, const std::string &phase) {
  char buf[1600];
  int n = std::snprintf(buf, sizeof buf,
                        "{\"t\":%.4f,\"phase\":%s,\"detected\":%d,\"accepted\":%d,\"held\":%d,\"fine\":%d,\"panel_cm\":[%.2f,%.2f,%.2f],"
                        "\"angles\":%d,\"yaw\":%.2f,\"pitch\":%.2f,\"roll\":%.2f,\"fit_px\":%.2f,\"refused\":%s,\"reason\":%s,"
                        "\"faces\":[%d,%d],\"ipd_mm\":%.1f",
                        t, quoted(phase.c_str()).c_str(), s.detected, s.accepted, s.predicted, s.fino, s.panelCentimetres[0],
                        s.panelCentimetres[1], s.panelCentimetres[2], s.headAnglesValid, s.yawDegrees, s.pitchDegrees, s.rollDegrees,
                        s.headAngleRms, quoted(s.headAngleWhy).c_str(), quoted(s.reason.c_str()).c_str(), s.facesLeft, s.facesRight,
                        s.ipdMillimetres);
  auto add = [&](const char *fmt, auto... args) {
    if (n > 0 && n < (int)sizeof buf) n += std::snprintf(buf + n, sizeof buf - (size_t)n, fmt, args...);
  };
  if (s.landmarksValid) {
    add(",\"landmarks_px\":[");
    for (int i = 0; i < 5; ++i) add("%s[%.2f,%.2f]", i ? "," : "", s.landmarksPx[i][0], s.landmarksPx[i][1]);
    add("]");
  }
  if (s.detected) add(",\"eyes_px\":[[%.2f,%.2f,%.2f,%.2f],[%.2f,%.2f,%.2f,%.2f]]", s.ojoPx[0][0], s.ojoPx[0][1], s.ojoPx[0][2],
                      s.ojoPx[0][3], s.ojoPx[1][0], s.ojoPx[1][1], s.ojoPx[1][2], s.ojoPx[1][3]);
  if (s.fino) add(",\"fine_mid_px\":[%.2f,%.2f,%.2f,%.2f],\"fine_scores\":[%.3f,%.3f]", s.medioPx[0], s.medioPx[1], s.medioPx[2],
                  s.medioPx[3], s.puntajeFranja, s.puntajeDisparidad);
  if (s.gazeValid) add(",\"pupils\":[%.4f,%.4f]", s.gazeX, s.gazeY);
  /* (3.1.2) where the angles came from (1 YuNet's five points, 2 the face mesh), the mesh's score and CPU time, the irises */
  add(",\"source\":%d", s.headAngleSource);
  if (s.meshScore > 0.0 || s.meshCpuMs > 0.0) add(",\"mesh_score\":%.3f,\"mesh_ms\":%.2f", s.meshScore, s.meshCpuMs);
  if (s.irisValid) add(",\"iris\":[%.4f,%.4f]", s.irisAcross, s.irisAlong);
  add("}");
  return std::string(buf, (size_t)std::max(0, std::min(n, (int)sizeof buf - 1)));
}

/* the tracker's side: called with every frame the tracker processed (its own thread) */
class Recorder {
 public:
  /* whether a recording is asked for; looked at twice a second, not every frame */
  bool wanted(double now) {
    if (now - checkedAt_ >= 0.5 || checkedAt_ < 0.0) {
      checkedAt_ = now;
      const Request r = read();
      if (r.on && !req_.on) begin(r);
      if (!r.on && req_.on) end();
      req_ = r;
    }
    return req_.on;
  }
  /* whether this record keeps pictures (the caller then keeps the camera's frame until frame()) */
  bool pictures() const { return req_.on && req_.eyes && pictures_ < kMostEyePictures; }
  /* `left`: the left view (w x h, grey), for the eye strip when it was asked for; `jpeg`: the camera's frame as it came (MJPEG),
     both may be null */
  void frame(const TrackSample &s, double now, const uint8_t *left, int w, int h, const uint8_t *jpeg = nullptr, size_t jpegBytes = 0) {
    if (!req_.on || !out_) return;
    const std::string l = line(s, now - startedAt_, req_.phase);
    std::fprintf(out_, "%s\n", l.c_str());
    frames_++;
    if (now - flushedAt_ >= 1.0) std::fflush(out_), flushedAt_ = now;
    if (pictures() && jpeg && jpegBytes > 0) {
      char name[64];
      std::snprintf(name, sizeof name, "/frame-%06ld.jpg", frames_ - 1);
      if (FILE *f = std::fopen((statePath("headrecord-eyes") + name).c_str(), "we")) std::fwrite(jpeg, 1, jpegBytes, f), std::fclose(f);
    }
    if (pictures() && left && s.landmarksValid) eyeStrip(s, left, w, h);
  }
  ~Recorder() { end(); }

 private:
  void begin(const Request &r) {
    makeStateDir();
    out_ = std::fopen(statePath("headrecord.jsonl").c_str(), "we");
    startedAt_ = checkedAt_, flushedAt_ = checkedAt_, frames_ = 0, pictures_ = 0;
    clearEyes();
    if (r.eyes) ::mkdir(statePath("headrecord-eyes").c_str(), 0700);
    std::printf("[head record] started%s: %s\n", r.eyes ? " with the eye strips" : "", statePath("headrecord.jsonl").c_str());
    std::fflush(stdout);
  }
  void end() {
    if (!out_) return;
    std::fclose(out_), out_ = nullptr;
    std::printf("[head record] stopped after %ld frames\n", frames_);
    std::fflush(stdout);
  }
  static void clearEyes() {
    const std::string dir = statePath("headrecord-eyes");
    if (DIR *d = ::opendir(dir.c_str())) {
      while (dirent *e = ::readdir(d))
        if (std::strncmp(e->d_name, "frame-", 6) == 0) std::remove((dir + "/" + e->d_name).c_str());
      ::closedir(d);
      ::rmdir(dir.c_str());
    }
  }
  /* the strip between the outer corners of the eyes, 2.2 eye separations wide and 0.9 tall, as an 8-bit PGM */
  void eyeStrip(const TrackSample &s, const uint8_t *left, int w, int h) {
    const double ax = s.landmarksPx[0][0], ay = s.landmarksPx[0][1], bx = s.landmarksPx[1][0], by = s.landmarksPx[1][1];
    const double sep = std::hypot(bx - ax, by - ay);
    if (!(sep > 8.0 && sep < 300.0)) return;
    const int sw = (int)std::lround(2.2 * sep), sh = (int)std::lround(0.9 * sep);
    const int x0 = std::clamp((int)std::lround(0.5 * (ax + bx) - 0.5 * sw), 0, std::max(0, w - sw));
    const int y0 = std::clamp((int)std::lround(0.5 * (ay + by) - 0.5 * sh), 0, std::max(0, h - sh));
    if (sw > w || sh > h) return;
    char name[64];
    std::snprintf(name, sizeof name, "/frame-%06ld.pgm", frames_ - 1);   /* the line of this frame, from 0 */
    FILE *f = std::fopen((statePath("headrecord-eyes") + name).c_str(), "we");
    if (!f) return;
    std::fprintf(f, "P5\n# x0 %d y0 %d\n%d %d\n255\n", x0, y0, sw, sh);
    for (int y = 0; y < sh; ++y) std::fwrite(left + (size_t)(y0 + y) * (size_t)w + (size_t)x0, 1, (size_t)sw, f);
    std::fclose(f);
    pictures_++;
  }

  Request req_;
  FILE *out_ = nullptr;
  double checkedAt_ = -1.0, startedAt_ = 0.0, flushedAt_ = 0.0;
  long frames_ = 0;
  int pictures_ = 0;
};

}  // namespace headrecord
