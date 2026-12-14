#include "panel.h"
#include "pantallas.h"
#include "util.h"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <memory>
#include <sstream>
#include <thread>
#include <tuple>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/file.h>
#include <unistd.h>
#endif

static std::string stripAnsi(const std::string &s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '\x1b') {
      while (i < s.size() && s[i] != 'm' && !(s[i] >= 'A' && s[i] <= 'Z')) i++;
      continue;
    }
    o.push_back(s[i]);
  }
  return o;
}

static std::string ksd(const std::string &args, int *status = nullptr) {
  std::string out;
  const int result = runCapture("kscreen-doctor " + args + " 2>&1", out);
  if (status) *status = result;
  return stripAnsi(out);
}

bool Panel::available() {
#ifdef _WIN32
  return false;   /* kscreen-doctor is KDE's: the Windows outputs are not changed yet (docs/PORT-WINDOWS.md, M1) */
#endif
  std::string out;
  int rc = runCapture("command -v kscreen-doctor >/dev/null 2>&1 && echo yes || echo no", out);
  return rc == 0 && out.find("yes") != std::string::npos;
}

const char *Panel::rotationWord(int r) {
  /* table checked against kscreen-doctor (see panel.h): 1 none, 2 left, 4 inverted, 8 right */
  switch (r) {
    case RotLeft: return "left";
    case RotInverted: return "inverted";
    case RotRight: return "right";
    case RotNone: return "none";
    default: return nullptr; /* unknown value: better not to touch the rotation */
  }
}

static double hzOf(const std::string &res) {
  size_t at = res.find('@');
  if (at == std::string::npos) return 0;
  return atof(res.c_str() + at + 1);
}

static std::vector<PanelState> parseAll(const std::string &text) {
  std::vector<PanelState> all;
  std::istringstream is(text);
  std::string raw;
  PanelState *cur = nullptr;
  while (std::getline(is, raw)) {
    std::string line = raw;
    size_t a = line.find_first_not_of(" \t");
    if (a == std::string::npos) continue;
    line = line.substr(a);
    if (line.rfind("Output:", 0) == 0) {
      all.emplace_back();
      cur = &all.back();
      /* "Output: 1 DP-4 <uuid>" */
      std::istringstream ss(line.substr(7));
      std::string tok;
      ss >> tok; /* number */
      ss >> cur->name;
      continue;
    }
    if (!cur) continue;
    if (line == "enabled") {
      cur->enabled = true;
    } else if (line == "connected") {
      cur->connected = true;
    } else if (line.rfind("Modes:", 0) == 0) {
      std::istringstream ss(line.substr(6));
      std::string tok;
      while (ss >> tok) {
        size_t colon = tok.find(':');
        if (colon == std::string::npos) continue;
        std::string res = tok.substr(colon + 1);
        bool current = false;
        for (char c : res)
          if (c == '*') current = true;
        std::string clean;
        for (char c : res)
          if (c != '*' && c != '!') clean.push_back(c);
        cur->modes.emplace_back(atoi(tok.substr(0, colon).c_str()), clean);
        if (current) {
          cur->modeIndex = atoi(tok.substr(0, colon).c_str());
          cur->modeRes = clean;
        }
      }
    } else if (line.rfind("Scale:", 0) == 0) {
      cur->scale = atof(line.c_str() + 6);
      cur->scaleReported = std::isfinite(cur->scale) && cur->scale > 0;
    } else if (line.rfind("Geometry:", 0) == 0) {
      /* "Geometry: 2560,624 2048x1536" -> logical position and logical size of the output. */
      int gx = 0, gy = 0, gw = 0, gh = 0;
      char coma = 0, equis = 0;
      std::istringstream ss(line.substr(9));
      if ((ss >> gx >> coma >> gy) && coma == ',' && (ss >> gw >> equis >> gh) && equis == 'x') {
        cur->x = gx; cur->y = gy; cur->w = gw; cur->h = gh;
        cur->geom = true;
      }
    } else if (line.rfind("Rotation:", 0) == 0) {
      cur->rotation = atoi(line.c_str() + 9);
    } else if (line.rfind("priority ", 0) == 0) {
      cur->priority = atoi(line.c_str() + 9);
    } else if (line.rfind("Vrr:", 0) == 0) {
      cur->vrr = strTrim(line.substr(4));
    } else if (line.rfind("HDR:", 0) == 0) {
      const std::string hdr = strTrim(line.substr(4));
      cur->hdr = hdr == "enabled";
      cur->hdrReported = cur->hdr || hdr == "disabled" || hdr == "incapable";
    }
  }
  return all;
}

std::vector<std::string> Panel::outputs(std::string *err) {
  std::string text = ksd("-o");
  if (text.empty() && err)
    *err = "kscreen-doctor no devolvió nada (¿sesión KDE/Wayland? revisa WAYLAND_DISPLAY y "
           "XDG_RUNTIME_DIR)";
  std::vector<std::string> names;
  for (const auto &o : parseAll(text))
    if (!o.name.empty()) names.push_back(o.name);
  return names;
}

bool Panel::query(const std::string &out, PanelState &st, std::string *err) {
  std::string text = ksd("-o");
  for (const auto &o : parseAll(text)) {
    if (o.name == out) {
      st = o;
      return true;
    }
  }
  if (err)
    *err = "output '" + out + "' no encontrado. Salidas: " + [&] {
             std::string s;
             for (const auto &o2 : parseAll(text)) {
               if (!s.empty()) s += ", ";
               s += o2.name;
             }
             return s;
           }();
  return false;
}

bool Panel::allOutputs(std::vector<PanelState> &todos, std::string *err) {
  std::string text = ksd("-o");
  todos = parseAll(text);
  if (todos.empty()) {
    if (err)
      *err = "kscreen-doctor no devolvio ninguna salida (¿sesión KDE/Wayland? revisa WAYLAND_DISPLAY "
             "y XDG_RUNTIME_DIR)";
    return false;
  }
  return true;
}

BeamDisplay BeamDisplayWatch::poll(const std::string &connector) {
  const auto now = std::chrono::steady_clock::now();
  if (connector != connector_) {
    connector_ = connector;
    current_ = {};
    next_ = now;
  }
  if (probe_.valid() && probe_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    const BeamDisplay result = probe_.get();
    if (requested_ == connector_) current_ = result;
  }
  if (!connector.empty() && !probe_.valid() && now >= next_) {
    requested_ = connector;
    next_ = now + std::chrono::seconds(5);
    probe_ = std::async(std::launch::async, [connector] {
      BeamDisplay result;
      std::vector<PanelState> outputs;
      if (!Panel::allOutputs(outputs)) return result;
      const auto state = std::find_if(outputs.begin(), outputs.end(), [&](const PanelState &output) {
        return output.name == connector && !output.modeRes.empty();
      });
      if (state == outputs.end()) return result;
      result.hz = hzOf(state->modeRes);
      result.refresh = beamRefreshPolicy(state->vrr);
      result.primary = state->priority == 1 || (state->priority == 0 &&
          std::count_if(outputs.begin(), outputs.end(), [](const PanelState &output) { return !output.modeRes.empty(); }) == 1);
      for (const auto &output : pantallas::lista()) {
        if (output.conector != connector) continue;
        result.digital = pantallas::digitalFlatPanelForBeam(output);
        break;
      }
      return result;
    });
  }
  return current_;
}

bool Panel::modeSize(const PanelState &st, int modeIndex, double scale, int &w, int &h) {
  std::string res = modeName(st, modeIndex);
  if (res.empty()) res = st.modeRes;
  const std::string base = res.substr(0, res.find('@'));
  size_t x = base.find('x');
  if (x == std::string::npos) return false;
  const int mw = atoi(base.substr(0, x).c_str());
  const int mh = atoi(base.substr(x + 1).c_str());
  if (mw <= 0 || mh <= 0) return false;
  const double s = scale > 0.0 ? scale : 1.0;
  w = (int)std::lround((double)mw / s);
  h = (int)std::lround((double)mh / s);
  return w > 0 && h > 0;
}

std::vector<Placement> Panel::despejar(const std::vector<PanelState> &todos, const std::string &panel,
                                       int panelW, int panelH) {
  std::vector<Placement> movidas;
  const PanelState *p = nullptr;
  for (const auto &s : todos)
    if (s.name == panel) p = &s;
  if (!p || !p->geom || panelW <= 0 || panelH <= 0) return movidas;
  const int px = p->x, py = p->y;
  /* kscreen's anchor is the top left corner: going from scale 1.5 to 1 the panel grows to the right and downwards, which is
     exactly where the other monitor is. Measured on this machine: DP-4 at 0,0 of 2560x1440 and DP-7 at 2560,624 of
     2048x1536; with DP-4 at 3840x2160 both areas overlap by 1280 logical px and the panel's right strip also shows up on
     the monitor next to it. */
  auto seSolapa = [](int x, int y, int w, int h, int px, int py, int pw, int ph) {
    return x < px + pw && x + w > px && y < py + ph && y + h > py;
  };
  for (const auto &s : todos) {
    if (s.name == panel || !s.geom || s.w <= 0 || s.h <= 0) continue;
    if (!seSolapa(s.x, s.y, s.w, s.h, px, py, panelW, panelH)) continue;  /* it is already clear */
    /* It is sent to the side it was already on: if its centre falls to the right of the panel, to the new right edge;
       otherwise, to the left one. Y is kept, so the monitor stays at the same height. */
    Placement q{s.name, s.x, s.y};
    const bool aLaDerecha = (s.x + s.w / 2) >= (px + panelW / 2);
    q.x = aLaDerecha ? px + panelW : px - s.w;
    if (!seSolapa(q.x, q.y, s.w, s.h, px, py, panelW, panelH)) {
      movidas.push_back(q);
      continue;
    }
    /* If that is not enough (the other monitor is above or below), it is moved fully below. */
    q.x = s.x;
    q.y = (s.y + s.h / 2) >= (py + panelH / 2) ? py + panelH : py - s.h;
    if (!seSolapa(q.x, q.y, s.w, s.h, px, py, panelW, panelH)) movidas.push_back(q);
    else movidas.push_back(Placement{s.name, px + panelW, py});  /* last resort: to the right, at the top */
  }
  return movidas;
}

/* "3840x2160@119.88": of the native size of a monitor whose 3D may be used (supported_monitors.h) */
static bool nativeMode(const std::string &mode) {
  int w = 0, h = 0;
  char at = 0;
  return std::sscanf(mode.c_str(), "%dx%d%c", &w, &h, &at) == 3 && at == '@' && supported::nativeSize(w, h);
}

int Panel::pickMode(const PanelState &st, double preferHz) {
  int best = -1;            /* -1 = this monitor does not have the native mode of a 3D monitor */
  double bestDiff = 1e9;
  /* (3.2.20) no rate asked for: the monitor's own, the one its desktop is at. Rodolfo, 12 Dec 2026, of the mode changing on
     every way into the 3D: «debe ser la del monitor». Up to 3.2.18 it was 120 whatever the desktop had (v0.71: 120 takes video
     of 24, 30 and 60 in whole refreshes, and nobody knew then whether the lens took 165), so an Odyssey kept at 165 went to
     119.88 on entering and back on leaving, twice within a second when a game took the screen from Full 3D mode, and the other
     monitor blinked with it. A desktop that is in the native size stays in the very mode it has; one in another size goes to the
     native mode of the nearest rate; one whose rate is not known, to the fastest */
  const double ownHz = hzOf(st.modeRes);
  if (preferHz <= 0 && nativeMode(st.modeRes))
    for (const auto &m : st.modes)
      if (m.first == st.modeIndex && nativeMode(m.second)) return m.first;
  for (const auto &m : st.modes) {
    double hz = hzOf(m.second);
    if (hz <= 0) continue;
    if (!nativeMode(m.second)) continue; /* only the panel's native mode */
    double diff = preferHz > 0 ? std::abs(hz - preferHz) : ownHz > 0 ? std::abs(hz - ownHz) : 1000.0 - hz;
    if (hz > preferHz + 0.5 && preferHz > 0) diff += 100.0; /* penalises exceeding the requested rate */
    if (diff < bestDiff) {
      bestDiff = diff;
      best = m.first;
    }
  }
  return best;
}

static std::string snapshotPath();

static auto lockSnapshot() {
  const std::string path = snapshotPath();
  std::error_code error;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
  const auto closeLock = [](FILE *file) { std::fclose(file); };
  std::unique_ptr<FILE, decltype(closeLock)> lock(std::fopen((path + ".lock").c_str(), "ae"), closeLock);
  if (lock) {
    int status;
#ifdef _WIN32
    OVERLAPPED whole{};
    status = LockFileEx((HANDLE)_get_osfhandle(_fileno(lock.get())), LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &whole) ? 0 : -1;
#else
    do {
      status = ::flock(::fileno(lock.get()), LOCK_EX);
    } while (status != 0 && errno == EINTR);
#endif
    if (status != 0) lock.reset();
  }
  return lock;
}

static bool writeSnapshot(const PanelState &st, std::string *path, std::string *err,
                          const std::vector<Placement> *positions, bool replace = false);

static bool checkSnapshot(const PanelBackup &backup, std::string *err, RestoreGeometry *geometry) {
  PanelState pending;
  std::vector<Placement> savedPositions;
  if (!Panel::loadSnapshot(pending, nullptr, err, &savedPositions)) return false;
  const std::vector<Placement> empty;
  const auto &positions = backup.positions ? *backup.positions : empty;
  const auto snapshotFields = [](const PanelState &saved) {
    return std::tie(saved.name, saved.modeRes, saved.modeIndex, saved.rotation, saved.geom, saved.x, saved.y,
                    saved.hdr, saved.hdrReported, saved.vrr);
  };
  if (snapshotFields(pending) == snapshotFields(backup.state) &&
      std::abs(pending.scale - backup.state.scale) < 1e-6 &&
      std::equal(positions.begin(), positions.end(), savedPositions.begin(), savedPositions.end(),
                 [](const Placement &a, const Placement &b) { return std::tie(a.name, a.x, a.y) == std::tie(b.name, b.x, b.y); })) {
    *geometry = pending.restoreGeometry;
    return true;
  }
  if (err) *err = "The pending display snapshot changed";
  return false;
}

static const PanelState *activeOutput(const std::vector<PanelState> &outputs, const std::string &name);
static bool matchesScaleAndRotation(const PanelState &saved, const PanelState &actual);
static bool matchesPosition(const Placement &saved, const PanelState *actual);

static bool canSaveDisplay(const PanelBackup &backup) {
  const auto &saved = backup.state;
  int status = -1;
  const auto outputs = parseAll(ksd("-o", &status));
  const auto *actual = activeOutput(outputs, saved.name);
  if (status != 0 || !actual || actual->modeIndex != saved.modeIndex || actual->modeRes != saved.modeRes ||
      !matchesScaleAndRotation(saved, *actual) || actual->vrr != saved.vrr ||
      (saved.hdrReported && (!actual->hdrReported || actual->hdr != saved.hdr)) ||
      (saved.geom && !matchesPosition({saved.name, saved.x, saved.y}, actual)))
    return false;
  return !backup.positions || std::all_of(backup.positions->begin(), backup.positions->end(),
      [&](const Placement &position) { return matchesPosition(position, activeOutput(outputs, position.name)); });
}

bool Panel::apply(const std::string &out, int modeIndex, double scale, int rotation, bool disableHdr,
                  const PanelBackup &backup, std::string *err, bool dryRun,
                  const std::vector<Placement> *movidas, bool sinGeometria) {
  std::ostringstream args;
  args << "output." << out << ".mode." << modeIndex << " output." << out << ".scale." << scale;
  if (const char *rot = rotationWord(rotation))
    args << " output." << out << ".rotation." << rot;
  if (movidas)
    for (const Placement &q : *movidas)
      args << " output." << q.name << ".position." << q.x << "," << q.y;
  if (dryRun) {
    if (err) *err = "kscreen-doctor " + args.str();
    return true;
  }
  // A concurrent restore must see either the original display or the completed change with its backup.
  const auto lock = lockSnapshot();
  if (!lock) {
    if (err) *err = "Could not lock the display snapshot";
    return false;
  }
  if (backup.reuse) {
    RestoreGeometry pending;
    if (!checkSnapshot(backup, err, &pending)) return false;
    if (pending != RestoreGeometry::All) {
      if (err) *err = "The previous display recovery must finish before applying a new mode";
      return false;
    }
  } else {
    if (!canSaveDisplay(backup)) {
      if (err) *err = "The active display configuration changed before it could be saved";
      return false;
    }
    PanelState pending = backup.state;
    if (sinGeometria) pending.restoreGeometry = RestoreGeometry::ModeOnly;
    if (!writeSnapshot(pending, nullptr, err, backup.positions)) return false;
  }
  int status = 0;
  const std::string r = sinGeometria ? std::string() : ksd(args.str(), &status);
  if (status != 0 || r.find("Unable to parse") != std::string::npos) {
    if (err) *err = r.empty() ? "KScreen rejected the display geometry" : r;
    return false;
  }
  /* VRR and HDR are tried separately: if the option does not exist in this version of KDE, it must not bring the rest down. */
  /* Adaptive sync (v0.72). These two old orders were `vrr.never` and `vrr.disable`, which kscreen-doctor does not know (the
     word is `vrrpolicy`): they never did anything, and ALL the 3D sessions have run with whatever the desktop had (Always on
     Rodolfo's machine), including those taken as good. So it is left as it is, which is what was tested and what they ask
     for; only with `vrr_en_3d = no` (ODYSSEYVK_VRR_3D=0) is it turned off during the session, now with the order that does
     exist. */
  /* v1.11: off by default (see main.cpp); only ODYSSEYVK_VRR_3D=1 (`vrr_en_3d = si`) leaves it */
  {
    const char *e = entornoOdyssey("ODYSSEYVK_VRR_3D");
    if (!(e && (e[0] == '1' || e[0] == 's'))) ksd("output." + out + ".vrrpolicy.never");
  }
  if (disableHdr) ksd("output." + out + ".hdr.disable");
  return true;
}

bool Panel::soloModo(const std::string &out, int modeIndex, std::string *err) {
  if (out.empty() || modeIndex < 0) return false;
  int status = -1;
  const std::string r = ksd("output." + out + ".mode." + std::to_string(modeIndex), &status);
  if (status != 0 || r.find("Unable to parse") != std::string::npos || r.find("rror") != std::string::npos) {
    if (err) *err = r.empty() ? "KScreen rejected the display mode" : r;
    return false;
  }
  return true;
}

static const PanelState *activeOutput(const std::vector<PanelState> &outputs, const std::string &name) {
  const auto match = std::find_if(outputs.begin(), outputs.end(), [&](const PanelState &output) {
    return output.name == name && output.connected && output.enabled && !output.modeRes.empty();
  });
  return match == outputs.end() ? nullptr : &*match;
}

static const char *vrrPolicy(const std::string &vrr) {
  if (vrr == "Always") return "always";
  if (vrr == "Automatic") return "automatic";
  if (vrr == "Never") return "never";
  return nullptr;
}

static int resolveSavedMode(const PanelState &saved, const PanelState &actual) {
  const auto oldIndex = Panel::modeName(actual, saved.modeIndex);
  if (!oldIndex.empty() && (saved.modeRes.empty() || oldIndex == saved.modeRes)) return saved.modeIndex;
  if (saved.modeRes.empty()) return -1;
  int candidate = -1;
  for (const auto &[index, name] : actual.modes) {
    if (name != saved.modeRes) continue;
    if (candidate >= 0) return -1;  // Rounded refresh strings can describe more than one mode.
    candidate = index;
  }
  return candidate;
}

static bool matchesScaleAndRotation(const PanelState &saved, const PanelState &actual) {
  return actual.scaleReported && std::abs(actual.scale - saved.scale) < 1e-6 &&
         (!Panel::rotationWord(saved.rotation) || actual.rotation == saved.rotation);
}

static bool matchesPosition(const Placement &saved, const PanelState *actual) {
  return actual && actual->geom && actual->x == saved.x && actual->y == saved.y;
}

/* The EDID key of the monitor on a connector, empty without one. */
static std::string edidIdentity(const std::string &connector, const std::vector<pantallas::Pantalla> &displays) {
  for (const pantallas::Pantalla &p : displays)
    if (p.conector == connector) return pantallas::detail::edidKey(p);
  return {};
}

/* The saved output under another connector name (DP-4 at one boot, DP-1 at the next): the only active output with the
   saved EDID key or, for snapshots written without one, the only active output that offers the saved mode. */
static std::string renamedOutput(const PanelState &saved, const std::vector<PanelState> &outputs,
                                 const std::vector<pantallas::Pantalla> &displays) {
  std::vector<std::string> found;
  for (const PanelState &output : outputs) {
    if (!activeOutput(outputs, output.name)) continue;
    const bool same = !saved.identity.empty()
        ? edidIdentity(output.name, displays) == saved.identity
        : !saved.modeRes.empty() && std::any_of(output.modes.begin(), output.modes.end(),
                                                [&](const auto &mode) { return mode.second == saved.modeRes; });
    if (same) found.push_back(output.name);
  }
  return found.size() == 1 ? found.front() : std::string();
}

bool Panel::restore(const PanelState &saved, std::string *err, const std::vector<Placement> *savedOthers,
                    RestoreGeometry geometry) {
  auto fail = [&](const std::string &reason) {
    if (err) *err = reason;
    return false;
  };
  const auto lock = lockSnapshot();
  if (!lock) return fail("Could not lock the display snapshot");
  RestoreGeometry pending;
  if (!checkSnapshot({saved, savedOthers}, err, &pending)) return false;
  auto readOutputs = [] {
    int status = -1;
    const auto text = ksd("-o", &status);
    return status == 0 ? parseAll(text) : std::vector<PanelState>{};
  };
  const auto outputs = readOutputs();

  PanelState st = saved;
  std::vector<Placement> others = savedOthers ? *savedOthers : std::vector<Placement>{};
  bool renamed = false;
  if (!activeOutput(outputs, st.name)) {
    const std::string moved = renamedOutput(st, outputs, pantallas::lista());
    if (moved.empty()) return fail("KScreen did not report an active output named " + st.name);
    std::printf("[panel] the saved output %s is now %s: restoring it there\n", st.name.c_str(), moved.c_str());
    std::fflush(stdout);
    st.name = moved;
    st.identity.clear();  // writeSnapshot reads it again from the new connector
    // The other outputs were renumbered too: the ones that are gone cannot be put back, and must not block the panel.
    others.erase(std::remove_if(others.begin(), others.end(),
                                [&](const Placement &q) { return q.name == moved || !activeOutput(outputs, q.name); }),
                 others.end());
    renamed = true;
  }
  const std::vector<Placement> *otras = others.empty() ? nullptr : &others;
  if (geometry == RestoreGeometry::Saved) geometry = pending;
  if (renamed || geometry != pending) {
    // Persist the scope (and the new output name) before changing any output, so a retry cannot alter settings the
    // viewer never owned and finds the snapshot under the name it now has.
    PanelState updated = st;
    updated.restoreGeometry = geometry;
    if (!writeSnapshot(updated, nullptr, err, otras, true)) return false;
  }

  auto finish = [&] {
    std::error_code error;
    std::filesystem::remove(snapshotPath(), error);
    if (error) return fail("KScreen restored the display, but its snapshot could not be removed: " + error.message());
    clearRate();
    return true;
  };
  auto apply = [&](const std::string &setting, const std::string &args) {
    int status = -1;
    const std::string output = strTrim(ksd(args, &status));
    if (status == 0 && output.find("Unable to parse") == std::string::npos) return true;
    return fail("KScreen rejected " + setting + " for " + st.name +
                (output.empty() ? " (exit " + std::to_string(status) + ")" : ": " + output));
  };

  const auto *current = activeOutput(outputs, st.name);
  if (!current) return fail("KScreen did not report an active output named " + st.name);

  const std::string output = "output." + st.name;
  // Older snapshots always wrote hdr=0 even if KScreen did not report HDR.
  const bool verifyHdr = st.hdr || st.hdrReported || current->hdrReported;
  const char *policy = vrrPolicy(st.vrr);
  bool submitted = false;
  std::ostringstream changes;
  if (geometry != RestoreGeometry::Unchanged) {
    const int mode = resolveSavedMode(st, *current);
    if (mode < 0) return fail("KScreen could not identify the saved mode on " + st.name);
    if (current->modeIndex != mode) changes << output << ".mode." << mode << " ";
  }
  if (geometry == RestoreGeometry::All) {
    if (!matchesScaleAndRotation(st, *current)) {
      changes << output << ".scale." << st.scale << " ";
      if (const char *rot = rotationWord(st.rotation)) changes << output << ".rotation." << rot << " ";
    }
    const Placement origin{st.name, st.x, st.y};
    if (st.geom && !matchesPosition(origin, current)) changes << output << ".position." << st.x << "," << st.y << " ";
    if (otras)
      for (const Placement &q : *otras) {
        const auto *other = activeOutput(outputs, q.name);
        if (other && !matchesPosition(q, other))
          changes << "output." << q.name << ".position." << q.x << "," << q.y << " ";
      }
  }
  const std::string args = changes.str();
  if (!args.empty()) {
    if (!apply("display geometry", args)) return false;
    submitted = true;
  }
  if (verifyHdr && current->hdr != st.hdr) {
    if (!apply("HDR", output + (st.hdr ? ".hdr.enable" : ".hdr.disable"))) return false;
    submitted = true;
  }
  if (policy && current->vrr != st.vrr) {
    if (!apply("adaptive sync", output + ".vrrpolicy." + policy)) return false;
    submitted = true;
  }

  auto mismatch = [&](const std::vector<PanelState> &reported) -> std::string {
    const auto *actual = activeOutput(reported, st.name);
    if (!actual) return "KScreen did not report an active output named " + st.name;
    if (geometry != RestoreGeometry::Unchanged && actual->modeIndex != resolveSavedMode(st, *actual))
      return "KScreen did not confirm the saved mode on " + st.name;
    if (geometry == RestoreGeometry::All && !matchesScaleAndRotation(st, *actual))
      return "KScreen did not confirm the saved scale and rotation on " + st.name;
    if (geometry == RestoreGeometry::All && st.geom && !matchesPosition({st.name, st.x, st.y}, actual))
      return "KScreen did not confirm the saved position of " + st.name;
    if (geometry == RestoreGeometry::All && otras)
      for (const Placement &q : *otras)
        if (!matchesPosition(q, activeOutput(reported, q.name)))
          return "KScreen did not confirm the saved position of " + q.name;
    if (verifyHdr && (!actual->hdrReported || actual->hdr != st.hdr))
      return "KScreen did not confirm the saved HDR setting on " + st.name;
    if (policy && actual->vrr != st.vrr)
      return "KScreen did not confirm the saved adaptive sync policy on " + st.name;
    return {};
  };
  if (!submitted) {
    const std::string reason = mismatch(outputs);
    return reason.empty() ? finish() : fail(reason);
  }
  // KScreen can acknowledge a request before the new output state is visible.
  std::string reason;
  for (int attempt = 0; attempt < 4; ++attempt) {
    if (attempt) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    reason = mismatch(readOutputs());
    if (reason.empty()) return finish();
  }
  return fail(reason);
}

/* ------------- snapshot on disk (in case the program dies half way) ------------- */

static std::string stateDir() {
  const char *xdg = std::getenv("XDG_STATE_HOME");
  if (xdg && *xdg) return std::string(xdg) + "/odysseyvk";
  const char *home = std::getenv("HOME");
  std::string base = (home && *home) ? std::string(home) : std::string(".");
  return base + "/.local/state/odysseyvk";
}

static std::string snapshotPath() { return stateDir() + "/panel.state"; }

int Panel::modeNumber(const PanelState &st, const std::string &name) {
  for (const auto &m : st.modes)
    if (m.second == name) return m.first;
  return -1;
}

static std::string ratePath() { return stateDir() + "/beam-rate"; }
void Panel::noteRate(const std::string &out, const std::string &mode) {
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(ratePath()).parent_path(), ec);
  std::ofstream(ratePath(), std::ios::trunc) << out << " " << mode << "\n";
}
bool Panel::notedRate(const std::string &out, const std::string &mode) {
  std::ifstream is(ratePath());
  std::string o, m;
  return (is >> o >> m) && o == out && m == mode;
}
void Panel::clearRate() {
  std::error_code ec;
  std::filesystem::remove(ratePath(), ec);
}

static bool writeSnapshot(const PanelState &st, std::string *path, std::string *err,
                          const std::vector<Placement> *otras, bool replace) {
  const std::string p = snapshotPath();
  std::string staged = p + ".XXXXXX";
  const int fd = ::mkstemp(staged.data());
  if (fd < 0) {
    if (err) *err = "Could not create a display snapshot: " + std::string(std::strerror(errno));
    return false;
  }
  std::ostringstream os;
  os << "output=" << st.name << "\n"
     << "mode=" << st.modeIndex << " " << st.modeRes << "\n"
     << "scale=" << std::setprecision(std::numeric_limits<double>::max_digits10) << st.scale << "\n"
     << "rotation=" << st.rotation << "\n"
     << "vrr=" << st.vrr << "\n"
     << "hdr=" << (st.hdr ? 1 : 0) << "\n"
     << "hdr-reported=" << (st.hdrReported ? 1 : 0) << "\n";
  const std::string identity = st.identity.empty() ? edidIdentity(st.name, pantallas::lista()) : st.identity;
  if (!identity.empty()) os << "edid=" << identity << "\n";
  if (st.restoreGeometry == RestoreGeometry::ModeOnly) os << "restore-geometry=mode\n";
  else if (st.restoreGeometry == RestoreGeometry::Unchanged) os << "restore-geometry=unchanged\n";
  if (st.geom) {
    char sitio[32];
    std::snprintf(sitio, sizeof(sitio), "%d,%d %dx%d", st.x, st.y, st.w, st.h);
    os << "geometry=" << sitio << "\n";
  }
  /* The original positions of the other outputs: if they were moved so as not to overlap the enlarged panel, on leaving
     they have to go back exactly where they were. */
  if (otras)
    for (const Placement &q : *otras)
      os << "otra=" << q.name << " " << q.x << "," << q.y << "\n";
  const std::string record = os.str();
  FILE *file = ::fdopen(fd, "w");
  const bool written = file && std::fwrite(record.data(), 1, record.size(), file) == record.size();
  const bool closed = file ? std::fclose(file) == 0 : (::close(fd), false);
  if (!written || !closed) {
    ::unlink(staged.c_str());
    if (err) *err = "Could not write the display snapshot";
    return false;
  }
  // Only the locked restore path replaces a pending snapshot, to record its scope.
#ifdef _WIN32
  /* Windows: a move that fails when the snapshot is there stands for link() */
  bool saved = replace && ::rename(staged.c_str(), p.c_str()) == 0;
  if (!replace) {
    saved = MoveFileExA(staged.c_str(), p.c_str(), MOVEFILE_COPY_ALLOWED) != 0;
    const DWORD why = saved ? 0 : GetLastError();
    errno = why == ERROR_ALREADY_EXISTS || why == ERROR_FILE_EXISTS ? EEXIST : saved ? 0 : EIO;
  }
#else
  const bool saved = (replace ? ::rename(staged.c_str(), p.c_str()) : ::link(staged.c_str(), p.c_str())) == 0;
#endif
  const int status = errno;
  ::unlink(staged.c_str());
  if (!saved) {
    if (err) *err = status == EEXIST ? "A display snapshot still needs confirmation. Use spatialhub ctl panel restore." :
        "Could not save the display snapshot: " + std::string(std::strerror(status));
    return false;
  }
  if (path) *path = p;
  return true;
}

bool Panel::saveSnapshot(const PanelState &st, std::string *path, std::string *err, const std::vector<Placement> *otras) {
  const auto lock = lockSnapshot();
  if (!lock) {
    if (err) *err = "Could not lock the display snapshot";
    return false;
  }
  if (!canSaveDisplay({st, otras})) {
    if (err) *err = "The active display configuration changed before it could be saved";
    return false;
  }
  return writeSnapshot(st, path, err, otras);
}

bool Panel::loadSnapshot(PanelState &st, std::string *path, std::string *err, std::vector<Placement> *otras) {
  std::string p = snapshotPath();
  if (path) *path = p;
  std::ifstream is(p);
  if (!is) {
    if (err) *err = "no hay instantanea en " + p;
    return false;
  }
  std::string line;
  while (std::getline(is, line)) {
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string key = line.substr(0, eq), val = line.substr(eq + 1);
    if (key == "output")
      st.name = val;
    else if (key == "mode") {
      std::istringstream ss(val);
      ss >> st.modeIndex;
      std::getline(ss, st.modeRes);
      st.modeRes = strTrim(st.modeRes);
    } else if (key == "scale")
      st.scale = atof(val.c_str());
    else if (key == "rotation")
      st.rotation = atoi(val.c_str());
    else if (key == "vrr")
      st.vrr = val;
    else if (key == "hdr")
      st.hdr = val == "1";
    else if (key == "hdr-reported")
      st.hdrReported = val == "1";
    else if (key == "edid")
      st.identity = val;
    else if (key == "restore-geometry") {
      if (val == "mode") st.restoreGeometry = RestoreGeometry::ModeOnly;
      else if (val == "unchanged") st.restoreGeometry = RestoreGeometry::Unchanged;
      else {
        if (err) *err = "The display snapshot contains an unknown recovery scope";
        return false;
      }
    }
    else if (key == "geometry") {
      int gx = 0, gy = 0, gw = 0, gh = 0;
      char coma = 0, equis = 0;
      std::istringstream ss(val);
      if ((ss >> gx >> coma >> gy) && coma == ',' && (ss >> gw >> equis >> gh) && equis == 'x') {
        st.x = gx; st.y = gy; st.w = gw; st.h = gh;
        st.geom = true;
      }
    } else if (key == "otra") {
      Placement q{};
      int qx = 0, qy = 0;
      char coma = 0;
      std::istringstream ss(val);
      if ((ss >> q.name >> qx >> coma >> qy) && coma == ',' && !q.name.empty()) {
        q.x = qx; q.y = qy;
        if (otras) otras->push_back(q);
      }
    }
  }
  if (st.name.empty()) {
    if (err) *err = "instantanea invalida en " + p;
    return false;
  }
  return true;
}

std::string Panel::resolveOutput(const std::string &want, const std::vector<PanelState> *snapshot) {
  if (!want.empty()) return want;
  /* a candidate whose 3D is being tried, with no confirmed monitor connected: its output is known by its EDID */
  if (const std::string c = pantallas::trialConnector(); !c.empty()) return c;
  /* Only a monitor with the native mode of a 3D monitor (3840x2160) is valid: the first one in the list used to be returned even
     without it, and with two monitors connected the viewer ended up on the normal one, where the weave's dots look like a
     blurry image. */
  std::string porNombre, porModo;
  const auto displays = pantallas::lista();
  std::vector<PanelState> states;
  if (!snapshot) allOutputs(states);
  for (const PanelState &state : snapshot ? *snapshot : states) {
    if (state.modeRes.empty() || pickMode(state, 1e9) < 0) continue;
    if (std::any_of(displays.begin(), displays.end(), [&](const pantallas::Pantalla &p) {
      return p.conector == state.name && p.clase == pantallas::Con3D;
    })) return state.name;
    if (porNombre.empty() && supported::outputNamed(state.name)) porNombre = state.name;
    if (porModo.empty()) porModo = state.name;
  }
  if (!porNombre.empty() || !porModo.empty()) return porNombre.empty() ? porModo : porNombre;
  std::fprintf(stderr, "[aviso] ningun monitor conectado tiene modo 3840x2160: el 3D necesita el "
                       "panel del Odyssey, conectaolo o apaga el otro monitor\n");
  return std::string{};
}

std::string Panel::modeName(const PanelState &st, int modeIndex) {
  for (const auto &m : st.modes)
    if (m.first == modeIndex) return m.second;
  return {};
}
