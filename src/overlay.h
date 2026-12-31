/* overlay.h — the hub's interface put ON TOP of a full-screen video.
   Wayland has no "keep this window on top" order: a normal window is always covered by another one that is full screen, and
   KDE's notifications stay behind the video (or end up filed under «do not disturb»), so they are no use to choose the 3D.
   This file uses the wlr-layer-shell protocol, which does allow an «overlay» layer above everything: the notice card is seen
   and can be clicked with the mouse, and it does not steal the keyboard (the player still rules with the keys).
   It is drawn on the CPU with the same geometry, the same fonts and the same colours as the Vulkan interface (vkui.h's
   classes), so it is identical to the hub's pill. */
#ifndef ODYSSEY_OVERLAY_H
#define ODYSSEY_OVERLAY_H

#include <cstdint>
#include <atomic>
#include <memory>

#include "vkui.h"
#include <string>
#include <utility>
#include <vector>

namespace gameintro { struct Cover; }
struct DesktopDepthPointer;

class Overlay {
public:
  Overlay();
  ~Overlay();
  Overlay(const Overlay &) = delete;
  Overlay &operator=(const Overlay &) = delete;

  /* Connects to the compositor and binds the overlay layer. Returns false if the compositor does not offer wlr-layer-shell
     (in that case the service will go on giving notice through the notification centre). */
  // Called by the service on a short-lived worker. Uses a private Wayland
  // connection and a surface which never accepts keyboard or pointer input.
  static bool showGameIntro(const std::string &output, const gameintro::Cover &art, const std::string &title,
                            bool animate, bool track, const std::atomic<bool> &cancelled);
  bool open(std::string *err = nullptr);
  bool available() const;
  bool openDesktopBeam(const std::string &output, int alpha);

  /* Descriptor for poll() and the way to move the event machine. */
  int fd() const;
  int dispatchPending();
  int waitAndDispatch(int timeoutMs);

  /* Shows the notice card (bottom right, like the hub's). `botones` are «key, text» pairs: the recognised keys are sbs, tb,
     flat and no. */
  void showAsk(const std::string &titulo, const std::string &cuerpo);
  // A passive guide centered vertically on the right edge.
  void showPadHints(bool keyboard, bool keyboardUp, bool video, bool youtube, bool collapsed, bool capturedOutput);
  bool showPadWindowFrame(const padframe::Layout &frame, bool flat, const std::array<float, 3> &accent,
                          const std::string &captureViewer = {});
  bool padWindowHasAnchor() const;
  bool padWindowPointerOnControl() const;
  void movePadWindowFrame(int x, int y);
  void showGameGuide(pad::GameGuideView view);
  void hideAsk();
  bool askVisible() const;

  /* state of the "save the kind and do not ask again" checkbox */
  bool remember() const;
  void setRemember(bool v);

  /* Action clicked with the mouse since the last call (empty if nobody clicked):
     "sbs", "tb", "flat" or "close". */
  std::string takeAction();

  /* ---- the settings panel (v0.84) -------------------------------------------------------- The same layer, but in the
     centre of the screen and with the floating panel instead of the card. Whoever shows it fills the rows in
     `hud().state()` (src/preferencias.cpp), puts it with `showPanel` and collects the mouse's hits with `takeGolpe`.
     `grande` draws it at double size: it is for when there is a video in 3D underneath and the panel is seen through the
     lens. */
  /* the click on the veil, outside the panel (experimental branch): whoever shows the panel closes it and the game
     underneath gets control back */
  static constexpr int kClicFuera = -100;
  struct Golpe {
    int tipo = 0;          /* a Hud::Hit: HitPanelCerrar, HitPanelPestana or HitPanelItem (or kClicFuera) */
    int item = -1, sub = 0;
    float frac = 0.0f;     /* where the slider is at */
    bool soltado = true;   /* false while a slider is being dragged */
    desktophome::ShelfPoint shelf{};
  };
  Hud &hud();
  /* `velo` (experimental branch): with the panel over a game, under the panel goes a transparent layer that covers the
     whole screen. It keeps the mouse while the panel is open: the game sees no movement or clicks and releases the cursor;
     a click on it arrives as `kClicFuera`. */
  void showPanel(bool grande, bool velo = false);
  void repaint();
  /* (v1.18) ask the compositor to blur what is behind the full-screen panel (by default, yes); `no` removes it: serve.conf's
     `desenfoque` setting */
  void desenfoque(bool si);
  /* (v1.18) the panel's appearance made by the compositor (see overlay.cpp): `puedeAparecerSola`, whether this compositor
     can (viewport and per-surface opacity); `aparicion(a)`, from 0 to 1, moves and fades the already painted canvas without
     repainting it. False if it could not: then the earlier way holds (State::aparicion and repaint) */
  bool puedeAparecerSola() const;
  bool lienzoPuesto() const;   /* the compositor already has a whole frame of the panel */
  bool aparicion(float a);
  bool hasPendingHits() const;
  bool takeGolpe(Golpe &g);
  /* (v1.72) the panel at rest (attract.h): the last time the mouse or the keyboard did something here (CLOCK_MONOTONIC), and the games'
     covers in a layer of their own over everything. `cover.x...`: its box in the grid, in pixels of the canvas. False if it could not be put */
  double lastTouch() const;
  void touch();   /* (1.98) the controller did something: it counts as the mouse would (the covers at rest wait) */
  /* (1.98) to be painted in the next screen frame, at the compositor's pace (repaint() paints now, out of step with it) */
  void dirty();
  struct RestCover {
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    bool inGrid = false;
    float x = 0.0f, y = 0.0f, gw = 0.0f, gh = 0.0f;
  };
  /* `caption` (v1.81): inside a game, what is being played beside its cover (attract.h, playing); its pixels, those of the screen: see canvas */
  bool restShow(const std::vector<RestCover> &covers, std::string *err = nullptr, const RestCover *caption = nullptr);
  void canvas(int *w, int *h) const;   /* the screen it is on, in pixels */
  std::vector<std::pair<std::string, std::pair<int, int>>> modes() const;   /* (v1.92) each screen's connector and the mode the system has it in */
  void restHead(bool seen, double cmX, double cmY, double cmZ);   /* the head of whoever looks (attract.h, Head) */
  void restWake();            /* they go back to their place */
  /* (1.98) the controller's carousel in Juegos: the covers at rest inside a box of the canvas (canvas points: Juegos' list, not the whole
     screen) and turned by hand, until carouselOff or the mouse moves. `covers` is a window of the library around the one in front;
     carouselCover puts another one in a place as the ring turns, and carouselLabel the name under the one in front */
  bool carouselShow(const std::vector<RestCover> &covers, float x, float y, float w, float h, double turned, std::string *err);
  bool carouselShown() const;
  void carouselTurn(double turned);
  bool carouselCover(int slot, const RestCover &c);
  void carouselLabel(const RestCover &c);
  void carouselOff();
  bool restShown() const;     /* also while they go back */
  bool restPng(const std::string &path, std::string *err = nullptr);   /* (the tests) what is on the screen now */
  /* The keyboard (v1.09): with `tomarTeclado(true)` the layer keeps the whole keyboard while it is on (the game or the video
     underneath gets no keys). `takeTecla` gives each combination pressed, written like the shortcuts ("Ctrl+Shift+K",
     "Alt+F5") or "Escape". */
  void tomarTeclado(bool si);
  /* 0 = without keyboard · 1 = exclusive · 2 = on demand (experimental branch: the panel pinned on top takes the keyboard
     only when it is clicked; a click on the game gives it back). `tecladoAPedido` says whether the compositor offers 2
     (layer-shell v4); if not, 2 is left without keyboard. */
  void modoTeclado(int modo);
  bool tecladoAPedido() const;
  /* removes the veil under the panel (when pinning it on top: clicks outside reach the game) */
  void quitarVelo();
  /* (v1.18) The veil alone, without card or panel: the viewer uses it to take the mouse away from the game without becoming
     the active window (Rodolfo: «no puedo usar las settings mientras el juego anda, el juego se pausa y quita foco»). A
     layer does not take focus: the game is still the active one, with its keyboard, and neither pauses nor minimises. What
     the mouse does over the veil comes out raw through `takeRaton`, in the screen's logical points */
  struct Raton {
    int que = 0;      /* 0 = moves · 1 = presses · -1 = releases · 2 = enters · -2 = leaves */
    int boton = 0;    /* 0 = left · 1 = right · 2 = other */
    double x = 0.0, y = 0.0;
  };
  /* (v1.58) the hub's cursor (cursor3d.h): its colour (without it, the hud's), hiding it (the viewer draws its own, woven) and its
     ring, the next time the mouse comes in */
  void cursorColour(const float rgb[3]);
  void cursorHidden(bool hidden);
  /* (v1.59) the next time the mouse comes into the veil, it goes to the middle of the screen (wp_pointer_warp_v1) */
  void cursorToCentre();
  static int cursorStyle(bool controller = false);
  void controllerCursor(bool active);
  bool ponSoloVelo();
  bool veloPuesto() const;
  bool ratonEnVelo() const;
  bool takeRaton(Raton &r);
  DesktopDepthPointer takeDesktopDepthPointer();
  /* to test it without moving the mouse: it puts it in the same queue, as if it had come from the compositor */
  void ratonPruebaVelo(const Raton &r);
  bool takeTecla(std::string &combo);
  /* (v1.15) and what that press writes (UTF-8, dead keys already applied; empty if it writes nothing): the text fields. The
     combination comes out empty for a key that only writes (the ñ, a letter with an accent); Backspace, Return and Tab go as
     "Backspace", "Return" and "Tab". A key held down repeats */
  bool takeTecla(std::string &combo, std::string &texto);
  /* (v1.15) `spatialhub ctl keyboard [es]`: without a compositor, what each press gives in that layout */
  static int pruebaTeclado(const char *distribucion);

  /* Dumps the card to a PNG file (to check the drawing without the compositor). */
  bool dumpPng(const std::string &ruta, std::string *err = nullptr);
  /* (v1.16) for the panel's script: a left button click at (x, y) of the virtual canvas, through the same path as one of the
     real mouse (the one that decides which hits reach the panel's loop) */
  void clicPrueba(float x, float y);
  /* (v1.16) to test the service: answer the card as if it had been clicked (`3d`, `2d` or `close`) */
  void contestaPrueba(const std::string &accion);
  /* (v1.16) and to drag (a slider): press at (x, y), move to (x, y) with the button down, release */
  void ratonPrueba(int que, float x, float y);   /* 2 = secondary press, 1 = press, 0 = move, -1 = release */

  /* Preference of screen for the card (name or model, case insensitive; for instance "DP-4"). Without this it is chosen by
     itself, and by default the words odyssey / syncmaster / g90 are looked for in the monitor the compositor announces.
     The environment variable ODYSSEYVK_PANTALLA is valid too. */
  void setPantalla(const std::string &pista);
  /* True if the chosen screen was recognised as the Odyssey's panel (or the user asked for it on purpose). If false, give
     notice: the card may land on another monitor. */
  bool pantallaReconocida() const;

  /* True if the compositor closed the layer's connection on us (something went wrong with the size or with the canvas). From
     then on the card does not appear again: restarting the service recovers it. */
  bool conexionCaida() const;
  /* An entry in the task bar while the panel is open (v1.04). Layers (layer-shell) never appear in KDE's task manager, so a
     normal 1x1 transparent window is put next to it, with OdysseyVK's name and icon and without mouse input: what is seen is
     its button in the bar. Closing it from the bar closes the panel (`entradaCerrada`). */
  void ponEntradaBarra(const std::string &titulo);
  void quitaEntradaBarra();
  bool entradaCerrada() const;

  /* Checks whether the compositor put the layer on the requested screen; if not, it remakes it (twice at most) and leaves
     the reason in `lastError()`. Returns true if it reacted. */
  bool corrigeColocacion();
  /* true only once each time `corrigeColocacion()` detects something, to give notice. */
  bool hayAvisoColocacion();

  /* All the screens the compositor announced, to choose `pantalla=`. */
  std::vector<std::string> pantallas() const;
  std::vector<std::pair<std::string, std::string>> namedOutputs() const;

  /* Monitor where the card was placed and its scale, for the messages. */
  std::string outputName() const;
  std::string connector() const;   /* (v1.80) its connector alone («DP-4»); empty without one */
  double scale() const;

  const std::string &lastError() const { return err_; }

private:
  struct Impl;
  std::unique_ptr<Impl> d;
  std::string err_;
};

// (3.0.14) The controller wheel's pulse when a game starts (wheel_pulse.h): a passive layer of its own on the viewer's screen, painted
// for its 3.4 s by a worker thread and gone; `stop` ends it at once (any controller input).
class WheelPulseOverlay {
public:
  WheelPulseOverlay();
  ~WheelPulseOverlay();
  void play(const std::string &output, const std::array<float, 3> &accent, float posX, float posY);
  void stop();
  bool playing() const;

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};

// Managed and standalone games use the same passive layer. Wayland round trips stay off the viewer's render loop.
class GameGuideOverlay {
public:
  GameGuideOverlay();
  ~GameGuideOverlay();
  void show(pad::GameGuideView view, const std::string &output, const std::array<float, 3> &accent);

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};

#endif
