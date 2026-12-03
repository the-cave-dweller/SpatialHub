// CPU integration test. Use the Wayland viewer's build flags plus
// -ffunction-sections -fdata-sections and link with -Wl,--gc-sections,
// replacing the main and vkview objects with this translation unit.
#include "../src/gamepad.h"
#include "../src/virtual_input.h"
#include "../src/wm.h"
#include <algorithm>
#include <cstdlib>

class VideoTestWindows : public WindowMonitor {
public:
  WindowInfo source;
  bool open(std::string *) { return true; }
  int waitAndDispatch(int) { return 0; }
  bool find(const std::string &uuid, WindowInfo &window) const {
    window = source;
    return uuid == source.uuid;
  }
};

class VideoTestPads {
public:
  std::vector<pad::Event> raw;
  pad::Bindings profile;
  bool requested = false, exclusive = false, available = true, held = false;
  void poll(double, std::vector<pad::Event> &events) {
    exclusive = requested && available;
    for (auto event : raw) {
      const auto mapped = std::find(profile.input.begin(), profile.input.end(), event.button);
      event.button = static_cast<pad::Button>(mapped - profile.input.begin());
      events.push_back(event);
    }
    raw.clear();
  }
  void grab(bool on) { requested = on; exclusive = on && available; }
  void settle() { raw.clear(); }
  bool ownsGrab() const { return exclusive; }
  bool idle() const { return !held; }
  bool takenElsewhere() const { return !available; }
  int count() const { return 1; }
  std::string names() const { return "test controller"; }
  const pad::Bindings &bindings() const { return profile; }
  void setBindings(const pad::Bindings &b) { if (idle()) profile = b; }
  void leftStickArrows(bool) {}
  void confirmEast(bool) {}
  void triggers(float *l, float *r) const { *l = *r = 0; }
  void leftStick(float *x, float *y) const { *x = *y = 0; }
};

struct VideoTestVolume {
  bool open(std::string *) { return true; }
  void tap(int) { std::abort(); }
};

#define WindowMonitor VideoTestWindows
#define Gamepads VideoTestPads
#define VirtualInput VideoTestVolume
#include "../src/vkview.cpp"
#undef VirtualInput
#undef Gamepads
#undef WindowMonitor

static void require(bool ok, const char *message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

int main() {
  // Guide preferences and adjustment history must live in a private directory.
  char scratch[] = "/tmp/spatialhub-video-back-test-XXXXXX";
  require(mkdtemp(scratch), "private test directory");
  for (const auto *key : {"HOME", "XDG_CONFIG_HOME", "XDG_RUNTIME_DIR", "XDG_STATE_HOME"}) setenv(key, scratch, 1);

  for (bool flat : {false, true}) {
    ViewerOpts opts;
    opts.no3d = opts.noLens = opts.noScaler = flat;
    opts.captureUuid = "{9abc925a-1ce0-4239-8448-c376375a9eb5}";
    VkUi ui;
    ui.opts = &opts;
    ui.managedVideo = true;
    ui.esJuego = 0;
    ui.serviceGuide = flat;
    ui.readGamepadProfilesAt = 1e6;
    ui.gamepadProfiles[padprofiles::Video].bind(pad::View, pad::X);
    ui.gamepadProfiles[padprofiles::Video].bind(pad::B, pad::Y);
    ui.wm.source.uuid = opts.captureUuid;
    ui.wm.source.states = WindowInfo::Fullscreen;
    ui.pads = std::make_unique<VideoTestPads>();
    auto &pads = *ui.pads;
    auto &st = ui.hud.state();
    st.overlayOn = st.ask = false;
    st.pastilla2D = flat;
    st.fg.generador = true;
    double now = 10.0;
    const auto step = [&] { padStep(ui, now += 0.02, false, false, true); };
    const auto request = [&] { requestControllerPill(ui, "video-back:" + opts.captureUuid); };

    requestControllerPill(ui, "video-back:");
    requestControllerPill(ui, "video-back:{deadbeef}");
    require(ui.videoBackSource.empty() && !ui.padPillAsked, "ignore empty or foreign sources");
    ui.esJuego = 1;
    request(); step();
    require(!st.pad, "ignore a game with the same UUID");
    ui.esJuego = 0;
    ui.wm.source.states = 0;
    request(); step();
    require(!st.pad, "ignore a source that left fullscreen");
    ui.wm.source.states = WindowInfo::Fullscreen;
    opts.desktop = true;
    request(); step();
    require(!st.pad, "ignore a session that returned to the desktop");
    opts.desktop = false;

    for (auto close : {pad::X, pad::Y}) {
      const bool savedFold = close == pad::Y;
      padguide::remember(controllerGuidePath(ui), savedFold);
      pads.available = false;
      pads.raw = {{pad::X, pad::Event::Press}};
      request(); step();
      require(st.pad && st.overlayOn && st.menuFg && st.fg.video && st.padGuideCollapsed, "open the viewer video controls once");
      require(ui.padFocusFrameGen, "request initial FrameGen focus");
      ui.hud.begin(1920, 1080);
      require(ui.hud.padFocusFrameGeneration(), "focus a usable FrameGen option");
      Hud::PadTarget target;
      require(ui.hud.padCurrent(&target) && target.x > 960 && target.hit == Hud::HitFgOpcion0, "focus video generation at the right edge");
      pads.available = true;
      pads.raw = {{pad::X, pad::Event::Press}};
      step();
      require(st.pad && pads.exclusive, "discard shared events queued before the exclusive grab");
      request();
      pads.raw = {{pad::X, pad::Event::Release}};
      step();
      require(st.pad && ui.videoBackSource.empty(), "ignore a duplicate open and the opening release");
      st.fg.videoPuesta = false;
      pads.raw = {{pad::Right, pad::Event::Press}, {pad::A, pad::Event::Press}};
      step();
      require(st.fg.videoPuesta && st.menuFg && st.pad, "apply a video FrameGen option and keep its menu open");
      pads.held = true;
      pads.raw = {{close, pad::Event::Press}, {pad::Menu, pad::Event::Press}};
      step();
      require(!st.pad && !st.overlayOn && !st.menuFg && !ui.padToPanel, "one mapped Back or B closes and consumes the batch");
      require(ui.padGive && ui.closingVideoPill && pads.exclusive, "retain the grab through button release");
      request(); step();
      releaseClosedVideoPill(ui);
      require(ui.videoBackSource.empty() && !st.pad && pads.exclusive, "discard an overlapping request during release");
      require(st.padGuideCollapsed == savedFold && padguide::folded(controllerGuidePath(ui)) == savedFold,
              "restore the prior guide appearance and preserve its saved preference");
      ui.region.hayHogar = true;
      ui.region.hogar[2] = ui.region.hogar[3] = 100.0f;
      ui.mx = ui.my = 10.0;
      require(!hoverOpensPill(ui), "a parked cursor cannot reopen the pill");
      ui.mx = 120.0;
      require(!hoverOpensPill(ui), "the pointer leaves the activation corner");
      ui.mx = 10.0;
      require(hoverOpensPill(ui), "a new mouse entry can intentionally open the pill");
      pads.held = false;
      pads.raw = {{close, pad::Event::Release}};
      step();
      require(ui.pads->idle() && ui.closingVideoPill, "the release is consumed before returning control");
      releaseClosedVideoPill(ui);
      require(!pads.exclusive && !ui.padGive && !ui.closingVideoPill && !st.pad, "return exclusive control after release");
    }
    requestControllerPill(ui, "framegen");
    require(ui.padPillAsked && ui.padFrameGenAsked, "preserve the wheel's FrameGen command");
  }
  std::filesystem::remove_all(scratch);
  std::puts("PASS: managed video Back in ShaderHub and Full 3D");
}
