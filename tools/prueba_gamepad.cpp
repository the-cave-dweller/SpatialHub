/* prueba_gamepad.cpp — the controller's pure part (src/gamepad.h, src/pad_focus.h), alone: presses, releases and repeats of the
   union of two controllers, the stick's hysteresis, and where the focus goes over the pill's, the frame generation menu's and a
   panel list's shapes.

     g++ -std=c++17 -O1 -Isrc tools/prueba_gamepad.cpp -o /tmp/prueba_gamepad && /tmp/prueba_gamepad */
#include "wm.h"
#include "gamepad.h"
#include "marca.h"
#include "pad_focus.h"
#include "pad_profiles.h"
#include "pad_guide.h"
#include "pad_launcher.h"
#include "pad_window_frame.h"
#include "steam_wheel.h"
#include "vkui.h"

#include <cstdio>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

static int count(const std::vector<pad::Event> &ev, pad::Button b, pad::Event::Kind k) {
  int n = 0;
  for (const pad::Event &e : ev) n += e.button == b && e.kind == k;
  return n;
}

int main() {
  {
    padguide::VideoBackRequest back;
    check(!back.press(), "Back stays with the desktop before a fullscreen video takes it");
    back.setTarget("video-a", 42);
    check(back.press() && back.setTarget("video-a", 42) && !back.setTarget("video-a", 42),
          "one press reaches its fullscreen video once");
    back.press();
    check(!back.setTarget("video-b", 42), "a capture handoff discards a press intended for the previous window");
    back.press();
    check(!back.setTarget("video-b", 43), "a replacement viewer does not receive an old press");
    back.press();
    check(!back.setTarget("", 43) && !back.press(), "returning to another desktop window cancels the video request");
  }
  check(marca::accentRgb(marca::kVirtualHubAccent) == 0x9AA7B4, "VirtualHub keeps the neutral provider accent");
  check(marca::accentRgb(marca::accent(false)) == 0x66B8FF &&
            marca::accentRgb(marca::accent(true)) == 0xE6454D,
        "SpatialHub and ShaderHub retain their blue and red accents");
  check(marca::accentRgb(marca::accent(false, false, false, true)) == 0x76B900 &&
            marca::accentRgb(marca::accent(false, true, false, true)) == 0xDEAA7C &&
            marca::accentRgb(marca::accent(false, true, true, true)) == 0xA85CF6,
        "live DLSS, Performance and OEM keep their green, orange and purple accents");
  check(marca::accent(true, true, true, true) == marca::kShaderHubAccent, "flat ShaderHub keeps its red accent");
  check(marca::accent(false, true, true, true) == marca::kOemAccent &&
            marca::accent(false, true, false, true) == marca::Accent{0xDE / 255.0f, 0xAA / 255.0f, 0x7C / 255.0f},
          "the controller palette matches the active SpatialHub mode");
  for (std::size_t i = 0; i < marca::kAccents.size(); ++i) {
    const auto rgb = marca::accentRgb(marca::kAccents[i]);
    const marca::Accent fromViewer{((rgb >> 16) & 255u) / 255.0f, ((rgb >> 8) & 255u) / 255.0f, (rgb & 255u) / 255.0f};
    check(marca::palette(fromViewer) == static_cast<marca::Palette>(i), "the viewer's RGB8 record selects the matching surface palette");
  }
  {
    using padlauncher::Action;
    padlauncher::State wheel{true, false, false, Action::None};
    check(wheel.aim(0, -1) == Action::Hub && wheel.aim(1, 0) == Action::Effects && wheel.aim(-1, 1) == Action::Debug &&
          wheel.aim(0, 1) == Action::Desktop, "the wheel's desktop actions occupy their fixed directions");
    check(wheel.aim(-1, 0) == Action::None && wheel.aim(1, -1) == Action::None, "desktop does not select the hidden Steam or pill actions");
    {
      const auto &hub = padlauncher::entries[0], &pill = padlauncher::entries[1], &desktop = padlauncher::entries[6];
      const float d = padlauncher::diagonal, half = 0.38268343f, rest = 0.92387953f;   // 22.5 degrees off the top
      check(hub.action == Action::Hub && pill.action == Action::Pill && desktop.action == Action::Desktop, "the glow test reads the entries it names");
      check(padlauncher::proximity(hub, 0, 0) == 0.0f && padlauncher::proximity(hub, 0, -0.1f) == 0.0f, "a resting stick lights no button");
      check(std::fabs(padlauncher::proximity(hub, 0, -1) - 1.0f) < 1e-4f && padlauncher::proximity(desktop, 0, -1) == 0.0f &&
            padlauncher::proximity(pill, 0, -1) < 1e-3f, "a stick on a button lights it alone");
      const float left = padlauncher::proximity(hub, half, -rest), right = padlauncher::proximity(pill, half, -rest);
      check(std::fabs(left - 0.5f) < 0.01f && std::fabs(right - 0.5f) < 0.01f, "halfway between two buttons both glow by half");
      check(padlauncher::proximity(hub, 0, -0.4f) > 0.05f && padlauncher::proximity(hub, 0, -0.4f) < padlauncher::proximity(hub, 0, -0.7f),
            "the glow grows as the stick is pushed out");
      check(padlauncher::proximity(pill, 2 * d, -2 * d) <= 1.0f, "a stick past its range does not overshoot");
    }
    {
      using padlauncher::Position;
      const Position corner;
      check(corner.x == 1.0f && corner.y == 1.0f, "the launcher starts in the bottom right corner");
      const Position wild = padlauncher::clampPosition({-0.4f, 7.0f}), broken = padlauncher::clampPosition({std::nanf(""), 0.5f});
      check(wild.x == 0.0f && wild.y == 1.0f && broken.x == 1.0f && broken.y == 0.5f, "a position off the screen or broken comes back inside it");
      const Position still = padlauncher::movePosition({0.5f, 0.5f}, 0.15f, -0.1f, 0.016f, 1000.0f, 500.0f);
      check(still.x == 0.5f && still.y == 0.5f && !padlauncher::moving(0.15f, -0.1f), "a resting right stick does not carry the launcher");
      const Position slow = padlauncher::movePosition({0.5f, 0.5f}, -0.5f, 0.0f, 0.016f, 1000.0f, 500.0f);
      const Position fast = padlauncher::movePosition({0.5f, 0.5f}, -1.0f, 0.0f, 0.016f, 1000.0f, 500.0f);
      check(fast.x < slow.x && slow.x < 0.5f && fast.y == 0.5f, "the further the right stick is pushed, the faster the launcher goes");
      check(std::fabs((0.5f - fast.x) * 1000.0f - padlauncher::kMoveSpeed * 0.016f) < 0.01f, "a full push carries it at its top speed");
      const Position half = padlauncher::movePosition({0.5f, 0.5f}, -1.0f, 0.0f, 0.008f, 1000.0f, 500.0f);
      const Position twice = padlauncher::movePosition(half, -1.0f, 0.0f, 0.008f, 1000.0f, 500.0f);
      check(std::fabs(twice.x - fast.x) < 1e-5f, "the launcher goes as far in two short frames as in a long one");
      Position edge{0.01f, 0.99f};
      for (int i = 0; i < 200; i++) edge = padlauncher::movePosition(edge, -1.0f, 1.0f, 0.016f, 1000.0f, 500.0f);
      check(edge.x == 0.0f && edge.y == 1.0f, "the launcher stops at the edges of the screen");
      const Position narrow = padlauncher::movePosition({0.5f, 0.5f}, 1.0f, 1.0f, 0.016f, 0.0f, 500.0f);
      check(narrow.x == 0.5f && narrow.y > 0.5f, "a screen with no room across only lets it move up and down");
      const auto read = padlauncher::parsePositions("SAM-1-2 0.2500 0.5000\nbroken line\nDP-1 3 -1\n\nLG-9 nan 0.5\n");
      check(read.size() == 2 && read.at("SAM-1-2").x == 0.25f && read.at("SAM-1-2").y == 0.5f && read.at("DP-1").x == 1.0f && read.at("DP-1").y == 0.0f,
            "each monitor keeps its own position, and what does not parse is left out");
      auto kept = read;
      kept["with space"] = {0.1f, 0.1f};
      const auto again = padlauncher::parsePositions(padlauncher::formatPositions(kept));
      check(again.size() == 2 && again.at("SAM-1-2").x == 0.25f && again.at("DP-1").y == 0.0f, "the positions come back as they were written");
      padlauncher::Area area{"DP-3", 0.25f, 0.5f, 0.1630f, 4242}, back;
      check(padlauncher::parseArea(padlauncher::formatArea(area), &back) && back.output == "DP-3" && back.x == 0.25f && back.y == 0.5f &&
            std::fabs(back.radius - 0.163f) < 1e-4f && back.pid == 4242, "the launcher's area comes back as it was told");
      check(!padlauncher::parseArea("", &back) && !padlauncher::parseArea("DP-3 0.2 0.3 0 12", &back) && !padlauncher::parseArea("DP-3 0.2 0.3 0.1 0", &back),
            "an empty or senseless area is no launcher");
      check(padlauncher::cover(500, 500, 176, 900, 480, 100, 40) == 0.0f, "a box far from the launcher stays as it is");
      check(padlauncher::cover(500, 500, 176, 600, 480, 100, 40) == 1.0f && padlauncher::cover(500, 500, 176, 676, 480, 100, 40) == 1.0f,
            "a box under or touching the launcher fades away");
      const float nearing = padlauncher::cover(500, 500, 176, 694, 480, 100, 40);
      check(nearing > 0.0f && nearing < 1.0f && nearing > padlauncher::cover(500, 500, 176, 704, 480, 100, 40),
            "a box fades little by little as the launcher comes near");
      check(padlauncher::cover(500, 500, 176, 600, 480, 0, 0) == 0.0f, "an empty box is never covered");
    }
    wheel.placementAvailable = true;
    check(wheel.aim(-1, 0) == Action::WindowPlacement, "ordinary desktop windows can be arranged from the wheel");
    check(wheel.aim(-1, -1) == Action::None, "the 2D toggle needs a desktop application");
    wheel.exclusionAvailable = true;
    check(wheel.aim(-1, -1) == Action::Exclude3D, "the desktop offers the same control to exclude and restore the active application");
    wheel.media = true;
    check(!wheel.shows(Action::WindowPlacement), "media never hands the controller to window placement");
    check(wheel.aim(1, -1) == Action::Pill && wheel.aim(-1, 0) == Action::None && wheel.aim(-1, -1) == Action::Fps,
          "video has the pill and FPS toggle, without Steam or the desktop toggle");
    wheel.videoFormatAvailable = true;
    check(wheel.aim(-1, 0) == Action::VideoFormat, "the 3D video has a manual format toggle");
    wheel.steam = true;
    wheel.selected = wheel.aim(-1, 0);
    check(wheel.selected == Action::Steam && wheel.aim(0.1f, 0) == Action::Steam && wheel.aim(1, 1) == Action::None,
          "Steam has its own slot, and FrameGen needs a viewer that supports it");
    wheel.frameGenAvailable = true;
    check(wheel.aim(1, 1) == Action::FrameGen && wheel.aim(-1, -1) == Action::Fps && wheel.aim(-1, 0) == Action::Steam,
          "FrameGen and FPS have their own slots alongside Steam");
    wheel.media = false;
    check(wheel.aim(1, 1) == Action::None && wheel.aim(-1, -1) == Action::Exclude3D,
          "the desktop reserves the upper left slot for its application rule");
  }
  {
    /* (3.6.2) over a Windows VM whose pads go through vm-device-bridge: Windows' Xbox button shares the left sector with recenter */
    using padlauncher::Action;
    padlauncher::State wheel;
    wheel.visible = true;
    wheel.vmGuide = true;
    check(!wheel.shows(Action::VmGuide), "Windows' Xbox button only over the VM's window, a game");
    wheel.game = true;
    check(wheel.shows(Action::VmGuide) && wheel.shows(Action::RecenterFace), "over the VM: Windows' Xbox button and recenter");
    check(wheel.aim(-0.966f, -0.259f) == Action::VmGuide && wheel.aim(-0.966f, 0.259f) == Action::RecenterFace,
          "the two share the left sector, Xbox above");
    wheel.vmGuide = false;
    check(!wheel.shows(Action::VmGuide) && wheel.aim(-1, 0) == Action::RecenterFace, "without the bridge recenter keeps the whole sector");
    wheel.vmGuide = true;
    wheel.steam = true;
    check(!wheel.shows(Action::VmGuide) && wheel.aim(-0.966f, -0.259f) == Action::Steam, "a Steam game keeps its overlay slot");
  }
  {
    padprofiles::Profiles profiles;
    profiles[padprofiles::Video].bind(pad::LT, pad::LB);
    const auto &video = profiles[padprofiles::Video];
    check(video.input[pad::LT] == pad::LB && video.input[pad::LB] == pad::LT, "assigning a button exchanges its old action");
    check(profiles[padprofiles::Desktop].input[pad::LT] == pad::LT && profiles[padprofiles::Game].input[pad::LB] == pad::LB,
          "desktop, video and game bindings are independent");
    check(padprofiles::parse(padprofiles::encode(video)).input == video.input, "a saved mapping round trips");
    const auto settings = padprofiles::fromSettings({{padprofiles::key(padprofiles::Video), padprofiles::encode(video)}});
    check(settings[padprofiles::Video].input == video.input && settings[padprofiles::Desktop].input == pad::Bindings().input &&
          settings[padprofiles::Game].input == pad::Bindings().input, "a saved video profile leaves the two other views at defaults");
    auto copy = video;
    copy.bind(pad::Guide, pad::A);
    copy.bind(pad::Y, pad::Effects);
    check(copy.input == video.input, "Guide and the hardware Effects shortcut remain available");
    check(padprofiles::parse("A A").input == pad::Bindings().input &&
          padprofiles::parse(padprofiles::encode(video) + " A").input == pad::Bindings().input,
          "missing, duplicate or extra data uses the factory bindings");
  }
  /* ---- presses and repeats ---- */
  {
    pad::Edges e;
    bool down[pad::kButtons] = {};
    std::vector<pad::Event> ev;
    double t = 10.0;
    down[pad::A] = true;
    e.step(down, t, ev);
    check(count(ev, pad::A, pad::Event::Press) == 1, "A down: one press");
    ev.clear();
    for (int k = 0; k < 100; k++) e.step(down, t += 0.01, ev);
    check(ev.empty(), "A held one second: no repeat (only directions repeat)");
    down[pad::A] = false;
    e.step(down, t += 0.01, ev);
    check(count(ev, pad::A, pad::Event::Release) == 1, "A up: one release");
    ev.clear();
    down[pad::Down] = true;
    e.step(down, t = 20.0, ev);
    check(count(ev, pad::Down, pad::Event::Press) == 1, "down: a press at once");
    for (double s = 0.0; s < 0.37; s += 0.01) e.step(down, t += 0.01, ev);
    check(count(ev, pad::Down, pad::Event::Repeat) == 0, "down held 0.37 s: not repeating yet");
    for (double s = 0.0; s < 0.86; s += 0.005) e.step(down, t += 0.005, ev);
    const int reps = count(ev, pad::Down, pad::Event::Repeat);
    std::printf("     repeats in the next 0.86 s: %d\n", reps);
    check(reps >= 9 && reps <= 11, "then one every 85 ms");
    ev.clear();
    e.step(down, t += 2.0, ev);   /* a stall of two seconds */
    check(count(ev, pad::Down, pad::Event::Repeat) == 1, "after a stall: one repeat, not a burst");
    down[pad::Down] = false;
    ev.clear();
    for (int k = 0; k < 100; k++) e.step(down, t += 0.01, ev);
    check(count(ev, pad::Down, pad::Event::Repeat) == 0 && count(ev, pad::Down, pad::Event::Release) == 1, "let go: it stops");
  }
  /* ---- two controllers (the real one and Steam's copy) are one: the union ---- */
  {
    pad::Edges e;
    bool real[pad::kButtons] = {}, copy[pad::kButtons] = {}, both[pad::kButtons] = {};
    std::vector<pad::Event> ev;
    real[pad::Guide] = true;
    for (int b = 0; b < pad::kButtons; b++) both[b] = real[b] || copy[b];
    e.step(both, 1.0, ev);
    copy[pad::Guide] = true;   /* the copy a moment later */
    for (int b = 0; b < pad::kButtons; b++) both[b] = real[b] || copy[b];
    e.step(both, 1.004, ev);
    real[pad::Guide] = false;
    for (int b = 0; b < pad::kButtons; b++) both[b] = real[b] || copy[b];
    e.step(both, 1.1, ev);
    copy[pad::Guide] = false;
    for (int b = 0; b < pad::kButtons; b++) both[b] = real[b] || copy[b];
    e.step(both, 1.104, ev);
    check(count(ev, pad::Guide, pad::Event::Press) == 1 && count(ev, pad::Guide, pad::Event::Release) == 1,
          "the central button on two devices at once: one press and one release (the hub opens once)");
  }
  /* ---- primed: what is already held when a controller opens is not a press ---- */
  {
    pad::Edges e;
    bool down[pad::kButtons] = {};
    down[pad::A] = true;
    e.prime(down);
    std::vector<pad::Event> ev;
    e.step(down, 1.0, ev);
    check(ev.empty(), "A held while the panel opens: no press (the cover under the focus is not launched)");
    down[pad::A] = false;
    e.step(down, 1.1, ev);
    check(count(ev, pad::A, pad::Event::Release) == 1, "its release still comes");
  }
  /* ---- the central button alone, or in a chord ---- */
  {
    pad::GuideTap g;
    const bool tap = !g.step({pad::Guide, pad::Event::Press}) && g.step({pad::Guide, pad::Event::Release});
    check(tap, "central button pressed and let go: the hub toggles");
    g.step({pad::Guide, pad::Event::Press}), g.step({pad::RB, pad::Event::Press}), g.step({pad::RB, pad::Event::Release});
    check(!g.step({pad::Guide, pad::Event::Release}), "with RB meanwhile (Steam's screenshot): it does not");
    check(!g.step({pad::Guide, pad::Event::Release}), "a release without its press (held when it was opened): nothing");
  }
  {
    pad::GuideTap dismiss;
    using E = pad::Event;
    using Result = padlauncher::SteamExit;
    for (auto button : {pad::B, pad::Guide}) {
      for (bool hubGuide : {false, true}) {
        const auto send = [&](E::Kind edge) { return padlauncher::steamExit(dismiss, {button, edge}, hubGuide); };
        const auto expected = button == pad::B || hubGuide ? Result::Toggle : Result::Leave;
        check(send(E::Release) == Result::Wait && send(E::Press) == Result::Wait && send(E::Repeat) == Result::Wait &&
              send(E::Release) == expected && send(E::Release) == Result::Wait,
              "B or a Hub-owned Guide sends one closing shortcut; Steam's raw Guide sends none");
      }
    }
    dismiss.step({pad::Guide, E::Press}, true);
    dismiss.step({pad::B, E::Press}, true);
    check(!dismiss.step({pad::B, E::Release}, true) && !dismiss.step({pad::Guide, E::Release}, true),
          "a Guide+B chord does not dismiss Steam");
    dismiss.step({pad::B, E::Press}, true);
    dismiss = {};
    check(!dismiss.step({pad::B, E::Release}, true), "returning focus cannot finish a tap started in another window");
    check(!dismiss.step({pad::B, E::Press}) && !dismiss.step({pad::B, E::Release}),
          "the ordinary Guide route leaves B for the game and its Back guide");
  }
  {
    using steamwheel::Focus;
    WindowInfo game, viewer, other;
    game.uuid = "game", game.pid = 40, game.states = WindowInfo::Active;
    viewer.uuid = "viewer", viewer.pid = 41, viewer.appId = "spatialhub", viewer.title = "SpatialHub";
    other.uuid = "other", other.pid = 42;
    std::vector<WindowInfo> windows{game, viewer, other};
    check(steamwheel::focus(windows, game, viewer.pid) == Focus::Game, "the original game owns focus");
    windows[0].states = 0;
    check(steamwheel::focus(windows, game, viewer.pid) == Focus::Unassigned, "unassigned focus does not target the game");
    windows[1].states = WindowInfo::Active;
    check(steamwheel::focus(windows, game, viewer.pid) == Focus::Viewer &&
          steamwheel::focus(windows, game, 0) == Focus::Other &&
          steamwheel::focus(windows, game, viewer.pid + 1) == Focus::Other, "only the associated viewer can hand focus back");
    windows[2].states = WindowInfo::Active;
    check(steamwheel::focus(windows, game, viewer.pid) == Focus::Other, "another active window blocks the viewer handoff");
    windows[0].pid += 10;
    check(steamwheel::focus(windows, game, viewer.pid) == Focus::Missing, "a reused window identity cannot receive an old chord");
    windows[0] = game;
    windows[0].states |= WindowInfo::Minimized;
    check(steamwheel::focus(windows, game, viewer.pid) == Focus::Missing, "a minimized game cannot receive a chord");
  }
  {
    using TimedKey = std::pair<int, char>;
    std::vector<TimedKey> edges;
    int elapsed = 0, loseFocusAt = 0;
    auto active = [&] { return elapsed < loseFocusAt; };
    auto wait = [&](int ms) { elapsed += ms; };
    auto shift = [&](bool down) { edges.emplace_back(elapsed, down ? 'S' : 's'); };
    auto tab = [&](bool down) { edges.emplace_back(elapsed, down ? 'T' : 't'); };
    auto chord = [&] { return steamwheel::sendChord(active, active, wait, shift, tab); };
    check(!chord() && edges.empty(), "away from the game, the shortcut sends no keys");
    loseFocusAt = 12;
    check(!chord() && edges == std::vector<TimedKey>{{0, 'S'}, {20, 's'}},
          "losing focus after Shift suppresses Tab and releases the modifier");
    edges.clear(), elapsed = 0, loseFocusAt = 40;
    const std::vector<TimedKey> complete{{0, 'S'}, {20, 'T'}, {70, 't'}, {70, 's'}};
    check(chord() && edges == complete && !active(), "Tab is held for 50 ms and both keys release after focus is lost");
    edges.clear(), elapsed = 0, loseFocusAt = 100;
    check(chord() && edges == complete, "the focused game receives the full timed chord");
  }
  {
    pad::ViewDoubleTap view;
    auto tap = [&](double time) {
      const bool onPress = view.step({pad::View, pad::Event::Press}, time);
      const bool onRelease = view.step({pad::View, pad::Event::Release}, time + 0.04);
      return !onPress && onRelease;
    };
    check(!tap(1.0), "one View tap leaves the controller with the game");
    check(tap(1.2), "two quick View taps hand the controller over on release");
    check(!tap(1.4), "a third tap does not reuse the completed pair");
    check(!tap(2.0), "a second tap outside the interval does not take the controller");
    view.step({pad::A, pad::Event::Press}, 2.1);
    check(!tap(2.2), "an intervening button cancels a View pair");
    view.step({pad::View, pad::Event::Press}, 2.3);
    check(!view.step({pad::View, pad::Event::Release}, 3.0), "holding View does not count as a tap");
  }
  {
    pad::GameGuide guide;
    Hud hud;
    using View = pad::GameGuideView;
    auto tap = [&](double time) {
      guide.step({pad::View, pad::Event::Press}, time);
      return guide.step({pad::View, pad::Event::Release}, time + 0.04);
    };
    check(!tap(1.0) && guide.view() == View::Hidden, "the game keeps the first Back tap");
    check(tap(1.2) && guide.view() == View::Expanded, "the second tap opens the whole game guide");
    check(!hud.pillAcceptsOutsideClick(guide.view()), "the expanded Back guide leaves outside pointer input with the game");
    check(!guide.step({pad::View, pad::Event::Release}, 1.25), "a release duplicated at handoff cannot fold the guide");
    guide.step({pad::View, pad::Event::Press}, 1.6);
    check(!guide.step({pad::View, pad::Event::Repeat}, 1.8) && guide.view() == View::Expanded, "a held button changes nothing until release");
    check(guide.step({pad::View, pad::Event::Release}, 2.3) && guide.view() == View::Folded, "one tap folds an expanded guide");
    check(!hud.pillAcceptsOutsideClick(guide.view()), "the folded Back guide leaves outside pointer input with the game");
    check(!tap(2.5) && tap(2.7) && guide.view() == View::Expanded, "a fresh double tap reopens the folded guide");
    check(guide.step({pad::B, pad::Event::Press}, 2.9) && guide.view() == View::Folded,
          "B folds the expanded guide to return control to the game");
    check(!guide.step({pad::B, pad::Event::Release}, 2.95), "releasing B does not reopen the guide");
    guide.reset();
    check(guide.view() == View::Hidden && !tap(3.0), "leaving the game clears the guide and any pending tap");

    auto &state = hud.state();
    state.pad = true;
    check(!hud.pillAcceptsOutsideClick(guide.view()), "the controller-operated pill leaves outside pointer input with the application");
    state.pad = false;
    check(hud.pillAcceptsOutsideClick(guide.view()), "the mouse-operated pill can be dismissed by an outside click");
    state.ask = true;
    check(!hud.pillAcceptsOutsideClick(guide.view()), "a prompt keeps its own input region");
    state.ask = false;
    state.menuFg = true;
    check(!hud.pillAcceptsOutsideClick(guide.view()), "the frame generation menu keeps its own input region");
    state.menuFg = false;
    state.overlayOn = false;
    check(!hud.pillAcceptsOutsideClick(guide.view()), "a hidden pill leaves the application accessible");
  }
  {
    padguide::Passive guide;
    check(!guide.update(false, 1.0) && !guide.expanded(), "waiting for the controller leaves the first introduction ready");
    check(!guide.update(true, 2.0) && guide.expanded(), "the introduction opens on first controller use");
    check(guide.update(true, 10.0) && !guide.expanded(), "the introduction hides automatically");
    guide.update(false, 11.0);
    guide.update(true, 12.0);
    check(!guide.expanded(), "regaining the controller does not restart the hidden introduction");
    guide.open();
    check(guide.manuallyOpen() && !guide.update(true, 100.0), "View can open the guide after an automatic dismissal");
    check(guide.update(false, 101.0) && !guide.expanded(), "an expanded guide folds when the controller leaves");
    guide.update(true, 102.0);
    check(!guide.expanded(), "an automatic handoff does not reopen the guide on return");
    guide.open();
    guide.fold();
    guide.update(true, 103.0);
    check(!guide.expanded(), "an explicit dismissal also survives returning to the controller");
  }
  {
    padguide::Passive guide;
    check(!guide.visible(true, true, false), "an earlier pad input cannot start a new desktop introduction under the mouse");
    guide.toggle();
    for (bool pointerLeads : {true, false, true, false}) {
      // A delayed compositor notification can change pointer ownership between two stick events.
      const bool visible = guide.visible(true, true, pointerLeads);
      guide.update(visible, 1.0);
      check(visible && guide.manuallyOpen(), "the manual desktop guide survives pointer ownership changes");
    }
    check(guide.visible(true, false, false) && !guide.update(guide.visible(true, false, false), 47.0),
          "reading a manual guide past the pointer idle timeout leaves it open");
    guide.toggle();
    check(!guide.expanded() && guide.visible(true, true, false),
          "Back folds the logical guide even while its surface is being recreated");
    guide.update(guide.visible(true, false, false), 95.0);
    guide.update(guide.visible(true, true, true), 96.0);
    check(!guide.expanded(), "returning with the stick after an idle period keeps the guide folded");
    guide.toggle();
    check(!guide.visible(false, true, true) && guide.update(guide.visible(false, true, true), 97.0),
          "handing the controller to a game or the hub dismisses the desktop guide immediately");
  }
  /* ---- the stick ---- */
  {
    check(pad::stickDirection(0.3f, 0.0f, -1) == -1, "stick at 30 %: nothing");
    check(pad::stickDirection(0.6f, 0.1f, -1) == pad::Right, "stick at 60 % right: right");
    check(pad::stickDirection(0.4f, 0.1f, pad::Right) == pad::Right, "back to 40 %: still right (hysteresis)");
    check(pad::stickDirection(0.3f, 0.1f, pad::Right) == -1, "under 35 %: let go");
    check(pad::stickDirection(0.6f, -0.7f, -1) == pad::Up, "diagonal leaning up: up (y goes down)");
    check(pad::triggerDown(0.8f, false) && pad::triggerDown(0.7f, true) && !pad::triggerDown(0.6f, true), "triggers: 75 % on, 65 % off");
    check(pad::fromName("guide") == pad::Guide && pad::fromName("Rb") == pad::RB && pad::fromName("zz") == -1, "names for the test hooks");
  }
  /* ---- where the focus goes: ShaderHub's pill and the frame generation menu at the right edge (the 1.98 layout at 1080p) ---- */
  {
    using padfocus::Box;
    std::vector<Box> b = {
        {1587, 10, 36, 36, 0},  {1640, 10, 91, 36, 0},  {1739, 10, 123, 36, 0}, {1870, 10, 36, 36, 0},    /* 0 cross, 1 effects, 2 performance, 3 gear */
        {1621, 329, 137, 30, 2}, {1761, 329, 137, 30, 2},                                                  /* 4 off, 5 on */
        {1621, 469, 67, 30, 2},  {1691, 469, 67, 30, 2}, {1761, 469, 67, 30, 2}, {1831, 469, 67, 30, 2}};  /* 6..9 x0..x4 */
    check(padfocus::next(b, 1, 1, 0) == 2, "pill: right from Effects is Performance");
    check(padfocus::next(b, 1, -1, 0) == 0, "left from Effects is the cross");
    check(padfocus::next(b, 0, -1, 0) == -1, "left from the cross: nothing (no wrap)");
    check(padfocus::next(b, 1, 0, 1) == 4, "down from Effects: the menu's first row, the one below it");
    check(padfocus::next(b, 3, 0, 1) == 5, "down from the gear: the option below it");
    check(padfocus::next(b, 5, 0, 1) == 8, "down from On: x3, the one in its column");
    check(padfocus::next(b, 9, 0, -1) == 5, "up from x4: On");
    check(padfocus::next(b, 4, 0, -1) == 1, "up from Off: Effects");
    check(padfocus::first(b, 2) == 4, "the menu's first control: Off");
    check(padfocus::nearest(b, 1800, 480) == 8, "the nearest to where the ring was");
  }
  /* ---- a panel list in two columns ---- */
  {
    using padfocus::Box;
    std::vector<Box> b = {{259, 474, 686, 46, 11}, {259, 520, 686, 46, 11}, {968, 240, 686, 46, 11}, {968, 286, 686, 46, 11},
                          {1412, 429, 42, 28, 11}, {1454, 429, 42, 28, 11}};
    check(padfocus::next(b, 0, 0, 1) == 1, "list: down stays in its column");
    const int r = padfocus::next(b, 0, 1, 0);
    check(r >= 2 && b[(size_t)r].x >= 968.0f, "right from the left column: into the right one");
    check(padfocus::next(b, 4, 1, 0) == 5, "options of a row: right is the next option");
  }
  {
    const WindowMonitor::Salida output{"desk", -1920, 100, 1920, 1080};
    WindowInfo viewer;
    viewer.pid = 41;
    viewer.x = output.x;
    viewer.y = output.y;
    viewer.w = output.w;
    viewer.h = output.h;
    viewer.states = WindowInfo::ExcludeFromCapture | WindowInfo::KeepAbove;
    check(output.coveredByDesktopViewer(viewer, 41) && !output.coveredByDesktopViewer(viewer, 0) &&
          !output.coveredByDesktopViewer(viewer, 42), "only the running desktop viewer owns the captured frame");
    auto other = output;
    other.x += other.w;
    --viewer.h;
    check(!other.coveredByDesktopViewer(viewer, 41) && !output.coveredByDesktopViewer(viewer, 41),
          "a viewer that does not cover the target output keeps ordinary controller controls");
    ++viewer.h;
    check(!other.coveredByDesktopViewer(viewer, 41), "a complete viewer on another output leaves its controls alone");
    viewer.states = WindowInfo::KeepAbove;
    check(!output.coveredByDesktopViewer(viewer, 41), "a visible capture source cannot own the controller frame");
    viewer.states = WindowInfo::ExcludeFromCapture;
    check(!output.coveredByDesktopViewer(viewer, 41), "the viewer must be above the ordinary window");
    viewer.states |= WindowInfo::KeepAbove | WindowInfo::Minimized;
    check(!output.coveredByDesktopViewer(viewer, 41), "a minimized viewer releases the controller frame");
    viewer.states &= ~WindowInfo::Minimized;
    viewer.mapped = false;
    check(!output.coveredByDesktopViewer(viewer, 41), "an unmapped viewer releases the controller frame");
  }
  {
    const padframe::Rect output{-1920, 100, 1920, 1080};
    const padframe::Rect window{-1800, 200, 800, 600}, client{-1798, 232, 796, 566};
    const auto frame = padframe::layout(window, output, true, client);
    check(frame.canvas == padframe::Rect{118, 98, 804, 604} && frame.window == padframe::Rect{2, 2, 800, 600},
          "window frame follows a window on a secondary output with negative coordinates");
    check(frame.close == padframe::Rect{746, 14, 44, 44} && frame.previewHeader.w == 0,
          "only the compact close button is drawn on a normal window");
    const auto clientDecorated = padframe::layout(window, output, true, window);
    check(frame.sameContent(clientDecorated), "native and client-drawn titles get exactly the same overlay");
    const auto moved = padframe::layout({-1770, 234, 800, 600}, output, true);
    check(moved.fullCanvas && moved.sameContent(frame) && moved.canvas.x != frame.canvas.x,
          "moving inside an output reuses the frame pixels");
    const auto resized = padframe::layout({-1770, 234, 950, 600}, output, true);
    check(resized.canvas.w == 954 && resized.close.x == moved.close.x + 150 && !resized.sameContent(moved),
          "the close button follows resized windows and the frame is repainted");
    const auto clipped = padframe::layout({-400, 200, 500, 600}, output, true);
    check(clipped.window.contains(clipped.close) && clipped.close.x + clipped.close.w <= clipped.canvas.w,
          "the close button remains accessible on the visible part of a clipped window");
    auto narrow = padframe::layout({-2660, 200, 800, 600}, output, true);
    narrow.adjustment = padframe::Adjustment::Available;
    check(narrow.close.w == 44 && !narrow.gripTarget().w, "a partly visible window skips a grip that would fall off the output");
    const padframe::Rect crossing{-410, 67, 800, 600};
    const auto dragging = padframe::layout(crossing, output, true, {}, false, false);
    check(dragging.fullCanvas && dragging.sameContent(frame) && dragging.canvas.y == -35 &&
              dragging.canvas.x + dragging.canvas.w > output.w,
          "dragging beyond the top and right edges translates the same frame buffer");
    const auto settled = padframe::layout(crossing, output, true);
    check(!settled.fullCanvas && !dragging.sameContent(settled) && settled.window.contains(settled.close) &&
              settled.close.x + settled.close.w <= settled.canvas.w,
          "the compact close button returns within the visible frame after a drag");
    const auto hint = padframe::placementHint(frame);
    check(frame.window.contains(hint) && !frame.close.overlaps(hint),
          "the temporary placement hint fits inside the window without covering the close button");
    check(padframe::layout(window, output, false).close.w == 0, "a window without a close action gets a passive outline");
    const auto typing = padframe::layout(window, output, true, client, true);
    check(typing.canvas == padframe::Rect{122, 132, 796, 566} && typing.shade == padframe::Rect{0, 0, 796, 566},
          "the typing shade covers only the active window content");
    check(typing.close.w == 0 && typing.grip().w == 0, "typing leaves the entire shade click-through");
    auto available = frame;
    available.adjustment = padframe::Adjustment::Available;
    using Control = padframe::Control;
    check(!available.grip().w && available.gripTarget().w > 0 &&
              available.controlAt(350, 18) == Control::None && available.controlAt(500, 70) == Control::None,
          "the ordinary title and content pass input through and the grip stays hidden at rest");
    check(padframe::selectControl(Control::None, true, true) == Control::Grip &&
              padframe::selectControl(Control::Grip, true, true) == Control::Close &&
              padframe::selectControl(Control::Close, false, true) == Control::Grip &&
              padframe::selectControl(Control::Grip, true, false) == Control::Grip,
          "the first direction selects the grip, the next can select Close, and absent controls are skipped");
    available.focus = Control::Grip;
    check(available.window.contains(available.grip()) && !available.grip().overlaps(available.close),
          "the focused grip appears next to the SpatialHub close button");
    const auto preview = padframe::previewLayout(window, output, true);
    check(preview.preview() && preview.previewHeader == padframe::Rect{7, 7, 790, 56} &&
              !preview.close.w && !preview.grip().w && !preview.sameContent(available),
          "the placement instructions appear only in the preview, with no pointer controls");
    check(padframe::adjustPlacement(window, output, 15, -12, -60, 30) == padframe::Rect{-1785, 188, 740, 630},
          "the sticks can move and resize a window at the same time");
    check(padframe::adjustPlacement(window, output, -1000, 900, -999, 0) == padframe::Rect{-1920, 580, 160, 600},
          "the preview keeps the window reachable without making it too small");
  }
  std::printf("%s\n", bad ? "SOMETHING FAILED" : "all good");
  return bad ? 1 : 0;
}
