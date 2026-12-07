/* neural_offload.h — (3.0) which card runs our own neural rendering (the spatialhub-neural plugin 0.5.0, its src/offload.h and
   src/remote.h; its docs/DESIGN.md section 20), as the panel keeps it, shows it and hands it to the plugin.

   Rodolfo: «have offload for DLSS5 and for the framegen, in the offloading section», the same four ways Neural Forge has, and
   designed for the PCIe x8 link his second card will have:
     auto        «Automática» (the default): the game's card, unless the plugin measures that the round trip saves it time
                 and its answers come back in time; and, when the game is drawn on a card that is not the monitor's
                 («Tarjeta de render»), «la muestra ella», because there the frame crosses to the monitor's card anyway;
     game        «La tarjeta del juego»: everything where the game draws (what the plugin did before 0.5.0);
     roundtrip   «Ida y vuelta»: the network on the other card. What crosses is at the network's size, never the picture's:
                 out 12 bytes a pixel of its field (the proxy and the carried answer, halves), back 4 (the edit). The edit lands
                 one or two frames later, carried along the game's motion; nothing is shown later and the game never waits;
     second      «La muestra ella»: the card the monitor hangs from runs the network in the viewer, on the finished frame the
                 game hands over; the game's hold stands aside.

   PER MONITOR, in the Offload section (offload.h's line of that monitor, `neural=`), and per game on the game's page; for
   the plugin it is `offload = <word>` in `[default@KEY]` and `[<appid>@KEY]` of plugins/neural.conf, which SpatialHub's
   layer reads with SPATIALHUB_SCREEN as KEY (neural_fovea.h). The launcher also names the monitor's card to the game
   (SPATIALHUB_DISPLAY_PCI) so that Automatic knows the layout.

   THE ESTIMATE shown next to the choice is the plugin's own arithmetic (decide/estimate there), with each card's link as
   /sys gives it (offload::Card) and the share of PCIe's arithmetic MEASURED on Rodolfo's machine with the plugin's
   tests/offload_bench (6 Dec 2026): RTX 4090 on PCIe 4.0 x16 26.3 GB/s both ways (83 %), RTX 5080 on 4.0 x4 6.8 down and
   6.4 up (86 and 81 %). Pure but for the status file: tools/test_neural_offload.cpp walks it. */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "neural_fovea.h"
#include "neural_switch.h"
#include "neural_plugin_ctl.h"
#include "offload.h"

namespace neuraloffload {

enum Mode { Auto = 0, GameCard = 1, RoundTrip = 2, SecondShows = 3 };
inline const char *word(int m) { return m == GameCard ? "game" : m == RoundTrip ? "roundtrip" : m == SecondShows ? "second" : "auto"; }
inline int modeOf(const std::string &v) {
  if (v == "game") return GameCard;
  if (v == "roundtrip") return RoundTrip;
  if (v == "second") return SecondShows;
  return Auto;
}

constexpr double kBytesOut = 12.0, kBytesBack = 4.0;   /* a pixel of the network's field, each way */
constexpr double kDownShare = 0.84, kUpShare = 0.81;  /* of PCIe's raw rate, measured (see above) */

/* PCIe's raw rate one way, before the share */
inline double rawRate(int gen, int width) {
  static const double kGts[] = {0.0, 2.5, 5.0, 8.0, 16.0, 32.0, 64.0};
  if (gen < 1 || gen > 6 || width < 1) return 0.0;
  const double code = gen <= 2 ? 0.8 : 128.0 / 130.0;
  return kGts[gen] * 1e9 * (double)width * code / 8.0;
}

struct Estimate {
  double outMb = 0.0, backMb = 0.0;
  double gameMs = 0.0;      /* what the round trip costs the game's card each frame: its write, its read, the carry */
  double latencyMs = 0.0;   /* from the frame that sends to its answer back in the computer's memory */
  int lagFrames = 0;        /* at the frame rate given: how many frames late the edit lands (1 at best) */
  double linkShare = 0.0;   /* of the busier link */
  bool fits = false;        /* answers within two frames and under 70 % of either link */
  bool known = false;
};
/* `pixels` of the network's field; `netMs` the network on the other card (0: the plugin's guess); `lanes` > 0 puts both cards
   on that many lanes (the x8 Rodolfo is moving to) */
inline Estimate estimate(double pixels, const offload::Card &game, const offload::Card &other, double netMs, double fps, int lanes = 0) {
  Estimate e;
  const int gw = lanes > 0 ? lanes : game.width, ow = lanes > 0 ? lanes : other.width;
  const double gDown = rawRate(game.gen, gw) * kDownShare, gUp = rawRate(game.gen, gw) * kUpShare;
  const double oDown = rawRate(other.gen, ow) * kDownShare, oUp = rawRate(other.gen, ow) * kUpShare;
  if (pixels <= 0.0 || gDown <= 0.0 || oDown <= 0.0) return e;
  const double out = pixels * kBytesOut, back = pixels * kBytesBack;
  const auto ms = [](double bytes, double rate) { return bytes / rate * 1000.0; };
  e.outMb = out / 1e6, e.backMb = back / 1e6;
  e.gameMs = ms(out, gDown) + ms(back, gUp) + 0.13 * pixels / 1e6 + 0.10;
  const double net = netMs > 0.0 ? netMs : std::max(2.6, 6.6 * pixels / (1920.0 * 1080.0));
  e.latencyMs = ms(out, gDown) + ms(out, oUp) + net + ms(back, oDown) + 0.25;
  if (fps > 0.0) {
    e.lagFrames = std::max(1, (int)std::ceil(e.latencyMs / (1000.0 / fps)));
    const double perSecond = (out + back) * fps;
    e.linkShare = std::max(perSecond / std::min(gDown, gUp), perSecond / std::min(oDown, oUp));
    e.fits = e.lagFrames <= 2 && e.linkShare <= 0.70;
  }
  e.known = true;
  return e;
}

/* what Automatic does in a layout, before anything is measured: the monitor's card is not the game's → the other card shows
   it (the frame crosses anyway); the same card → the plugin measures and decides between the game's card and the round trip */
inline int automaticIn(const std::string &drawingPci, const std::string &displayPci) {
  return !drawingPci.empty() && !displayPci.empty() && drawingPci != displayPci ? SecondShows : Auto;
}

/* ---- what the plugin says it does (its status file, `offload*` lines) ---- */
struct Now {
  bool found = false;
  std::string mode, now, reason, phase, card, cardPci, cardOff;
  double gameMs = 0.0, sendMs = 0.0, inMs = 0.0, netMs = 0.0, outMs = 0.0, latencyMs = 0.0;
  double landed = 0.0;
  int lag[6] = {0, 0, 0, 0, 0, 0};   /* per mille of the frames, by the age of what landed: none, 1..4, older */
};
inline Now parseNow(const std::string &text) {
  Now n;
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(at, end - at);
    at = end + 1;
    const size_t eq = line.find(" = ");
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 3);
    if (k == "offload") n.mode = v, n.found = true;
    else if (k == "offload_now") n.now = v;
    else if (k == "offload_reason") n.reason = v;
    else if (k == "offload_auto") n.phase = v;
    else if (k == "offload_card") n.card = v;
    else if (k == "offload_card_pci") n.cardPci = v;
    else if (k == "offload_card_off") n.cardOff = v;
    else if (k == "offload_measured") std::sscanf(v.c_str(), "%lf %lf %lf %lf %lf %lf", &n.gameMs, &n.sendMs, &n.inMs, &n.netMs, &n.outMs, &n.latencyMs);
    else if (k == "offload_landed")
      std::sscanf(v.c_str(), "%lf %d %d %d %d %d %d", &n.landed, &n.lag[0], &n.lag[1], &n.lag[2], &n.lag[3], &n.lag[4], &n.lag[5]);
  }
  return n;
}

/* ---- the choice: a monitor's (the Offload section) and a game's own on it (its page) ----
   A monitor's lives in offload's line of it and is copied into the plugin's [default@KEY] as `offload = <word>`; a game's is
   `offload` in its [<appid>@KEY] alone. An empty `app`: the monitor's */
inline std::string read(const std::string &app, const std::string &monitor) {
  if (!app.empty()) {
    std::string text;
    neuralown::readFile(neuralown::configPath(), &text);
    for (const auto &[k, v] : neuralfovea::sectionLines(text, neuralfovea::onMonitor(app, monitor)))
      if (k == "offload") return v;
  }
  return offload::of(monitor).neural;
}
/* whether a game has a choice of its own on this monitor */
inline bool own(const std::string &app, const std::string &monitor) {
  if (app.empty()) return false;
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  for (const auto &[k, v] : neuralfovea::sectionLines(text, neuralfovea::onMonitor(app, monitor)))
    if (k == "offload") return true;
  return false;
}
/* `mode` empty on a game: it goes back to the monitor's */
inline bool write(const std::string &app, const std::string &monitor, const std::string &mode, std::string *err = nullptr) {
  if (monitor.empty()) {
    if (err) *err = "no monitor";
    return false;
  }
  if (app.empty()) {
    offload::Choice c = offload::of(monitor);
    c.neural = mode.empty() ? "auto" : mode;
    if (!offload::tell(monitor, c)) {
      if (err) *err = offload::path();
      return false;
    }
  }
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  std::vector<neuralown::Section> all = neuralown::sections(text);
  neuralown::Section &sec = neuralfovea::sectionIn(all, neuralfovea::onMonitor(app.empty() ? std::string("default") : app, monitor));
  if (mode.empty()) {
    for (size_t i = 0; i < sec.lines.size(); i++)
      if (sec.lines[i].first == "offload") sec.lines.erase(sec.lines.begin() + (long)i), i--;
  } else {
    neuralfovea::putLine(sec, "offload", mode);
  }
  return neuralown::writeWhole(neuralfovea::renderPlugin(all), err);
}

/* the newest status of the plugin in a game (empty `app`: any) */
inline Now nowOf(const std::string &app) {
  const neuralswitch::Plugin p = neuralswitch::pluginOf(app, 3.0);
  return p.found ? parseNow(p.raw) : Now();
}

}  // namespace neuraloffload
