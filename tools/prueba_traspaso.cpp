/* prueba_traspaso.cpp — the open game that changes monitor from the settings (src/handover.h), over a desktop made of numbers: one
   that moves, one that is minimised, one that loses full screen on the way, one that remakes its window, one that always goes
   back, one that does not close, the session that does not leave. Without windows or card: only the clock.
   g++ -std=c++17 -O1 -Isrc tools/prueba_traspaso.cpp src/util.cpp -o /tmp/traspaso && /tmp/traspaso   */
#include "handover.h"

#include <cmath>

static int bad = 0;
static void check(bool ok, const char *what) {
  if (!ok) ++bad;
  std::printf("%s  %s\n", ok ? "bien " : "MAL  ", what);
}

struct Desk {
  WindowInfo w;
  bool there = true, session = false, sessionStuck = false, running = true, goesBack = false, dropsFull = false, remakes = false, deaf = false, immortal = false;
  double endedAt = -1.0, now = 0.0, backAt = -1.0;
  int asks = 0, tells = 0, sends = 0, terms = 0, closes = 0, settledN = 0, offs = 0;
  bool moved = false;
  std::string launched;
  handover::Hands h;
  handover::Handover m;

  static void place(WindowInfo &w, const std::string &o) {
    if (o == "DP-4") w.x = 0, w.y = 0, w.w = 2560, w.h = 1440;
    else w.x = 2560, w.y = 0, w.w = 1600, w.h = 1200;
  }
  static std::string at(const WindowInfo &w) { return w.x + (int)w.w / 2 < 2560 ? "DP-4" : "DP-7"; }
  Desk() {
    w.uuid = "{a}", w.appId = "steam_app_730390", w.pid = 0;
    w.states = WindowInfo::Fullscreen | WindowInfo::Active;
    place(w, "DP-4");
    h.find = [this](const std::string &u, WindowInfo &o) { return there && u == w.uuid ? (o = w, true) : false; };
    h.again = [this](const handover::Game &g, handover::Game &o) {
      if (!there || w.uuid == g.uuid) return false;
      o = g, o.uuid = w.uuid;
      return true;
    };
    h.outputOf = [](const WindowInfo &x) { return at(x); };
    h.fills = [](const WindowInfo &x, const std::string &o) {
      WindowInfo f;
      place(f, o);
      return f.x == x.x && f.y == x.y && f.w == x.w && f.h == x.h;
    };
    h.send = [this](const std::string &u, const std::string &o) {
      sends++;
      if (u != w.uuid) return false;
      place(w, o);
      if (dropsFull && sends == 1) w.states &= ~(uint32_t)WindowInfo::Fullscreen, w.w = 800, w.h = 600;
      if (remakes && sends == 1) w.uuid = "{b}", there = false, backAt = now + 1.0;
      if (goesBack) backAt = now + 0.3;
      return true;
    };
    h.set = [this](const std::string &, uint32_t s, bool on) {
      if (s == WindowInfo::Fullscreen && !on) offs++;
      w.states = on ? w.states | s : w.states & ~s;
      if (s == WindowInfo::Fullscreen && on) place(w, at(w));
    };
    h.close = [this](const std::string &) { closes++; if (!deaf) there = running = false; };
    h.terminate = [this](long) { terms++; if (!immortal) there = running = false; };
    h.sessionOver = [this](const std::string &) { return session && (sessionStuck || endedAt < 0.0 || now < endedAt); };
    h.endSession = [this] { endedAt = now + 2.5; };
    h.running = [this](const std::string &) { return running; };
    h.launch = [this](const std::string &id, const std::string &) { launched = id; };
    h.ask = [this](const handover::Game &, const std::string &) { asks++; return asks > 2; };   /* the first two, another card is up */
    h.tell = [this](const handover::Game &, const std::string &, int) { tells++; };
    h.settled = [this](const handover::Game &, bool ok) { settledN++, moved = ok; };
  }
  handover::Game game(const char *steam = "730390") {
    handover::Game g;
    g.uuid = w.uuid, g.appId = w.appId, g.steamId = steam, g.output = at(w), g.pid = 4242;
    return g;
  }
  /* until it is over or `secs` pass; `reply`: 1 reopens, 0 leaves, -1 says nothing */
  double run(double secs, int reply = -1) {
    const double t0 = now;
    double askedAt = -1.0;
    while (m.busy() && now - t0 < secs) {
      now += 0.2;
      if (backAt >= 0.0 && now >= backAt) {
        backAt = -1.0, there = true;
        if (goesBack) place(w, "DP-4");
      }
      m.tick(now, h);
      if (m.step() == handover::Handover::Asking && asks > 2) {
        if (askedAt < 0.0) askedAt = now;
        if (reply >= 0 && now - askedAt > 3.0) m.answer(reply == 1, now, h);
      }
    }
    return now - t0;
  }
};

int main() {
  if (std::getenv("ODYSSEYVK_TEST_LAUNCH_TARGET")) {
    check(handover::noteLaunch({"DP-7", "730390"}), "record the selected output before the launcher starts");
    const auto first = handover::launchTarget();
    check(first && first.output == "DP-7" && first.game == "730390", "window routing and launch performance read the same output");
    check(handover::noteLaunch({"HDMI-A-2", "620"}), "record a later launch on the fifth output");
    const auto latest = handover::launchTarget();
    check(latest && latest.output == "HDMI-A-2" && latest.game == "620" && latest.request != first.request,
          "a later launch replaces the full previous request");
    ::unlink(handover::launchPath().c_str());
  }
  {
    Desk d;
    check(!d.m.start(d.game(), "DP-4", true, 0.0, d.h) && !d.m.busy() && d.sends == 0, "ya estaba en esa pantalla: nada");
  }
  {
    Desk d;
    d.session = true;
    check(d.m.start(d.game(), "DP-7", true, 0.0, d.h), "con sesion: empieza");
    const double t = d.run(60.0);
    std::printf("        %.1f s, %d envio(s)\n", t, d.sends);
    check(d.moved && d.settledN == 1 && d.sends == 1 && Desk::at(d.w) == "DP-7" && t < 7.0, "se cierra la sesion y pasa a la otra, a la primera");
    check(d.asks == 0 && d.closes == 0 && d.launched.empty(), "sin preguntar ni cerrar");
  }
  {
    Desk d;
    d.w.states = WindowInfo::Fullscreen | WindowInfo::Minimized;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    d.run(60.0);
    check(d.moved && !d.w.minimized(), "minimizado: sale de ahi y pasa");
  }
  {
    Desk d;
    d.dropsFull = true;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    const double t = d.run(60.0);
    std::printf("        %.1f s, %d envio(s)\n", t, d.sends);
    check(d.moved && d.w.fullscreen() && d.h.fills(d.w, "DP-7"), "pierde la pantalla completa al pasar: se le devuelve");
  }
  {
    Desk d;
    d.remakes = true;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    d.run(60.0);
    check(d.moved && d.m.game().uuid == "{b}", "rehace su ventana: se sigue a la nueva");
  }
  {
    Desk d;
    d.w.states = WindowInfo::Active;
    d.w.w = 1280, d.w.h = 720;
    d.m.start(d.game(), "DP-7", false, 0.0, d.h);
    d.run(60.0);
    check(d.moved && !d.w.fullscreen() && d.offs == 0, "en ventana: pasa y sigue en ventana");
  }
  {
    Desk d;
    d.goesBack = true;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    const double t = d.run(60.0, 1);
    std::printf("        %.1f s, %d envio(s), %d pregunta(s)\n", t, d.sends, d.asks);
    check(d.asks == 3 && d.closes == 1 && d.launched == "730390", "vuelve siempre a la suya: se avisa, se cierra y se reabre");
    check(d.terms == 0 && d.settledN == 1, "se cierra solo: sin SIGTERM");
  }
  {
    Desk d;
    d.goesBack = true;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    d.run(60.0, 0);
    check(d.asks == 3 && d.closes == 0 && d.launched.empty() && d.settledN == 1 && !d.moved && !d.m.busy(), "«Dejarlo aqui»: ni se cierra ni se abre");
  }
  {
    Desk d;
    d.goesBack = d.deaf = true;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    const double t = d.run(90.0, 1);
    std::printf("        %.1f s\n", t);
    check(d.closes == 1 && d.terms == 1 && d.launched == "730390" && d.tells == 0, "no hace caso al cierre: SIGTERM a los 12 s y se reabre");
  }
  {
    Desk d;
    d.goesBack = d.deaf = d.immortal = true;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    d.run(50.0, 1);
    check(d.m.busy() && d.terms == 1 && d.tells == 1 && d.launched.empty(), "ni con SIGTERM: se avisa una vez y se espera");
    d.m.start(d.game(), "DP-4", true, d.now, d.h);
    d.there = d.running = false;   /* closed by hand */
    d.run(10.0);
    check(d.launched == "730390" && d.m.target() == "DP-4", "lo cierra el usuario: se abre donde pidio por ultimo");
  }
  {
    Desk d;
    d.goesBack = d.deaf = d.immortal = true;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    const double t = d.run(400.0, 1);
    check(!d.m.busy() && d.launched.empty() && t < 200.0, "no se cierra nunca: a los tres minutos se deja");
  }
  {
    Desk d;
    d.goesBack = true;
    d.m.start(d.game(""), "DP-7", true, 0.0, d.h);
    d.run(60.0, 1);
    check(d.tells == 1 && d.asks == 0 && d.closes == 0 && !d.moved, "no es de Steam: solo se dice");
  }
  {
    Desk d;
    d.session = d.sessionStuck = true;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    const double t = d.run(60.0);
    check(!d.m.busy() && d.sends == 0 && !d.moved && t < 17.0, "la sesion no se va: el juego se queda donde esta");
  }
  {
    Desk d;
    d.session = true;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    d.now = 0.6;
    d.m.tick(d.now, d.h);
    d.m.start(d.game(), "DP-4", true, d.now, d.h);
    d.run(60.0);
    check(d.moved && Desk::at(d.w) == "DP-4", "otra pantalla a medio camino: va a la ultima");
  }
  {
    Desk d;
    d.m.start(d.game(), "DP-7", true, 0.0, d.h);
    d.there = false;
    d.run(60.0);
    check(!d.m.busy() && !d.moved && d.asks == 0, "se cerro el juego a medio camino: nada");
  }
  check(handover::isNumber("730390") && !handover::isNumber("0") && !handover::isNumber("") && !handover::isNumber("12a"), "los numeros de Steam");
  check(handover::steamIdOf("steam_app_1332010", 0, 0) == "1332010" && handover::steamIdOf("gamescope", 0, 0).empty(), "el juego por el nombre de su ventana");
  std::printf("%s\n", bad ? "HAY FALLOS" : "todo bien");
  return bad ? 1 : 0;
}
