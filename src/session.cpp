/* session.cpp — the monitor's hardware, display and keys shared by the two viewers. */
#include "session.h"

#include "ajuste.h"
#include "idioma.h"
#include "pantallas.h"
#include "panel_handoff.h"
#include "optics_release.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

/* (3.5.10) why nothing is woven, in the log and on the service's card */
static void tellLensAway(const lensowner::Report &board) {
  const std::string holder = lensowner::holderOf(board);
  std::fprintf(stderr, "[lente] The lens board is not usable by Linux: %s%s. No 3D is woven on this monitor\n",
               lensowner::describe(board).c_str(), holder.empty() ? "" : (", held by " + holder).c_str());
  std::string title;
  std::vector<std::string> lines;
  lensAwayNotice(board, holder, title, lines);
  ajuste::pedirAviso(title, lines, 10);
}

static const char *rotW(int r) {
  const char *w = Panel::rotationWord(r);
  return w ? w : "desconocida";
}

void Rig::bringUp(const ViewerOpts &o, bool deferOptics) {
  panelSetupFailed_ = false;
  ambiguousDevices_ = !o.noLens && pantallas::ambiguousLens(o.output, pantallas::lista());
  if (ambiguousDevices_) {
    std::fprintf(stderr, "[panel] Cannot select the correct lens among identical 3D outputs\n");
    return;
  }
  /* (3.5.10) weave belongs to whoever holds the lens board (lens_owner.h). Without it (passed to a virtual machine, unplugged,
     without its driver or its permission) nothing is touched and nothing is woven: before, this went on with a warning */
  lensAway_ = false;
  lensLost_ = false;
  if (!o.noLens && lensowner::gateEnabled()) {
    const lensowner::Report board = lensowner::look(pantallas::monitorOf(o.output)->lens.text());
    if (!lensowner::weaveAllowed(board.state)) {
      lensAway_ = true;
      tellLensAway(board);
      return;
    }
  }
  /* 1) panel mode: the weave demands pixel by pixel (scale 1, normal rotation, 3840x2160). */
  if (!o.noPanel) {
    if (!Panel::available()) {
      std::fprintf(stderr,
                   "[aviso] kscreen-doctor no esta disponible: deja el panel a 3840x2160, escala 1 y rotacion normal\n");
    } else {
      std::string err;
      std::vector<PanelState> todos;
      Panel::allOutputs(todos, &err);
      const std::string name = Panel::resolveOutput(o.output, &todos);
      const auto current = std::find_if(todos.begin(), todos.end(), [&](const PanelState &s) { return s.name == name; });
      if (name.empty() || current == todos.end()) {
        std::fprintf(stderr, "[aviso] no se pudo leer el estado del panel (%s): no se cambia el modo\n",
                     err.empty() ? name.c_str() : err.c_str());
      } else {
        PanelState st = *current;
        output = name;
        panelHdr = st.hdr ? 1 : 0;
        int idx = Panel::pickMode(st, o.hz);
        if (idx < 0) {
          std::fprintf(stderr, "[aviso] %s no tiene modo 3840x2160: no se cambia el modo\n", name.c_str());
        } else {
          /* Give notice if an earlier session was left without restoring (we touch nothing by ourselves: the user may have
             changed the display afterwards). */
          PanelState stale{};
          std::vector<Placement> staleOtras;   /* original places saved by that cut session */
          const bool hayStale = Panel::loadSnapshot(stale, nullptr, nullptr, &staleOtras) &&
                                stale.name == name &&
                                (stale.modeRes != st.modeRes || stale.scale != st.scale ||
                                 stale.rotation != st.rotation);
          /* If besides the panel is exactly in our 3D configuration, what we see is not the user's state but the residue of
             a session that died half way: the real state is the snapshot's, and the file must not be overwritten with the
             residue. */
          /* (v1.71) or at the rate ShaderBeam had put (Panel::noteRate) */
          const bool beamRate = hayStale && Panel::notedRate(name, st.modeRes) && stale.scale == st.scale && stale.rotation == st.rotation;
          const bool residual = beamRate || (hayStale && st.modeIndex == idx && st.scale == 1.0 && st.rotation == RotNone);
          /* (3.2.20) with no rate asked for, the monitor's own is the desktop's: in the residue of a cut session, the snapshot's */
          if (residual && o.hz <= 0) {
            PanelState desktop = st;
            desktop.modeRes = stale.modeRes, desktop.modeIndex = stale.modeIndex;
            if (const int own = Panel::pickMode(desktop, 0.0); own >= 0) idx = own;
          }
          const std::string nombreModo = Panel::modeName(st, idx);  /* the name is lost if we replace st */
          if (hayStale) {
            if (residual)
              std::fprintf(stderr,
                           "[aviso] el panel seguia en el modo 3D de una sesion anterior cortada: se devuelve el "
                           "estado guardado (modo %d %s, escala %g, rotacion %s)\n",
                           stale.modeIndex, stale.modeRes.c_str(), stale.scale, rotW(stale.rotation));
            else
              std::fprintf(stderr,
                           "[aviso] hay un estado del panel sin restaurar de otra sesion (modo %d %s, escala %g, "
                           "rotacion %s). Si quieres recuperarlo: spatialhub ctl panel restore\n",
                           stale.modeIndex, stale.modeRes.c_str(), stale.scale, rotW(stale.rotation));
          }
          /* Places of the other outputs. When the panel goes to scale 1 its logical area grows (here: from 2560x1440 to
             3840x2160) and if the other monitor is attached to the right, the two areas overlap by 1280 logical px: that
             strip is seen on both monitors at once and KWin resizes the video's window in the middle of the session. We
             move the other monitor in the SAME atomic order as the mode and give it back on leaving.
             Gate: ODYSSEYVK_LAYOUT=0 or --no-layout leave the desktop untouched. */
          /* Panel scale in 3D (v0.76). It always went to scale 1, and that changes the desktop's logical size. KWin keeps
             how each window was in each display configuration and restores it on going back to it: measured on 25 Nov, on
             entering 3D it took the video out of full screen (as it had been left the time before) and on leaving it put it
             back, and the browser (Zen) did not come out well from that back and forth. Scale 1 is not needed: with the
             desktop at 1.5 the viewer's window measures 2560x1440 logical and its canvas is the panel's 3840x2160 points
             (measured: «lienzo 3840x2160 fisicos, ventana logica 2560x1440»), and the video's window reaches 3840x2160 all
             the same (measured with `ctl capture-rate`: 2014x868 logical -> 3022x1303). So the panel keeps the desktop's scale and
             KWin has nothing to restore. `escala_3d = 1` in serve.conf (ODYSSEYVK_ESCALA_3D=1) goes back to the earlier
             way. */
          static const bool kEscalaUno = [] {
            const char *e = entornoOdyssey("ODYSSEYVK_ESCALA_3D");
            return e && std::atof(e) == 1.0;
          }();
          const double escalaEscritorio = residual ? stale.scale : st.scale;
          const double escala3d = (kEscalaUno || escalaEscritorio <= 0.0) ? 1.0 : escalaEscritorio;
          std::vector<Placement> movidas, originales;
          const char *noLayout = entornoOdyssey("ODYSSEYVK_LAYOUT");
          const bool dejar = o.noLayout || (noLayout && !std::strcmp(noLayout, "0"));
          if (!dejar) {
            int nw = 0, nh = 0;
            if (Panel::modeSize(st, idx, escala3d, nw, nh)) {
              movidas = Panel::despejar(todos, name, nw, nh);
              if (residual) {
                // The reused snapshot can only restore positions it already recorded.
                movidas.erase(std::remove_if(movidas.begin(), movidas.end(), [&](const Placement &move) {
                  return std::none_of(staleOtras.begin(), staleOtras.end(), [&](const Placement &savedPosition) {
                    return savedPosition.name == move.name;
                  });
                }), movidas.end());
              }
              for (const Placement &q : movidas) {
                for (const PanelState &s : todos)
                  if (s.name == q.name && s.geom) originales.push_back(Placement{s.name, s.x, s.y});
                std::printf("[panel] %s pasa a %d,%d: con el panel a %dx%d logicos las dos zonas se "
                            "montaban y esa franja se veia duplicada (al salir vuelve a su sitio)\n",
                            q.name.c_str(), q.x, q.y, nw, nh);
              }
              if (movidas.empty() && st.geom && st.w > 0 && st.w != nw)
                std::printf("[panel] el panel pasa de %dx%d a %dx%d logicos y el resto del escritorio"
                            " ya esta despejado: no se mueve nada\n", st.w, st.h, nw, nh);
            }
          }
          if (residual) st = stale;
          const auto &positions = residual ? staleOtras : originales;
          const PanelBackup backup{st, &positions, residual};
          /* HDR in 3D: the desktop's is always respected (experimental branch, 26 Nov). Up to v0.71 it was turned off on
             entering (with HDR the compositor mixes the channels and in the weave a point's three subpixels may belong to
             different eyes), but Rodolfo tried it on the panel on 25 Nov and with HDR the colours stop looking dry; since
             then it was asked for without an option. */
          /* if the panel is already in the mode, scale and rotation needed, no geometry order is sent: not a flicker, not a
             configuration change for KWin */
          const bool yaEsta = st.modeIndex == idx && std::fabs(st.scale - escala3d) < 1e-6 &&
                              st.rotation == RotNone && movidas.empty() && !residual;
          if (Panel::apply(name, idx, escala3d, RotNone, false, backup, &err, false, movidas.empty() ? nullptr : &movidas,
                           yaEsta)) {
            panelSinGeometria = yaEsta;
            saved = st;
            /* In the residual case the valid original places are the snapshot's: what is seen on the desktop now is already
               the moved desktop of the session that was cut. */
            otras = positions;
            panelApplied = true;
            Panel::clearRate();
            std::printf("[panel] %s: modo %d %s, escala %g%s, rotacion normal, HDR %s\n", name.c_str(), idx,
                        nombreModo.c_str(), escala3d,
                        yaEsta ? " (la del escritorio: no se cambia nada)" : "",
                        "como en el escritorio");
            if (!yaEsta) {
              std::printf("[panel] al salir se restaura el modo %d %s con escala %g y rotacion %s\n", saved.modeIndex,
                          saved.modeRes.c_str(), saved.scale, rotW(saved.rotation));
              usleep(400000); /* let KWin settle before creating the window */
            }
          } else {
            std::fprintf(stderr, "[panel] Could not prepare the 3D display: %s\n", err.c_str());
            panelSetupFailed_ = true;
            return;
          }
        }
        if (!st.vrr.empty() && st.vrr != "Never") {
          /* v1.11: the message says what is left set, not only what there was on the desktop */
          const char *e = entornoOdyssey("ODYSSEYVK_VRR_3D");
          const bool deja = e && (e[0] == '1' || e[0] == 's');
          if (deja)
            std::printf("[panel] sincronizacion adaptativa: %s, como en el escritorio (`vrr_en_3d = si`)\n", st.vrr.c_str());
          else
            std::printf("[panel] sincronizacion adaptativa: apagada durante el 3D (en el escritorio: %s; al salir vuelve)\n",
                        st.vrr.c_str());
        }
      }
    }
  }

  marcaArranque("panel");
  opticsPending_ = deferOptics;
  const ViewerOpts op = o;
  /* which monitor: its lens board, and whether it has a scaler, are its row's */
  const supported::Monitor *mon = pantallas::monitorOf(o.output.empty() ? output : o.output);
  noScalerInMonitor = !mon->scaler;
  hilo_ = std::thread([this, op, mon, deferOptics]() {
    const ViewerOpts &o = op;
    // Authenticate the lens in parallel with renderer startup.
    if (!o.noLens) {
      /* (3.5.10) the board was seen usable a moment ago; if it went away since, or its port does not open, the session leaves
         through the usual path (fallo) instead of weaving without the lens */
      const bool gate = lensowner::gateEnabled();
      std::string port = Lens::findPort(*mon);
      if (port.empty()) {
        std::fprintf(stderr, "[aviso] lens not found (USB %s): is the monitor's USB-B cable missing?\n", mon->lens.text().c_str());
        if (gate) {
          lensLost_ = true;
          tellLensAway(lensowner::look(mon->lens.text()));
        }
      } else if (!lens.open(port)) {
        std::fprintf(stderr, "[aviso] lens: %s\n", lens.lastError().c_str());
        if (gate) {
          lensowner::Report board = lensowner::look(mon->lens.text());
          if (lensowner::weaveAllowed(board.state)) board.state = lensowner::State::NoAccess;   /* sysfs looks fine, the port does not open */
          lensLost_ = true;
          tellLensAway(board);
        }
      } else {
        std::printf("[lente] %s\n", port.c_str());
        if (!lens.authenticate()) std::fprintf(stderr, "[aviso] lens authentication failed: %s\n", lens.lastError().c_str());
      }
    }
    /* (3.5.10) without the lens nothing else is touched: the scaler is not opened and the monitor is not put into 3D, only to
       be switched back to 2D while the session leaves */
    if (lensLost_) return;

    if (!o.noScaler && !mon->scaler) {
      std::printf("[scaler] %s: no scaler known, none is touched\n", mon->name);
    } else if (!o.noScaler) {
      scalerDevice_ = Scaler::findDevice();
      if (scalerDevice_.empty()) {
        std::fprintf(stderr, "[aviso] no se encontro el scaler (dispositivo SCSI con vendor GCREADER)\n");
      } else if (!scaler.open(scalerDevice_)) {
        std::fprintf(stderr, "[aviso] scaler: %s\n", scaler.lastError().c_str());
      }
    }
    if (!deferOptics) switchOnOptics();
  });
}

void Rig::esperar() {
  if (hilo_.joinable()) hilo_.join();
}

void Rig::switchOnOptics() {
  if (lens.isOpen()) {
    if (!lens.on()) std::fprintf(stderr, "[lente] Could not turn on the lens: %s\n", lens.lastError().c_str());
    lensOk = lens.state();
    std::printf("[lente] estado: %s\n", lensOk ? "3D" : "2D");
  }
  marcaArranque("lente");
  if (scaler.deviceFd() >= 0) {
    if (scaler.set3d(true)) {
      scalerOn = true;
      std::printf("[scaler] %s: modo 3D activado (resid %d)\n", scalerDevice_.c_str(), scaler.ultimoResid());
    } else {
      scalerIncierto_ = true;   // The monitor may have received a command it did not acknowledge.
      std::fprintf(stderr, "[scaler] Could not confirm 3D mode: %s\n", scaler.lastError().c_str());
    }
  }
  marcaArranque("scaler");
}

bool Rig::enableOpticsAfterFrame() {
  esperar();
  if (!opticsPending_) return true;
  if (lensLost_) {   /* (3.5.10) the lens board's port was lost while starting: the scaler is not switched to 3D */
    opticsPending_ = false;
    return false;
  }
  opticsPending_ = false;
  switchOnOptics();
  return lensOk && !fallo();
}

namespace {

bool matchingFull3DMode(const PanelState &saved, const PanelState &current, double hz) {
  return !saved.modeRes.empty() && current.modeRes == saved.modeRes &&
         current.modeIndex >= 0 && current.modeIndex == Panel::pickMode(current, hz) && current.rotation == RotNone &&
         std::fabs(current.scale - saved.scale) < 1e-6;
}

}  // namespace

bool Rig::canHoldForFull3D(double hz) {
  if (!panelApplied || !panelSinGeometria || rateOwed || !lensOk || (!noScalerInMonitor && !scalerOn)) return false;
  PanelState snapshot, current;
  std::vector<Placement> placements;
  return Panel::loadSnapshot(snapshot, nullptr, nullptr, &placements) && placements.empty() &&
         snapshot.name == output && snapshot.modeRes == saved.modeRes && snapshot.scale == saved.scale &&
         Panel::query(output, current) && matchingFull3DMode(snapshot, current, hz) && lens.state();
}

bool Rig::takeFromVideo(const ViewerOpts &opts, int channel, std::string &err) {
  if (opts.no3d || opts.noLens || opts.noPanel || opts.noScaler || opts.output.empty()) {
    err = "the viewer is not configured to manage the 3D display";
    return false;
  }
  PanelState snapshot, current;
  std::vector<Placement> placements;
  if (!Panel::loadSnapshot(snapshot, nullptr, &err, &placements)) {
    err = "cannot read the original display configuration: " + err;
    return false;
  }
  if (!placements.empty() || snapshot.name != opts.output) {
    err = "the saved display configuration belongs to another layout or output";
    return false;
  }
  if (!Panel::query(opts.output, current, &err) || !matchingFull3DMode(snapshot, current, opts.hz)) {
    err = "the active display mode could not be verified (" + snapshot.modeRes + " -> " + current.modeRes + ") " + err;
    return false;
  }

  const auto *monitor = pantallas::monitorOf(opts.output);
  panelhandoff::Fd lensFd, scalerFd;
  if (!panelhandoff::receive(channel, monitor->scaler, lensFd, scalerFd)) {
    err = "the previous viewer did not deliver the expected device handles";
    return false;
  }
  lens.adoptDeviceFd(lensFd.release());
  if (monitor->scaler) scaler.adoptDeviceFd(scalerFd.release());

  saved = snapshot;
  output = opts.output;
  panelHdr = current.hdr ? 1 : 0;
  panelApplied = panelSinGeometria = lensOk = true;
  noScalerInMonitor = !monitor->scaler;
  scalerOn = monitor->scaler;
  std::printf("[full3d] keeping the active 3D mode on %s\n", output.c_str());
  return true;
}

void Rig::stopOptics() {
  esperar();   /* (v1.12) if the lens or the scaler are still being set, let them finish first */
  if (scalerOn || scalerIncierto_) {
    /* (v1.16, PR #2) also if the switch-on was not confirmed: the monitor may have got it */
    if (optics::turnOff(scaler, [&] { return scaler.set3d(false); }))
      std::printf("[scaler] 3D mode off (resid %d)\n", scaler.ultimoResid());
    else std::fprintf(stderr, "[aviso] Could not confirm 3D mode off: %s\n", scaler.lastError().c_str());
    scalerOn = false;
    scalerIncierto_ = false;
  }
  scaler.close();
  if (lens.isOpen()) {
    if (!opticsPending_) {
      if (optics::turnOff(lens, [&] { return lens.off(); })) std::printf("[lente] Returned to 2D\n");
      else std::fprintf(stderr, "[lente] The lens did not confirm the return to 2D\n");
    }
    lens.close();
  }
  lensOk = false;
  opticsPending_ = false;
}

void Rig::shutDown() {
  stopOptics();
  if (panelApplied) {
    std::string err;
    const RestoreGeometry geometry = !panelSinGeometria ? RestoreGeometry::All :
                                     rateOwed ? RestoreGeometry::ModeOnly : RestoreGeometry::Unchanged;
    if (Panel::restore(saved, &err, otras.empty() ? nullptr : &otras, geometry)) {
      if (panelSinGeometria && !rateOwed)
        std::printf("[panel] el modo y la escala no se tocaron: nada que devolver (solo HDR y sincronizacion, si cambiaron)\n");
      else if (geometry == RestoreGeometry::ModeOnly)
        std::printf("[panel] Restored the saved refresh on %s\n", saved.name.c_str());
      else
      std::printf("[panel] restaurado: modo %d %s, escala %g, rotacion %s\n", saved.modeIndex, saved.modeRes.c_str(),
                  saved.scale, rotW(saved.rotation));
      for (const Placement &q : otras)
        std::printf("[panel] %s devuelta a %d,%d\n", q.name.c_str(), q.x, q.y);
    } else {
      std::fprintf(stderr, "[aviso] no se pudo restaurar el panel: %s\n", err.c_str());
      std::fprintf(stderr, "[panel] The display snapshot is still saved. Retry with `spatialhub ctl panel restore`.\n");
    }
    panelApplied = false;
    rateOwed = false;
  }
}

/* ---------------- display ---------------- */

GLFWmonitor *pickMonitor(const std::string &output, bool requireMatch) {
  int n = 0;
  GLFWmonitor **ms = glfwGetMonitors(&n);
  for (int i = 0; i < n; i++)
    if (!output.empty() && output == glfwGetMonitorName(ms[i])) return ms[i];
  if (requireMatch && !output.empty()) return nullptr;
  for (int i = 0; i < n; i++) { /* if the name does not match, the panel with a 4K mode */
    int nm = 0;
    const GLFWvidmode *modes = glfwGetVideoModes(ms[i], &nm);
    for (int j = 0; j < nm; j++)
      if (supported::nativeSize(modes[j].width, modes[j].height)) return ms[i];
  }
  return glfwGetPrimaryMonitor();
}

int refreshOf(GLFWmonitor *mon, double wantHz) {
  if (wantHz <= 0.0) {   /* (3.2.20) none asked for: the one the monitor is at */
    const GLFWvidmode *own = glfwGetVideoMode(mon);
    return own ? own->refreshRate : 0;
  }
  int n = 0;
  const GLFWvidmode *modes = glfwGetVideoModes(mon, &n);
  int best = 0;
  double bestd = 1e9;
  for (int i = 0; i < n; i++) {
    double d = std::fabs((double)modes[i].refreshRate - wantHz);
    if (d < bestd) {
      bestd = d;
      best = modes[i].refreshRate;
    }
  }
  const GLFWvidmode *cur = glfwGetVideoMode(mon);
  return best > 0 ? best : (cur ? cur->refreshRate : 0);
}

/* ---------------- keys ---------------- */

bool tuningKey(WeaveTuning &t, int key, const char **tag, int mods) {
  *tag = nullptr;
  static char etiqueta[48];   /* for the labels with a number (the ramps) */
  switch (key) {
    case GLFW_KEY_3:
      t.weave = !t.weave;
      *tag = "3D/2D";
      break;
    case GLFW_KEY_F:
      t.swapLR = !t.swapLR;
      *tag = "invertir";
      break;
    case GLFW_KEY_LEFT:
      t.align -= 0.002f;
      *tag = "fase -";
      break;
    case GLFW_KEY_RIGHT:
      t.align += 0.002f;
      *tag = "fase +";
      break;
    case GLFW_KEY_PAGE_UP:
      t.pitch += 0.0002f;
      *tag = "paso +";
      break;
    case GLFW_KEY_PAGE_DOWN:
      t.pitch -= 0.0002f;
      *tag = "paso -";
      break;
    case GLFW_KEY_UP:
      t.xtalkDyn += 0.002f;
      *tag = "crosstalk +";
      break;
    case GLFW_KEY_DOWN:
      t.xtalkDyn -= 0.002f;
      *tag = "crosstalk -";
      break;
    case GLFW_KEY_COMMA:
      t.filterSlope = t.filterSlope < 0.5f ? 0.0f : t.filterSlope - 0.5f;
      *tag = "filtro -";
      break;
    case GLFW_KEY_PERIOD:
      t.filterSlope += 0.5f;
      *tag = "filtro +";
      break;
    case GLFW_KEY_9:
      t.conv -= 0.0005f;
      *tag = "conv -";
      break;
    case GLFW_KEY_0:
      t.conv += 0.0005f;
      *tag = "conv +";
      break;
    /* Pitch of the written grid. If it does not match the real pitch of the panel's lens, ours and the lens's beat and
       thick bands come out across the whole image; these two pairs of keys move the clean phase ramp (the same for the
       three channels) on top of the configuration's `rampa_x`/`rampa_y`, so it can be tuned by eye looking at the panel.
       Fine step with Shift (v0.59). The coarse one (0.0004 cycles per pixel) runs the phase 1.5 cycles from one edge to the
       other of the 3840 px: between one press and the next the good point is skipped. For no band to be left on the screen
       the phase has to drift less than 0.1 cycle from edge to edge, that is a pitch error below 0.1/3840 = 2.6e-5. The fine
       one is 2e-5: 0.077 cycles of drift per press, below that tolerance. */
    case GLFW_KEY_LEFT_BRACKET:
    case GLFW_KEY_RIGHT_BRACKET:
    case GLFW_KEY_SEMICOLON:
    case GLFW_KEY_APOSTROPHE: {
      const bool fino = (mods & GLFW_MOD_SHIFT) != 0;
      const float paso = fino ? 0.00002f : 0.0004f;
      const bool enX = key == GLFW_KEY_LEFT_BRACKET || key == GLFW_KEY_RIGHT_BRACKET;
      const float signo = (key == GLFW_KEY_LEFT_BRACKET || key == GLFW_KEY_SEMICOLON) ? -1.0f : 1.0f;
      float &r = enX ? t.rampaDX : t.rampaDY;
      r += signo * paso;
      if (std::fabs(r) < 1e-7f) r = 0.0f;   /* so that going back to zero does not leave a -0.000000 */
      std::snprintf(etiqueta, sizeof etiqueta, "rampa_%s %+.6f sobre la config%s", enX ? "x" : "y", r,
                    fino ? " (fino)" : "");
      *tag = etiqueta;
      break;
    }
    /* Single-eye pattern: see `unOjo` in weave.h. */
    case GLFW_KEY_B:
      t.unOjo = (t.unOjo + 1) % 3;
      *tag = t.unOjo == 0 ? "patron de un ojo apagado: imagen normal"
           : t.unOjo == 1 ? "un ojo: blanco a la vista izquierda (cierra un ojo)"
                          : "un ojo: blanco a la vista derecha (cierra un ojo)";
      break;
    /* Layers by depth. A single key (the relief) forces a choice between a background set back and a strong foreground;
       here the two sides of the rest plane are separated, which is how the Windows converter brings it. `j`/`k` move what
       is BEHIND the screen and `u`/`i` what is IN FRONT. Limit 0.2..2.0: outside it the relief leaves the lens's budget and
       all one gets is sore eyes. The official limit per eye is imposed afterwards, in the shader, so a background at 2.0
       does not go past 9.98 points inwards. */
    case GLFW_KEY_J:
    case GLFW_KEY_K:
    case GLFW_KEY_U:
    case GLFW_KEY_I: {
      const auto topeGan = [](float v) { return v < 0.2f ? 0.2f : (v > 2.0f ? 2.0f : v); };
      if (key == GLFW_KEY_J) t.ganFondo = topeGan(t.ganFondo - 0.05f);
      if (key == GLFW_KEY_K) t.ganFondo = topeGan(t.ganFondo + 0.05f);
      if (key == GLFW_KEY_U) t.ganFrente = topeGan(t.ganFrente - 0.05f);
      if (key == GLFW_KEY_I) t.ganFrente = topeGan(t.ganFrente + 0.05f);
      t.capaTocada = true;
      std::snprintf(etiqueta, sizeof etiqueta, "fondo %.2f · frente %.2f", t.ganFondo, t.ganFrente);
      *tag = etiqueta;
      break;
    }
    /* Push per layer: a FIXED shift, in panel points, added to the relief each band already has. It serves to take a whole
       band to a given plane (subtitles and windows to the front, the background of the shot sunk) without depending on the
       rest plane; it is the `far_diff_popup -1.0` of `scene_dspr` and the `depth_offset` of the `overlay` layer of
       `degraph` in the Windows config. Positive = out of the screen. It is limited to 12 points because that is exactly the
       official outward limit (9.98 inwards) and going beyond is not seen. */
    case GLFW_KEY_H:
    case GLFW_KEY_L:
    case GLFW_KEY_Y:
    case GLFW_KEY_O: {
      const auto topeEmp = [](float v) { return v < -12.0f ? -12.0f : (v > 12.0f ? 12.0f : v); };
      if (key == GLFW_KEY_H) t.empFondo = topeEmp(t.empFondo - 0.5f);
      if (key == GLFW_KEY_L) t.empFondo = topeEmp(t.empFondo + 0.5f);
      if (key == GLFW_KEY_Y) t.empFrente = topeEmp(t.empFrente - 0.5f);
      if (key == GLFW_KEY_O) t.empFrente = topeEmp(t.empFrente + 0.5f);
      t.capaTocada = true;
      std::snprintf(etiqueta, sizeof etiqueta, "empuje fondo %+.1f · frente %+.1f puntos",
                    t.empFondo, t.empFrente);
      *tag = etiqueta;
      break;
    }
    /* Two planes. `g` raises and `v` lowers the hardness with which the depth map is squashed towards the only TWO values
       in the frame (a background and a foreground): the image is left in two sheets with their own shift, which is how the
       Nintendo 3DS treats it. At 0 the usual continuous depth goes on, which is how the program starts. The sheets already
       placed are moved with the earlier pairs: `j`/`k` and `u`/`i` to stretch them, `h`/`l` and `y`/`o` to take a whole
       sheet to a fixed plane. */
    case GLFW_KEY_G:
    case GLFW_KEY_V: {
      const auto topeDureza = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
      if (key == GLFW_KEY_G) t.planos = topeDureza(t.planos + 0.1f);
      if (key == GLFW_KEY_V) t.planos = topeDureza(t.planos - 0.1f);
      std::snprintf(etiqueta, sizeof etiqueta, "dos planos %.1f%s", t.planos,
                    t.planos <= 0.0f ? " (relieve continuo)" : "");
      *tag = etiqueta;
      break;
    }
    /* Intermediate samples between the two sheets. With low hardness the middle stretch is a ramp and the gradient from one
       layer to the other is noticeable; `n` adds an intermediate level with its own plateau (there the centre looks solid)
       and `x` removes it. The step between levels is still narrow and smooth, so the edge neither breaks nor flickers.
       Without hardness there are no sheets. */
    case GLFW_KEY_N:
    case GLFW_KEY_X: {
      if (t.planos <= 0.0f) {
        *tag = "sin dureza no hay laminas: subela con `g`";
        break;
      }
      if (key == GLFW_KEY_N) t.muestras = t.muestras < 3 ? t.muestras + 1 : 3;
      else t.muestras = t.muestras > 0 ? t.muestras - 1 : 0;
      if (t.muestras == 0) {
        *tag = "sin muestras: la rampa continua de siempre";
        break;
      }
      std::snprintf(etiqueta, sizeof etiqueta, "%d muestra%s intermedia%s", t.muestras,
                    t.muestras > 1 ? "s" : "", t.muestras > 1 ? "s" : "");
      *tag = etiqueta;
      break;
    }
    case GLFW_KEY_8:
      t.conv = 0.0f;
      t.align = 0.0f;
      t.pitch = 1.0f;
      t.xtalkDyn = 0.0f;
      t.rampaDX = 0.0f;
      t.rampaDY = 0.0f;
      t.unOjo = 0;
      *tag = "reiniciar";
      break;
    default:
      break;
  }
  return *tag != nullptr;
}

/* ---------------- CPU test pattern ---------------- */

namespace {
inline void px(std::vector<uint8_t> &img, int w, int x, int y, uint8_t r, uint8_t g, uint8_t b) {
  if (x < 0 || y < 0 || x >= w) return;
  size_t o = ((size_t)y * (size_t)w + (size_t)x) * 4u;
  if (o + 3 >= img.size()) return;
  img[o] = r, img[o + 1] = g, img[o + 2] = b, img[o + 3] = 255;
}
inline void rect(std::vector<uint8_t> &img, int w, int h, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g,
                 uint8_t b) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      if (y >= 0 && y < h) px(img, w, x, y, r, g, b);
}
/* colour by index, like the hsv() of the OpenGL pattern */
inline void hue(int i, uint8_t &r, uint8_t &g, uint8_t &b) {
  float hh = (float)i / 9.0f;
  float c[3];
  for (int k = 0; k < 3; k++) {
    float x = std::fabs(std::fmod(hh * 6.0f + (float)k * 2.0f, 6.0f)) - 3.0f;
    x = std::fabs(x) - 1.0f;
    x = x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
    c[k] = 0.25f + 0.75f * (1.0f - x);
  }
  r = (uint8_t)(c[0] * 255.0f);
  g = (uint8_t)(c[1] * 255.0f);
  b = (uint8_t)(c[2] * 255.0f);
}
}  // namespace

void makeTestSbs(std::vector<uint8_t> &img, int w, int h, double t, double parallax) {
  img.assign((size_t)w * (size_t)h * 4u, 0);
  const int hw = w / 2;
  for (int eye = 0; eye < 2; eye++) {
    const int ox = eye * hw;
    const double s = eye == 0 ? 1.0 : -1.0;  /* the other eye, shifted the opposite way */
    for (int y = 0; y < h; y++) {
      float fy = (float)(h - 1 - y); /* like gl_FragCoord: 0 at the bottom, so that the drawing matches */
      for (int x = 0; x < hw; x++) {
        float pxx = (float)x, pyy = fy;
        uint8_t r = 13, g = 13, b = 15;
        /* reference grid on the screen plane */
        float gx = std::fmod(pxx + (float)(s * 0.0), 96.0f), gy = std::fmod(pyy, 96.0f);
        if (gx < 2.0f || gy < 2.0f) r = g = b = 51;
        /* depth staircase: 9 squares, each one with another disparity (one oscillates) */
        for (int i = 0; i < 9; i++) {
          double disp = ((double)i - 4.0) * 14.0 + (i == 4 ? 12.0 * std::sin(t * 0.9) : 0.0);
          double cx = (double)hw * ((double)i + 0.5) / 9.0 + s * disp;
          double cy = (double)h * 0.55;
          if (std::fabs(pxx - cx) < 66.0 && std::fabs(pyy - cy) < 66.0) hue(i, r, g, b);
        }
        /* cross on the screen plane */
        double ccx = hw * 0.5, ccy = h * 0.86;
        if ((std::fabs(pxx - ccx) < 3.0 && std::fabs(pyy - ccy) < 40.0) ||
            (std::fabs(pyy - ccy) < 3.0 && std::fabs(pxx - ccx) < 40.0))
          r = g = b = 255;
        /* two vertical marks with strong disparity: they must fuse in front */
        if (std::fabs(pxx - (hw * 0.5 - s * parallax)) < 3.0 && std::fabs(pyy - h * 0.16) < 50.0) r = g = b = 255;
        /* R/G/B bars without disparity: they serve to see the weave's per-channel alignment */
        if (pyy > 70.0 && pyy < 114.0) {
          float tt = (pxx - hw * 0.30f) / (hw * 0.40f);
          if (tt > 0.0f && tt < 1.0f) {
            if (tt < 0.333f)
              r = 255, g = b = 0;
            else if (tt < 0.666f)
              g = 255, r = b = 0;
            else
              b = 255, r = g = 0;
          }
        }
        px(img, w, ox + x, y, r, g, b);
      }
    }
  }
  (void)rect;
}

void lensAwayNotice(const lensowner::Report &r, const std::string &holder, std::string &title, std::vector<std::string> &lines) {
  using lensowner::State;
  lines.clear();
  switch (r.state) {
    case State::Claimed:
    case State::OtherDriver:
      title = idioma::tr("La lente 3D está en uso por otro sistema");
      lines.push_back(!holder.empty()                 ? idioma::trf("La tiene {}.", {holder})
                      : r.state == State::OtherDriver ? idioma::trf("Su placa está con el controlador {}.", {r.driver})
                                                      : std::string(idioma::tr("Por ejemplo, la máquina virtual.")));
      lines.push_back(idioma::tr("El 3D de este monitor espera a que vuelva a Linux."));
      break;
    case State::Unbound:
      title = idioma::tr("La placa de la lente 3D no tiene controlador");
      lines.push_back(idioma::tr("Puede estar pasando a otro sistema, como la máquina virtual."));
      lines.push_back(idioma::tr("El 3D de este monitor espera a que vuelva a Linux."));
      break;
    case State::NoAccess:
      title = idioma::tr("No se puede abrir la lente 3D");
      lines.push_back(idioma::trf("Falta permiso sobre {} (las reglas de udev de SpatialHub).", {"/dev/" + r.tty}));
      lines.push_back(idioma::tr("Sin la lente, el 3D no se muestra en ese monitor."));
      break;
    case State::Absent:
    case State::Usable:
      title = idioma::tr("No se encuentra la placa de la lente 3D");
      lines.push_back(idioma::tr("¿Falta el cable USB-B del monitor, o la tiene la máquina virtual?"));
      lines.push_back(idioma::tr("Sin la lente, el 3D no se muestra en ese monitor."));
      break;
  }
}

void lensBackNotice(std::string &title, std::vector<std::string> &lines) {
  title = idioma::tr("La lente 3D vuelve a estar en Linux");
  lines = {idioma::tr("El 3D de este monitor funciona otra vez.")};
}
