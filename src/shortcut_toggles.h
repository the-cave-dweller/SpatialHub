/* shortcut_toggles.h — (2.7.5) what the «Efectos» and «Renderizado neuronal» shortcuts switch, shared by the viewer (a game
   or a video in its 3D) and the service (the Full 3D desktop, where the service holds the shortcuts).

   Efectos (Meta+Shift+E): the shader effects of what is in sight. A game or a video: the general switch of its ReShade
   effects (the game's own file, or the one shared by every game; the videos' own; the Full 3D desktop's own, effects/desktop.conf,
   whose chain the Full 3D viewer runs on the whole desktop since 2.7.5). ShaderBeam is not touched: it has its own switch.
   Renderizado neuronal (Meta+Shift+N): the neural pass of what is in sight. A game: the plugin inside the game (its own
   section of neural.conf, which the layer reads every second); a video or the desktop: the viewer's pass ([video],
   [desktop]). They are two keys because the two cost very different amounts and are compared separately.

   Both only write the settings files the panel writes; whoever applies them reads them live. They return the sentence the
   toast shows, in Spanish (it goes through idioma::tr). */
#pragma once

#include "efectos.h"
#include "idioma.h"
#include "neural_plugin_ctl.h"
#include "neural_viewer_host.h"

#include <string>

namespace shortcuttoggles {

enum class Content { Desktop, Video, Game };

struct Result {
  bool ok = false;
  bool on = false;
  std::string said;   /* the toast */
  std::string log;    /* English, for the log */
};

/* `app`: the game's Steam app id (empty: every game's shared effects) */
inline Result toggleEffects(Content content, const std::string &app) {
  Result r;
  std::string err;
  if (content == Content::Desktop) {
    efectos::Ajustes a = efectos::cargar(efectos::kDesktop);
    a.puestos = !a.puestos;
    r.on = a.puestos;
    r.ok = efectos::guardar(efectos::kDesktop, a, &err);
    r.log = std::string("the desktop's effects ") + (r.on ? "on" : "off");
  } else {
    const std::string owner = content == Content::Video ? std::string(efectos::kVideos) : app;
    efectos::Ajustes a = efectos::cargar(owner);
    a.puestos = !a.puestos;
    r.on = a.puestos;
    r.ok = efectos::guardar(a.propio || content == Content::Video ? owner : std::string(), a, &err);
    r.log = std::string(content == Content::Video ? "the videos' effects " : a.propio ? "the game's effects " : "every game's effects ") +
            (r.on ? "on" : "off");
  }
  r.said = r.ok ? std::string(idioma::tr(r.on ? "Efectos encendidos" : "Efectos apagados")) : idioma::trf("no se pudo guardar: {}", {err});
  if (!r.ok) r.log += " (not saved: " + err + ")";
  return r;
}

/* `screen`: the viewer's screen key for a video (empty: the 3D monitor); the desktop is always the 3D monitor's.
   (2.7.7) The other screens' switches are not touched: which one runs is decided while the viewers run (neural_viewer_host.h) */
inline Result toggleNeural(Content content, const std::string &app, const std::string &screen = std::string()) {
  Result r;
  std::string err;
  if (content == Content::Game && !app.empty()) {
    neuralown::Settings s = neuralown::read(app);
    s.enabled = !s.enabled;
    r.on = s.enabled;
    r.ok = neuralown::write(app, s, &err);
    r.log = std::string("in-game neural rendering of ") + app + (r.on ? " on" : " off");
  } else {
    const std::string section = neuralviewer::sectionOf(content == Content::Desktop ? neuralviewer::Desktop : neuralviewer::Video, std::string(),
                                                        content == Content::Desktop ? std::string() : screen);
    neuralviewer::Settings s = neuralviewer::read(section);
    if (!s.own) s = neuralviewer::starting(content == Content::Desktop ? neuralviewer::Desktop : neuralviewer::Video, s.reuseEdits);
    s.enabled = !s.enabled;
    r.on = s.enabled;
    r.ok = neuralviewer::write(section, s, &err);
    r.log = "the viewer's neural pass [" + section + "]" + (r.on ? " on" : " off");
  }
  r.said = r.ok ? std::string(idioma::tr(r.on ? "Renderizado neuronal encendido" : "Renderizado neuronal apagado"))
                : idioma::trf("no se pudo guardar: {}", {err});
  if (!r.ok) r.log += " (not saved: " + err + ")";
  return r;
}

/* (2.7.7) Meta+Shift+N on the screen where it is pressed (KWin's active output: the pointer's, or the focused window's), for
   whatever a viewer shows there. `claims`: the viewers running (neuralviewer::claimsNow); `pressedOn`: that output, empty
   when it is not known; `here`: the claim of the one asking (nullptr: the service, on the Full 3D desktop). Returns the claim
   whose pass the key is for, or nullptr for the asker's own */
inline const neuralviewer::Claim *neuralTarget(const std::vector<neuralviewer::Claim> &claims, const std::string &pressedOn,
                                               const std::string &ownOutput) {
  if (pressedOn.empty() || pressedOn == ownOutput) return nullptr;
  return neuralviewer::claimOn(claims, pressedOn);
}
/* the switch of the pass a claim shows: a game's in-game renderer (as on its own screen), a video's, or the desktop's */
inline Result toggleNeuralOf(const neuralviewer::Claim &c) {
  const Content content = c.content == neuralviewer::Game ? Content::Game : c.content == neuralviewer::Video ? Content::Video : Content::Desktop;
  return toggleNeural(content, c.app, c.screen);
}

}  // namespace shortcuttoggles
