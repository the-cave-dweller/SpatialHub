/* prueba_gamepad.cpp — the controller's pure part (src/gamepad.h, src/pad_focus.h), alone: presses, releases and repeats of the
   union of two controllers, the stick's hysteresis, and where the focus goes over the pill's, the frame generation menu's and a
   panel list's shapes.

     g++ -std=c++17 -O1 -Isrc tools/prueba_gamepad.cpp -o /tmp/prueba_gamepad && /tmp/prueba_gamepad */
#include "gamepad.h"
#include "marca.h"
#include "pad_focus.h"
#include "pad_profiles.h"
#include "pad_launcher.h"
#include "pad_window_frame.h"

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
    using View = pad::GameGuideView;
    auto tap = [&](double time) {
      guide.step({pad::View, pad::Event::Press}, time);
      return guide.step({pad::View, pad::Event::Release}, time + 0.04);
    };
    check(!tap(1.0) && guide.view() == View::Hidden, "the game keeps the first Back tap");
    check(tap(1.2) && guide.view() == View::Expanded, "the second tap opens the whole game guide");
    check(!guide.step({pad::View, pad::Event::Release}, 1.25), "a release duplicated at handoff cannot fold the guide");
    guide.step({pad::View, pad::Event::Press}, 1.6);
    check(!guide.step({pad::View, pad::Event::Repeat}, 1.8) && guide.view() == View::Expanded, "a held button changes nothing until release");
    check(guide.step({pad::View, pad::Event::Release}, 2.3) && guide.view() == View::Folded, "one tap folds an expanded guide");
    check(!tap(2.5) && tap(2.7) && guide.view() == View::Expanded, "a fresh double tap reopens the folded guide");
    check(guide.step({pad::B, pad::Event::Press}, 2.9) && guide.view() == View::Folded,
          "B folds the expanded guide to return control to the game");
    check(!guide.step({pad::B, pad::Event::Release}, 2.95), "releasing B does not reopen the guide");
    guide.reset();
    check(guide.view() == View::Hidden && !tap(3.0), "leaving the game clears the guide and any pending tap");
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
    const padframe::Rect output{-1920, 100, 1920, 1080};
    const padframe::Rect window{-1800, 200, 800, 600}, client{-1798, 232, 796, 566};
    const auto frame = padframe::layout(window, output, true, client);
    check(frame.canvas == padframe::Rect{118, 76, 804, 626} && frame.window == padframe::Rect{2, 24, 800, 600},
          "window frame follows a window on a secondary output with negative coordinates");
    check(frame.titleBar.contains(frame.close) && frame.close.w >= 110 && frame.close.h == 23,
          "the wide close target stays inside the title bar");
    check(frame.titleBar == padframe::Rect{7, 29, 790, 27} && !frame.titleBar.contains(20, 56) &&
              !frame.closeInput().contains(3, 29) && !frame.closeInput().contains(775, 26),
          "the decorated bar leaves the top and side resize strips and the app's first content row available");
    check(frame.titleContour == padframe::Rect{7, 0, 790, 56} && frame.titleContour.contains(frame.titleBar) &&
              frame.titleContour.y < frame.window.y && frame.titleContour.y + frame.titleContour.h == frame.titleBar.y + frame.titleBar.h,
          "the tall contour extends above the window and stops at the bottom of the native title");
    const auto moved = padframe::layout({-1770, 234, 800, 600}, output, true, {-1768, 266, 796, 566});
    check(moved.sameContent(frame) && moved.canvas.x != frame.canvas.x, "moving inside an output reuses the frame pixels");
    const auto resized = padframe::layout({-1770, 234, 950, 600}, output, true, {-1768, 266, 946, 566});
    check(resized.canvas.w == 954 && resized.close.x == moved.close.x + 150 && !resized.sameContent(moved),
          "the close button follows resized windows and the frame is repainted");
    const auto nearEdge = padframe::layout({-800, 200, 800, 600}, output, true, {-798, 232, 796, 566});
    check(nearEdge.titleBar.contains(nearEdge.close) && nearEdge.canvas.x + nearEdge.canvas.w == output.w,
          "the same wide button stays inside at the output edge");
    const auto clipped = padframe::layout({-400, 200, 500, 600}, output, true);
    check(clipped.window.contains(clipped.close) && clipped.close.x + clipped.close.w <= clipped.canvas.w,
          "the close button remains accessible on the visible part of a clipped window");
    const padframe::Rect crossing{-410, 67, 800, 600}, crossingClient{-408, 99, 796, 566};
    const auto dragging = padframe::layout(crossing, output, true, crossingClient, false, false);
    check(dragging.fullCanvas && dragging.sameContent(frame) && dragging.canvas.y == -57 &&
              dragging.canvas.x + dragging.canvas.w > output.w,
          "dragging beyond the top and right edges translates the same frame buffer");
    const auto settled = padframe::layout(crossing, output, true, crossingClient);
    check(!settled.fullCanvas && !dragging.sameContent(settled) && settled.titleBar.w == 0 &&
              settled.titleContour.w == 0 && settled.close.w == 0,
          "a title above the display edge does not put controls over the client");
    const auto nearTop = padframe::layout({-1800, 108, 800, 600}, output, true, {-1798, 140, 796, 566});
    check(!nearTop.fullCanvas && nearTop.canvas.y == 0 && nearTop.titleContour.y == 0 && nearTop.titleContour.h == 40 &&
              nearTop.titleBar.contains(nearTop.close),
          "near the top edge the outward extension clips and the native title keeps its controls");
    const auto clientDecorated = padframe::layout(window, output, true, window);
    check(clientDecorated.titleBar.w == 0 && clientDecorated.close.w > 0, "client-drawn chrome keeps its own controls");
    const auto hint = padframe::placementHint(clientDecorated);
    check(clientDecorated.window.contains(hint) && !clientDecorated.close.overlaps(hint),
          "the frameless placement hint fits inside the client without covering its close target");
    check(padframe::layout(window, output, false, client).close.w == 0,
          "a window without a close action still gets a passive outline");
    const auto typing = padframe::layout(window, output, true, client, true);
    check(typing.canvas == padframe::Rect{122, 132, 796, 566} && typing.shade == padframe::Rect{0, 0, 796, 566},
          "the typing shade covers only the active window content");
    check(typing.close.w == 0 && typing.titleBar.w == 0, "typing leaves the entire shade click-through");
    auto available = frame;
    available.adjustment = padframe::Adjustment::Available;
    check(available.titleBar.contains(available.grip()) && !available.grip().overlaps(available.close),
          "placement grip is inside the title bar next to the native drag region");
    check(!available.grip().contains(350, 40) && !available.closeInput().contains(350, 40) &&
              available.closeInput().contains(796, 40),
          "native title drags pass through while the replaced button strip stays covered");
    check(available.titleContour.contains(775, 15) && available.controlAt(775, 15) == padframe::Control::None &&
              !available.closeInput().contains(775, 15) && !available.grip().contains(24, 15) &&
              !available.closeInput().contains(775, 56) && !available.grip().contains(24, 56),
          "the decoration above the window and the client below the title both pass clicks through");
    using Control = padframe::Control;
    check(padframe::selectControl(Control::None, true, true) == Control::Grip &&
              padframe::selectControl(Control::Grip, true, true) == Control::Close &&
              padframe::selectControl(Control::Close, false, true) == Control::Grip &&
              padframe::selectControl(Control::Grip, true, false) == Control::Grip,
          "the first direction selects the grip, the next can select Close, and absent controls are skipped");
    auto framelessFocus = clientDecorated;
    framelessFocus.adjustment = padframe::Adjustment::Available;
    check(!framelessFocus.grip().w && framelessFocus.gripTarget().w > 0, "the frameless grip appears only on entering with the d-pad");
    framelessFocus.focus = Control::Grip;
    check(framelessFocus.grip().w && !framelessFocus.grip().overlaps(framelessFocus.close),
          "a frameless window shows the focused grip next to the SpatialHub close button");
    auto preview = available;
    preview.adjustment = padframe::Adjustment::MoveAndResize;
    check(preview.preview() && !preview.grip().w && !preview.sameContent(available),
          "the adjustment preview removes the grip and invalidates the normal frame image");
    check(padframe::adjustPlacement(window, output, 15, -12, -60, 30) == padframe::Rect{-1785, 188, 740, 630},
          "the sticks can move and resize a window at the same time");
    check(padframe::adjustPlacement(window, output, -1000, 900, -999, 0) == padframe::Rect{-1920, 580, 160, 600},
          "the preview keeps the window reachable without making it too small");
  }
  std::printf("%s\n", bad ? "SOMETHING FAILED" : "all good");
  return bad ? 1 : 0;
}
