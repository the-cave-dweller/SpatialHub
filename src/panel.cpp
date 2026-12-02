#include "panel.h"
#include "pantallas.h"
#include "util.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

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

static std::string ksd(const std::string &args) {
  std::string out;
  runCapture("kscreen-doctor " + args + " 2>&1", out);
  return stripAnsi(out);
}

bool Panel::available() {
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
    if (line.rfind("Modes:", 0) == 0) {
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
      cur->hdr = line.find("enabled") != std::string::npos;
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
  for (const auto &m : st.modes) {
    double hz = hzOf(m.second);
    if (hz <= 0) continue;
    if (!nativeMode(m.second)) continue; /* only the panel's native mode */
    double diff = preferHz > 0 ? std::abs(hz - preferHz) : std::abs(hz - 120.0);
    if (hz > preferHz + 0.5 && preferHz > 0) diff += 100.0; /* penalises exceeding the requested rate */
    if (diff < bestDiff) {
      bestDiff = diff;
      best = m.first;
    }
  }
  return best;
}

bool Panel::apply(const std::string &out, int modeIndex, double scale, int rotation, bool disableHdr,
                  std::string *err, bool dryRun, const std::vector<Placement> *movidas, bool sinGeometria) {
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
  std::string r = sinGeometria ? std::string() : ksd(args.str());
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
  if (!r.empty() && r.find("Unable to parse") != std::string::npos) {
    if (err) *err = r;
    return false;
  }
  return true;
}

bool Panel::soloModo(const std::string &out, int modeIndex, std::string *err) {
  if (out.empty() || modeIndex < 0) return false;
  const std::string r = ksd("output." + out + ".mode." + std::to_string(modeIndex));
  if (r.find("Unable to parse") != std::string::npos || r.find("rror") != std::string::npos) {
    if (err) *err = r;
    return false;
  }
  return true;
}

bool Panel::restore(const PanelState &st, std::string *err, const std::vector<Placement> *otras, bool sinGeometria) {
  if (st.name.empty()) return true;
  std::ostringstream args;
  if (!sinGeometria) {
    PanelState now;
    if (!query(st.name, now, err)) return false;
    const int mode = st.modeRes.empty() ? st.modeIndex : modeNumber(now, st.modeRes);
    if (mode >= 0) args << "output." << st.name << ".mode." << mode << " ";
    else std::fprintf(stderr, "[panel] %s no longer has the mode %s: it stays at %s\n", st.name.c_str(), st.modeRes.c_str(), now.modeRes.c_str());
  }
  args << "output." << st.name << ".scale." << st.scale;
  if (const char *rot = rotationWord(st.rotation))
    args << " output." << st.name << ".rotation." << rot;
  if (otras)
    for (const Placement &q : *otras)
      args << " output." << q.name << ".position." << q.x << "," << q.y;
  std::string r = sinGeometria ? std::string() : ksd(args.str());
  if (st.hdr) ksd("output." + st.name + ".hdr.enable");
  if (st.vrr == "Always")
    ksd("output." + st.name + ".vrrpolicy.always");
  else if (st.vrr == "Automatic")
    ksd("output." + st.name + ".vrrpolicy.automatic");
  return r.find("Unable to parse") == std::string::npos;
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

bool Panel::saveSnapshot(const PanelState &st, std::string *path, std::string *err,
                         const std::vector<Placement> *otras) {
  std::string p = snapshotPath();
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(p).parent_path(), ec);
  std::ofstream os(p, std::ios::trunc);
  if (!os) {
    if (err) *err = "no se pudo escribir " + p;
    return false;
  }
  char num[32];
  std::snprintf(num, sizeof(num), "%g", st.scale);
  os << "output=" << st.name << "\n"
     << "mode=" << st.modeIndex << " " << st.modeRes << "\n"
     << "scale=" << num << "\n"
     << "rotation=" << st.rotation << "\n"
     << "vrr=" << st.vrr << "\n"
     << "hdr=" << (st.hdr ? 1 : 0) << "\n";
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
  os.close();
  if (path) *path = p;
  return true;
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

bool Panel::clearSnapshot(std::string *path) {
  std::string p = snapshotPath();
  if (path) *path = p;
  std::error_code ec;
  std::filesystem::remove(std::filesystem::path(p), ec);
  return !ec;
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
