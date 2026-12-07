/* head_calibration.h — (3.0.44) where the head points on the panel, calibrated for each user, monitor and camera. Rodolfo: «que el mire al
   centro y postura centrada sea visual», «ayúdame a crear la calibración mirando a cada borde», «centras primero, y luego ya calibras».

   headlook.h gives the point on the panel the head points at (centimetres from the panel's middle, x right, y up) from the face model's
   angles, less a neutral taken looking at the middle. Faces and cameras differ: on one user the point overshoots the edges, on another it
   falls short. The calibration looks at the middle first (the neutral, taken again: «Centrar la postura»), then at the left, right, top
   and bottom edges and the middle again, and fits on each axis   panel = gain · point + offset   by least squares.

   Where it is kept: the user's in ~/.config/spatialhub/head-calibration, one line per monitor (its EDID key) and camera (`monitor`, the
   3D monitor's own, or `webcam`). Packaged defaults, by monitor model and camera, in <prefix>/share/odysseyvk/head-calibration-defaults
   (from the author's measured unit; empty until there is one). Lookup: the user's, then the default, then none (gain 1, offset 0).

   While the panel calibrates it says so in ~/.local/state/odysseyvk/head-calibrating (refreshed every second): the trackers then publish
   the point without the mapping, which is what is measured. A recentre is asked for in head-recenter (a ticket): the trackers forget
   their neutral and take it again, and say so in head-recentered (the same ticket) once the new one is complete. Pure, apart from the files; tools/test_head_calibration.cpp */
#pragma once

#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <cstdlib>
#include <ctime>

#include <sys/stat.h>
#include <unistd.h>

namespace headcal {

struct Mapping {
  double gain[2] = {1.0, 1.0}, offset[2] = {0.0, 0.0};   /* x, y */
  double rms = 0.0;                                     /* centimetres, of the fit */
  bool valid = false;
};

inline void apply(const Mapping &m, double point[2]) {
  if (!m.valid) return;
  for (int a = 0; a < 2; a++) point[a] = m.gain[a] * point[a] + m.offset[a];
}

/* one target: where it was on the panel and the mean point measured looking at it (centimetres) */
struct Sample {
  double target[2] = {0.0, 0.0}, measured[2] = {0.0, 0.0};
  bool axis[2] = {true, true};   /* which axes it informs: an edge on the left says nothing of y */
};

/* the least squares line on each axis; `residuals` (if given) the distance left at each target. A fit needs two different points per
   axis and a positive gain (looking right must move the point right) */
inline Mapping fit(const std::vector<Sample> &samples, std::vector<double> *residuals = nullptr) {
  Mapping m;
  bool ok = true;
  for (int a = 0; a < 2; a++) {
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (const Sample &s : samples) {
      if (!s.axis[a]) continue;
      n += 1, sx += s.measured[a], sy += s.target[a], sxx += s.measured[a] * s.measured[a], sxy += s.measured[a] * s.target[a];
    }
    const double den = n * sxx - sx * sx;
    if (n < 2 || std::fabs(den) < 1e-6) {
      ok = false;
      continue;
    }
    m.gain[a] = (n * sxy - sx * sy) / den;
    m.offset[a] = (sy - m.gain[a] * sx) / n;
    if (!(m.gain[a] > 0.05) || m.gain[a] > 20.0) ok = false;
  }
  m.valid = ok;
  double sum = 0.0;
  int count = 0;
  if (residuals) residuals->clear();
  for (const Sample &s : samples) {
    double p[2] = {s.measured[0], s.measured[1]};
    if (ok) apply(m, p);
    const double dx = s.axis[0] ? p[0] - s.target[0] : 0.0, dy = s.axis[1] ? p[1] - s.target[1] : 0.0;
    const double r = std::hypot(dx, dy);
    if (residuals) residuals->push_back(r);
    sum += r * r, count++;
  }
  m.rms = count ? std::sqrt(sum / count) : 0.0;
  return m;
}

/* 0 very good, 1 good, 2 fair, 3 poor, by the fit's error against the panel's width (on a 70 cm panel: under 1.5, 3 and 6 cm) */
inline int grade(const Mapping &m, double panelWidthCm) {
  const double k = std::fmax(1.0, panelWidthCm) / 70.0, e = m.rms / k;
  return e < 1.5 ? 0 : e < 3.0 ? 1 : e < 6.0 ? 2 : 3;
}

/* ---- the files ---- */
inline std::string configPath() {
  const char *x = std::getenv("XDG_CONFIG_HOME");
  const std::string base = x && *x ? x : std::string(std::getenv("HOME") ? std::getenv("HOME") : "/tmp") + "/.config";
  return base + "/spatialhub/head-calibration";
}
inline std::string statePath(const char *name) {
  const char *x = std::getenv("XDG_STATE_HOME");
  const std::string base = x && *x ? x : std::string(std::getenv("HOME") ? std::getenv("HOME") : "/tmp") + "/.local/state";
  return base + "/odysseyvk/" + name;
}
/* the packaged defaults: next to the program (<prefix>/bin/spatialhub → <prefix>/share/odysseyvk), or SPATIALHUB_HEAD_DEFAULTS */
inline std::string defaultsPath() {
  if (const char *o = std::getenv("SPATIALHUB_HEAD_DEFAULTS"); o && *o) return o;
  char exe[4096] = "";
  const ssize_t n = ::readlink("/proc/self/exe", exe, sizeof exe - 1);
  std::string p = n > 0 ? std::string(exe, (size_t)n) : std::string();
  const size_t bin = p.rfind("/bin/");
  return bin == std::string::npos ? std::string() : p.substr(0, bin) + "/share/odysseyvk/head-calibration-defaults";
}

/* a model as a key: «Odyssey G90XF» → «Odyssey_G90XF» */
inline std::string modelKey(std::string model) {
  for (char &c : model)
    if (c == ' ' || c == '\t') c = '_';
  return model.empty() ? std::string("-") : model;
}

/* lines «KEY CAMERA gainX offsetX gainY offsetY rms»; '#' comments */
inline std::map<std::string, Mapping> read(const std::string &path) {
  std::map<std::string, Mapping> out;
  std::ifstream f(path);
  for (std::string line; std::getline(f, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream w(line);
    std::string key, camera;
    Mapping m;
    if (!(w >> key >> camera >> m.gain[0] >> m.offset[0] >> m.gain[1] >> m.offset[1])) continue;
    w >> m.rms;
    m.valid = m.gain[0] > 0.0 && m.gain[1] > 0.0;
    if (m.valid) out[key + " " + camera] = m;
  }
  return out;
}

inline bool write(const std::string &path, const std::map<std::string, Mapping> &all) {
  const size_t slash = path.rfind('/');
  if (slash != std::string::npos) ::mkdir(path.substr(0, slash).c_str(), 0755);
  const std::string tmp = path + ".tmp";
  FILE *f = std::fopen(tmp.c_str(), "we");
  if (!f) return false;
  std::fprintf(f, "# SpatialHub: where your head points on each monitor and camera (head_calibration.h), from «Calibrar la cabeza».\n"
                  "# monitor camera gainX offsetX(cm) gainY offsetY(cm) error(cm)\n");
  for (const auto &[k, m] : all) std::fprintf(f, "%s %.4f %.3f %.4f %.3f %.2f\n", k.c_str(), m.gain[0], m.offset[0], m.gain[1], m.offset[1], m.rms);
  const bool ok = std::fclose(f) == 0;
  return ok && std::rename(tmp.c_str(), path.c_str()) == 0;
}

enum class From { None, Default, User };

/* the mapping for a monitor (its EDID key and its model) and a camera, and where it came from */
inline Mapping lookup(const std::string &monitorKey, const std::string &model, const std::string &camera, From *from = nullptr) {
  if (from) *from = From::None;
  const auto user = read(configPath());
  if (const auto it = user.find(monitorKey + " " + camera); it != user.end()) {
    if (from) *from = From::User;
    return it->second;
  }
  const std::string d = defaultsPath();
  if (!d.empty()) {
    const auto defaults = read(d);
    if (const auto it = defaults.find(modelKey(model) + " " + camera); it != defaults.end()) {
      if (from) *from = From::Default;
      return it->second;
    }
  }
  return Mapping{};
}

inline bool save(const std::string &monitorKey, const std::string &camera, const Mapping &m) {
  auto all = read(configPath());
  all[monitorKey + " " + camera] = m;
  return write(configPath(), all);
}
/* «Volver a la calibración de fábrica»: the user's line goes; the default (or none) applies again */
inline bool forget(const std::string &monitorKey, const std::string &camera) {
  auto all = read(configPath());
  if (!all.erase(monitorKey + " " + camera)) return false;
  return write(configPath(), all);
}

/* ---- between the panel and the trackers ---- */
inline double fileAge(const std::string &path) {
  struct stat s {};
  if (::stat(path.c_str(), &s) != 0) return 1e9;
  timespec now{};
  clock_gettime(CLOCK_REALTIME, &now);
  return (double)now.tv_sec + 1e-9 * now.tv_nsec - ((double)s.st_mtim.tv_sec + 1e-9 * s.st_mtim.tv_nsec);
}
/* the panel is measuring: the trackers publish the raw point */
inline bool calibrating() { return fileAge(statePath("head-calibrating")) < 3.0; }
inline void markCalibrating(bool on) {
  const std::string p = statePath("head-calibrating");
  if (!on) {
    std::remove(p.c_str());
    return;
  }
  if (FILE *f = std::fopen(p.c_str(), "we")) std::fclose(f);
}
/* a recentre asked for: the ticket, which the trackers compare with the last one they did */
inline std::string recenterTicket() {
  std::ifstream f(statePath("head-recenter"));
  std::string t;
  std::getline(f, t);
  return t;
}
inline void askRecenter(const std::string &ticket) {
  if (FILE *f = std::fopen(statePath("head-recenter").c_str(), "we")) {
    std::fprintf(f, "%s\n", ticket.c_str());
    std::fclose(f);
  }
}

/* (3.0.56) the tracker's answer: the ticket whose neutral it has taken, once the new neutral is complete. The panel waits for it
   before it shows where the head points: until then the point counts from the old neutral (or is the head's place while the new
   one is gathered), and the dot sat to one side while the user looked at the middle. No answer at all: the tracker is older than
   the panel (a session opened before an update) */
inline std::string recenteredTicket() {
  std::ifstream f(statePath("head-recentered"));
  std::string t;
  std::getline(f, t);
  return t;
}
inline void markRecentered(const std::string &ticket) {
  if (FILE *f = std::fopen(statePath("head-recentered").c_str(), "we")) {
    std::fprintf(f, "%s\n", ticket.c_str());
    std::fclose(f);
  }
}

/* what a tracker keeps: the mapping for its monitor and camera, read again when the files change (at most every 2 s), and the
   recentre it last did. (3.0.56) The recentre ticket and «calibrating» are looked at every quarter of a second, not every 2 s */
class Tracker {
 public:
  /* the point after the mapping (or raw while the panel calibrates); true when the neutral has to be taken again now */
  bool step(const std::string &monitorKey, const std::string &model, bool webcam, double point[2], double now) {
    if (now - lookedAt_ >= 2.0 || monitorKey != key_ || webcam != webcam_) {
      lookedAt_ = now, key_ = monitorKey, webcam_ = webcam;
      mapping_ = lookup(monitorKey, model, webcam ? "webcam" : "monitor");
    }
    if (now - polledAt_ >= 0.25) {
      polledAt_ = now;
      calibrating_ = calibrating();
      const std::string t = recenterTicket();
      if (!seenTicket_) seenTicket_ = true, ticket_ = t;
      else if (t != ticket_) ticket_ = t, recenter_ = true, pendingAck_ = t;
    }
    if (!calibrating_) apply(mapping_, point);
    const bool r = recenter_;
    recenter_ = false;
    return r;
  }
  /* the panel is measuring: the neutral should not drift meanwhile (headlook.h) */
  bool measuring() const { return calibrating_; }
  /* after the point: whether the neutral is complete again; the first time it is after a recentre, the panel is told */
  void settled(bool neutralReady) {
    if (neutralReady && !pendingAck_.empty()) markRecentered(pendingAck_), pendingAck_.clear();
  }

 private:
  double lookedAt_ = -10.0, polledAt_ = -10.0;
  std::string key_, ticket_, pendingAck_;
  bool webcam_ = false, calibrating_ = false, seenTicket_ = false, recenter_ = false;
  Mapping mapping_;
};

}  // namespace headcal
