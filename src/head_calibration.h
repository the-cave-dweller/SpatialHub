/* head_calibration.h — (3.0.44) where the head points on the panel, calibrated for each user, monitor and camera. Rodolfo: «que el mire al
   centro y postura centrada sea visual», «ayúdame a crear la calibración mirando a cada borde», «centras primero, y luego ya calibras».

   headlook.h gives the point on the panel the head points at (centimetres from the panel's middle, x right, y up) from the face model's
   angles, less a neutral taken looking at the middle. Faces and cameras differ: on one user the point overshoots the edges, on another it
   falls short. The calibration looks at the middle first (the neutral, taken again: «Centrar la postura»), then at the left, right, top
   and bottom edges and the middle again, and fits on each axis   panel = gain · point + offset   by least squares. (3.0.56) Per side, with the
   height's dependence on the yaw taken out: see Mapping.

   Where it is kept: the user's in ~/.config/spatialhub/head-calibration, one line per monitor (its EDID key) and camera (`monitor`, the
   3D monitor's own, or `webcam`). Packaged defaults, by monitor model and camera, in <prefix>/share/odysseyvk/head-calibration-defaults
   (from the author's measured unit; empty until there is one). Lookup: the user's, then the default, then none (gain 1, offset 0).

   While the panel calibrates it says so in ~/.local/state/odysseyvk/head-calibrating (refreshed every second): the trackers then publish
   the point without the mapping, which is what is measured. A recentre is asked for in head-recenter (a ticket): the trackers forget
   their neutral and take it again, and say so in head-recentered (the same ticket) once the new one is complete.
   Pure, apart from the files; tools/test_head_calibration.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <cstdlib>
#include <ctime>

#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

namespace headcal {

/* (3.0.56) the mapping, around the centre the user looked at and per side. Rodolfo's probe (14:06, HP 320 webcam above the panel):
   the point went 35 cm left but 23 cm right for the edges, and its height followed the yaw (left +12 cm, right 0) while the top and
   bottom edges were only some 3° of pitch apart. So, from the centre `centre`:
     dx = x - cx                      X = dx · gainX[dx < 0 ? 0 : 1]                       (left, right)
     dy = y - cy - dx · slopeY[side]  Y = dy · gainY[dy < 0 ? 0 : 1]                       (down, up; y up)
   slopeY takes out what turning sideways does to the height. A gain may be negative (an axis that came out turned over).
   A plain line per axis (the files of before: gain, offset) is the same with both gains equal, no slope and cx = -offset/gain */
struct Mapping {
  double centre[2] = {0.0, 0.0};   /* centimetres, x right, y up */
  double gainX[2] = {1.0, 1.0}, gainY[2] = {1.0, 1.0}, slopeY[2] = {0.0, 0.0};
  double rms = 0.0;                /* centimetres, of the fit */
  bool valid = false;
};

inline void apply(const Mapping &m, double point[2]) {
  if (!m.valid) return;
  const double dx = point[0] - m.centre[0];
  const int side = dx < 0.0 ? 0 : 1;
  const double dy = point[1] - m.centre[1] - dx * m.slopeY[side];
  point[0] = dx * m.gainX[side];
  point[1] = dy * m.gainY[dy < 0.0 ? 0 : 1];
}

/* one target: where it was on the panel and the median point measured looking at it (centimetres, x right, y up) */
struct Sample {
  double target[2] = {0.0, 0.0}, measured[2] = {0.0, 0.0};
  bool axis[2] = {true, true};   /* (before 3.0.56) which axes it informed; the piecewise fit reads the target instead */
};

/* the fit: the centre from the centre target, the height's slope on each side from the edge level with the centre, and each side's
   gain from its edge (the corners only measure how good it came out). If both edges of an axis landed on the same side of the centre
   (Rodolfo's probe: the bottom edge measured above a centre taken high), one line through the two edges instead, its middle moved to
   where the two say. `residuals` (if given): the distance left at each target. It needs the centre and the four edges, and gains of
   some size and the same sign */
inline Mapping fit(const std::vector<Sample> &samples, std::vector<double> *residuals = nullptr) {
  Mapping m;
  constexpr double kNear = 0.5;   /* centimetres: «on the middle line» */
  bool ok = true;
  int nc = 0;
  for (const Sample &s : samples)
    if (std::fabs(s.target[0]) < kNear && std::fabs(s.target[1]) < kNear) m.centre[0] += s.measured[0], m.centre[1] += s.measured[1], nc++;
  if (nc) m.centre[0] /= nc, m.centre[1] /= nc;
  else ok = false;
  /* the mean of the edges on one side of one axis: target and measured, from the centre (y after the slope) */
  auto edge = [&](int axis, bool positive, double *target, double *moved) {
    double t = 0, d = 0;
    int n = 0;
    for (const Sample &s : samples) {
      if (std::fabs(s.target[1 - axis]) >= kNear || std::fabs(s.target[axis]) < kNear || (s.target[axis] > 0) != positive) continue;
      const double dx = s.measured[0] - m.centre[0];
      t += s.target[axis], d += axis == 0 ? dx : s.measured[1] - m.centre[1] - dx * m.slopeY[dx < 0.0 ? 0 : 1], n++;
    }
    if (n) *target = t / n, *moved = d / n;
    return n > 0;
  };
  auto axisFit = [&](int axis, double gain[2]) {
    double tn = 0, dn = 0, tp = 0, dp = 0;
    if (!edge(axis, false, &tn, &dn) || !edge(axis, true, &tp, &dp)) return false;
    if ((dn < 0.0) != (dp < 0.0) && std::fabs(dn) > 1e-6 && std::fabs(dp) > 1e-6) {   /* the two sides apart: a gain each */
      gain[dn < 0.0 ? 0 : 1] = tn / dn, gain[dp < 0.0 ? 0 : 1] = tp / dp;
      return true;
    }
    if (std::fabs(dp - dn) < 1e-6) return false;   /* one line through both edges */
    const double g = (tp - tn) / (dp - dn);
    m.centre[axis] += dp - tp / g;
    gain[0] = gain[1] = g;
    return true;
  };
  if (ok) {   /* the slope of the height on each side, from the edges level with the centre */
    for (int side = 0; side < 2; side++) {
      double num = 0, den = 0;
      for (const Sample &s : samples) {
        const double dx = s.measured[0] - m.centre[0];
        if (std::fabs(s.target[1]) >= kNear || std::fabs(s.target[0]) < kNear || (dx >= 0.0) != (side == 1)) continue;
        num += dx * (s.measured[1] - m.centre[1]), den += dx * dx;
      }
      m.slopeY[side] = den > 1e-6 ? num / den : 0.0;
    }
    ok = axisFit(0, m.gainX) && axisFit(1, m.gainY);
  }
  for (int a = 0; a < 2 && ok; a++) {
    const double g = a == 0 ? m.gainX[0] : m.gainY[0], h = a == 0 ? m.gainX[1] : m.gainY[1];
    if (!(std::fabs(g) > 0.05 && std::fabs(g) < 20.0 && std::fabs(h) > 0.05 && std::fabs(h) < 20.0) || g * h < 0.0) ok = false;
  }
  m.valid = ok;
  double sum = 0.0;
  int count = 0;
  if (residuals) residuals->clear();
  for (const Sample &s : samples) {
    double p[2] = {s.measured[0], s.measured[1]};
    if (ok) apply(m, p);
    const double r = std::hypot(p[0] - s.target[0], p[1] - s.target[1]);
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

/* (3.0.56) when a target counts. Rodolfo: «se mueve de forma imprecisa por todos los puntos de la calibración y como no tienen tiempo
   de espera para validar cada uno se ponen verde mal calibrados». One target at a time; it counts only after the point stays ON it
   and STILL for `seconds` (the ring fills meanwhile, and empties if the point leaves or wanders); what is kept is the median of that
   window, not the moment it arrived. Passing over a target never counts.
   Units: fractions of the panel's WIDTH from the centre, x right and y down, the same on both axes. On it: within `nearRadius` of
   the target, or moved its way: on each axis the target lies along, at least `minMove` towards it, and on an axis it does not
   (an edge), less than along the one it does. Not a share of the way: before the calibration the point falls short of the edges,
   and with a webcam above the panel far short upwards (Rodolfo's top edge: some 3.5° of pitch, «no se mueve hacia el punto de
   arriba»); that shortfall is what is measured. `anywhere` (the centre): wherever the head rests. Still: every sample within
   `stillRadius` of the window's mean */
class Hold {
 public:
  double seconds = 1.5, stillRadius = 0.03, nearRadius = 0.16;
  /* how far towards the target on each axis: 0.035 of the width is some 2° of yaw at arm's length; less upwards, where a webcam
     above the panel sees the head turn least */
  double minMove[2] = {0.035, 0.025};
  /* (3.0.56) per axis: 1, the point moves the way the target is drawn; 0, either way (the first target on that axis, while it is
     not known whether the face model's axis comes out turned over: the panel learns it from medianJudged()) */
  int sign[2] = {1, 1};
  /* where the moves count from, per axis (default the centre). The panel sets the opposite edge's point for the second edge of an
     axis, and the middle of the two edges for the corners: a weak vertical axis whose centre came out high (the probe's bottom edge
     sat above it) still tells top from bottom */
  double from[2] = {0.0, 0.0};
  bool anywhere = false;

  void reset() { window_.clear(), done_ = false; }
  /* one look at the point (`judged` as above; `raw`, what is measured, any units); the progress 0..1 */
  double step(double t, const double judged[2], const double raw[2], const double target[2]) {
    if (done_) return 1.0;
    if (!on(judged, target)) {
      window_.clear();
      return 0.0;
    }
    if (!window_.empty()) {
      double mx = 0.0, my = 0.0;
      for (const P &p : window_) mx += p.j[0], my += p.j[1];
      mx /= (double)window_.size(), my /= (double)window_.size();
      if (std::hypot(judged[0] - mx, judged[1] - my) > stillRadius) window_.clear();
    }
    window_.push_back({t, {judged[0], judged[1]}, {raw[0], raw[1]}});
    const double held = t - window_.front().t;
    if (held >= seconds && window_.size() >= 6) {
      for (int a = 0; a < 2; a++) {
        std::vector<double> v, u;
        for (const P &p : window_) v.push_back(p.r[a]), u.push_back(p.j[a]);
        std::nth_element(v.begin(), v.begin() + (long)v.size() / 2, v.end());
        std::nth_element(u.begin(), u.begin() + (long)u.size() / 2, u.end());
        median_[a] = v[v.size() / 2], judged_[a] = u[u.size() / 2];
      }
      done_ = true;
      return 1.0;
    }
    return std::min(1.0, held / seconds);
  }
  bool done() const { return done_; }
  const double *median() const { return median_; }
  const double *medianJudged() const { return judged_; }

 private:
  bool on(const double j[2], const double t[2]) const {
    if (anywhere) return true;
    if (sign[0] && sign[1] && std::hypot(j[0] - t[0], j[1] - t[1]) <= nearRadius) return true;
    bool along[2], any = false;
    for (int a = 0; a < 2; a++) along[a] = std::fabs(t[a]) > 0.05, any = any || along[a];
    if (!any) return false;
    double least = 1e9;
    for (int a = 0; a < 2; a++) {
      if (!along[a]) continue;
      const double moved = j[a] - from[a];
      const double towards = sign[a] == 0 ? std::fabs(moved) : t[a] > 0.0 ? moved : -moved;
      if (towards < minMove[a]) return false;
      least = std::min(least, towards);
    }
    for (int a = 0; a < 2; a++)
      if (!along[a] && std::fabs(j[a] - from[a]) >= least) return false;
    return true;
  }
  struct P {
    double t, j[2], r[2];
  };
  std::vector<P> window_;
  bool done_ = false;
  double median_[2] = {0.0, 0.0}, judged_[2] = {0.0, 0.0};
};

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

/* lines «KEY CAMERA v2 cx cy gainLeft gainRight gainDown gainUp slopeLeft slopeRight rms» (3.0.56), or the plain line of before,
   «KEY CAMERA gainX offsetX gainY offsetY rms»; '#' comments */
inline std::map<std::string, Mapping> read(const std::string &path) {
  std::map<std::string, Mapping> out;
  std::ifstream f(path);
  for (std::string line; std::getline(f, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream w(line);
    std::string key, camera, first;
    Mapping m;
    if (!(w >> key >> camera >> first)) continue;
    if (first == "v2") {
      if (!(w >> m.centre[0] >> m.centre[1] >> m.gainX[0] >> m.gainX[1] >> m.gainY[0] >> m.gainY[1] >> m.slopeY[0] >> m.slopeY[1])) continue;
    } else {
      double gx = std::atof(first.c_str()), ox = 0, gy = 0, oy = 0;
      if (!(w >> ox >> gy >> oy) || std::fabs(gx) < 0.01 || std::fabs(gy) < 0.01) continue;
      m.gainX[0] = m.gainX[1] = gx, m.gainY[0] = m.gainY[1] = gy, m.centre[0] = -ox / gx, m.centre[1] = -oy / gy;
    }
    w >> m.rms;
    m.valid = std::fabs(m.gainX[0]) > 0.01 && std::fabs(m.gainX[1]) > 0.01 && std::fabs(m.gainY[0]) > 0.01 && std::fabs(m.gainY[1]) > 0.01;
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
                  "# monitor camera v2 centreX centreY(cm) gainLeft gainRight gainDown gainUp slopeLeft slopeRight error(cm)\n");
  for (const auto &[k, m] : all)
    std::fprintf(f, "%s v2 %.3f %.3f %.4f %.4f %.4f %.4f %.4f %.4f %.2f\n", k.c_str(), m.centre[0], m.centre[1], m.gainX[0], m.gainX[1],
                 m.gainY[0], m.gainY[1], m.slopeY[0], m.slopeY[1], m.rms);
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
inline double wallNow() {
  timespec now{};
  clock_gettime(CLOCK_REALTIME, &now);
  return (double)now.tv_sec + 1e-9 * now.tv_nsec;
}
/* (3.0.56) when this program was loaded (wall clock): a recentre asked for after it is this process's to answer, even if the
   tracker first looks after it (its camera took 25 s to open, and the ticket written meanwhile became the baseline) */
inline const double kLoadedAt = wallNow();
/* (3.1.2) a request written this many seconds before the program was loaded, and not answered yet, is still pending: the viewer was
   restarted (a monitor power-cycled) between the panel's request and the tracker's first look, and the new tracker must answer it */
inline constexpr double kPendingGrace = 5.0;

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

/* (3.0.56) the tracker's camera: «opening PID» while it is being opened (a hung monitor camera kept it 25 s), «ready PID» or
   «failed PID». The panel says «Abriendo la cámara…» meanwhile and starts its wait for an answer only once the camera is ready */
inline void markCamera(const char *state) {
  const std::string path = statePath("head-camera"), tmp = path + ".tmp";
  if (FILE *f = std::fopen(tmp.c_str(), "we")) {
    std::fprintf(f, "%s %ld\n", state, (long)::getpid());
    if (std::fclose(f) == 0) std::rename(tmp.c_str(), path.c_str());
  }
}
/* the state, if its writer still lives; empty otherwise */
inline std::string cameraState() {
  std::ifstream f(statePath("head-camera"));
  std::string state;
  long pid = 0;
  if (!(f >> state >> pid) || pid <= 0 || ::kill((pid_t)pid, 0) != 0) return {};
  return state;
}

/* (3.1.2) the PID of the tracker that wrote head-camera, if it still lives; 0 otherwise */
inline long cameraPid() {
  std::ifstream f(statePath("head-camera"));
  std::string state;
  long pid = 0;
  if (!(f >> state >> pid) || pid <= 0 || ::kill((pid_t)pid, 0) != 0) return 0;
  return pid;
}
/* (3.1.2) the panel's wait for the answer to a recentre: if the tracker is another one than when the request was made (the viewer
   was restarted, a monitor power-cycled), the request went to a program that is gone or never read it, and it is made again */
struct TrackerWatch {
  long pid = 0;
  void seed(long current) { pid = current; }
  /* true once a live tracker other than the one seeded (or the last seen) shows up */
  bool changed(long current) {
    if (current <= 0 || current == pid) return false;
    pid = current;
    return true;
  }
};

/* (3.0.56) the tracker's answer: the ticket whose neutral it has taken, once the new neutral is complete. The panel waits for it
   before it shows where the head points: until then the point counts from the old neutral (or is the head's place while the new
   one is gathered), and the dot sat to one side while the user looked at the middle. No answer at all: the tracker is older than
   the panel (a session opened before an update). «TICKET ok» once the neutral is complete, or «TICKET noangles» while the face model has given no angles for
   a while after the recentre (a face too dark, turned, half out): the panel says so instead of waiting in silence */
inline std::string recenteredTicket(std::string *state = nullptr) {
  std::ifstream f(statePath("head-recentered"));
  std::string t, s;
  f >> t >> s;
  if (state) *state = s.empty() ? "ok" : s;
  return t;
}
inline void markRecentered(const std::string &ticket, const char *state = "ok") {
  const std::string path = statePath("head-recentered"), tmp = path + ".tmp";
  if (FILE *f = std::fopen(tmp.c_str(), "we")) {
    std::fprintf(f, "%s %s\n", ticket.c_str(), state);
    if (std::fclose(f) == 0) std::rename(tmp.c_str(), path.c_str());
  }
}

/* what a tracker keeps: the mapping for its monitor and camera, read again when the files change (at most every 2 s), and the
   recentre it last did. (3.0.56) The recentre ticket and «calibrating» are looked at every quarter of a second, not every 2 s */
class Tracker {
 public:
  /* the point after the mapping (or raw while the panel calibrates); true when the neutral has to be taken again now */
  /* (3.1.2) `mesh`: the angles come from the face mesh (face_mesh.h). Its angles are the head's own (the five points' read some
     +18° of yaw looking at the middle and twice the turn at the edges), so a mapping learned on the five points does not fit
     them: the mesh's has a camera of its own, «monitor-mesh» */
  static const char *cameraKey(bool webcam, bool mesh) { return webcam ? "webcam" : mesh ? "monitor-mesh" : "monitor"; }
  bool step(const std::string &monitorKey, const std::string &model, bool webcam, double point[2], double now, bool mesh = false) {
    if (now - lookedAt_ >= 2.0 || monitorKey != key_ || webcam != webcam_ || mesh != mesh_) {
      lookedAt_ = now, key_ = monitorKey, webcam_ = webcam, mesh_ = mesh;
      mapping_ = lookup(monitorKey, model, cameraKey(webcam, mesh));
    }
    if (now - polledAt_ >= 0.25) {
      polledAt_ = now;
      calibrating_ = calibrating();
      const std::string t = recenterTicket();
      if (!seenTicket_) {
        seenTicket_ = true, ticket_ = t;
        if (!t.empty()) {
          const double age = fileAge(statePath("head-recenter")), sinceLoad = wallNow() - loadedAt_;
          /* written after this program was loaded, or just before it and not answered yet (never an old one already done) */
          if (age < sinceLoad || (age < sinceLoad + kPendingGrace && recenteredTicket() != t)) recenter_ = true, pendingAck_ = t, askedAt_ = now;
        }
      } else if (t != ticket_) ticket_ = t, recenter_ = true, pendingAck_ = t, askedAt_ = now, toldNoAngles_ = false;
    }
    if (!calibrating_) apply(mapping_, point);
    const bool r = recenter_;
    recenter_ = false;
    return r;
  }
  /* for the tests: as if this tracker's program had been loaded at `wall` (seconds, CLOCK_REALTIME) */
  void loadedAt(double wall) { loadedAt_ = wall; }
  /* the panel is measuring: the neutral should not drift meanwhile (headlook.h) */
  bool measuring() const { return calibrating_; }
  /* (4.0) someone waits for where the head points: the panel calibrates, or a recentre has no «ok» yet. The tracker measures the
     head's angles meanwhile, whatever its own options say. Before, a viewer with the tilt motion and the foveation off left its
     face model idle: the recentre was answered «noangles» for ever and the calibration said it could not see the face. A
     recentre nobody could answer (no face in front of the camera) stops asking after kAnglesWait seconds */
  static constexpr double kAnglesWait = 30.0;
  bool wantsAngles(double now) const { return calibrating_ || (!pendingAck_.empty() && now - askedAt_ < kAnglesWait); }
  /* after the point: whether the neutral is complete again; the first time it is after a recentre, the panel is told. Before
     that, `withoutAngles` seconds with no angles at all (1.5 s or more) tell it the face is not seen well (once; «ok» follows) */
  void settled(bool neutralReady, double withoutAngles = 0.0) {
    if (pendingAck_.empty()) return;
    if (neutralReady) {
      markRecentered(pendingAck_, "ok"), pendingAck_.clear(), toldNoAngles_ = false;
    } else if (withoutAngles >= 1.5 && !toldNoAngles_) {
      markRecentered(pendingAck_, "noangles"), toldNoAngles_ = true;
    }
  }

 private:
  double lookedAt_ = -10.0, polledAt_ = -10.0, loadedAt_ = kLoadedAt, askedAt_ = 0.0;
  std::string key_, ticket_, pendingAck_;
  bool webcam_ = false, mesh_ = false, calibrating_ = false, seenTicket_ = false, recenter_ = false, toldNoAngles_ = false;
  Mapping mapping_;
};

}  // namespace headcal
