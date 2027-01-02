/* vkview.cpp — the Vulkan viewer (see viewer.h). GLFW only provides the window, the input and the cursor; everything else
   is drawn with Vulkan: the full-screen lattice and the SpatialHub interface. The compositor's frame is
   sampled from its DMA-BUF, without a copy through the CPU. */
#define GLFW_INCLUDE_VULKAN 1  /* before any header that brings GLFW */

#include "viewer.h"
#include "video_pause.h"
#include "video_profile.h"
#include "parallax_axes.h"
#include "video_fps.h"
#include "depth_guide_pack.h"
#include "plugin_depth.h"
#include "beam_scan.h"
#include "headshare.h"   /* (2.0) the head, shared with the rest of the runtime */
#include "headlook.h"    /* (2.7.9) where the head points, for the foveated neural rendering */
#include "head_calibration.h"   /* (3.0.44) and calibrated, per user, monitor and camera */
#include "head_away.h"   /* (4.0) the lens while nobody is in front of the camera */
#include "camera_hang.h"        /* (3.0.56) which camera, and a hung one */
#include "neural_fovea.h"
#include "face_watch.h"   /* (2.7.9) «Caras con detalle»: faces in what the viewer shows */
#include "gaze.h"

#ifdef HAVE_CAPTURE
#include "capture.h"
#include "capture_cadence.h"
#include "desk_session.h"   /* (2.0) Full 3D mode */
#include "wallpaper.h"
#include "screen_lock.h"
#include "screensavers.h"
#include "saver_media.h"
#include "pipes.h"
#include "solids.h"
#include "saver_windows.h"
#include "window_shots.h"
#include "idle.h"
#include "wallvideo.h"
#include <sys/stat.h>
#ifdef HAVE_PLASMA_SHELL
#include "plasma-shell-client-protocol.h"
#endif
#include "wm.h"
#endif
#ifdef HAVE_WAYLAND_WM
#include "overlay.h"
#endif
#include "plataforma.h"
#include "shaderhub.h"   /* (v1.18) ShaderHub's performance mode */
#include "fgauto.h"      /* (v1.18) the frame generation's flow and performance mode, tested by themselves */
#include "reescala.h"    /* (v1.18) the videos' upscaling */
#include <functional>
#include <future>
#include <optional>
#include "glutil.h"
#ifdef HAVE_OPENCV
#include "trackfeed.h"
#include "track_module.h"   /* (3.6.28) */
#include "head_predictor.h"
#endif
#include "panel_colour.h"
#include "session.h"
#include "panel_handoff.h"
#include "desktop_progress.h"
#include "pantallas.h"
#include "wheel_pulse.h"   /* (3.0.14) the controller wheel's pulse at a game start */
#include "ajuste.h"
#include "barra.h"
#include "mpris.h"
#include "atajos.h"
#include "handover.h"   /* (1.98) a process's environment */
#include "stores.h"
#include "util.h"
#include "compositor_card.h"   /* (2.6.20) the card the compositor really composites on */
#include "capasajenas.h"
#include "wheel_capture.h"
#include "guest_game_depth.h"
#include "guest_parallax.h"
#include "guest_weft.h"
#include "provider_depth.h"
#include "guest_window.h"   /* (3.5.10) the "vm" class of a session over a virtual machine's screen */
#include "profjuego.h"   /* (v1.16) DLSS's layer does not depend on the network: without ONNX Runtime too */
#include "depth_memory.h"
#include "viewer_guard.h"
#include "covered_depth.h"   /* (3.0.16) what the game's depth holds under a menu goes back to its surroundings */
#include "edge_menu.h"   /* (v1.69) the frame generation menu, at the right edge */
#include "fg_memory.h"
#include "fg_menu.h"
#include "fg_video_edit.h"
#include "fg_next_launch_state.h"   /* (3.2.18) a generator chosen with the game open: now, at its next launch, or never */
#include "direct_frames.h"          /* (3.2.34) the frames of a game on another card than the monitor's, straight from the game */
#include "guesthouse_mirror_vk.h"   /* (3.5.8) a Guesthouse VM's frames, from its daemon's mirror socket, copied on the card */
#include "forge_sink_choice.h"        /* (3.5.6) Neural Forge's finished frames from the game's card */
#include "forge_sink_source.h"
#include "net_card.h"               /* (3.2.36) the depth network never on the card that draws the game */
#include "net_process.h"   /* (3.2.40) */
#include "loop_wait.h"     /* (3.5.14) the loop's turns and how late a frame is picked up */
#include "close_and_apply.h"
#include "oem.h"
#include "cursor3d.h"
#include "reach.h"
#include "relief_memory.h"
#include "relief_presets.h"
/* (2.0) always: they do not depend on ONNX Runtime, and the viewer names their types also without it (Ubuntu 24.04 has none: without them it
   did not build) */
#include "depth.h"
#include "tipovideo.h"   /* (v1.18) the kind of video: it is no longer looked at only once */
#include "apretado.h"    /* (v1.18) the unsqueezed split one: by the title, by the image or by hand */
#include "paso.h"        /* (v1.18) Movie Mode: the film's frames, at a fixed pace */
#include "proporcion.h"  /* (v1.18) the full split one, at its aspect ratio */
#include "aspect.h"      /* (v1.57) the shape of a game on a 4:3 monitor */
#include "recuadro.h"    /* (v1.18) the player's thumbnail on hovering the time bar */
#include "cadencia.h"    /* (v1.18) the video's pace: «Movie Mode» */
#include "hoyos.h"
#include <condition_variable>
#include "idioma.h"
#include "integraciones.h"   /* (v1.18) where the game goes without telling it anything: integ::tarjetasParaJuego */
#include "rendimiento.h"
#include "monitor.h"
#include "filasmonitor.h"
#include "mako.h"   /* (v1.18) MAKO's frame generation, from its menu */
#include "efectos.h"   /* (v1.18) each game's ReShade effects */
#include "fgvideo.h"   /* (v1.18) and the videos' one, inside the viewer */
#include "guest_gpu.h"
#include "offload.h"   /* (2.6.20) what runs on the card opposite to the one that draws */
#include "fg_defaults.h"   /* (3.0.12) the frame generation by default */
#include "weft_profile.h"   /* (2.6.17) Weft, the viewer's own generator, in each game */
#include "option_conflicts.h"   /* (3.0.6) options that break each other */
#include "../capa/reflex_state.h"
#include "../capa/protocolo.h"   /* (v1.18) OdvkFgCuenta: what the counter counts, below MAKO */
#include "vkui.h"
#include "kwin_output.h"   /* (2.7.7) the screen a shortcut is pressed on */
#include "neural_where.h"   /* (2.7.3) where neural rendering acts, for the depth-source labels */
#include "neural_stage.h"
#include "neural_offload.h"
#include "viewer_stages.h"   /* (2.8.0) */
#include "saver_scene.h"     /* (2.8.0) */
#include "shortcut_toggles.h"   /* (2.7.5) the Efectos and neural rendering shortcuts */   /* (2.7.5) the neural plugin's pass in the viewer: the desktop, videos and any game */
#include "gamepad.h"   /* (1.98) the controller opens the hub with its central button */
#include "pad_profiles.h"
#include "pad_guide.h"
#include "virtual_input.h"
#include <linux/input-event-codes.h>
#include "hdr_watch.h"
#include "vkweave.h"
#include "attract.h"   /* (2.4.1) kHeadUp: Full 3D mode's up and down, as the covers' */

#include <GLFW/glfw3.h>
#ifdef HAVE_WAYLAND_WM
/* GLFW provides the viewer's window, but the compositor asks for the input region: for that we need the wl_surface GLFW
   created behind the scenes */
#define GLFW_EXPOSE_NATIVE_WAYLAND 1
#include <GLFW/glfw3native.h>
#include <wayland-client.h>
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
#include "screen_feedback.h"
#include "desktop_sync.h"
#include "weft_game_sync.h"
#endif
#else
struct wl_compositor;
struct wl_surface;
struct wl_region;
#endif

#include <cmath>
#include <csignal>
#include <cstdio>
#include <ctime>
#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <sstream>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <thread>
#include <utility>
#include <mutex>
#include <atomic>
#include <chrono>
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>

static void vkGlfwError(int code, const char *desc) { std::fprintf(stderr, "[glfw %d] %s\n", code, desc); }

namespace {

#if defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
/* Compare KWin's window and output scheduling while the video stays the same. The output stream is measured only.
   KWin filters the requesting viewer's own window out of this stream. */
static bool compareOutputCadence(const WindowCapture &window, const std::string &connector, const std::atomic<bool> &cancel) {
  using Clock = std::chrono::steady_clock;
  using namespace std::chrono_literals;

  WindowCapture output;
  auto waitUntil = [&](auto limit, bool waitForFirstFrame = false) {
    while (!cancel && Clock::now() < limit) {
      if (output.running()) output.pump();
      if (waitForFirstFrame && output.framesFlowing()) return true;
      std::this_thread::sleep_for(20ms);
    }
    return !cancel && !waitForFirstFrame;
  };
  auto sample = [&](const char *phase) {
    const uint64_t firstWindow = window.frameCount();
    const uint64_t firstOutput = output.frameCount();
    const auto started = Clock::now();
    if (!waitUntil(started + 3s)) return false;
    const double seconds = std::chrono::duration<double>(Clock::now() - started).count();
    const uint64_t windowFrames = window.frameCount() - firstWindow;
    const uint64_t outputFrames = output.frameCount() - firstOutput;
    std::printf("[capture comparison] %s: window %.1f/s, output %.1f/s\n", phase, windowFrames / seconds, outputFrames / seconds);
    std::fflush(stdout);
    return windowFrames >= 15 || outputFrames >= 15;
  };
  if (!sample("window alone")) return false;
  std::string error;
  if (!output.startOutput(connector, &error) || !waitUntil(Clock::now() + 2s, true)) {
    if (!cancel) {
      std::printf("[capture comparison] the output stream did not become ready: %s\n",
                  error.empty() ? output.describe().c_str() : error.c_str());
      std::fflush(stdout);
    }
    return false;
  }
  if (!sample("window with output capture")) return false;
  output.stop();
  return sample("window after closing output capture");
}

static bool windowFillsOutput(const WindowInfo &window, const WindowMonitor::Salida &output, const std::string &connector) {
  return output.name == connector && output.x == window.x && output.y == window.y && output.w > 0 && output.h > 0 &&
         window.w == static_cast<unsigned>(output.w) && window.h == static_cast<unsigned>(output.h);
}

static bool videoFillsOutputWithFocusElsewhere(const WindowMonitor &wm, const WindowInfo &video, const std::string &connector) {
  if (video.active() || video.minimized()) return false;
  const auto outputs = wm.outputs();
  const auto output = std::find_if(outputs.begin(), outputs.end(), [&](const WindowMonitor::Salida &o) {
    return windowFillsOutput(video, o, connector);
  });
  if (output == outputs.end()) return false;
  for (const WindowInfo &w : wm.windows()) {
    if (w.active() && w.w && w.h) {
      const int64_t right = static_cast<int64_t>(w.x) + w.w;
      const int64_t bottom = static_cast<int64_t>(w.y) + w.h;
      return right <= output->x || w.x >= output->x + output->w ||
             bottom <= output->y || w.y >= output->y + output->h;
    }
  }
  return false;
}

static bool videoIsVisibleInOutputCapture(WindowMonitor &wm, const WindowInfo &video) {
  std::vector<std::string> order;
  if (!wm.stackingOrder(&order)) return false;
  const int64_t right = static_cast<int64_t>(video.x) + video.w;
  const int64_t bottom = static_cast<int64_t>(video.y) + video.h;
  for (auto it = order.rbegin(); it != order.rend(); ++it) {
    if (*it == video.uuid) return true;
    WindowInfo w;
    if (!wm.find(*it, w) || !w.mapped || w.minimized() || !w.w || !w.h || (w.states & WindowInfo::ExcludeFromCapture)) continue;
    if (w.x < right && w.y < bottom && static_cast<int64_t>(w.x) + w.w > video.x && static_cast<int64_t>(w.y) + w.h > video.y)
      return false;
  }
  return false;
}
#endif

/* ---- so that the mouse does not stay in the viewer --------------------------------------------- The viewer's window
   covers the whole screen and, if we tell the compositor nothing, it swallows every click and the whole wheel: the video
   cannot be paused nor its progress bar moved because what is clicked is the viewer. We mark it an input region with the
   pill (and with the notice, if it is up): outside those boxes the mouse goes through the viewer and reaches the window
   behind. The keys keep going to the window that has the focus: a click on the video keeps it and a click on the pill gives
   the control back to the viewer. --no-mouse-passthrough turns it off. */
struct RegionEntrada {
#ifdef HAVE_PLASMA_SHELL
  struct org_kde_plasma_shell *shell = nullptr;   /* (2.0) */
  struct org_kde_plasma_surface *place = nullptr;
#endif
  struct wl_compositor *comp = nullptr;  /* who makes the region's boxes */
  struct wl_surface *surf = nullptr;     /* the surface of the viewer's window */
  std::string firma = "?";              /* what was sent last time, so as not to repeat each frame. It starts with an impossible value: the empty region (without a pill) also has an empty signature and has to be sent just the same. */
  bool avisoImpreso = false;               /* the keyboard's explanation is only said once */
  bool activo = false;
  /* The corner we leave clickable when the pill is hidden, in pixels of the window. Without any box in the region not one
     movement of the pointer arrives and the pill no longer comes back by itself: with this gap the pointer can enter it and
     the pill reappears. */
  float hogar[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  bool hayHogar = false;
};

struct VkUi {
  std::string confirmedRecenter;
  /* the set shortcuts (v1.09): combination -> action ("Ctrl+Shift+1" -> "3d"), from serve.conf */
  std::map<std::string, std::string> atajosPuestos;
  WeaveTuning tune{};
  Hud hud;
  RegionEntrada region;
  bool quit = false;
  bool exitVideo = false;
  float convBase = 0.0f;  /* the convergence the keys move; the slider's is added */
  double mx = -1.0, my = -1.0;
  Hud::Hit dragging = Hud::HitNone;
  /* The eye's pose the lattice uses, from one frame to the next. The camera brings it when the tracking is on and delivers
     a fresh pose; if not, it is the usual nominal one (the pill's angle by hand was removed in v0.34). */
  EyePose ojoBase{};
  bool ojoBasePuesto = false;
  int anguloImpreso = 0;     /* the last angle we reported in the journal */
  bool inputChanged = true;  /* force a frame when the mouse or the keyboard moved */
  int fbW = 0, fbH = 0;
  int logH = 0;            /* the window's logical height (the one the desktop sees), for the interface */
  /* Handing the screen over: with Tab we minimise ourselves and turn the panel's 3D off, and the browser can be reached
     with the mouse again. On recovering the focus (Meta+Alt+Tab or the task bar) we set the 3D again. entregada=true while
     we are aside. */
  bool entregar = false, entregada = false, recuperar = false;
  GLFWwindow *win = nullptr;
  Rig *rig = nullptr;
  const ViewerOpts *opts = nullptr;
  /* The viewer keeps the screen's keyboard and mouse (that is why the browser stops answering): to be able to pause the
     video without removing the layer we talk to the browser's MPRIS player. mediaPausaManual avoids resuming a video the
     user paused on purpose. */
  Mpris *media = nullptr;
  bool mediaPausaManual = false;
  std::string fmtInfo;       /* " · lado a lado": reminds which format is being interlaced */
  bool convToggle = false;   /* the C key: the viewer's loop turns the converter on or off */
  /* the depth's debug view (v1.12, Ctrl+Shift+9, see weave.frag): the shortcut changes it and the loop passes it to the
     lattice. ODYSSEYVK_VER_PROFUNDIDAD=1 starts with it (for --dump). */
  bool verProfundidad = entornoOdyssey("ODYSSEYVK_VER_PROFUNDIDAD") != nullptr;
  bool compactDepth = false;
#if defined(__linux__) && defined(HAVE_CAPTURE) && defined(HAVE_OPENCV) && defined(HAVE_WAYLAND_WM)
  panelhandoff::Fd poseCapture;
  bool poseCaptureReady = false;
  std::string poseReturnFocus;
#endif
  float compactDepthMix = [] {
    const char *value = entornoOdyssey("ODYSSEYVK_VER_MEZCLA");
    const float mix = value ? (float)std::atof(value) / 100.0f : depthdiag::kCenter;
    return std::isfinite(mix) ? std::clamp(mix, 0.0f, 1.0f) : depthdiag::kCenter;
  }();
  // How much of the image shows through the map side of the comparison (the panel's `depth_blend` order, in %;
  // ODYSSEYVK_DEPTH_BLEND sets a different starting value, 0 for the map alone).
  float depthBlend = [] {
    const char *value = entornoOdyssey("ODYSSEYVK_DEPTH_BLEND");
    const float blend = value ? (float)std::atof(value) / 100.0f : depthdiag::kImageBlend;
    return std::isfinite(blend) ? std::clamp(blend, 0.0f, 1.0f) : depthdiag::kImageBlend;
  }();
  depthdiag::PointerDrag depthPointer;
  depthdiag::Divider depthDivider = [this] {
    depthdiag::Divider divider;
    divider.set(compactDepthMix);
    return divider;
  }();
  bool depthPadGrab = false, depthPadReady = false;
  double depthPadAt = -1.0;
  bool alternarModelo = false;   /* (v1.18) Del in a game: DLSS or the chosen model (the loop attends to it: it has the network) */
  std::string extraInfo;     /* the moment's notice, below the pill: it goes away by itself */
  std::string estadoVideo;   /* " · video en pausa": it is no longer painted (the video itself says so), it stays for debugging */
  bool convInfo = false;     /* tell in the status sentence that the 2D/3D converter is on */
  bool convWant = false;     /* the hub's card asked for "normal video": turn on, do not toggle */
  /* (3.2.42) the user (or the session's start) said the picture is a normal video to be made 3D: the card's or the pill's
     «Normal video», or `--convert`. Not the C key nor a network that just finished downloading: those also run over a real
     side by side, which must stay so if the converter does not open (sinConversor) */
  bool pidioNormal = false;
  bool convFuera = false;    /* the pill's split video button: turn off, do not toggle */
  int modoPedido = 0;        /* the icon buttons: 1 normal · 2 split · 3 smoothed split (0 = nothing) */
  int proporcionMano = 0;    /* (v1.18) clicking «Dividido» again: 0 automatic · 1 unsqueezed · 2 squeezed */
  bool modoTocado = false;   /* (v1.18) the mode was chosen with a button or a key: the detector of the kind of video no longer has a say */
  bool peliHz = false;       /* (v1.18) «Movie Mode · 120 Hz»: in addition, the monitor at a multiple of the film's pace */
  bool peli = false;         /* (v1.18) «Movie Mode»: the viewer draws at the film's pace (see the loop) */
  int preajustePedido = -1;  /* a preset of the performance mode (pill or `preajuste` order): 0..2 */
  int focoPedido = 0;        /* the «AI» chip's menu: 1 = Auto, 2 = Manual (the loop attends to it) */
  /* the games' cursor (experimental branch). With a game below, the pill put up by hand takes the cursor away from it
     (`robando`): the viewer keeps the whole mouse and becomes the active window, which is what releases the game's confined
     cursor (KWin only keeps it confined while the game is the active one). On hiding it, or with a click outside the pill,
     it is given back to `devolverA`. `esJuego`: -1 = not known yet. On going into a game's 3D the pill is shown for a few
     seconds (the shortcuts) and leaves. */
#ifdef HAVE_WAYLAND_WM
  WindowMonitor wm;
#endif
  bool wmProbado = false, wmAbierto = false;
  int esJuego = -1;
  // Guest profiles never turn the host viewer into a local game process.
  guestwin::Kind guest = guestwin::Kind::None;
  bool guestGameDepth = false, guestVideo = false;
  std::string guestRenderPci, providerLease, guestViewLease, guestSteam, guestKey;
  const std::string &effectProfile() const { return guestGameDepth ? guestSteam : appJuego; }
  bool gameRelief() const { return esJuego == 1 || guestGameDepth; }
  std::string appJuego;   /* Steam appid or canonical store ID of the captured game */
  bool robando = false;
  /* (v1.45) the mouse was taken for the frame generation menu: it goes back when the menu closes. (v1.69) when that menu comes out
     of the right edge and when it hides */
  bool menuTookMouse = false, veilReached = false, fgMenuWas = false;
  edgemenu::Watch edge;
  edgemenu::PillIdle pillIdle;
  /* (v1.45) the mouse was taken by the shortcut with the FPS box up and the pill hidden: it is for going to the corner, where
     the pill comes out by proximity; the last time it moved */
  bool mouseForHub = false;
  double mouseForHubAt = 0.0, mouseForHubX = -1.0, mouseForHubY = -1.0;
  bool oyeClicFuera = false;   /* (v1.23) with the pill in sight, the viewer hears the whole window: a click outside it hides it */
  std::string devolverA;
  double robadoMirar = -1.0;
#ifdef HAVE_WAYLAND_WM
  /* (v1.18) the pill's veil: with it, the viewer keeps the mouse without becoming the active window (the game does not lose
     the focus, is not paused or minimised). `conVelo`: this taking goes with the veil and not with the activation */
  std::unique_ptr<Overlay> velo;
  bool veloProbado = false;
#endif
  bool conVelo = false;
  bool presentacionHecha = false;
  /* (1.98) the controller (gamepad.h): `pads` reads them (`mando = no` in serve.conf: none); `padOpening`, the hub is being put up by
     it (the mouse is not taken from the game); `padGive`, it goes back to the game as soon as nothing is held; `padToPanel`, the
     settings panel was opened from it and has it while it is open */
  std::unique_ptr<Gamepads> pads;
  padprofiles::Profiles gamepadProfiles;
  std::unique_ptr<VirtualInput> padVolume;
  double padVolumeNext = 0.0;
  int padVolumeDirection = 0;
  bool padPillAsked = false;
  bool managedVideo = false, closingVideoPill = false, blockPillHover = false;
  std::string videoBackSource;
  std::optional<bool> videoGuidePreference;
  bool padFrameGenAsked = false, padFocusFrameGen = false;
  int fpsFromPill = -1;
  double readGamepadProfilesAt = -1.0;
  bool padOn = true, padEast = false, padOpening = false, padGive = false, padToPanel = false;
  double padToPanelAt = -1.0;   /* when it was handed to the panel: until it is seen running (or 3 s), it is not taken for closed */
  double padPointerAt = -1.0;
  bool padPanelSeen = false, resumePadPill = false;
  bool steamGuide = false, serviceGuide = false;
  pad::GuideTap guideTap;
  pad::GameGuide gameGuide;
#ifdef HAVE_WAYLAND_WM
  GameGuideOverlay gameGuideLayer;
  WheelPulseOverlay wheelPulse;   /* (3.0.14) wheel_pulse.h */
#endif
  double wheelPulseArmed = -1.0;   /* (3.0.14) since when a game is in front, and whether this game start already had its pulse */
  bool wheelPulseDone = false;
  bool gameGuideInViewer = false;
  bool suavizado = true;     /* the split button sets it smoothed (the program's settings remove it) */
  bool suavizadoAuto = false; /* ...or the separation's meter decides it by itself (v0.88) */
  std::string modoElegido;   /* "conv" / "sbs" / "tb": with which kind of 3D the «do not ask again» is stored */
  /* the pill's button and keys 1 and 2: 1 = Samsung's network (mde_*.onnx), 2 = the native one (Depth Anything). redPedida
     is a pending errand the loop attends to with the network stopped. */
  bool textoToggle = false;  /* the R key: signs resting on the screen or not */
  int redPedida = 0;
  /* (v1.12) the pill's Neural | Rendimiento switch: 1 = go to the mode without a network, 2 = to the network. The loop
     attends to it with the network's thread stopped, like redPedida. */
  int modoRedPedido = 0;
  /* (v1.45) the capsule over a game: 1 = DLSS's depth, 2 = the network, 3 = the game's buffer; 0 = nothing pending */
  int depthSourceAsked = 0;
  /* (v1.48) which game this is (its SteamAppId or its executable), for remembering the depth mode it was left in, and whether
     what is asked comes from that memory (it is not written again, and serve.conf neither) */
  std::string gameKey;
  bool fromMemory = false;
  /* (v1.50) the margin of reach over a video (reach.h), in percent: `alcance_margen` in serve.conf */
  int reachMargin = reach::kDefault;
  /* (v1.50) and the head's parallax over it, in percent: `paralaje_video`; -1 = without a line of its own, `paralaje` */
  int videoParallax = -1;
  parallaxaxes::Settings motionSettings;
  bool motionVideo = false;  // Target of the displayed controller and mouse actions.
  /* (v1.56) the same two in the OEM mode: `alcance_margen_oem` and `paralaje_oem` */
  int oemMargin = oem::kMarginDefault, oemParallax = oem::kHeadDefault;
  /* (v1.58) and over a game in the other modes: `alcance_margen_juego` and `paralaje_juego` */
  int gameMargin = oem::kMarginDefault, gameParallax = oem::kHeadDefault;
  /* (v1.68) the strength of the relief in Auto, in percent (relief_presets.h), over a video and over a game: `relieve_fuerza` and
     `relieve_fuerza_juego`; and the preset asked for in the menu (0 to 2) */
  bool youtube = false;
  int youtubeStrength = 0;
  int videoStrength = relief::kStrengthDefault, gameStrength = relief::kStrengthDefault;
  int reliefPresetAsked = -1;
  /* (v1.48) the OEM mode (oem.h): on; what it goes back to (the source and whether the game's depth was wanted); what its
     notice was answered (1 yes, 2 no); what is asked of it (1 = turn it on, with its notice first; 2 = off); and whether the
     notice came from the game's memory */
  bool mouseToCentre = false;   /* (v1.59) the mouse is being taken with its key */
  double mouseTaken = -1.0;   /* (v1.58) when the mouse was last taken: the cursor's ring */
  bool oemOn = false, oemBaseWanted = true, oemFromMemory = false;
  int oemBaseSource = 2, oemAnswer = 0, oemAsked = 0;
  oem::SceneState oemScene;
  bool outsideOnly = false;
  bool layerPresent = false;   /* a game with the layer, alive (once per second) */
  std::string rutaRed[3];    /* [1] and [2]: .onnx path of each network; empty = that network is not available */
  double extraHasta = 0.0;   /* the extra sentence goes away by itself after a few seconds */
  /* The settings window (a SEPARATE process) and `spatialhub ctl tuning` write numbers and an .onnx path in
     ~/.local/state/odysseyvk/ajuste; the loop reads them from there. redRutaPedida is the model change ordered, which is
     attended to with the network stopped, just as keys 1 and 2, and stays ordered until the converter is on. */
  std::string redRutaPedida;
  bool avisoRedLejos = false;   /* report only once that "the converter is off" */
};

/* closing signal (systemctl stop, kill, or serve itself): the session has to leave through the front door to give the panel
   back its mode, turn the lens off and turn the scaler off. If it died of a plain SIGTERM, the monitor stayed in 3D mode
   and the lens on. */
static volatile std::sig_atomic_t gTerm = 0;
static void onTermSignal(int signal) {
  if (signal != SIGUSR1 || !gTerm) gTerm = signal;
}

void printTuning(const VkUi &ui, const char *what) {
  std::printf("[%-11s] weave=%d swap=%d fs=%5.2f align=%+.4f pitch=%.5f xtdyn=%+.4f conv=%+.5f"
              " rampa %+.6f %+.6f prof=%d rel=%d\n",
              what, (int)ui.tune.weave, (int)ui.tune.swapLR, ui.tune.filterSlope, ui.tune.align, ui.tune.pitch,
              ui.tune.xtalkDyn, ui.tune.conv, ui.tune.rampaDX, ui.tune.rampaDY,
              ui.hud.state().depth, ui.hud.state().popout);
  std::fflush(stdout);
}

/* ---- the live adjustment channel ------------------------------------------------------------- The viewer keeps the
   keyboard of the panel's screen, so the numbers could only be moved with that window's keys. The settings window (another
   process) and `spatialhub ctl tuning` move them through files: see src/ajuste.h. Here is the other half: the snapshot of
   what the viewer really uses (the `estado` file) and the account of what keeps changing (`preferencias.log`). */
/* The settings panel, on top of the video. It is another process (the overlaid layer of the card at the edge); it is fully
   detached so that it lives on its own, and pressing the gear again closes it. The pill's gear opens it and, since v0.94,
   the viewer itself when it is asked for the converter and there is no depth network to load. */
static uint64_t g_reflexSignal = 0;
static long g_reflexGamePid = 0;
static float g_gamePresentFps = -1.0f;
static std::string g_pantallaVisor;   /* (v1.18) the viewer's output: the pill's veil and the panel go on the same one */
/* (3.0.44) the monitor the head is calibrated for: `connector`'s, or the first 3D one; its EDID key and its model (head_calibration.h).
   Looked up again every 5 s at most: reading the screens reads their EDID */
static void headCalibrationMonitor(const std::string &connector, double now, std::string *key, std::string *model) {
  static double at = -10.0;
  static std::string lastConnector, k, m;
  if (now - at < 5.0 && connector == lastConnector) {
    *key = k, *model = m;
    return;
  }
  at = now, lastConnector = connector;
  const auto all = pantallas::lista();
  k = connector, m.clear();
  for (const pantallas::Pantalla &p : all)
    if (connector.empty() ? p.clase != pantallas::Normal : p.conector == connector) {
      k = pantallas::keyOf(p.conector, all), m = p.nombre;
      break;
    }
  *key = k, *model = m;
}
static std::string g_neuralScreenKey;   /* (2.7.5) its key for the neural pass's own sections; empty on the 3D monitor */
static std::string g_beamDesktopVrr;
/* (2.6.20) Offload (offload.h), for the state the panel reads: the card the viewer opened on instead of the monitor's (empty:
   the monitor's), and Weft's analysis on another card as «name · ms a flow takes · flows that came · flows that did not» */
static std::string g_offloadViewer, g_offloadWeft;
static std::string g_offloadCompose;   /* (3.0.28) Weft whole on the other card: «name · first ms · shown · late» */
static bool controllerFrameGenAvailable(const VkUi &ui) {
  const auto &framegen = ui.hud.state().fg;
  return framegen.controllerMenu() || (framegen.mako && ui.esJuego == 1);
}

enum class SettingsPage { Hub, Effects, Launcher };
static bool sobreJuego(VkUi &ui);
static weftprofile::Game syncGuestWeft(VkUi &ui);

static std::vector<std::string> viewerPanelArgs(const VkUi *viewer, SettingsPage page, bool fromPad) {
  std::vector<std::string> args = {"--from-pill"};
  if (fromPad) args.push_back("--pad");
  if (viewer) {
    const bool desktop = viewer->opts && viewer->opts->desktop;
    const bool game = !desktop && viewer->gameRelief();
    const bool video = !desktop && viewer->esJuego == 0 && !viewer->guestGameDepth;
    if (viewer->opts && !viewer->opts->captureUuid.empty()) {
      args.insert(args.end(), {"--guide-window", viewer->opts->captureUuid});
      if (video) args.push_back("--guide-video");
    }
    const std::string profile = desktop ? efectos::kDesktop : video ? efectos::kVideos :
                                viewer->effectProfile().empty() ? "*" : viewer->effectProfile();
    if (page == SettingsPage::Effects) {
      if (game) args.insert(args.end(), {"--game-effects", profile});
      else if (desktop) args.push_back("--desktop-effects");
      else if (video) args.push_back("--video-effects");
      else args.insert(args.end(), {"--tab", "5"});
    } else if (game || video || desktop) {
      args.insert(args.end(), {"--effects-profile", profile});
    }
    if (page == SettingsPage::Launcher) {
      args.insert(args.end(), {"--pad-wheel", "--circular-multimedia"});
      if (game) args.push_back("--circular-game");
      else if (!viewer->hud.state().pastilla2D) args.push_back("--circular-video-3d");
      if (controllerFrameGenAvailable(*viewer)) args.push_back("--circular-framegen");
      if (viewer->hud.state().fpsToggleOn) args.push_back("--circular-fps-on");
    }
  }
  if (!g_pantallaVisor.empty()) args.insert(args.end(), {"--output", g_pantallaVisor});
  return args;
}

static void abrirPanelDeAjustes(VkUi *viewer = nullptr, SettingsPage page = SettingsPage::Hub, bool fromPad = false) {
  if (viewer && viewer->opts && !viewer->opts->desktop && !viewer->opts->captureUuid.empty()) sobreJuego(*viewer);
  const auto args = viewerPanelArgs(viewer, page, fromPad);
  const pid_t pid = ::fork();
  if (pid == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    /* (v1.16) from the pill: the panel carries the arrow to go back to it, next to the cross; and the light one if it is
       there */
    /* (v1.18) and on the viewer's screen: with ShaderHub's session on another screen, the panel came out on the 3D's
       (MEASURED on 28 Nov: the session on DP-7 and «panel puesto en DP-4») */
    /* (1.98) and from the controller: the panel takes it and shows its focus ring at once */
    execPanelDeAjustes(args);
    ::_exit(127);
  }
  if (pid > 0) {
    int stHijo = 0;
    ::waitpid(pid, &stHijo, 0);
  }
}
static bool g_cantosFinos = true;   /* v0.89: the map goes as it is and the shader looks for each eye's view */
static double g_fpsVisto = 0.0, g_mapaMs = 0.0;   /* for the `estado`: the performance tab shows it */
/* (v1.25) for ShaderBeam: the panel's Hz (the settings panel takes the CRT's Hz slider that far), the viewer's frames that
   took more than one and a half refreshes (each one is a lost refresh: a flash with the beam) and how long the viewer's
   frame takes on the card (the average of the last 5 s) */
static double g_hzPanel = 0.0, g_tarjetaMs = 0.0;
/* (3.0.22) what a turn that presents takes in Mailbox (ms, the 90th percentile): the lock's grid never has points closer than that */
static double g_mailboxDrawMs = 0.0;
static double g_lockLateSum = 0.0;   /* (3.0.22) how late the locked points went out (for ODYSSEYVK_WEFT_STEPS) */
static long g_lockLateN = 0, g_lockLateOver = 0;
/* (v1.31) THE MAP, TO A FILE. Rodolfo, with Stray and 1.30: «igual» (the squares next to the posts). Three supposed causes
   (resolution, delay, the cut's threshold) do not reproduce them with a scene of exact depth: the real map is needed. On
   setting the debug view (Ctrl+Shift+9) the network's thread stores once, in ~/.local/state/odysseyvk/foto-mapa/: crudo.pgm
   (the map before signs and HUD), rotulos.pgm (after the signs), mapa.pgm (after the HUD and the other layers: the one that
   is uploaded) and guia.ppm (the colours that travel with it). Only on this machine and always the same four files */
static std::atomic<bool> g_fotoMapa{false};
static void guardaFoto(const char *nombre, const uint8_t *d, int n, int canales) {
  ::mkdir(rutaEstadoOdyssey("foto-mapa").c_str(), 0700);
  const std::string ruta = rutaEstadoOdyssey("foto-mapa") + "/" + nombre;
  FILE *f = std::fopen(ruta.c_str(), "wbe");
  if (!f) return;
  std::fprintf(f, "P%d\n%d %d\n255\n", canales == 1 ? 5 : 6, n, n);
  if (canales == 1) std::fwrite(d, 1, (size_t)n * n, f);
  else
    for (size_t i = 0; i < (size_t)n * n; i++) std::fwrite(d + 4 * i, 1, 3, f);
  std::fclose(f);
}
static uint64_t g_refrescosLentos = 0, g_vueltasLargas = 0;   /* and, of those, the ones that are the viewer's: its turn took more than one refresh */
/* (v1.16) and for the panel's debug view: the maps made (from there, the maps per second) and what the network alone
   takes */
static long long g_mapasHechos = 0;
static Cadencia g_cadencia;   /* (v1.18) the pace of the arriving video: «Movie Mode» */
static PasoFijo g_paso;       /* (v1.18) and its clock: the film's frames, at a fixed pace (paso.h) */
/* (v1.18) «Movie Mode · 120 Hz». Rodolfo: «quiero que la pantalla muestre 24», and about both ways (spreading at a fixed
   pace, or in addition setting the monitor to 119.88 Hz): «probar ambos». MEASURED: at 164.98 Hz a film frame lasts 7
   refreshes 88 % of the times and 6 the other 12 %; at 119.88, always 5. Here ONLY that output's mode is changed
   (Panel::soloModo) and the earlier one is noted to give it back: on removing Movie Mode and before each rig.shutDown() (on
   Rodolfo's machine the 3D changes neither mode nor scale, so the session, on leaving, would not give it back) */
struct PeliHz {
  bool puesto = false;
  std::string salida;
  std::string originalMode;
  double hz = 0.0, hzAntes = 0.0;
};
static PeliHz g_peliHz;
static bool peliHzPoner(const std::string &salidaPedida, double fps, std::string &dicho) {
  if (!g_peliHz.originalMode.empty()) {
    dicho = "The previous movie refresh rate still needs restoration";
    return false;
  }
  if (const char *e = entornoOdyssey("ODYSSEYVK_PELI_HZ"); e && (e[0] == '0' || e[0] == 'n')) return dicho = "apagado con ODYSSEYVK_PELI_HZ", false;
  const std::string salida = salidaPedida.empty() ? Panel::resolveOutput("") : salidaPedida;
  PanelState st;
  std::string err;
  if (salida.empty() || !Panel::query(salida, st, &err)) return dicho = "no se pudo leer el monitor" + (err.empty() ? std::string() : ": " + err), false;
  double hz = 0.0;
  const int modo = paso::modoParaPelicula(st.modes, st.modeRes, fps, &hz);
  if (modo < 0) return dicho = "el monitor no tiene un modo con un numero entero de refrescos por cuadro (esta en " + st.modeRes + ")", false;
  const size_t arroba = st.modeRes.find('@');
  g_peliHz = PeliHz{};
  g_peliHz.salida = salida, g_peliHz.hz = hz, g_peliHz.hzAntes = arroba == std::string::npos ? 0.0 : std::atof(st.modeRes.c_str() + arroba + 1);
  if (modo != st.modeIndex) {
    g_peliHz.originalMode = st.modeRes;
    if (!Panel::soloModo(salida, modo, &err)) return dicho = "kscreen-doctor no quiso cambiar el modo: " + err, false;
  }
  g_peliHz.puesto = true;
  dicho = salida + " de " + st.modeRes + " a " + Panel::modeName(st, modo) + (modo == st.modeIndex ? " (ya estaba)" : "");
  return true;
}
static bool peliHzQuitar() {
  g_peliHz.puesto = false;
  if (!g_peliHz.originalMode.empty()) {
    PanelState display;
    std::string err;
    const auto &output = g_peliHz.salida;
    const auto &savedMode = g_peliHz.originalMode;
    bool restored = Panel::query(output, display, &err);
    if (restored && display.modeRes != savedMode) {
      restored = Panel::soloModo(output, Panel::modeNumber(display, savedMode), &err) &&
                 Panel::query(output, display, &err) && display.modeRes == savedMode;
    }
    if (!restored) {
      std::fprintf(stderr, "[pelicula] KScreen did not confirm the saved mode %s on %s%s%s\n",
                   savedMode.c_str(), output.c_str(), err.empty() ? "" : ": ", err.c_str());
      return false;
    }
    std::printf("[pelicula] Restored %s on %s\n", savedMode.c_str(), output.c_str());
  }
  g_peliHz = PeliHz{};
  return true;
}
/* (v1.71) ShaderBeam by itself, over a video: the monitor's rate. Rodolfo: «Sigue con los Hz». Which one and when, haz_clock.h (modeFor,
   RateKeeper); here it is put and given back, with kscreen-doctor on another thread: each order takes tenths of a second and the beam paints
   every refresh. The modes are told apart by their name: kscreen-doctor's numbers run over all the monitors, and they change if another one
   goes away. What is put is noted on disk (Panel::noteRate) and the mode there was is given back on leaving (beamHzBack); if it cannot be, or
   the viewer dies, the panel's snapshot stays for the service or for the next session */
struct BeamHz {
  struct Answer {
    bool read = false, put = true, sent = false, byUser = false;
    PanelState st;
    std::string err, asked;
  };
  std::future<Answer> job;
  haz::RateKeeper keeper;
  std::vector<haz::Mode> modes;       /* those of the present size; `index` is the place in `names` */
  std::vector<std::string> names;
  std::string output, own, now;       /* the names of the mode it had and of the one it has (empty: not known) */
  double ownHz = 0.0, hz = 0.0;       /* their exact Hz, 0 = not known */
  bool asked = false, touched = false;   /* touched: the viewer has ordered another rate, and its own has not been seen back */
  int tries = 0;
  double nextRead = 0.0;
  std::string refused;                /* the last mode it would not take, so as to say it once */
  int at(const std::string &name) const {
    for (size_t i = 0; i < names.size(); i++)
      if (names[i] == name) return (int)i;
    return -1;
  }
  bool changed() const { return touched && now != own; }
};
static BeamHz g_beamHz;
static double g_hzOwn = 0.0;   /* the rate the monitor has been given back, until the viewer's loop notes it */
static bool g_beamHzMay = false;   /* it may change it here and now (for the panel) */
static double hzDeModo(const std::string &name) {
  const size_t at = name.find('@');
  return at == std::string::npos ? 0.0 : std::atof(name.c_str() + at + 1);
}
/* puts that mode (empty = none, it only reads) and reads how it was left. `believed` is the one it is thought to have: if it has another, the
   user has changed it, and nothing is sent. `own`: giving its own back is not noted */
static BeamHz::Answer beamHzOrder(const std::string &output, const std::string &mode, const std::string &believed, const std::string &own) {
  BeamHz::Answer a;
  a.asked = mode;
  a.read = Panel::query(output, a.st, &a.err) && !a.st.modeRes.empty();
  if (mode.empty() || !a.read) return a.put = mode.empty(), a;
  if (a.st.modeRes == mode) return a;
  if (!believed.empty() && a.st.modeRes != believed) return a.byUser = true, a.put = false, a;
  const int number = Panel::modeNumber(a.st, mode);
  if (number < 0) return a.put = false, a.err = "it no longer has the mode " + mode, a;
  if (mode != own) Panel::noteRate(output, mode);
  a.sent = true;
  a.put = Panel::soloModo(output, number, &a.err);
  std::string err;
  a.read = Panel::query(output, a.st, &err) && !a.st.modeRes.empty();
  if (!a.read && a.err.empty()) a.err = err;
  return a;
}
static void beamHzTake(const BeamHz::Answer &a) {
  BeamHz &b = g_beamHz;
  if (!a.read) {
    if (a.sent) b.now.clear(), b.hz = 0.0;   /* it may be at the new one: it is not known, and it is read again */
    return;
  }
  if (b.own.empty()) {   /* the first time: the modes of the size it is in */
    const std::string size = a.st.modeRes.substr(0, a.st.modeRes.find('@') + 1);
    int w = 0, h = 0;
    if (size.empty() || std::sscanf(size.c_str(), "%dx%d@", &w, &h) != 2 || !supported::nativeSize(w, h)) return;
    for (const auto &m : a.st.modes)
      if (m.second.rfind(size, 0) == 0 && b.at(m.second) < 0) b.modes.push_back({(int)b.names.size(), hzDeModo(m.second)}), b.names.push_back(m.second);
    b.own = a.st.modeRes, b.ownHz = hzDeModo(b.own);
  }
  if (a.byUser) b.own = a.st.modeRes, b.ownHz = hzDeModo(b.own);   /* what the user puts is its own from now on */
  b.now = a.st.modeRes, b.hz = hzDeModo(b.now);
  if (b.touched && b.now == b.own) b.touched = false, Panel::clearRate();
}
/* the monitor's own rate back: on leaving, or on letting go of the panel. False if it could not be */
static bool beamHzBack() {
  BeamHz &b = g_beamHz;
  if (b.job.valid()) beamHzTake(b.job.get());
  bool done = true;
  if (b.touched) {
    const BeamHz::Answer a = beamHzOrder(b.output, b.own, b.now, b.own);
    beamHzTake(a);
    done = !b.touched;
    if (done) g_hzOwn = b.hz;
    std::printf("[shaderbeam] the monitor %s %s%s\n", b.output.c_str(), a.byUser ? ("was put at " + b.now + " by hand: it is left so").c_str() : done ? ("is back at " + b.now).c_str() : ("could NOT go back to " + b.own).c_str(),
                done || a.err.empty() ? "" : (": " + a.err).c_str());
    std::fflush(stdout);
  }
  b = BeamHz{};
  return done;
}
/* the exact ones (119.88, 164.98) when they are known: GLFW rounds them */
static double exactHz(int hz) {
  const double rounded = hz > 0 ? (double)hz : 60.0;
  for (double exact : {g_peliHz.puesto ? g_peliHz.hz : 0.0, g_beamHz.hz})
    if (exact > 1.0 && std::fabs(exact - rounded) < 0.6) return exact;
  return rounded;
}
/* everything the viewer changed in the monitor's mode. False if something could not be given back */
static bool monitorHzBack() {
  const bool movieRestored = peliHzQuitar();
  return beamHzBack() && movieRestored;
}
/* each turn: the order under way and, if it is time, the next one. `may`: the beam goes by itself over a video and is allowed to change it ·
   `frames`: the ones that come out, at their pace (0 = not known now). It says in `*hz` the monitor's, and in `*said` what to tell the user */
static void beamHzStep(double now, bool may, double frames, int *hz, std::string *said) {
  BeamHz &b = g_beamHz;
  g_beamHzMay = may;
  if (b.job.valid()) {
    if (b.job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    const BeamHz::Answer a = b.job.get();
    beamHzTake(a);
    if (a.read && b.hz > 30.0) *hz = (int)std::lround(b.hz);
    if (a.byUser) {
      b.keeper = haz::RateKeeper{};
      std::printf("[shaderbeam] the monitor %s has been put at %s by hand: that is its own now\n", b.output.c_str(), b.now.c_str());
    } else if (!a.asked.empty() && !a.read) {
      b.nextRead = now + 2.0;
      std::printf("[shaderbeam] the monitor %s: it is not known how it was left (%s)\n", b.output.c_str(), a.err.c_str());
    } else if (!a.asked.empty()) {
      const bool there = a.put && b.now == a.asked;
      std::printf("[shaderbeam] the monitor %s: %s%s\n", b.output.c_str(), there ? ("at " + b.now).c_str() : ("it stays at " + b.now).c_str(),
                  there ? "" : (" and not at " + a.asked + (a.err.empty() ? std::string() : " (" + a.err + ")")).c_str());
      if (there) b.refused.clear();
      else if (b.refused != a.asked) b.refused = a.asked, *said = idioma::trf("El monitor no quiso cambiar a {} Hz", {std::to_string((int)std::lround(hzDeModo(a.asked)))});
      if (!there && a.asked != b.own) {   /* that mode is not asked for again */
        const int i = b.at(a.asked);
        b.modes.erase(std::remove_if(b.modes.begin(), b.modes.end(), [&](const haz::Mode &m) { return m.index == i; }), b.modes.end());
      }
    } else if (!a.read) {
      b.nextRead = now + 5.0;
      if (b.own.empty() && ++b.tries < 6) b.asked = false;
      std::printf("[shaderbeam] the monitor %s could not be read: %s\n", b.output.c_str(), a.err.c_str());
    } else {
      std::string list;
      for (const haz::Mode &m : b.modes) list += (list.empty() ? "" : ", ") + b.names[(size_t)m.index];
      std::printf("[shaderbeam] the monitor %s is at %s; of that size it has %s\n", b.output.c_str(), a.st.modeRes.c_str(), list.empty() ? "none that can be used" : list.c_str());
    }
    std::fflush(stdout);
    return;
  }
  if (!b.asked) {
    if (!may || now < b.nextRead) return;
    b.asked = true;
    b.output = g_pantallaVisor;
    b.job = std::async(std::launch::async, beamHzOrder, b.output, std::string(), std::string(), std::string());
    return;
  }
  if (b.own.empty()) return;
  if (b.now.empty()) {   /* the last order's result could not be read */
    if (now >= b.nextRead) b.nextRead = now + 5.0, b.job = std::async(std::launch::async, beamHzOrder, b.output, std::string(), std::string(), std::string());
    return;
  }
  const int own = b.at(b.own), present = b.at(b.now), put = b.keeper.step(now, may, frames, b.modes, own, present);
  if (put < 0 || put == present) return;
  const std::string name = b.names[(size_t)put];
  std::printf("[shaderbeam] %.2f frames: the monitor goes from %s to %s\n", frames, b.now.c_str(), name.c_str());
  std::fflush(stdout);
  const std::string n = std::to_string((int)std::lround(hzDeModo(name)));
  if (b.refused != name) *said = name == b.own ? idioma::trf("ShaderBeam: el monitor vuelve a {} Hz", {n}) : idioma::trf("ShaderBeam: el monitor pasa a {} Hz, a la medida del vídeo", {n});
  if (name != b.own) b.touched = true;
  b.job = std::async(std::launch::async, beamHzOrder, b.output, name, b.now, b.own);
}
static double g_redMs = 0.0;
static std::string g_modeloEnUso;   /* the .onnx the converter has open, for the notices */
/* (v1.13) DLSS's depth, for the `estado` (the settings window) and the box next to the pill: the FPS of the game and of the
   layer (0 = none arrives), what is read and the share of the map of the game's HUD (< 0 = without it) */
[[maybe_unused]] static float g_fpsJuego = 0.0f, g_fpsCapa = 0.0f, g_hudJuego = -1.0f;   /* (v1.16) without the network they are not used */
/* (v1.15) what other layers draw on top of the game (capasajenas.h: vkDaedalus's menu and HUD, MangoHud). The main thread
   looks at it; the map's thread flattens its pieces, and with the menu open the pill steps aside */
static std::mutex g_ajenasMx;
static std::vector<ajenas::Zona> g_zonasAjenas;
static ajenas::Estado g_ajenas;

/* those pieces (from 0 to 1) to the support plane in the map (n x n, the frame squashed to a square), with a soft border of
   two points of the map; the side that touches the image's edge, without a border */
[[maybe_unused]] static void aplanarZonas(std::vector<uint8_t> &m, int n, float plano, const std::vector<ajenas::Zona> &zs) {
  if (n < 2 || m.size() != (size_t)n * n) return;
  const float destino = plano * 255.0f, borde = 2.0f, lejos = 1e9f;
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      const float px = (float)x + 0.5f, py = (float)y + 0.5f;
      float w = 0.0f;
      for (const ajenas::Zona &z : zs) {
        const float d = std::min(std::min(z.x0 <= 0.0f ? lejos : px - z.x0 * n, z.x1 >= 1.0f ? lejos : z.x1 * n - px),
                                 std::min(z.y0 <= 0.0f ? lejos : py - z.y0 * n, z.y1 >= 1.0f ? lejos : z.y1 * n - py));
        w = std::max(w, std::max(0.0f, std::min(1.0f, d / borde + 0.5f)));
      }
      if (w > 0.0f) {
        uint8_t &v = m[(size_t)y * n + x];
        v = (uint8_t)std::lround((float)v + (destino - (float)v) * w);
      }
    }
}
static std::string g_profJuego;
static std::string g_directFrames;   /* (3.2.34) the game's frames straight from the game (direct_frames.h): how it stands, for the state file */
/* (3.2.38) the reader itself, at file scope so that the paths that leave the capture branch early (the screen handed over) can
   stop asking at once; and whether the frames come that way right now (the effects «inside the game» then run here) */
static directframes::Reader g_direct;
static bool g_directOn = false;
/* (3.5.6) Neural Forge's finished frames (forge_sink_source.h): whether they flow right now (the effects and the neural budget
   then behave as with the direct frames: the viewer applies the effects, once), which present the frame shown was (for the
   depth guide) and how it stands, for the state file */
static bool g_forgeSinkOn = false;
static uint64_t g_forgeSourcePresent = 0;
static uint32_t g_forgeSourceW = 0, g_forgeSourceH = 0;
static uint64_t g_forgeSourceArrivedNs = 0;   /* when that frame's FRAME arrived (CLOCK_MONOTONIC) */
static std::string g_forgeSinkFrames;
/* (3.5.6) Neural Forge's frames are the viewer's source and Neural Forge is connected: the game's swapchain hands them here, and
   its window gets only the first frame of each swapchain. The screen is not handed over to that window meanwhile */
static bool g_forgeHoldsGame = false;
/* the FPS box: `fps_juego = no` in serve.conf (ODYSSEYVK_FPS_JUEGO=0) removes it; the settings window changes it live with
   the `fps_juego` order */
static bool g_fpsCuadro = [] {
  const char *e = std::getenv("ODYSSEYVK_FPS_JUEGO");
  return !(e && e[0] == '0');
}();
/* (v1.18) and the videos' one, apart. Rodolfo: «que haya monitor basico de fps en videos, y que se pueda activar y
   desactivar separado del de juegos, no opciones en el de video, solo los de cuadros normales y generados si se activa el
   boton». `fps_video = si` in serve.conf (the FG tab's switch; ODYSSEYVK_FPS_VIDEO=1 for the tests): off by default
   (before, they had asked for none to come out over videos). `g_genVideoPorSeg`: the video's generated frames shown per
   second (0 without the generation) */
static bool g_fpsVideo = [] {
  const char *e = std::getenv("ODYSSEYVK_FPS_VIDEO");
  return e && e[0] == '1';
}();
static std::string g_screenKey;   /* (3.0.12) this monitor's key (pantallas::keyOf), for fg_defaults.h */
static float g_realPerSec = 0.0f;   /* (2.6.17) the real frames the viewer's generation is given per second: the menu's «Ahora» */
/* (2.7.x) the pictures presented (fg_pacing.h, ShownCount), and what the turn being drawn carries: counted after its present */
static fgpacing::ShownCount g_pictures;
static const void *g_turnView = nullptr;
static bool g_turnNew = false, g_turnHeld = false, g_turnFg = false;
/* (2.7.21) Mailbox with Weft's batches: a slot of the batch came due this turn (it is presented at once, past the refresh:
   fgpacing::mailboxMay), and when the next one is due (-1 = none), for the nap of a turn that draws nothing */
static bool g_fgSlotDue = false;
static double g_fgNextDue = -1.0;
static float g_genVideoPorSeg = 0.0f, g_shownPerSec = 0.0f;   /* (v1.78) the second one, the pictures on screen: made to measure, the real one is not shown */
/* (v1.18) ShaderBeam, asked for in the settings of the game below: -1 not known yet · 0 no · 1 yes (see the loop, where it
   is read, and where the game's frame generation is turned off while it is on) */
/* (v1.70) where a turn of the loop that takes more than a refresh spends it: with ShaderBeam each one is a flash. MEASURED in the log (30 Nov
   and 1 Dec): from 60 s on, 48 in 40 minutes, of 14 or of 32 ms, without anything saying whose they are */
struct Stretch {
  double last = 0.0, worst = 0.0;
  const char *what = "";
  int said = 0;
  double saidAt = -10.0;
  void start(double t) { last = t, worst = 0.0, what = ""; }
  void mark(const char *name) {
    const double t = glfwGetTime();
    if (t - last > worst) worst = t - last, what = name;
    last = t;
  }
  void say(double whole, double now) {
    if (said >= 80 || now - saidAt < 0.5) return;
    said++, saidAt = now;
    std::printf("[vuelta] a turn of %.1f ms: %.1f of them in %s\n", 1000.0 * whole, 1000.0 * worst, what);
  }
};
static double hazFramesTaller() {
  static const double v = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_SHADERBEAM_FRAMES");
    return e ? std::atof(e) : 0.0;
  }();
  return v;
}
static haz::Auto g_haz;       /* (v1.70) ShaderBeam by itself (haz_clock.h): the pace of the frames that arrive and what beats the CRT */
static double g_hazStopped = -1.0;   /* the image has stopped and is being nudged (see there): those frames are not the video's pace */
/* (2.6.12) this session's game: DLSS's depth brought a scene, and the most used buffer did not. MEASURED on 4 Dec with
   NINJA GAIDEN 2 Black: 6 s after the viewer asked the layer for the most used buffer again (performance mode, then a
   probe to DLSS and back), the game's GPU stopped with Xid 69 and Xid 32. Once these are known the viewer keeps DLSS's
   depth and does not ask for that buffer again */
static bool g_dlssDepthScene = false, g_nativeDepthEmpty = false;
static long g_hazGroups = 0, g_hazEmpty = 0;   /* groups of CRT refreshes (one per frame of the video), and those that found no new one */
static int g_hazPedido = -1;
/* (v1.18) the FPS monitor's style (Hud::State::fpsEstilo): `fps_estilo = completo|pastilla|cuadrado|compacto|basico` in
   serve.conf and the panel's `fps_estilo` order */
static int estiloFpsDe(const std::string &t) {
  const std::string v = strLower(t);
  return v == "pastilla" ? 1 : v == "cuadrado" ? 2 : v == "compacto" ? 3 : v == "basico" ? 4 : 0;
}
/* (v1.48) the OEM mode's pill: `pildora_oem = no` in serve.conf (ODYSSEYVK_PILDORA_OEM=0) takes it away; live, the order of the
   same name (the 3D tab's switch) */
static bool g_oemPill = [] {
  const char *e = entornoOdyssey("ODYSSEYVK_PILDORA_OEM");
  return !(e && e[0] == '0');
}();
static int g_fpsEstilo = [] {
  const auto conf = ajuste::leerServeConf();
  const auto it = conf.find("fps_estilo");
  return it == conf.end() ? 0 : estiloFpsDe(it->second);
}();
/* (v1.17) what the box watches besides the FPS: `monitor = ...` in serve.conf and the panel's `monitor` order */
/* (v1.69) `borde_fg_juegos = no` in serve.conf: over a game the right edge only brings the menu out with the mouse already taken (games
   that scroll at the edge of the screen) */
static bool g_edgeInGames = true;
static std::set<std::string> g_monitor = [] {
  const auto conf = ajuste::leerServeConf();
  const auto it = conf.find("monitor");
  return it == conf.end() ? std::set<std::string>() : monitor::deTexto(it->second);
}();
/* (v1.14) the layer's FPS cap: `capa_fps_tope` in serve.conf (ODYSSEYVK_CAPA_TOPE) and the settings window's
   `capa_fps_tope` order, at once; it is passed to the layer with the heartbeat (protocol v6) */
static const bool g_topeCapaPuesto = [] {
  const char *e = std::getenv("ODYSSEYVK_CAPA_TOPE");
  ponerTopeCapa(e ? (unsigned)std::max(0, std::atoi(e)) : 0u);
  if (const char *f = std::getenv("ODYSSEYVK_FUENTE_PROF")) ponerFuenteJuego(std::strcmp(f, "nativa") == 0 ? 2 : 1);   /* (v1.45) */
  return true;
}();
static std::string g_tarjetaEnUso;    /* "NVIDIA" or "CPU": what ONNX Runtime reports */
/* (2.6.20) why the capture fell back to memory, for the hub (`captura_memoria` in the state; see compositor_card.h) */
static compositorcard::MemoryFallback g_captureMemory;

/* ---------- (v1.18) the network's card, alone (`red = auto`) ---------- Rodolfo: «replicar el offloading de gpu: ellos
   hacen evaluaciones al inicio de la partida y ajustan y se quedan con la gpu y capa que mejor rinda», «que se haga con la
   capa que corre, que solo se repita al cambiar de capa», «prioritize dedicated cards», «recuerda que la tarjeta secundaria
   debe procesar lo pesado del modelo, no la principal». What Neural Forge does (its code, AGPL; here only the idea): the
   network on another card and on the game's only the capture and the composition; the user chooses the other one
   (NEURAL_FORGE_OFFLOAD_GPU) and if it cannot cope it goes back to the game's (LateRule); the first frames after starting
   do not count. Here: the main one is the viewer's (the one that draws the 3D and the game) and the capture, the small copy
   and the lattice stay on it; the heavy part, the network, goes to a secondary one (paraLaRed). If there is more than one
   where it can go, they are measured with the running layer (EvalTarjeta) and the winner for that layer is stored: it is
   not measured again until the layer changes (another network) or the machine's cards do. */
static std::string g_tarjetaNombre;   /* the network's one now, short («RTX 5080»); empty = unknown */
static std::string g_tarjetaPor;      /* why it is there: «secundaria», «medida», «a mano»... */
static std::string g_netProcess;      /* (3.2.40) «own <pid>»: the network runs in a process of its own (net_process.h); «viewer»: in this one */
static std::string g_prueba;          /* what the last test of what runs said («[prueba]» in the log) */

/* The UUID of the viewer's card written as CUDA writes it («gpu-xxxxxxxx-xxxx-…»): NVIDIA gives the same one to Vulkan and
   to CUDA (it is how they are matched in their interoperability), so it is known which of the network's is the main one.
   And its PCI address (VK_EXT_pci_bus_info), which is how the network's AMD ones are named */
static void idsDeVulkan(VkPhysicalDevice p, std::string &uuid, std::string &pci) {
  uuid.clear(), pci.clear();
  if (p == VK_NULL_HANDLE) return;
  uint32_t n = 0;
  vkEnumerateDeviceExtensionProperties(p, nullptr, &n, nullptr);
  std::vector<VkExtensionProperties> ext(n);
  if (n) vkEnumerateDeviceExtensionProperties(p, nullptr, &n, ext.data());
  bool hayPci = false;
  for (const VkExtensionProperties &e : ext)
    if (std::strcmp(e.extensionName, VK_EXT_PCI_BUS_INFO_EXTENSION_NAME) == 0) hayPci = true;
  VkPhysicalDevicePCIBusInfoPropertiesEXT bus{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PCI_BUS_INFO_PROPERTIES_EXT};
  VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
  id.pNext = hayPci ? &bus : nullptr;
  VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
  p2.pNext = &id;
  vkGetPhysicalDeviceProperties2(p, &p2);
  static constexpr char hex[] = "0123456789abcdef";
  uuid = "gpu-";
  for (int k = 0; k < 16; ++k) {
    if (k == 4 || k == 6 || k == 8 || k == 10) uuid += '-';
    uuid += hex[id.deviceUUID[k] >> 4];
    uuid += hex[id.deviceUUID[k] & 15];
  }
  if (hayPci) {
    char b[32];
    std::snprintf(b, sizeof b, "%04x:%02x:%02x.%x", bus.pciDomain, bus.pciBus, bus.pciDevice, bus.pciFunction);
    pci = b;
  }
}

static bool mismaDireccionPci(const std::string &a, const std::string &b) {
  unsigned d1 = 0, b1 = 0, s1 = 0, f1 = 0, d2 = 0, b2 = 0, s2 = 0, f2 = 0;
  return !a.empty() && !b.empty() && std::sscanf(a.c_str(), "%x:%x:%x.%x", &d1, &b1, &s1, &f1) == 4 &&
         std::sscanf(b.c_str(), "%x:%x:%x.%x", &d2, &b2, &s2, &f2) == 4 && d1 == d2 && b1 == b2 && s1 == s2 && f1 == f2;
}

/* (3.2.36) the UUID (as the network's engine writes it) of the Vulkan device at that PCI address; empty if none is there */
static std::string uuidOfPci(VkInstance inst, const std::string &pci) {
  if (inst == VK_NULL_HANDLE || pci.empty()) return {};
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(inst, &n, nullptr);
  std::vector<VkPhysicalDevice> devs(n);
  if (n) vkEnumeratePhysicalDevices(inst, &n, devs.data());
  for (uint32_t i = 0; i < n && i < devs.size(); i++) {
    std::string uuid, at;
    idsDeVulkan(devs[i], uuid, at);
    if (mismaDireccionPci(at, pci)) return uuid;
  }
  return {};
}

/* the viewer's card: the main one. (v1.18) And the game's, if it was sent to another (its line's variables, see
   integ::tarjetasParaJuego): with the 3D monitor on one card and the game on another, both work and neither is the
   secondary one */
struct TarjetaVisor {
  std::string uuid, pci;
  std::string juego;   /* the name of the game's card («RTX 4090»), or empty: the viewer's */
  /* (3.2.36) and by address, from the game's settings: known when the viewer starts, before the game's window gives its process
     (the name above comes from that process, and on 12 Dec 2026 it came a second after the network had opened on the game's card) */
  std::string juegoUuid, juegoPci;
  netcard::Who who() const {
    netcard::Who w;
    w.viewerUuid = uuid, w.viewerPci = pci, w.gameUuid = juegoUuid, w.gamePci = juegoPci, w.gameName = juego;
    return w;
  }
  static netcard::Card card(const DepthNet::Candidata &c) {
    netcard::Card k;
    k.gpu = c.gpu, k.id = c.id, k.name = c.nombre, k.dedicated = c.dedicada, k.fits = c.cabe;
    return k;
  }
  bool esJuego(const DepthNet::Candidata &c) const { return netcard::isGame(card(c), who()); }
  bool es(const DepthNet::Candidata &c) const {
    return (!uuid.empty() && strLower(c.id) == uuid) || mismaDireccionPci(c.id, pci);
  }
  /* by the key of the watching module («gpu:GPU-…» from NVML, «gpu:amd:0000:03:00.0»): to read how busy it is */
  bool esMonitor(const std::string &clave) const {
    if (clave.rfind("gpu:amd:", 0) == 0) return mismaDireccionPci(clave.substr(8), pci);
    return clave.rfind("gpu:", 0) == 0 && !uuid.empty() && strLower(clave.substr(4)) == uuid;
  }
};

/* Where the network's heavy part can go, of the cards with room:
   1. the dedicated ones that are not the viewer's (the secondary one: Rodolfo, «debe procesar lo pesado del modelo, no la
      principal»); with one, it goes there without measuring anything;
   2. if there is none, the viewer's and the integrated ones, which are measured (an integrated one may not cope, and the
     main one also draws the game: the one that takes the least from it wins);
   3. if not either, none: the network decides by itself (the CPU), as always.
   ODYSSEYVK_TARJETA_MEDIR=todas measures all those with room, the viewer's included (to try the measurement on a machine
   with a single secondary one, like Rodolfo's) */
static std::vector<DepthNet::Candidata> paraLaRed(const std::vector<DepthNet::Candidata> &ts, const TarjetaVisor &visor) {
  const char *m = entornoOdyssey("ODYSSEYVK_TARJETA_MEDIR");
  const bool todas = m && strLower(m) == "todas";
  /* (3.2.36) the rule is net_card.h's: with the game drawn on another card than the viewer's, that card is no candidate at all
     (before, with no secondary left, it was one of «the rest», and the engine's first card was the game's) */
  std::vector<netcard::Card> cards;
  for (const DepthNet::Candidata &c : ts) cards.push_back(TarjetaVisor::card(c));
  std::vector<DepthNet::Candidata> out;
  for (const netcard::Card &k : netcard::candidates(cards, visor.who(), todas).cards)
    for (const DepthNet::Candidata &c : ts)
      if (c.gpu == k.gpu) out.push_back(c);
  return out;
}

/* the layer being measured: the network (its file) and the cards there are (all of them, whether or not the network fits).
   Another network, or another card in the machine, is another layer: it is measured again */
static std::string claveCapa(const std::string &modelo, const std::vector<DepthNet::Candidata> &ts) {
  std::vector<std::string> ids;
  for (const DepthNet::Candidata &c : ts) ids.push_back(strLower(c.id));
  std::sort(ids.begin(), ids.end());
  std::string base = modelo;
  if (const size_t b = base.find_last_of('/'); b != std::string::npos) base = base.substr(b + 1);
  std::string k = base + "|";
  for (size_t i = 0; i < ids.size(); i++) k += (i ? "," : "") + ids[i];
  return k;
}

/* what was measured, in ~/.local/state/odysseyvk/tarjeta_red: «key = id · name · when · what was measured» */
static std::string rutaTarjetaRed() { return rutaEstadoOdyssey("tarjeta_red"); }
static std::map<std::string, std::string> leerTarjetasRed() {
  std::map<std::string, std::string> m;
  std::string t;
  if (!readSmallFile(rutaTarjetaRed(), t)) return m;
  std::istringstream in(t);
  std::string l;
  while (std::getline(in, l)) {
    if (l.empty() || l[0] == '#') continue;
    const size_t e = l.find(" = ");
    if (e == std::string::npos) continue;
    std::string v = l.substr(e + 3);
    const size_t f = v.find(" · ");
    m[l.substr(0, e)] = strTrim(f == std::string::npos ? v : v.substr(0, f));
  }
  return m;
}
static void guardarTarjetaRed(const std::string &clave, const std::string &valor) {
  std::string t, fuera = "# The depth network's card for each layer (the network and the computer's cards), measured by the\n"
                         "# viewer with `red = auto`. Deleting a line measures it again.\n";
  if (readSmallFile(rutaTarjetaRed(), t)) {
    std::istringstream in(t);
    std::string l;
    while (std::getline(in, l))
      if (!l.empty() && l[0] != '#' && l.rfind(clave + " = ", 0) != 0) fuera += l + "\n";
  }
  fuera += clave + " = " + valor + "\n";
  const std::string ruta = rutaTarjetaRed(), tmp = ruta + ".nuevo";
  {
    std::ofstream o(tmp, std::ios::trunc);
    if (!o) return;
    o << fuera;
  }
  std::rename(tmp.c_str(), ruta.c_str());
}
/* The settings window's Preview checkbox (`vista = 1`): while it is asked for, the copy of the frame we store in
   `camara.jpg` goes out eight times per second instead of one every two seconds. The tracking is already reading the camera
   at its rate, so this opens nothing and takes nothing from the monitor's camera: it only changes how often we store a
   photo of what we already had in hand. */
static bool g_vistaRapida = false;
static int g_barraGuardar = 0;   /* small copies left to store (`ctl player-bar save`) */
/* Whether this session wants the camera (`--track`, the hub decides it): it is noted from the start, even if opening it
   fails. It is the sign `ctl camera-preview` looks at to yield it: the settings window's preview knows the viewer wants it and
   releases it within half a second, and the viewer opens it again. */
static bool g_camaraPedida = false;
/* (4.0) the panel waits for where the head points (head_calibration.h, Tracker::wantsAngles): the tracker measures the head's
   angles even when no option of this viewer asks for them */
static bool g_headAnglesAsked = false;

static std::string nombreCorto(const std::string &ruta) {
  const size_t b = ruta.find_last_of('/');
  return b == std::string::npos ? ruta : ruta.substr(b + 1);
}

static std::string fmtNumero(double v) {
  char b[40];
  std::snprintf(b, sizeof b, "%.6f", v);
  std::string s(b);
  while (s.size() > 1 && s.back() == '0') s.pop_back();
  if (!s.empty() && s.back() == '.') s.pop_back();
  for (char &c : s)
    if (c == '.') c = ',';
  return s;
}

/* The same names serve.conf and the settings window use: a single word for each number, here and there. `rampa_x` /
   `rampa_y` are the base the configuration brings, and `rampa_x_teclas` / `rampa_y_teclas` what the keys [ ] and ; ' added
   on top. */
static std::map<std::string, double> ajusteActual(const VkUi &ui, const VkWeave &wv) {
  const Hud::State &st = ui.hud.state();
  const WeaveTuning &t = ui.tune;
  std::map<std::string, double> v;
  v["fase"] = t.align;
  v["paso"] = t.pitch;
  v["filtro"] = t.filterSlope;
  v["crosstalk"] = t.xtalkDyn;
  v["crosstalk_base"] = t.xtalkFac;
  v["conv"] = t.conv;
  v["rampa_x"] = wv.rampaBase(true);
  v["rampa_y"] = wv.rampaBase(false);
  v["rampa_x_teclas"] = t.rampaDX;
  v["rampa_y_teclas"] = t.rampaDY;
  v["fondo"] = t.ganFondo;
  v["frente"] = t.ganFrente;
  v["empuje_fondo"] = t.empFondo;
  v["empuje_frente"] = t.empFrente;
  v["planos"] = t.planos;
  v["muestras"] = t.muestras;
  v["temblor"] = wv.temblor();
  v["canto"] = wv.canto();
  v["fase_temblor"] = wv.faseTemblor();
  v["relieve"] = st.popout;
  v["apoyo"] = st.depth;
  return v;
}

/* Applies ONE number asked for from outside. It goes through the same fields as the keys, so there are not two versions of
   the truth, and it leaves a line in the log and in preferencias.log. */
static void aplicarAjuste(VkUi &ui, VkWeave &wv, const std::string &k, double v) {
  WeaveTuning &t = ui.tune;
  Hud::State &st = ui.hud.state();
  /* in legacy mode the lattice uses the factory numbers and nothing else: there the video already arrives in two views, so
     the only two numbers that move are the pill's (relief and support). The window's advanced editing tab stays off while
     the mode lasts. */
  if (st.legado && k != "relieve" && k != "apoyo") {
    const double ahora = ajusteActual(ui, wv)[k];
    if (std::fabs(ahora - v) > 1e-9)
      std::printf("[legado] `%s` no se mueve en modo de legado (esta en %s): para eso hay que apagar el modo\n",
                  k.c_str(), fmtNumero(ahora).c_str());
    std::fflush(stdout);
    return;
  }
  std::string antes;
  if (k == "fase") { antes = fmtNumero(t.align); t.align = (float)v; }
  else if (k == "paso") { antes = fmtNumero(t.pitch); t.pitch = (float)v; }
  else if (k == "filtro") { antes = fmtNumero(t.filterSlope); t.filterSlope = (float)v; }
  else if (k == "crosstalk") { antes = fmtNumero(t.xtalkDyn); t.xtalkDyn = (float)v; }
  else if (k == "crosstalk_base") { antes = fmtNumero(t.xtalkFac); t.xtalkFac = (float)v; }
  else if (k == "conv") { antes = fmtNumero(t.conv); t.conv = (float)v; }
  else if (k == "rampa_x") { antes = fmtNumero(wv.rampaBase(true)); wv.setRampaBase(true, (float)v); }
  else if (k == "rampa_y") { antes = fmtNumero(wv.rampaBase(false)); wv.setRampaBase(false, (float)v); }
  else if (k == "rampa_x_teclas") { antes = fmtNumero(t.rampaDX); t.rampaDX = (float)v; }
  else if (k == "rampa_y_teclas") { antes = fmtNumero(t.rampaDY); t.rampaDY = (float)v; }
  else if (k == "fondo") { antes = fmtNumero(t.ganFondo); t.ganFondo = (float)v; }
  else if (k == "frente") { antes = fmtNumero(t.ganFrente); t.ganFrente = (float)v; }
  else if (k == "empuje_fondo") { antes = fmtNumero(t.empFondo); t.empFondo = (float)v; }
  else if (k == "empuje_frente") { antes = fmtNumero(t.empFrente); t.empFrente = (float)v; }
  else if (k == "planos") { antes = fmtNumero(t.planos); t.planos = (float)v; }
  else if (k == "muestras") { antes = fmtNumero(t.muestras); t.muestras = (int)(v + 0.5); }
  else if (k == "temblor") { antes = fmtNumero(wv.temblor()); wv.setTemblor((float)v); }
  else if (k == "canto") { antes = fmtNumero(wv.canto()); wv.setCanto((float)v); }
  else if (k == "fase_temblor") { antes = fmtNumero(wv.faseTemblor()); wv.setFaseTemblor((float)v); }
  else if (k == "relieve") { antes = fmtNumero(st.popout); st.popout = (int)(v + 0.5); }
  else if (k == "apoyo") { antes = fmtNumero(st.depth); st.depth = (int)(v + 0.5); }
  else {
    std::fprintf(stderr, "[ajuste] no conocemos ese numero: %s\n", k.c_str());
    std::fflush(stderr);
    return;
  }
  const std::string ahora = fmtNumero(ajusteActual(ui, wv)[k]);
  if (ahora == antes) return;   /* the file drags the other numbers along: we do not count them again */
  std::printf("[ajuste] %s %s -> %s (lo pidio la ventana de ajustes)\n", k.c_str(), antes.c_str(), ahora.c_str());
  std::fflush(stdout);
  ajuste::registrar(k, antes, ahora, nombreCorto(g_modeloEnUso), "la ventana de ajustes");
  printTuning(ui, "ajuste");
}

/* Number there was in the lattice before going into the legacy mode, to be able to go back. */
static std::map<std::string, double> previoLegado;
static bool previoLegadoPuesto = false;

/* The legacy mode changes HOW the image is put together, not the session: the video, the screen, the lens and the ON/OFF
   stay where they were. What it does is leave the lattice with the factory numbers (which are the ones due to a video that
   already arrives in two views), close the door to the converter that takes two views out of one, remove the network's
   button from the pill and trim it to just enough. On turning it off the numbers one was using come back. */
static void cambioLegado(VkUi &ui, VkWeave &wv, bool querido, const char *origen) {
  Hud::State &st = ui.hud.state();
  if (st.legado == querido) return;
  if (querido) {
    previoLegado = ajusteActual(ui, wv);
    previoLegadoPuesto = true;
    st.legado = true;   /* from here on `aplicarAjuste` no longer lets the fine numbers be moved */
    for (const auto &kv : ajuste::valoresFabrica())
      if (kv.first != "relieve" && kv.first != "apoyo") aplicarAjuste(ui, wv, kv.first, kv.second);
    std::printf("[legado] modo de legado ACTIVADO (%s): trama con los numeros de fabrica, sin conversor"
                " de video normal y pastilla sencilla\n", origen);
  } else {
    st.legado = false;
    if (previoLegadoPuesto)
      for (const auto &kv : previoLegado) aplicarAjuste(ui, wv, kv.first, kv.second);
    previoLegadoPuesto = false;
    std::printf("[legado] modo de legado APAGADO (%s): vuelven los numeros que estabas usando\n", origen);
  }
  std::fflush(stdout);
  printTuning(ui, "legado");
}

/* What the viewer is really using, written every half second: the settings window reads from there so as not to have to
   guess. They are `key = value` keys, with a decimal comma as in serve.conf. */
static std::string textoEstado(const VkUi &ui, const VkWeave &wv) {
  char hora[32] = {0};
  const std::time_t qt = std::time(nullptr);
  std::tm tm{};
  localtime_r(&qt, &tm);
  std::strftime(hora, sizeof hora, "%Y-%m-%d %H:%M:%S", &tm);
  std::string s;
  s += "# the viewer's real state: written by the viewer itself, read by the settings window\n";
  s += std::string("hora = ") + hora + "\n";
  s += std::string("visor = ") + ODYSSEYVK_VERSION + "\n";
  s += "viewer_pid = " + std::to_string(::getpid()) + "\n";
  if (!ui.confirmedRecenter.empty()) s += "full3d_recenter_done = " + ui.confirmedRecenter + "\n";
  s += "viewer_output = " + g_pantallaVisor + "\n";
  s += std::string("game_reflex = ") + reflexstate::name(g_reflexSignal) + "\n";
  s += "game_reflex_pid = " + std::to_string(g_reflexGamePid) + "\n";
  const auto &gameFrames = ui.hud.state().fg;
  if (g_gamePresentFps >= 0.0f) s += "game_present_fps = " + std::to_string(g_gamePresentFps) + "\n";
  if (gameFrames.gameSimulationFps >= 0.0f) s += "game_simulation_fps = " + std::to_string(gameFrames.gameSimulationFps) + "\n";
  if (gameFrames.gameOutputFps >= 0.0f) s += "game_output_fps = " + std::to_string(gameFrames.gameOutputFps) + "\n";
  if (gameFrames.gameGeneratedFps >= 0.0f) s += "game_generated_fps = " + std::to_string(gameFrames.gameGeneratedFps) + "\n";
  s += reflexstate::split(g_reflexSignal, depthdevice::viewer.load(std::memory_order_relaxed)) ? "game_reflex_split = 1\n" : "game_reflex_split = 0\n";
  s += wv.neuralGameStatus();
  s += "beam_desktop_vrr = " + g_beamDesktopVrr + "\n";
  // Report the actual cadence, including the fixed-rate path that has no haz_auto entry.
  const auto &beam = wv.hazAjustes();
  s += std::string("shaderbeam_mode = ") + (!wv.hazPuesto() ? "off" : beam.modo == haz::BfiSimple ? "bfi" :
                                            beam.followsOutput() ? "auto" : "manual") + "\n";
  if (wv.hazPuesto()) {
    s += "shaderbeam_refreshes = " + std::to_string(wv.hazRefrescos()) + "\n";
    s += "shaderbeam_gamma = " + std::to_string(beam.gamma) + "\n";
    s += "shaderbeam_modulation = " + std::to_string(wv.hazModulation()) + "\n";
    const bool blanking = beam.modo == haz::BfiSimple && wv.hazRefrescos() > 1.0f;
    s += "shaderbeam_bfi_auto = " + std::to_string(beam.automaticBfi()) + "\n";
    s += "shaderbeam_bfi_active = " + std::to_string(blanking) + "\n";
    const double effective = beam.automaticBfi() && !blanking ? 0.0 : haz::hzReales(wv.hazHzPanel(), wv.hazRefrescos());
    s += "shaderbeam_hz = " + std::to_string(effective) + "\n";
  }
  if (!g_offloadViewer.empty()) s += "offload_viewer = " + g_offloadViewer + "\n";   /* (2.6.20) */
  if (!g_offloadWeft.empty()) s += "offload_weft = " + g_offloadWeft + "\n";
  if (!g_offloadCompose.empty()) s += "offload_compose = " + g_offloadCompose + "\n";   /* (3.0.28) */
  s += std::string("video_profile = ") + (ui.youtube ? "youtube" : "general") + "\n";
  {
    char num[64];
    const auto &fg = ui.hud.state().fg;
    std::snprintf(num, sizeof num, "%.1f", fg.screenTotal >= 0.0f ? fg.screenTotal : ui.hud.state().fpsModo == 3 ? fg.enPantalla : g_fpsVisto);
    s += std::string("fps = ") + num + "\n";
    std::snprintf(num, sizeof num, "%.3f", g_hzPanel);
    s += std::string("hz_panel = ") + num + "\n";   /* (v1.25) how far ShaderBeam's Hz slider goes */
    std::snprintf(num, sizeof num, "%.1f", g_realPerSec);
    s += std::string("real_fps = ") + num + "\n";   /* (3.0.28) the real frames Weft is given: Ajustes › Offload works its figures out with them */
    /* (v1.70) ShaderBeam by itself: the frames that arrive, by how many come out of each, the CRT's Hz (0 not needed, -1 this panel cannot
       without flicker, -2 its pace is being looked for) and how many times each one is lit */
    if (wv.hazEncendido() && wv.hazAjustes().porSiSolo()) {
      std::snprintf(num, sizeof num, "%.2f %d %.2f %d %d %d", g_haz.pace.known() ? g_haz.pace.fps() : g_haz.pace.mean, g_haz.mult,
                    g_haz.beat.hz > 0.0 ? g_haz.beat.hz : g_haz.beat.needless ? 0.0 : g_haz.beat.tooSlow ? -1.0 : -2.0, g_haz.beat.flashes, g_haz.beat.uneven, g_haz.beat.made ? 1 : 0);   /* (v1.78) the last one, made to measure */
      s += std::string("haz_auto = ") + num + "\n";
      /* (v1.71) the monitor's Hz now and its own (0 = not known), and whether they may be changed here */
      std::snprintf(num, sizeof num, "%.2f %.2f %d", g_beamHz.hz, g_beamHz.ownHz, g_beamHzMay ? 1 : 0);
      s += std::string("haz_monitor = ") + num + "\n";
    }
    std::snprintf(num, sizeof num, "%.1f", g_mapaMs);
    s += std::string("mapa_ms = ") + num + "\n";
    /* (v1.16) the maps that really come out per second (counted between one write and the next) and what the network alone
       takes, without preparing the photo or cleaning the map: the panel's debug view shows it */
    static double tAntes = -1.0;
    static long long nAntes = 0;
    static double porSegundo = 0.0;
    const double ahora = glfwGetTime();
    if (tAntes < 0.0) tAntes = ahora, nAntes = g_mapasHechos;
    else if (ahora - tAntes >= 0.45) {
      porSegundo = (double)(g_mapasHechos - nAntes) / (ahora - tAntes);
      tAntes = ahora, nAntes = g_mapasHechos;
    }
    std::snprintf(num, sizeof num, "%.1f", porSegundo);
    s += std::string("mapas_s = ") + num + "\n";
    std::snprintf(num, sizeof num, "%.1f", g_redMs);
    s += std::string("red_ms = ") + num + "\n";
  }
  s += std::string("ver_profundidad = ") + (ui.verProfundidad ? "si" : "no") + "\n";
  s += std::string("profundidad_compacta = ") + (ui.compactDepth && !ui.verProfundidad ? "si" : "no") + "\n";
#if defined(__linux__) && defined(HAVE_CAPTURE) && defined(HAVE_OPENCV) && defined(HAVE_WAYLAND_WM)
  if (ui.poseCapture.get() >= 0 && ui.poseCaptureReady)
    s += "camara_prueba = /proc/" + std::to_string(::getpid()) + "/fd/" + std::to_string(ui.poseCapture.get()) + "\n";
#endif
  {
    char vm[24];
    std::snprintf(vm, sizeof vm, "%d", (int)std::lround(wv.verMezcla() * 100.0f));
    s += std::string("ver_mezcla = ") + vm + "\n";   // The standalone divider, in percent.
    std::snprintf(vm, sizeof vm, "%d", (int)std::lround(ui.depthBlend * 100.0f));
    s += std::string("depth_blend = ") + vm + "\n";   // The image over the map side, in percent.
  }
  s += "captura_memoria = " + compositorcard::memoryFallbackText(g_captureMemory) + "\n";   // (2.6.20) read by the hub
  s += std::string("trama = ") + (ui.tune.weave && ui.hud.state().weaveOn ? "activa" : "apagada") + "\n";
  /* whether the pill is in sight or hidden (Ctrl+Shift+F1 / `ctl pill`): `ctl pill status` and the settings window read it.
     With the pill hidden the lattice goes on just the same, only the interface is removed. */
  s += std::string("capa = ") + (ui.hud.overlayVisible() ? "puesta" : "oculta") + "\n";
  s += std::string("fps_visible = ") + (ui.hud.state().fpsToggleOn ? "si" : "no") + "\n";
  s += std::string("framegen_menu = ") + (controllerFrameGenAvailable(ui) ? "si" : "no") + "\n";
  /* the legacy mode: a lattice with factory numbers, without a converter and with the pill trimmed */
  s += std::string("legado = ") + (ui.hud.state().legado ? "si" : "no") + "\n";
#ifdef HAVE_ORT
  s += std::string("conversor = ") + (wv.converterOn() ? "puesto" : "apagado") + "\n";
  s += std::string("modelo = ") + (g_modeloEnUso.empty() ? "(ninguno)" : g_modeloEnUso) + "\n";
  s += std::string("red = ") + std::to_string(ui.hud.state().red) + "\n";
  s += std::string("tarjeta = ") + (g_tarjetaEnUso.empty() ? "-" : g_tarjetaEnUso) + "\n";
  /* (v1.18) why the network is on that card: secondary, measured, the viewer's (there was no other) or by hand */
  s += std::string("tarjeta_por = ") + (g_tarjetaPor.empty() ? "-" : g_tarjetaPor) + "\n";
  s += std::string("net_process = ") + (g_netProcess.empty() ? "-" : g_netProcess) + "\n";   /* (3.2.40) */
  /* (v1.18) the last test of what runs, after a layer change */
  s += std::string("prueba = ") + (g_prueba.empty() ? "-" : g_prueba) + "\n";
  /* (v1.40) the FPS box as it is now, for the panel's preview: its mode, the game's (or video's) and the layer's (or
     generated) frames, the count (measured or not, real, generated), MAKO in the game, its generation on, its multiplier,
     adaptive or not, what reaches the screen, the pill without 3D and the interface's scale */
  {
    const Hud::State &hb = ui.hud.state();
    char line[160];
    std::snprintf(line, sizeof line, "%d %.1f %.1f %d %.1f %.1f %d %d %d %d %.1f %d %.3f", hb.fpsModo, hb.fpsJuego, hb.fpsCapa,
                  hb.fg.medida ? 1 : 0, hb.fg.reales, hb.fg.generados, hb.fg.enJuego ? 1 : 0, hb.fg.puesta ? 1 : 0,
                  hb.fg.multiplicador, hb.fg.adaptativa ? 1 : 0, hb.fg.screenTotal >= 0.0f ? hb.fg.screenTotal : hb.fg.enPantalla, hb.pastilla2D ? 1 : 0, ui.hud.scale());
    if (hb.fg.screenConfirmed && hb.fg.viewerLatencyMs >= 0.0f)
      s += "viewer_latency_ms = " + std::to_string(hb.fg.viewerLatencyMs) + "\n";
    s += hb.fg.screenConfirmed ? "fps_screen_classified = 1\n" : "fps_screen_classified = 0\n";
    s += hb.fg.screenTotal >= 0.0f ? "fps_screen_confirmed = 1\n" : "fps_screen_confirmed = 0\n";
    if (hb.fg.screenTotal >= 0.0f) s += "fps_screen_total = " + std::to_string(hb.fg.screenTotal) + "\n";
    if (hb.fpsModo != 3 && hb.fg.weftLive && hb.fg.weftProduced >= 0) {
      s += "weft_produced_fps = " + std::to_string(hb.fg.weftProduced) + "\n";
      s += "weft_interpolated_gpu_fps = " + std::to_string(hb.fg.weftInterpolated) + "\n";
    }
    if (hb.fpsModo == 3) {
      if (hb.fg.videoInput >= 0.0f) {
        s += "video_input_fps = " + std::to_string(hb.fg.videoInput) + "\n";
        if (hb.fg.weftProduced >= 0) {
          s += "video_produced_fps = " + std::to_string(hb.fg.weftProduced) + "\n";
          s += "video_interpolated_gpu_fps = " + std::to_string(hb.fg.weftInterpolated) + "\n";
        }
        s += hb.fg.videoWeft ? "video_input_engine = weft\n" : "video_input_engine = mako\n";
      }
      s += "video_original_fps = " + std::to_string(hb.fpsJuego) + "\n";
      s += "video_generated_fps = " + std::to_string(hb.fpsCapa) + "\n";
    }
    s += std::string("cuadro_fps = ") + line + "\n";
  }
  s += std::string("hud_plane = ") + (!hudPlano() ? "off" : excludeSmallHud() ? "exclude-small" : "all") + "\n";
  s += std::string("oem_scene = ") + (!ui.oemOn ? "off" : ui.oemScene.what == oem::SceneState::kPlaying ? "playing" :
                                     ui.oemScene.what == oem::SceneState::kInterface ? "interface" : "menu") + "\n";
  if (ui.oemOn) s += "oem_scene_factor = " + std::to_string(ui.oemScene.k) + "\n";
  /* (v1.13) DLSS's depth: what is read, the FPS of the game and of the layer, and the game's HUD */
  s += std::string("prof_juego = ") + (g_profJuego.empty() ? "-" : g_profJuego) + "\n";
  s += std::string("direct_frames = ") + (g_directFrames.empty() ? "-" : g_directFrames) + "\n";   /* (3.2.34) */
  s += std::string("forge_sink = ") + (g_forgeSinkFrames.empty() ? "-" : g_forgeSinkFrames) + "\n";   /* (3.5.6) */
  {
    char num[64];
    std::snprintf(num, sizeof num, "%.1f", g_fpsJuego);
    s += std::string("fps_juego = ") + (g_profJuego.empty() ? "-" : num) + "\n";
    std::snprintf(num, sizeof num, "%.1f", g_fpsCapa);
    s += std::string("fps_capa = ") + (g_profJuego.empty() ? "-" : num) + "\n";
    std::snprintf(num, sizeof num, "%.1f", g_hudJuego * 100.0f);
    s += std::string("hud_juego = ") + (g_profJuego.empty() || g_hudJuego < 0.0f ? "-" : num) + "\n";
    /* (v1.18) MAKO's frame generation, from the counter: the game's frames and the generated ones per second */
    const Hud::State::Fg &fgE = ui.hud.state().fg;
    std::snprintf(num, sizeof num, "%.1f %.1f", fgE.reales, fgE.generados);
    s += std::string("fg_reales_generados = ") + (fgE.reales > 0.5f ? num : "-") + "\n";
    /* (v1.18) the game below, for the panel's FG tab: its executable and whether MAKO is loaded in it */
    s += std::string("fg_exe = ") + (fgE.exe.empty() ? "-" : fgE.exe) + "\n";
    s += std::string("fg_en_juego = ") + (fgE.enJuego ? "si" : "no") + "\n";
  }
#else
  s += "conversor = no compilado\n";
#endif
  for (const auto &kv : ajusteActual(ui, wv)) s += kv.first + " = " + fmtNumero(kv.second) + "\n";
  /* the Facetracking: with which camera the face is being followed and what it is seeing. The settings window reads it from
     here and its camera tab comes from there too. */
  {
    const Hud::State &hs = ui.hud.state();
    s += std::string("facetracking = ") + (hs.rastreoVivo ? "abierto" : "sin abrir") + "\n";
    s += std::string("camara = ") + (hs.rastreoCamara.empty() ? "-" : hs.rastreoCamara) + "\n";
    if (hs.rastreoVivo)
      s += std::string("camara_tipo = ") + (hs.rastreoEstudio ? "3D Studio" : "externa") + "\n";
    s += std::string("camara_cara = ") + (hs.rastreoCara ? "si" : "no") + "\n";
    s += std::string("camara_nota = ") + (hs.rastreoNota.empty() ? "-" : hs.rastreoNota) + "\n";
    s += std::string("camara_sin_calibrar = ") + (hs.uncalibrated ? "si" : "no") + "\n";
    /* (3.0.22) a webcam standing in for the monitor's camera: what that one answered («-»: no stand-in) */
    std::string standIn = hs.rastreoRespaldo;
    for (char &c : standIn)
      if (c == '\n') c = ' ';
    s += std::string("camara_respaldo = ") + (standIn.empty() ? "-" : standIn) + "\n";
    /* whether this session wants the camera, even if it does not have it open right now (it found it busy and is retrying):
       `ctl camera-preview` looks at it to yield it at once, and the settings window to know whether the preview has to get out of
       the way or can go on with the camera free. */
    s += std::string("camara_pedida = ") + (g_camaraPedida ? "si" : "no") + "\n";
    /* how often we store the copy in `camara.jpg`: `rapida` while the Preview checkbox asks for it. The window reads it to
       confirm that the viewer accepted the order. */
    s += std::string("camara_vista = ") + (g_vistaRapida ? "rapida" : "normal") + "\n";
  }
  return s;
}

/* short sentence below the pill: what is being watched and what state the hardware is in */
/* The line at the bottom left (v0.78): only what has to be known. Before, it was a whole report ("ventana capturada
   3022x1303 con trama · lente 3D · scaler 3D · conversor...") that stayed on top of the video. Now it says what FAILS (the
   lens, the scaler or the camera do not answer) and the moment's notice (pause, network change...), which goes away by
   itself. With everything in order it paints nothing. */
std::string infoLine(const Hud::State &st, const std::string &extra) {
  std::string out;
  auto suma = [&](const std::string &s) {
    if (s.empty()) return;
    if (!out.empty()) out += " · ";
    out += s;
  };
  if (st.weaveOn && !(st.hud & 1)) suma(idioma::tr("la lente 3D no respondió"));
  if (st.weaveOn && !st.legado && !(st.hud & 2)) suma(idioma::tr("el scaler del monitor no respondió"));
  if (st.controlOjo && !st.rastreoVivo)
    suma(st.uncalibrated ? st.rastreoNota : std::string(idioma::tr("sin cámara: la trama va con la posición de fábrica")));
  size_t i = 0;
  while (i < extra.size() && (extra[i] == ' ' || (unsigned char)extra[i] == 0xC2 || (unsigned char)extra[i] == 0xB7)) i++;
  suma(extra.substr(i));   /* the old sentences came with their " · " in front */
  return out;
}

/* slotRed() lives in util.h: it is the same rule for the hub and for the viewer. */
[[maybe_unused]] const char *nombreRed(int slot) { return slot == 1 ? "la de Samsung" : "la nativa"; }

/* hiding or showing the pill. The Ctrl+Shift+F1 key, `spatialhub ctl pill` (which arrives through a file) and the clickable
   corner Hud::huecoDeLaPastilla talks about rule there. The only thing removed is the interface: the lattice keeps being
   woven and the tracking keeps watching the eyes, which is what one wants while watching something full screen. The input
   region is redone with `inputChanged`, because without a pill there is nothing to click except the corner at the top
   right. */
/* ---- the kind of video (normal or split), looking at the image: tipovideo.h ---- */

/* ---- the games' cursor (experimental branch) ---- */
static bool monitorVentanas(VkUi &ui) {
#ifdef HAVE_WAYLAND_WM
  if (!ui.wmProbado) {
    ui.wmProbado = true;
    std::string e;
    ui.wmAbierto = ui.wm.open(&e);
    if (!ui.wmAbierto) std::printf("[raton] sin el gestor de ventanas de KWin: la pastilla no puede quitarle el cursor a un juego (%s)\n", e.c_str());
    std::fflush(stdout);
  }
  if (ui.wmAbierto) ui.wm.waitAndDispatch(0);
  return ui.wmAbierto;
#else
  (void)ui;
  return false;
#endif
}
#if defined(__linux__) && defined(HAVE_CAPTURE) && defined(HAVE_OPENCV) && defined(HAVE_WAYLAND_WM)
static void stopPoseCapture(VkUi &ui, bool restoreFocus) {
  if (ui.poseCapture.get() < 0) return;
  ui.poseCapture.reset();
  ui.poseCaptureReady = false;
  if (restoreFocus && !ui.poseReturnFocus.empty() && monitorVentanas(ui)) {
    WindowInfo previous;
    if (ui.wm.find(ui.poseReturnFocus, previous) && previous.mapped && !previous.minimized()) {
      ui.wm.setState(ui.poseReturnFocus, WindowInfo::Active, true);
      ui.wm.flush();
    }
  }
  ui.poseReturnFocus.clear();
  std::printf("[head angle] diagnostic capture stopped\n");
  std::fflush(stdout);
}

static void togglePoseCapture(VkUi &ui) {
  if (ui.poseCapture.get() >= 0) {
    stopPoseCapture(ui, true);
    return;
  }
  if (!ui.hud.state().headPosePreview.captureAvailable) return;
  const int fd = ::memfd_create("odysseyvk-diagnostic-preview", MFD_CLOEXEC);
  if (fd < 0) {
    std::fprintf(stderr, "[head angle] could not start diagnostic capture: %s\n", std::strerror(errno));
    return;
  }
  ui.poseCapture.reset(fd);
  glfwFocusWindow(ui.win);
  std::printf("[head angle] diagnostic capture started\n");
  std::fflush(stdout);
}

static void publishPoseCapture(VkUi &ui, const std::vector<uint8_t> &jpeg) {
  const int fd = ui.poseCapture.get();
  if (jpeg.empty() || jpeg.size() > 8u * 1024u * 1024u || ::flock(fd, LOCK_EX | LOCK_NB) != 0) return;
  // The inspector takes a shared lock while reading the JPEG published in the viewer state.
  ui.poseCaptureReady = ::pwrite(fd, jpeg.data(), jpeg.size(), 0) == (ssize_t)jpeg.size() &&
                        ::ftruncate(fd, (off_t)jpeg.size()) == 0;
  if (!ui.poseCaptureReady) ::ftruncate(fd, 0);
  ::flock(fd, LOCK_UN);
}
#endif
// Resolve the captured window lazily. The pill follows the content being
// shown, while process discovery, launchers and game layers stay local.
static bool viewerGame(VkUi &ui) {
  sobreJuego(ui);
  return ui.gameRelief();
}

/* (v1.18) that it is already known NOT to be a game: sobreJuego says «no» while it does not yet know which window it is.
   MEASURED on 27 Nov: on opening Stray the videos' generation was turned on for 2 s until it was known to be a game
   (Rodolfo: «it shouldnt, i opened a game») */
static bool seguroNoJuego(VkUi &ui) {
  sobreJuego(ui);
  return ui.esJuego == 0 && !ui.guestGameDepth;
}
#ifdef HAVE_WAYLAND_WM
static std::string gamescopeGameProfile(long pid) {
  const long inner = ajenas::juegoDeLaVentana(pid);
  const std::string other = stores::gameIdOfProcess(inner);
  if (!other.empty()) return other;
  const std::string steam = handover::steamIdOf("gamescope", pid, inner);
  return steam.empty() ? gsmode::steamAppInside(pid) : steam;
}
#endif
static bool sobreJuego(VkUi &ui) {
  if (ui.esJuego >= 0) return ui.esJuego == 1;
  /* ODYSSEYVK_JUEGO=1|0 sets it by hand: to try it in the separate compositor, which does not have KWin's */
  if (const char *f = entornoOdyssey("ODYSSEYVK_JUEGO")) {
    ui.esJuego = f[0] == '1' ? 1 : 0;
    return ui.esJuego == 1;
  }
#ifdef HAVE_WAYLAND_WM
  if (!ui.opts || ui.opts->captureUuid.empty() || !monitorVentanas(ui)) return false;
  WindowInfo w{};
  if (!ui.wm.find(ui.opts->captureUuid, w)) return false;   /* no data yet */
  /* (3.5.10) a VM's screen may be an X11 window without an app id: its command line tells it, read once per process */
  static long guestPidLooked = 0;
  static guestwin::Kind guestOfPid = guestwin::Kind::None;
  if (w.appId.empty() && w.pid > 0 && (long)w.pid != guestPidLooked)
    guestPidLooked = (long)w.pid, guestOfPid = guestwin::kindOfWindow(std::string(), (long)w.pid);
  const guestwin::Kind guest = w.appId.empty() ? guestOfPid : guestwin::kindOf(w.appId);
  if (w.appId.empty() && guest == guestwin::Kind::None) return false;   /* no data yet */
  const std::string a = strLower(w.appId);
  ui.esJuego = 0;
  ui.guest = guest;
  ui.hud.state().virtualSurface = guest != guestwin::Kind::None;
  // Only the host post-processing path is shared. The guest has no
  // Linux game ID, injection target or motion vectors. Maps have their own opt-in.
  const auto selected = guest == guestwin::Kind::None ? guestwin::GameSelection{} : guestwin::selection(w.appId, (long)w.pid);
  ui.guestGameDepth = selected.enabled;
  ui.guestVideo = selected.video;
  ui.guestViewLease = selected.viewLease;
  ui.guestSteam = selected.steam;
  ui.guestKey = selected.key;
  ui.guestRenderPci = selected.renderPci;
  ui.providerLease = selected.providerLease;
  if (ui.guestGameDepth) {
    syncGuestWeft(ui);
    std::printf("[viewer] VirtualHub game preset %s\n", ui.hud.state().fg.virtualProfile.c_str());
  }
  if (guest != guestwin::Kind::None) {
    // Use its numeric ID for viewer presets only, never as a local process.
  } else if (!hubidentity::isAppId(a) && a != "steam" && a != "plasmashell" && a != "org.kde.plasmashell") {
    const std::string other = stores::gameIdOfProcess(w.pid);
    if (!other.empty()) ui.appJuego = other;
    else if (a == "gamescope") ui.appJuego = gamescopeGameProfile(w.pid);
    else ui.appJuego = handover::steamIdOf(a, w.pid, 0);
    ui.esJuego = !ui.appJuego.empty() || a.rfind("steam_app_", 0) == 0 || a == "gamescope";
  }
  std::printf("[raton] the 3D window is %s (%s)\n", w.appId.empty() ? guestwin::kScreenProgram : w.appId.c_str(),
              guest != guestwin::Kind::None ? "a virtual machine's: the vm class" : ui.esJuego ? "a game" : "not a game");
  std::fflush(stdout);
  return ui.esJuego == 1;
#else
  return false;
#endif
}
/* the head's parallax gain, `paralaje` in serve.conf (0 = off, 1 = the real geometry, negative = the camera's axis the other way
   round) */
static double headParallaxGain() {
  static const double v = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_PARALAJE");
    std::string s = e ? e : "";
    for (char &c : s)
      if (c == ',') c = '.';
    const double x = s.empty() ? 0.0 : std::atof(s.c_str());
    return (x >= -2.0 && x <= 2.0) ? x : 0.0;
  }();
  return v;
}
/* Ask the game's Gamescope to compose every frame. The command runs outside the renderer's loop. */
static bool composeInGamescope(pid_t game) {
  std::string env, display;
  if (game <= 0) return false;
  const std::string process = "/proc/" + std::to_string((long)game);
  if (!readSmallFile(process + "/environ", env)) return false;
  for (size_t a = 0; a < env.size();) {
    const size_t b = std::min(env.find('\0', a), env.size());
    if (env.compare(a, 26, "GAMESCOPE_WAYLAND_DISPLAY=") == 0) display = env.substr(a + 26, b - a - 26);
    a = b + 1;
  }
  if (display.empty() || ::access("/usr/bin/gamescopectl", X_OK) != 0) return false;
  if (display.front() == '/') {
    // Steam can expose Gamescope under a socket path that exists only in the game's mount namespace.
    display = process + "/root" + display;
    std::error_code error;
    if (!std::filesystem::is_socket(display, error)) return false;
  }
  const pid_t p = ::fork();
  if (p < 0) return false;
  if (p == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int null = ::open("/dev/null", O_RDWR);
    if (null >= 0) ::dup2(null, 0), ::dup2(null, 1);
    for (int fd = 3; fd < 1024; fd++) ::close(fd);
    ::setenv("GAMESCOPE_WAYLAND_DISPLAY", display.c_str(), 1);
    ::execl("/usr/bin/gamescopectl", "gamescopectl", "composite_force", "1", (char *)nullptr);
    ::_exit(127);
  }
  int st = 0;
  while (::waitpid(p, &st, 0) < 0 && errno == EINTR) {
  }
  return true;
}
/* (v1.48) the game under the 3D, as it goes in the memory of depth modes: the Steam appid of its window, the one in the
   environment of the process that writes the depth or of the one with the window (gamescope's), or the executable's name */
static std::string gameKeyOf(VkUi &ui) {
  if (!ui.appJuego.empty()) return ui.appJuego;
  if (!ui.outsideOnly) {
    if (const std::string k = depthmem::keyOf(depthmem::layerPid()); !k.empty()) return k;
  }
#ifdef HAVE_WAYLAND_WM
  if (ui.opts && !ui.opts->captureUuid.empty() && monitorVentanas(ui)) {
    WindowInfo w{};
    if (ui.wm.find(ui.opts->captureUuid, w) && w.pid != 0) return depthmem::keyOf((long)w.pid);
  }
#endif
  return {};
}
/* (v1.18) the card the game goes on if it was sent to one by its Steam line (Integraciones, «Tarjeta del juego»:
   DXVK_FILTER_DEVICE_NAME, VKD3D_FILTER_DEVICE_NAME or MESA_VK_DEVICE_SELECT), read from the environment of its window's
   process: its name («RTX 4090»), or empty (it goes where the 3D monitor does) */
/* (3.2.36) The PCI address of the card that draws the game under the viewer, from the game's own settings (its «Tarjeta de render»,
   else the card of the games' monitor: integ::renderCard): known when the viewer starts, from the game's id in its command line,
   before the game's window gives its process. Empty when the viewer is not over a game */
static std::string gameCardPci(VkUi &ui) {
  if (ui.esJuego < 0) sobreJuego(ui);
  if (ui.guestGameDepth) return ui.guestRenderPci;
  std::string app = ui.appJuego;
  if (app.empty() && ui.opts && ui.opts->recordarApp.rfind("steam_app_", 0) == 0) app = ui.opts->recordarApp.substr(10);
  if (app.empty() && !sobreJuego(ui)) return {};
  const integ::Estado e = integ::cargar();
  const std::string drawn = integ::renderCard(app.empty() ? e.todos : integ::efectivo(e, app));
  return !drawn.empty() ? drawn : integ::pciJuego();
}

static std::string tarjetaDelJuego(VkUi &ui) {
  if (ui.guestGameDepth) return {};
#ifdef HAVE_WAYLAND_WM
  if (!ui.opts || ui.opts->captureUuid.empty() || !monitorVentanas(ui)) return {};
  WindowInfo w{};
  if (!ui.wm.find(ui.opts->captureUuid, w) || w.pid == 0) return {};
  std::string env;
  if (!readSmallFile("/proc/" + std::to_string(w.pid) + "/environ", env)) return {};
  std::string porNombre, porIds;
  size_t a = 0;
  while (a < env.size()) {
    size_t b = env.find('\0', a);
    if (b == std::string::npos) b = env.size();
    const std::string v = env.substr(a, b - a);
    a = b + 1;
    const size_t ig = v.find('=');
    if (ig == std::string::npos) continue;
    const std::string n = v.substr(0, ig), x = v.substr(ig + 1);
    if ((n == "DXVK_FILTER_DEVICE_NAME" || n == "VKD3D_FILTER_DEVICE_NAME") && !x.empty()) porNombre = x;
    if (n == "MESA_VK_DEVICE_SELECT" && x.size() >= 9 && x[4] == ':') {
      std::string nom = nombrePciIds(x.substr(0, 4), x.substr(5, 4));
      for (const char *q : {"GeForce ", "NVIDIA "})
        if (nom.rfind(q, 0) == 0) nom = nom.substr(std::strlen(q));
      porIds = nom;
    }
  }
  if (!porNombre.empty()) return porNombre;
  if (!porIds.empty()) return porIds;
  /* with nothing in its line, the game goes where Proton puts it: the first dedicated one (integ::tarjetasParaJuego), which
     need not be the 3D monitor's (with the monitor on another, the game stays there) */
  if (sobreJuego(ui))
    for (const integ::TarjetaJuego &tj : integ::tarjetasParaJuego())
      if (tj.predeterminada) return tj.nombre;
  return {};
#else
  (void)ui;
  return {};
#endif
}

/* (v1.18) While the pill has the cursor taken away from the game, the viewer leaves it said in
   ~/.local/state/odysseyvk/cursor-visor (its process number; what counts is the file's time, which is refreshed every half
   second). Rodolfo: «cyberpunk tuvo crasheos y perdidas de foco». MEASURED on 28 Nov (09:11:03 to 09:11:45): Cyberpunk, in
   exclusive full screen, is minimised as soon as the viewer becomes the active window; the service, which did not know it
   was on purpose, closed the 3D 6 s after seeing it minimised (with the settings panel open on top: 09:11:23 and 09:11:44).
   With the mark fresh the service waits: the viewer goes on with the last frame and on giving the cursor back it
   unminimises the game */
static void marcaCursor(bool puesta) {
  const std::string ruta = rutaEstadoOdyssey("cursor-visor");
  if (!puesta) {
    ::unlink(ruta.c_str());
    return;
  }
  if (FILE *f = std::fopen(ruta.c_str(), "w")) {
    std::fprintf(f, "%d\n", (int)::getpid());
    std::fclose(f);
  }
}

/* (v1.69) `veilOnly`: without the veil, nothing is taken. What the mouse does on passing by cannot make the viewer the active window */
static void robarCursor(VkUi &ui, const char *fuente, bool veilOnly = false) {
  if (ui.robando || !viewerGame(ui)) return;
  ui.robando = true;
  ui.mouseTaken = glfwGetTime();   /* (v1.58) */
  marcaCursor(true);
  ui.inputChanged = true;   /* the input region becomes the whole window */
  ui.conVelo = false;
  std::string como = "sin el gestor de ventanas de KWin: solo se queda con el raton, sin hacerse la ventana activa";
#ifdef HAVE_WAYLAND_WM
  /* (v1.18) With a veil and without activating itself (Rodolfo: «no puedo usar las settings mientras el juego anda, el
     juego se pausa y quita foco, hace muchas versiones se podia»). Until here the viewer asked to be the active window so
     that the game released the cursor, and the game, without the focus, was paused (and Cyberpunk, in exclusive full
     screen, was minimised: MEASURED on 28 Nov). A transparent layer on top of everything keeps the mouse just the same
     (KWin only confines the cursor while the window under the pointer is the active one, and under the pointer there is now
     the veil) and does not take the focus: the game is still the active one, with its keyboard. ODYSSEYVK_CURSOR_ACTIVA=1
     leaves the earlier way, to compare */
  if (!entornoOdyssey("ODYSSEYVK_CURSOR_ACTIVA")) {
    if (!ui.velo && !ui.veloProbado) {
      ui.veloProbado = true;
      ui.velo = std::make_unique<Overlay>();
      if (!g_pantallaVisor.empty()) ui.velo->setPantalla(g_pantallaVisor);
      std::string e;
      if (!ui.velo->open(&e)) {
        std::printf("[raton] sin la capa del velo (%s): se queda la forma de antes\n", e.c_str());
        ui.velo.reset();
      }
    }
    if (ui.velo && ui.mouseToCentre) ui.velo->cursorToCentre();
    if (ui.velo && ui.velo->ponSoloVelo()) {
      ui.conVelo = true;
      ui.robadoMirar = glfwGetTime() + 0.6;
      como = "con el velo: el raton es de la pastilla y el juego sigue siendo la ventana activa";
    }
  }
  if (veilOnly && !ui.conVelo) {
    ui.robando = false;
    marcaCursor(false);
    std::printf("[raton] %s: without the veil the mouse stays with the game\n", fuente);
    std::fflush(stdout);
    return;
  }
  if (monitorVentanas(ui)) {
    std::string propia, activa;
    for (const WindowInfo &w : ui.wm.windows()) {
      if (w.pid == (uint32_t)::getpid() && propia.empty()) propia = w.uuid;
      if (w.active()) activa = w.uuid;
    }
    ui.devolverA = (!activa.empty() && activa != propia) ? activa : (ui.opts ? ui.opts->captureUuid : std::string());
    if (!ui.conVelo) {
      std::string e;
      const bool pedido = !propia.empty() && ui.wm.setState(propia, WindowInfo::Active, true, &e);
      ui.wm.flush();
      ui.robadoMirar = glfwGetTime() + 0.6;
      como = pedido ? "el visor pide ser la ventana activa"
                    : "no se pudo pedir ser la ventana activa: " + (propia.empty() ? std::string("sin la ventana del visor") : e);
    }
  }
#endif
  std::printf("[raton] %s: la pastilla le quita el cursor al juego (%s)\n", fuente, como.c_str());
  std::fflush(stdout);
}
/* (v1.69) `veilOff`: only the veil is taken off. With it the game never stopped being the active one, so if another window is now it
   is the user's doing: what hides by itself does not take them back to the game */
static void devolverCursor(VkUi &ui, const char *fuente, bool veilOff = false) {
  if (!ui.robando) return;
  ui.robando = false;
  ui.hud.state().menuFg = false;   /* (v1.69) it does not outlive its veil: a click on it would make the viewer the active window */
  marcaCursor(false);
  ui.inputChanged = true;
  ui.robadoMirar = -1.0;
  std::string e = "sin el gestor de ventanas de KWin";
  bool ok = false;
#ifdef HAVE_WAYLAND_WM
  if (ui.velo) ui.velo->quitarVelo();   /* (v1.18) the mouse goes back to what is below: the game, which never stopped being the active one */
  ui.conVelo = false;
  if (veilOff) {
    ok = true;
  } else if (ui.wmAbierto && !ui.devolverA.empty()) {
    /* (v1.18) the one that was minimised on being left without the focus comes back in sight before being activated */
    for (const WindowInfo &w : ui.wm.windows())
      if (w.uuid == ui.devolverA && w.minimized()) ui.wm.setState(ui.devolverA, WindowInfo::Minimized, false, &e);
    ok = ui.wm.setState(ui.devolverA, WindowInfo::Active, true, &e);
    ui.wm.flush();
  }
#endif
  std::printf("[raton] %s: el cursor vuelve al juego%s%s%s\n", fuente, ok ? "" : " (sin activarlo: ", ok ? "" : e.c_str(),
              ok ? "" : ")");
  std::fflush(stdout);
}

/* a click with the cursor taken away from the game: outside the pill (and its menu) it gives it back. The pill leaves, the
   settings panel too if it was open, and the game becomes the active one again. It says whether the click ended there
   (true) or has to be attended to as always. */
static void cerrarPanelDeAjustes();
static std::string controllerGuidePath(VkUi &ui) {
  if (!ui.opts || ui.opts->desktop) return padguide::marker(padguide::Mode::Desktop);
  return padguide::marker(viewerGame(ui) ? padguide::Mode::Game : padguide::Mode::Video, ui.opts->captureUuid);
}

static void readControllerGuide(VkUi &ui) {
  ui.videoGuidePreference.reset();
  const auto path = controllerGuidePath(ui);
  if (!path.empty()) ui.hud.state().padGuideCollapsed = padguide::folded(path);
}

static void foldControllerGuide(VkUi &ui) {
  auto &state = ui.hud.state();
  if (ui.videoGuidePreference) {
    state.padGuideCollapsed = *ui.videoGuidePreference;
    ui.videoGuidePreference.reset();
    return;
  }
  if (state.padGuideCollapsed) return;
  state.padGuideCollapsed = true;
  padguide::remember(controllerGuidePath(ui), true);
}

static void cambioCapa(VkUi &ui, bool puesta, const char *fuente);
static bool clicFuera(VkUi &ui, Hud::Hit hit, double x, double y) {
  /* (v1.23) and without having taken the cursor away from it (a video, or the presentation's pill over a game): with the
     pill in sight the viewer hears the whole window's clicks (oyeClicFuera) and one outside it hides it. Rodolfo: «que dar
     click directo al juego o video esconda directamente el pill» */
  if ((!ui.robando && !ui.oyeClicFuera) || hit != Hud::HitNone) return false;
  if (ui.hud.state().oemAsk) ui.oemAnswer = 2;   /* (v1.48) outside the OEM mode's notice: its no */
  if (ui.mouseForHub && !ui.hud.overlayVisible()) {   /* (v1.45) the mouse was for the corner (v1.69: or the right edge): back to the game */
    ui.hud.state().menuFg = false;
    ui.mouseForHub = false;
    devolverCursor(ui, "clic en el juego");
    return true;
  }
  if (ui.menuTookMouse) {   /* (v1.45) outside the menu: it closes, and the loop gives the mouse back */
    ui.hud.state().menuFg = false;
    ui.inputChanged = true;
    return true;
  }
  if (ui.hud.onControls(x,y)) return false;
  ui.hud.state().menuFg = false;   /* (v1.69) */
  if (ui.robando && !panelFijado()) cerrarPanelDeAjustes();   /* pinned on top (the panel's pin), it stays */
  cambioCapa(ui, false, ui.robando ? "clic en el juego" : "clic fuera de la pastilla");
  return true;
}

static void cambioCapa(VkUi &ui, bool puesta, const char *fuente) {
  if (puesta && ui.opts && ui.opts->desktop) return;   /* (2.0) */
  const bool antes = ui.hud.overlayVisible();
  if (puesta == antes) {
    std::printf("[capa] la pastilla ya estaba %s (%s)\n", puesta ? "a la vista" : "ocultada", fuente);
    std::fflush(stdout);
    return;
  }
  if (puesta) ui.hud.showOverlay();
  else ui.hud.state().overlayOn = false;
  ui.inputChanged = true;
  ui.presentacionHecha = true;   /* touched by hand (or already gone): the presentation does not remove it again */
  if (!puesta) ui.hud.state().menuRendimiento = ui.hud.state().menuNormal = ui.hud.state().menuFg = false;
  ajuste::registrar("capa", antes ? "puesta" : "oculta", puesta ? "puesta" : "oculta",
                    nombreCorto(g_modeloEnUso), fuente);
  std::printf("[capa] la pastilla %s (%s)\n", puesta ? "a la vista" : "ocultada", fuente);
  std::fflush(stdout);
  /* with a game below, the pill put up by hand takes the cursor away from it and on leaving gives it back. (1.98) Not the one the
     controller opens: the mouse stays with the game, nothing is clicked */
  if (puesta && !ui.padOpening) robarCursor(ui, fuente);
  else if (!puesta) devolverCursor(ui, fuente);
  /* (1.98) hidden however it was (`ctl pill`, the panel's Guide), the controller goes back to the game */
  if (!puesta && ui.hud.state().pad) {
    foldControllerGuide(ui);
    ui.hud.state().pad = ui.hud.state().padPointer = false;
    ui.dragging = Hud::HitNone;
    ui.padGive = true;
  }
}

/* turning the 3D off or on from outside: it is the pill's ON/OFF switch sent through a file (`spatialhub ctl 3d`), the same
   as clicking the track with the mouse or pressing Ctrl+Shift+1. With the 3D off the window is still there and the panel
   goes back to 2D; on turning it on the lattice comes back. */
static void cambio3D(VkUi &ui, bool puesto, const char *fuente) {
  const bool antes = ui.hud.state().weaveOn;
  if (puesto == antes) {
    std::printf("[3d] la trama ya estaba %s (%s)\n", puesto ? "activa" : "apagada", fuente);
    std::fflush(stdout);
    return;
  }
  ui.hud.toggle3D();
  ajuste::registrar("trama", antes ? "activa" : "apagada", puesto ? "activa" : "apagada",
                    nombreCorto(g_modeloEnUso), fuente);
  std::printf("[3d] trama %s (%s)\n", puesto ? "activa" : "apagada", fuente);
  std::fflush(stdout);
  printTuning(ui, fuente);
}

/* (v1.18) the viewer tests the frame generation's flow and performance mode by itself (fgauto.h): the test in progress, of
   which game, and what is said of a combination */
struct FgAuto {
  fgauto::Prueba prueba;
  std::string exe;
  int mult = 2, modelo = 1;
  bool adaptativa = false;   /* (v1.27) */
  fgauto::Candidato antes;   /* what there was in the profile, in case it is interrupted */
};
static FgAuto g_fgAuto;
/* (v1.48) the flow and the performance mode are chosen by hand in the menu (Rodolfo: «el test de framegen tarda mucho, trae de
   vuelta las opciones manuales»): the test no longer starts by itself. ODYSSEYVK_FG_AUTO=1 brings it back */
static const bool g_fgAutoOn = [] {
  const char *e = std::getenv("ODYSSEYVK_FG_AUTO");
  return e && e[0] == '1';
}();
static std::string rutaFgAuto() { return rutaAjusteOdyssey("fg-auto.conf"); }
/* (v1.27) what was tested as fixed is not valid in adaptive: there the game was held back to refresh / multiplier (41 real
   frames with x4 at 165 Hz) and 100 % flow came for free; in adaptive the game gives 100 or more and each one has its
   cost */
static std::string claveFgAuto(const std::string &exe, int modelo, int mult, bool adaptativa) {
  return fgauto::clave(exe, modelo, mult) + (adaptativa ? "|adaptativo" : "");
}
static std::string textoFgAuto(const fgauto::Candidato &c) {
  return idioma::trf("Flujo {} % · {}", {std::to_string(c.flujo), idioma::tr(c.rendimiento ? "con modo rendimiento" : "sin modo rendimiento")});
}
static bool ponerFgAuto(const std::string &exe, const fgauto::Candidato &c, std::string *err) {
  char b[16];
  std::snprintf(b, sizeof b, "%.2f", c.flujo / 100.0);
  return mako::fijar(exe, {{"flow_scale", b}, {"performance_mode", c.rendimiento ? "true" : "false"}}, err);
}

/* (v1.27) the keys of MAKO's adaptive pacing: the target is the screen's refresh (the one gamescope gives it; without it,
   `target_fps`, which here is that of the session's screen) and the chosen multiplier becomes the cap. CHECKED with
   `mako-cli validate` and MEASURED with vkcube inside gamescope (see the menu's row in vkui.cpp) */
static std::map<std::string, std::string> clavesAdaptativa(int mult, float hz) {
  std::map<std::string, std::string> c{{"adaptive", "true"},
                                       {"adaptive_target_refresh_rate", "true"},
                                       {"adaptive_max_multiplier", std::to_string(std::max(2, std::min(5, mult)))}};
  if (hz > 10.0f) c["target_fps"] = std::to_string((int)std::lround(std::min(1000.0f, hz)));
  return c;
}

/* (3.0.12) the games' default on this monitor (fg_defaults.h), for the menu's «Juegos (por defecto)» */
static fgmenu::Choices fgChoices(const Hud::State::Fg &g) {
  return {g.mako, g.generador, g.lsfg};
}

static void leerFgDefaults(Hud::State::Fg &g) {
  const auto d = fgChoices(g).gameDefaults(fgdefaults::of(false, g_screenKey));
  g.defModel = (int)d.model, g.defOn = d.on, g.defMult = d.multiplier, g.defPresent = d.present, g.defTarget = d.target, g.defaultAdaptiveFps = d.adaptiveFps;
  g.defaultNeural = d.neural;
}

/* (declared here since 3.2.18, for leerFg; its story is further down, where it was) */
static bool g_fgVideoMirarYa = false;

/* (3.2.18) the running game, as fg_next_launch.h asks about it */
static fgnext::Running fgRunning(const Hud::State::Fg &g) {
  fgnext::Running r;
  r.makoInGame = g.enJuego, r.bits = g.bits, r.gamescopeHdr = g.gamescopeHdr, r.mako32 = g.mako32;
  /* `blocked` is launchdecision::blocked's answer for this game: 2 says it presents through gamescope's WSI layer */
  r.launched.known = true, r.launched.insideGamescope = g.enGamescope || g.blocked == 2;
  r.launched.path = g.blocked == 2 ? launchdecision::Path::Wsi : g.enGamescope ? launchdecision::Path::Xwayland : launchdecision::Path::Direct;
  r.launched.neuralForge = g.launchNeuralForge;
  return r;
}

// Keep the displayed setting and the renderer on the same snapshot. A
// local in-game generator appears as Weft off, without changing its preset.
static void showViewerWeft(Hud::State::Fg &g, const weftprofile::Game &w, bool viewerOnly = true) {
  g.propio = w.stored;
  if (viewerOnly) g.mako = g.enJuego = false;
  g.modelo = 2;
  g.puesta = w.selected && w.on;
  g.multiplicador = w.multiplier;
  g.mailbox = w.mailbox;
  g.jit = w.justInTime;
  g.objetivo = w.target;
  g.adaptiveFps = w.adaptiveFps;
  g.neural = w.neural;
  g.adaptativa = true;
  if (viewerOnly) g.scope = 0;
  g.pendingWhy = 0;
}

static weftprofile::Game syncGuestWeft(VkUi &ui) {
  auto &fg = ui.hud.state().fg;
  const auto profiles = weftprofile::load();
  const auto key = guestwin::weftKey(ui.guestKey, ui.guestSteam, profiles);
  const auto it = profiles.find(key);
  const auto w = it == profiles.end() ? weftprofile::byDefault(g_screenKey) : it->second;
  if (fg.virtualProfile != key || fg.puesta != (w.selected && w.on) || fg.multiplicador != w.multiplier ||
      fg.mailbox != w.mailbox || fg.jit != w.justInTime || fg.objetivo != w.target || fg.adaptiveFps != w.adaptiveFps || fg.neural != w.neural) ui.inputChanged = true;
  fg.virtualProfile = key;
  showViewerWeft(fg, w);
  return w;
}

static void leerFg(Hud::State::Fg &g) {
  leerFgDefaults(g);
  if (g.weftKey().empty()) return;
  {
    weftprofile::Game w = weftprofile::of(g.weftKey(), g_screenKey);
    if (g.outsideOnly || !g.virtualProfile.empty()) {
      showViewerWeft(g, w);
      return;
    }
    if (!w.selected && !fgChoices(g).games()) {
      showViewerWeft(g, w, false);
      return;
    }
    g.propio = w.stored;   /* (3.0.12) a line of its own; otherwise it follows the games' default (fg_defaults.h) */
    /* (3.2.18) MAKO's or Lossless Scaling's generation in the game as it runs (fg_next_launch.h): live, at its next launch (and
       why), or never (a 32-bit game with MAKO's 64-bit layer). A game left on a generator that can never run in it goes back to
       Weft with the power, multiplier and presentation it had, said once: before 3.2.18 the menu let it be chosen */
    g.mako32 = g.mako && mako::capa32();
    const fgnext::Verdict inGame = fgnext::whenFor(launchdecision::Generator::MakoFg, fgRunning(g));
    g.never = g.mako && inGame.when == fgnext::When::Never;
    if (g.never && !w.selected && w.stored) {
      w.selected = true;
      if (weftprofile::store(g.exe, w)) {
        fgnext::clear(g.exe);
        const fgnext::Settled back = fgnext::settle(g.appid, launchdecision::Generator::Weft);
        g.aviso = std::string(idioma::tr(fgnext::reason(inGame.why))) + " " + idioma::tr("Este juego vuelve a Weft, con lo que tenía elegido.");
        if (const std::string more = fgnext::said(back, idioma::tr); !more.empty()) g.aviso += " " + more;
        std::printf("[fg] %s · a %d-bit game and MAKO has no layer for it: its line goes back to Weft (%s, x%d)%s\n", g.exe.c_str(), g.bits, w.on ? "on" : "off",
                    w.multiplier, back.written ? "; its HDR is put back for the next launch" : "");
        std::fflush(stdout);
        g_fgVideoMirarYa = true;
      }
    }
    {
      /* a generator in the game chosen from elsewhere with this game open (the panel, the files by hand): the same as from the
         menu. Weft's line as this run last had it goes on until the game closes, and what waits is noted */
      static std::string seenExe;
      static long seenPid = 0;
      static weftprofile::Game seenWeft;
      if (g.exe != seenExe || g.gamePid != seenPid) seenExe = g.exe, seenPid = g.gamePid, seenWeft = weftprofile::Game{};
      if (w.selected) seenWeft = w;
      else if (seenWeft.selected && g.mako && g.gamePid > 0 && inGame.when == fgnext::When::NextLaunch && !fgnext::pendingOf(g.exe).valid) {
        fgnext::Pending p;
        p.exe = g.exe, p.appid = g.appid, p.pid = g.gamePid, p.start = g.gameStart, p.wants = fgnext::chosenFor(g.exe), p.why = inGame.why;
        p.running = seenWeft, p.weftRuns = true;
        if (fgnext::mark(p)) {
          std::printf("[fg] %s · another generator was chosen for this game from outside the menu and cannot start in it now: it waits for the next launch%s\n",
                      g.exe.c_str(), seenWeft.on ? "; Weft goes on generating until it closes" : "");
          std::fflush(stdout);
          g_fgVideoMirarYa = true;
        }
        seenWeft = weftprofile::Game{};
      }
      const fgnext::Pending waits = w.selected ? fgnext::Pending{} : fgnext::pendingOf(g.exe);
      if (w.selected && fgnext::pendingOf(g.exe).valid) fgnext::clear(g.exe);   /* Weft chosen elsewhere (the panel): nothing waits */
      g.pendingWhy = !w.selected && g.mako && inGame.when == fgnext::When::NextLaunch ? (int)inGame.why : 0;
      g.weftKeeps = g.pendingWhy != 0 && waits.valid && waits.weftRuns && waits.running.on;
      g.heldHdr = !g.appid.empty() && fgnext::holds(g.appid, optconflict::kHdrGamescope);
      if (g.pendingWhy == 0) g.closeArmed = false;
    }
    if (w.selected && g.mako) {
      const mako::Perfil theirs = mako::leer(g.exe);
      /* (3.0.12) MAKO's profile generating no longer makes MAKO the model of a game without a line (weftprofile::rules): only
         choosing it in «Dónde se generan los cuadros» does. So a game with no line comes here too */
      if (theirs.existe && theirs.puesta) {
        /* (3.0.6) turned on from elsewhere (MAKO's own window; the hub no longer lets it, option_conflicts.h): Weft stays this game's
           model and MAKO's generation is the inactive side, said once in the menu's footer. Before, this switched the model to MAKO
           without a word. Where MAKO's layer is in the running game it would generate over Weft's frames, so there its profile goes
           off again, as choosing Weft does; elsewhere MAKO is not in the game and the profile is left as it is */
        static std::set<std::string> said;
        std::string err;
        const bool off = g.enJuego && mako::fijar(g.exe, {{"frame_generation_enabled", "false"}}, &err);
        if (said.insert(g.exe).second) {
          const optconflict::Verdict v = optconflict::check(optconflict::State().set(optconflict::kWeftModel), optconflict::kMakoFg);
          g.aviso = idioma::trf("Opción inactiva: {}. {}", {idioma::tr(optconflict::labelOf(optconflict::kMakoFg)), idioma::tr(v.reason)});
          std::printf("[conflicts] %s · MAKO's frame generation was turned on from elsewhere; Weft stays the model and MAKO is inactive%s\n", g.exe.c_str(),
                      off ? " (its profile off again: MAKO's layer is in the running game)" : "");
          std::fflush(stdout);
        }
      }
    }
    if (w.selected) {
      g.modelo = 2, g.puesta = w.on, g.multiplicador = w.multiplier, g.mailbox = w.mailbox, g.jit = w.justInTime, g.objetivo = w.target, g.adaptiveFps = w.adaptiveFps, g.adaptativa = true;
      g.neural = w.neural;
      return;
    }
    if (g.modelo == 2) g.modelo = 1, g.puesta = false;
  }
  if (!g.mako) return;
  const mako::Perfil p = mako::leer(g.exe);
  g.puesta = p.existe && p.puesta;
  g.multiplicador = std::max(2, std::min(4, p.multiplicador));
  /* (v1.27) the pacing. A profile of those OdysseyVK writes that does not say it (those from before 1.27: nobody chose
     «fixed», it was all there was) goes to adaptive, once; those from elsewhere (vkDaedalus's, the ones written by hand)
     stay as they are until the menu's row is touched */
  if (p.existe && !p.adaptativaDicha && p.nombre.rfind("OdysseyVK", 0) == 0) {
    std::string err;
    if (mako::fijar(g.exe, clavesAdaptativa(std::max(2, std::min(4, p.multiplicador)), g.hzPantalla), &err))
      std::printf("[fg] %s · su perfil pasa a adaptativo (el juego da sus cuadros y MAKO genera hasta el refresco, como mucho x%d): "
                  "fijo, dentro de gamescope, MAKO lo dejaba en refresco / multiplicador cuadros de verdad\n",
                  g.exe.c_str(), std::max(2, std::min(4, p.multiplicador)));
    else
      std::printf("[fg] %s · no se pudo pasar su perfil a adaptativo: %s\n", g.exe.c_str(), err.c_str());
    std::fflush(stdout);
    g.adaptativa = err.empty();
  } else {
    g.adaptativa = p.existe ? p.adaptativa : true;   /* without a profile: the one created will be adaptive */
    /* (v1.27) Rodolfo: «siempre considera el max de cada monitor», «si no se usa un juego va a bajar por debajo de 30», «de
       preferencia que alcance 45 reales», «de minimo». Two things, with the refresh of the screen the game is on
       (g.hzPantalla: 165 on one, 75 on the other):
         - a FIXED profile from any source that, inside gamescope, would leave the game below 45 real frames (refresh /
           multiplier: x4 at 165 Hz are 41; x2 at 75 Hz, 37) goes to adaptive, once per game and session (if someone sets it
           to fixed again, it is respected);
         - the adaptive one's target (`target_fps`, what MAKO uses when gamescope does not give it the refresh) is THIS
           screen's: the profile goes per game and the game changes monitors */
    static std::set<std::string> pasados;
    const int mult = std::max(2, std::min(4, p.multiplicador));
    const int hz = (int)std::lround(std::min(1000.0f, g.hzPantalla));
    std::string err;
    if (p.existe && p.puesta && !p.adaptativa && g.enJuego && g.enGamescope && hz > 10 && (float)hz / (float)mult < 45.0f &&
        pasados.insert(g.exe).second) {
      if (mako::fijar(g.exe, clavesAdaptativa(mult, g.hzPantalla), &err)) {
        g.adaptativa = true;
        g.aviso = idioma::trf("Fijo x{} dejaba al juego en {} cuadros de verdad a {} Hz: pasado a adaptativo",
                              {std::to_string(mult), std::to_string((int)std::lround((float)hz / (float)mult)), std::to_string(hz)});
        std::printf("[fg] %s · fijo x%d a %d Hz dejaba al juego en %d cuadros de verdad (menos de 45): su perfil pasa a adaptativo\n",
                    g.exe.c_str(), mult, hz, (int)std::lround((float)hz / (float)mult));
      } else {
        std::printf("[fg] %s · fijo x%d a %d Hz deja al juego en menos de 45 cuadros de verdad, y no se pudo pasar a adaptativo: %s\n",
                    g.exe.c_str(), mult, hz, err.c_str());
      }
      std::fflush(stdout);
    } else if (p.existe && p.adaptativa && hz > 10 && p.objetivo != hz && p.nombre.rfind("OdysseyVK", 0) == 0) {
      if (mako::fijar(g.exe, {{"target_fps", std::to_string(hz)}}, &err))
        std::printf("[fg] %s · el objetivo del adaptativo pasa a %d (el refresco de esta pantalla; era %d)\n", g.exe.c_str(), hz, p.objetivo);
      std::fflush(stdout);
    }
  }
  g.flujo = (int)std::lround(p.flujo * 100.0);
  g.rendimiento = p.rendimiento;
  g.mailbox = p.mailbox;
  g.jit = false;   /* Weft's only */
  /* without a profile, the model there is: its own if it is there, if not Lossless Scaling's */
  g.modelo = p.existe ? (p.modelo == "lossless-scaling" ? 0 : 1) : (g.generador || !g.lsfg ? 1 : 0);
  /* the menu's «Automático» line: what there is in the profile and, if it came from a test, that it is tested (while one
     lasts, the test keeps saying it) */
  if (!g_fgAutoOn) {
    g.automatico.clear();   /* (v1.48) the menu's rows say it */
  } else if (!g_fgAuto.prueba.activa) {
    fgauto::Candidato c;
    const bool probado = fgauto::leer(rutaFgAuto(), claveFgAuto(g.exe, g.modelo, g.multiplicador, g.adaptativa), &c) && c.flujo == g.flujo &&
                         c.rendimiento == g.rendimiento;
    g.automatico = textoFgAuto({g.flujo, g.rendimiento}) + (probado ? std::string(" · ") + idioma::tr("probado solo") : std::string());
  }
}

/* (v1.18) after choosing the multiplier (or turning the generation on): if that combination of game, model and multiplier
   was already tested, what came out is set; if not (or if the multiplier already set was clicked: `otraVez`), the test
   starts. It can only be tested with the generation on and MAKO loaded in the game: if not, it is left for when it is */
static void fgAutoTrasElegir(VkUi &ui, bool otraVez) {
  Hud::State::Fg &g = ui.hud.state().fg;
  if (!g.mako || g.exe.empty()) return;
  if (g_fgAuto.prueba.activa) {   /* there was one half done (of another multiplier): what was there before comes back and it starts again */
    g_fgAuto.prueba.activa = false;
    if (g_fgAuto.exe == g.exe) ponerFgAuto(g.exe, g_fgAuto.antes, nullptr), leerFg(g);
  }
  const std::string k = claveFgAuto(g.exe, g.modelo, g.multiplicador, g.adaptativa);
  fgauto::Candidato c;
  if (!otraVez && fgauto::leer(rutaFgAuto(), k, &c)) {
    std::string err;
    if ((c.flujo != g.flujo || c.rendimiento != g.rendimiento) && ponerFgAuto(g.exe, c, &err)) {
      std::printf("[fg-auto] %s x%d: lo ya probado, flujo %d %% %s modo rendimiento\n", g.exe.c_str(), g.multiplicador, c.flujo,
                  c.rendimiento ? "con" : "sin");
      std::fflush(stdout);
    }
    leerFg(g);
    return;
  }
  if (!g.puesta || !g.enJuego) {
    g.automatico = idioma::tr("se probará solo al encender la generación con el juego abierto");
    return;
  }
  g_fgAuto.exe = g.exe, g_fgAuto.mult = g.multiplicador, g_fgAuto.modelo = g.modelo, g_fgAuto.adaptativa = g.adaptativa;
  g_fgAuto.antes = {g.flujo, g.rendimiento};
  const fgauto::Candidato primero = g_fgAuto.prueba.empezar(glfwGetTime());
  std::string err;
  if (!ponerFgAuto(g.exe, primero, &err)) {
    g_fgAuto.prueba.activa = false;
    g.automatico = idioma::trf("MAKO no lo aceptó: {}", {err});
    return;
  }
  g.automatico = idioma::trf("probando {} ({} de {})…", {textoFgAuto(primero), "1", std::to_string(g_fgAuto.prueba.cola.size())});
  std::printf("[fg-auto] %s x%d (%s): empieza la prueba del flujo y del modo rendimiento (habia flujo %d %% %s modo rendimiento)\n",
              g.exe.c_str(), g.multiplicador, g.modelo == 0 ? "LSFG" : "MAKO FG", g.flujo, g.rendimiento ? "con" : "sin");
  std::fflush(stdout);
}

/* (v1.18) one turn of the test (every quarter of a second, with the latest from the counter): what comes out of MAKO is
   what the layer counts (real + generated) or, without a counter, the frames that reach the viewer */
static void fgAutoPaso(VkUi &ui, double now, double hz) {
  FgAuto &a = g_fgAuto;
  if (!a.prueba.activa) return;
  Hud::State::Fg &g = ui.hud.state().fg;
  if (g.exe != a.exe || !g.puesta || !g.enJuego || g.multiplicador != a.mult) {
    a.prueba.activa = false;
    std::string err;
    if (!a.exe.empty() && mako::leer(a.exe).existe) ponerFgAuto(a.exe, a.antes, &err);
    std::printf("[fg-auto] %s: la prueba se interrumpe (%s) y vuelve lo que habia\n", a.exe.c_str(),
                g.exe != a.exe ? "ya no es ese juego" : !g.puesta ? "se apago la generacion" : !g.enJuego ? "MAKO ya no esta en el juego" : "otro multiplicador");
    std::fflush(stdout);
    leerFg(g);
    ui.inputChanged = true;
    return;
  }
  /* (v1.27) in adaptive what comes out of MAKO is always the refresh: what each flow costs is seen in the game's REAL
     frames (the layer's), and those are the ones compared */
  const bool deVerdad = a.adaptativa && g.reales > 0.5f;
  const double salida = deVerdad ? (double)g.reales : g.reales > 0.5f ? (double)g.reales + (double)g.generados : (double)g.enPantalla;
  fgauto::Candidato c;
  const size_t antes = a.prueba.hechas.size();
  const fgauto::Prueba::Que q = a.prueba.paso(now, salida, hz, &c);
  if (a.prueba.hechas.size() != antes) {
    const fgauto::Medida &m = a.prueba.hechas.back();
    std::printf("[fg-auto]   flujo %3d %% %s modo rendimiento: %.1f cuadros %s por segundo%s\n", m.c.flujo, m.c.rendimiento ? "con" : "sin", m.salida,
                deVerdad ? "de verdad" : "en pantalla", g.reales > 0.5f ? "" : " (sin el contador de la capa: los que llegan al visor)");
    std::fflush(stdout);
  }
  if (q == fgauto::Prueba::Esperar) return;
  std::string err;
  if (q == fgauto::Prueba::Poner) {
    if (!ponerFgAuto(a.exe, c, &err)) std::printf("[fg-auto] MAKO no acepto flujo %d %%: %s\n", c.flujo, err.c_str());
    g.automatico = idioma::trf("probando {} ({} de {})…", {textoFgAuto(c), std::to_string(a.prueba.i + 1), std::to_string(a.prueba.cola.size())});
  } else if (q == fgauto::Prueba::Acabada) {
    ponerFgAuto(a.exe, c, &err);
    fgauto::guardar(rutaFgAuto(), claveFgAuto(a.exe, a.modelo, a.mult, a.adaptativa), c);
    leerFg(g);
    ui.extraInfo = idioma::trf("Generación x{} ajustada sola: {}", {std::to_string(a.mult), textoFgAuto(c)});
    ui.extraHasta = glfwGetTime() + 6.0;
    std::printf("[fg-auto] %s x%d: se queda flujo %d %% %s modo rendimiento (de %zu probadas, monitor a %.0f Hz); apuntado en %s\n", a.exe.c_str(),
                a.mult, c.flujo, c.rendimiento ? "con" : "sin", a.prueba.hechas.size(), hz, rutaFgAuto().c_str());
  } else {
    ponerFgAuto(a.exe, a.antes, &err);
    leerFg(g);
    g.automatico = idioma::tr("no se pudo medir: se queda lo que había");
    std::printf("[fg-auto] %s: no llego ninguna medida (ni el contador de la capa ni cuadros al visor): vuelve lo que habia\n", a.exe.c_str());
  }
  std::fflush(stdout);
  ui.inputChanged = true;
}

/* (v1.18) the menu over a video asked for something else: the loop reads serve.conf again right away, without waiting its 2
   s */
/* g_fgVideoMirarYa (defined above leerFg) */

/* (v1.18) the videos' upscaling (reescala.h): its settings (from serve.conf, each second), the pass's measurement (the
   source's crops, each second until there are nine measurements and then every three) and what the effects chain carries */
struct Reescalado {
  reescala::Ajustes aj;
  reescala::Historia historia;
  double paso = 0.0;                      /* the one valid now (0 = it is not upscaled) */
  int salW = 0, salH = 0;                 /* (v1.23) the chain's background if the final resolution exceeds the screen's (6K, 8K); 0 = no */
  double tAjustes = -10.0, tMedida = -10.0;
  int vuelta = 0, w = 0, h = 0;
  std::string firma, dicho;               /* what has to be given to the chain · the last thing noted in the log */
  /* (v1.24) the three-stage measurement: the crops asked from the lattice (where, and with which source) and the arithmetic
     in its thread */
  bool pedido = false, contando = false;
  int px[reescala::kRecortes] = {0}, py[reescala::kRecortes] = {0}, pw = 0, ph = 0;
  std::future<std::pair<reescala::Votos, std::string>> cuenta;
};
static Reescalado g_reescala;
/* (2.6.20) the game under the viewer was launched with its ReShade effects inside it (vkDaedalus's or vkBasalt's layer with
   SpatialHub's config, launch_decision.h): the viewer then applies none, or they would go twice. ShaderBeam stays here */
static bool g_effectsInGame = false;
static std::string g_renderEffects;
/* (2.6.31) the game under the viewer runs inside gamescope and presents through its Xwayland (launch_decision.h, Launched): where
   its picture was measured to stop while the mouse moves over it */
static bool g_gameThroughXwayland = false;
static bool g_gameMakoIn = false;   /* (2.6.32) and with MAKO's layer in it (launchdecision::Launched::makoOut) */

/* (v1.18) what the layer's counter counts, below MAKO (capa/protocolo.h, OdvkFgCuenta): the region of the running game, and
   its real and generated frames per second, taken from the two counts each second. False if there is none */
static bool leerCuentaFg(long pid, double t, float *reales, float *generados, bool *conSalida, int *modoPresenta, reflexstate::GameRates &native) {
  static long pidVisto = -1;
  static bool salidaViva = false;
  static const OdvkFgCuenta *c = nullptr;
  static double t0 = 0.0, tMirada = -10.0;
  static uint64_t r0 = 0, s0 = 0, frames0 = 0, work0 = 0;
  static float r = 0.0f, g = 0.0f;
  static reflexstate::GameRates lastNative;
  static bool previousExtraRender = false;
  if (pid != pidVisto || (!c && t - tMirada >= 2.0)) {
    if (c) munmap((void *)c, ODVK_FG_TAM), c = nullptr;
    pidVisto = pid, tMirada = t, r = g = 0.0f, salidaViva = false;
    lastNative = {};
    previousExtraRender = false;
    if (pid > 0) {
      const std::string nombre = "/odysseyvk-fg-" + std::to_string(pid);
      const int fd = shm_open(nombre.c_str(), O_RDONLY, 0);
      if (fd >= 0) {
        struct stat sb {};
        void *m = fstat(fd, &sb) == 0 && sb.st_size >= (off_t)sizeof(OdvkFgCuenta)
                      ? mmap(nullptr, ODVK_FG_TAM, PROT_READ, MAP_SHARED, fd, 0)
                      : MAP_FAILED;
        close(fd);
        if (m != MAP_FAILED) {
          c = (const OdvkFgCuenta *)m;
          if (__atomic_load_n(&c->magia, __ATOMIC_ACQUIRE) != ODVK_FG_MAGIA || c->pid != (int32_t)pid) munmap(m, ODVK_FG_TAM), c = nullptr;
          else {
            t0 = t, r0 = __atomic_load_n(&c->reales, __ATOMIC_RELAXED), s0 = __atomic_load_n(&c->salida, __ATOMIC_RELAXED);
            frames0 = __atomic_load_n(&c->reflexFrames, __ATOMIC_ACQUIRE);
            work0 = __atomic_load_n(&c->reflexRenderWork, __ATOMIC_RELAXED);
          }
        }
      }
    }
  }
  if (!c) return false;
  g_reflexSignal = __atomic_load_n(&c->reflexDeviceMode, __ATOMIC_ACQUIRE);
  g_reflexGamePid = pid;
  const uint64_t frames = __atomic_load_n(&c->reflexFrames, __ATOMIC_ACQUIRE);
  const uint64_t work = __atomic_load_n(&c->reflexRenderWork, __ATOMIC_RELAXED);
  if (!frames || (frames >> 48) != (frames0 >> 48)) {
    lastNative = {};
    previousExtraRender = false;
  }
  if (t - t0 >= 1.0) {
    const uint64_t r1 = __atomic_load_n(&c->reales, __ATOMIC_RELAXED), s1 = __atomic_load_n(&c->salida, __ATOMIC_RELAXED);
    const double dt = t - t0;
    r = (float)((double)(r1 - r0) / dt);
    /* the output is the real and the generated ones together */
    g = std::max(0.0f, (float)((double)(s1 - s0) / dt) - r);
    /* (v1.27) without the counter below MAKO (it does not go with Neural Forge) the output does not move: there are only
       real ones */
    salidaViva = s1 != s0;
    lastNative = {};
    if (reflexstate::rates(frames0, frames, dt, lastNative.simulations, lastNative.output)) {
      const float generated = reflexstate::generatedRate(frames0, frames, work0, work, dt);
      // Confirm extra render work in consecutive rate windows before classifying generated frames.
      if (generated == 0.0f || (generated > 0.0f && previousExtraRender)) lastNative.generated = generated;
      previousExtraRender = generated > 0.0f;
    } else previousExtraRender = false;
    frames0 = frames, work0 = work;
    t0 = t, r0 = r1, s0 = s1;
  }
  native = lastNative;
  *reales = r, *generados = g, *conSalida = salidaViva;
  *modoPresenta = (int)c->modoPresenta - 1;   /* (v1.27) -1 = the layer does not say it (one earlier than 1.27) */
  return true;
}

/* Read settings only when the menu opens or a choice changes. */
static void readGpuMenu(Hud::State::GpuMenu &gpu) {
  const auto saved = integ::cargar();
  gpu.shield = integ::effectsViewerOnly(saved, gpu.app);
  const auto choice = gpu.shield ? offload::viewerOnly() : offload::of(gpu.screen, "");
  gpu.weft = offload::weftPlacement(choice);
  gpu.shader = choice[offload::kBeam];
  gpu.beamPinned = choice[offload::kViewer] == offload::kOther;
  gpu.neural = !neuralown::installedLibrary().empty() && !gpu.app.empty();
  gpu.gamePlugin = !gpu.shield && gpu.neural && neuralswitch::pluginOf(gpu.app, 3.0).found;
  gpu.viewerOnly = gpu.shield || gpu.app.empty() || !integ::sinCapa(gpu.app).empty();
  if (gpu.neural) {
    const auto model = neuraloffload::read(gpu.app, gpu.screen, choice.neural, gpu.split);
    gpu.model = model.mode == neuraloffload::SecondShows ? 1 : model.mode == neuraloffload::GameCard ? 2 :
                model.mode == neuraloffload::Auto ? 0 : -1;
  }
  gpu.direct = true;
  gpu.effects = 0;
  if (!gpu.app.empty()) {
    auto settings = integ::efectivo(saved, gpu.app);
    const bool shield = gpu.shield;
    if (shield) gpu.model = 1, gpu.weft = gpu.shader = gpu.viewerMoved ? offload::kOther : offload::kOutput;
    gpu.effects = !shield && settings["efectos_juego"] == "1";
    settings["efectos_juego"] = "1";
    gpu.direct = gpu.viewerOnly || shield || g_directOn || g_forgeSinkOn ||
                 integ::effectsOf(settings).layer == launchdecision::EffectsLayer::None;
  }
}

/* Per-monitor Weft and beam settings share the Hub's file. Neural and ReShade
   are per-game choices so a live change cannot silently affect the next title. */
static void applyGpuMenu(VkUi &ui, int row, int option) {
  auto &gpu = ui.hud.state().gpu;
  if (!gpu.available || !gpu.left || gpu.screen.empty() || option < 0 || option > 2 || !(sobreJuego(ui) || ui.guestGameDepth)) return;
  readGpuMenu(gpu);
  gpu.notice.clear();
  if (gpu.shield) { ui.inputChanged = true; return; }
  std::string error;
  if (row == 12 || row == 14) {
    auto choice = offload::of(gpu.screen, "");
    const auto where = static_cast<offload::Where>(option);
    if (row == 12) {
      if (where == offload::kOther && !gpu.wholeAllowed) return;
      choice = offload::withWeft(choice, where);
    } else {
      if (!gpu.beam || (where == offload::kOutput && choice[offload::kViewer] == offload::kOther)) return;
      choice.set(offload::kBeam, where);
    }
    if (!offload::tell(gpu.screen, choice)) error = offload::path();
    else if (row == 12) g_fgVideoMirarYa = true;
    else if (row == 14) gpu.notice = idioma::tr("ShaderBeam se mueve con todo el visor. Usar la otra tarjeta añade copias por cada refresco.");
  } else if (row == 13 && gpu.neural && !gpu.app.empty()) {
    if ((option != 0 && !gpu.gamePlugin) || (option == 2 && gpu.viewerOnly) || (option == 1 && (!gpu.split || gpu.viewerMoved))) return;
    const auto mode = option == 1 ? neuraloffload::SecondShows : option == 2 ? neuraloffload::GameCard : neuraloffload::Auto;
    if (neuraloffload::write(gpu.app, gpu.screen, neuraloffload::word(mode), &error))
      gpu.notice = idioma::tr("Neural usa el visor o la tarjeta del juego si su complemento está activo.");
  } else if (row == 15 && !gpu.app.empty() && option <= 1 && option != gpu.effects) {
    if (option == 1 && gpu.direct) return;
    auto settings = integ::cargar();
    integ::fijar(settings, gpu.app, "efectos_juego", option ? "1" : "0");
    if (integ::guardar(settings, &error)) {
      // Use the same deferred launch update as FG. Never rewrite Steam's
      // files on the render thread or clear another game's pending changes.
      integ::ponerMarca();
      gpu.notice = idioma::tr("Se aplica al volver a abrir el juego");
    }
  }
  if (!error.empty()) gpu.notice = idioma::trf("No se pudo guardar: {}", {error});
  readGpuMenu(gpu);
  ui.inputChanged = true;
}

static void aplicarFg(VkUi &ui, int fila, int k) {
  Hud::State::Fg &g = ui.hud.state().fg;
  if (fila >= 12) {
    // A guest may move viewer-side Weft only. A protected local game
    // cannot change a device handoff from a previously rendered menu.
    if (!ui.outsideOnly || (ui.guestGameDepth && fila == 12)) applyGpuMenu(ui, fila, k);
    return;
  }
  if (!g.video && (ui.guestGameDepth || ui.outsideOnly || ui.hud.state().gpu.shield || (!g.appid.empty() && integ::effectsViewerOnly(integ::cargar(), g.appid)))) {
    if (!viewerguard::frameControl(fila, k) || g.weftKey().empty()) return;
    g.modelo = 2;
    g.scope = 0;
    g.outsideOnly = true;
  }
  // Ignore a queued click or controller press after the provider disappears.
  if ((fila == 1 || fila == 7 || fila == 9) && !fgChoices(g).selector(g.video)) return;
  const bool neuralControl = fila == 0 && k >= weftneural::toggle;
  if (neuralControl) {
    if (g.video || g.weftKey().empty() || k > weftneural::last) return;
    const bool defaults = g.scope == 1;
    if (defaults ? g.defModel > 1 : g.modelo != 2) return;
    if (k == weftneural::expand) {
      if (!(defaults ? g.defaultNeural : g.neural).automatic) return;
      g.neuralExpanded = !g.neuralExpanded;
      ui.inputChanged = true;
      return;
    }
    if (k >= weftneural::first && !g.neuralExpanded) return;
  }
  auto neuralLabel = [](const weftneural::Profile &profile) {
    return std::string("Neural Render · ") + (profile.automatic ? std::to_string(profile.target) + "p" : idioma::tr("Manual"));
  };
  const bool stepLimit = fila == 2 && (k == weftlimit::minus || k == weftlimit::plus);
  if (stepLimit && (g.beamOn || g.fillRefresh)) return;
  auto adjustLimit = [&](int &value) {
    if (!weftlimit::enabled(value, g.hzPantalla, k)) return false;
    value = weftlimit::adjust(value, g.hzPantalla, k);
    return true;
  };
  auto limitLabel = [&](int value) {
    return std::to_string(weftlimit::display(value, g.hzPantalla)) + " FPS";
  };
  // Row 5 is reserved for video presentation. Ignore stale game targets.
  if (fila == 5 && !g.video) return;
  /* (3.0.12) the menu's scope (row 8: this game or «Juegos (por defecto)»), «Volver al por defecto» (row 10) and, with the
     default as the scope, the default's own rows (9 its model; 2, 6 and 3 as the game's) to fg_defaults.h */
  if (!g.video && fila == 8 && k <= 1) {
    g.scope = k, g.neuralExpanded = false, g.aviso.clear();
    leerFgDefaults(g);
    ui.inputChanged = true;
    return;
  }
  /* (3.2.18) «Cerrar y aplicar» (close_and_apply.h), while a generator waits for the game's next launch: the game and Steam are
     closed the way Steam's «Stop» does, what waits is written and both open again. The first press says so and arms it; the second
     one, within 8 s, is the yes (Rodolfo: ask before closing a game that is open) */
  if (!g.video && fila == 11 && k == 0) {   /* Hud::kFgCloseApply */
    static double armed = -1e9;
    const double now = glfwGetTime();
    if (g.pendingWhy == 0 || g.appid.empty()) return;
    if (!g.closeArmed || now - armed > 8.0) {
      armed = now, g.closeArmed = true;
      g.aviso = idioma::tr("Se cierran el juego y Steam, se aplica lo pendiente y se vuelven a abrir. Pulsa otra vez para confirmarlo.");
    } else {
      g.closeArmed = false;
      const bool started = closeapply::spawnApply(true);
      g.aviso = started ? idioma::tr("Cerrando el juego y Steam para aplicarlo; se vuelven a abrir solos.") : idioma::trf("no se pudo: {}", {rutaEstadoOdyssey("apply-now.log")});
      std::printf("[fg] %s · close and apply: %s\n", g.exe.c_str(), started ? "started apart (spatialhub integrations apply-now --close-game)" : "could not be started");
      std::fflush(stdout);
    }
    ui.inputChanged = true;
    return;
  }
  if (!g.video && fila == 10 && k == 0 && !g.exe.empty()) {
    const bool ok = weftprofile::forget(g.exe);
    if (ok) {   /* (3.2.18) what waited for the next launch was this game's own choice, and what was turned off for it goes back */
      fgnext::clear(g.exe);
      fgnext::settle(g.appid, fgnext::chosenFor(g.exe));
    }
    g.aviso = ok ? idioma::tr("Este juego sigue ahora a «Juegos (por defecto)»") : idioma::trf("no se pudo guardar: {}", {weftprofile::path()});
    std::printf("[weft] %s · back to the games' default%s\n", g.exe.c_str(), ok ? "" : " · could not write the file");
    std::fflush(stdout);
    g_fgVideoMirarYa = true;
    leerFg(g);
    ui.inputChanged = true;
    return;
  }
  if (!g.video && (fila == 9 || (g.scope == 1 && (fila == 0 || fila == 2 || fila == 6 || fila == 3)))) {
    auto d = fgChoices(g).gameDefaults(fgdefaults::of(false, g_screenKey));
    const bool weftDefault = fgdefaults::weftModel(d.model);
    std::string said;
    if (neuralControl) {
      if (!weftDefault || !d.neural.select(k)) return;
      if (!d.neural.automatic) g.neuralExpanded = false;
      said = neuralLabel(d.neural);
    } else if (stepLimit) {
      if (!weftDefault || d.target != 3 || !adjustLimit(d.adaptiveFps)) return;
      said = limitLabel(d.adaptiveFps);
    } else if (fila == 0 && k <= 1) {
      d.on = k == 1;
      said = idioma::tr(d.on ? "Generación encendida" : "Generación apagada");
    } else if (fila == 9 && k <= 3) {
      if ((k == 2 && !(g.mako && g.generador)) || (k == 3 && !(g.mako && g.lsfg))) return;
      d.model = (fgdefaults::Model)k;
      said = k == 0 ? std::string(idioma::tr("Automático")) + " (Weft)" : k == 1 ? std::string("Weft") : k == 2 ? std::string("MAKO FG") : std::string("LSFG");
    } else if (fila == 2 && k == 0) {
      d.on = false, said = "x0";
    } else if (fila == 2 && k <= (weftDefault ? fgpacing::kWeftMost - 1 : 3)) {
      d.on = true, d.multiplier = k + 1, said = "x" + std::to_string(k + 1);
    } else if (fila == 6 && k <= 2 && weftDefault) {
      d.present = k, said = k == 2 ? idioma::tr("Justo a tiempo") : k == 1 ? "Mailbox" : "FIFO";
    } else if (fila == 3 && k <= 3 && weftDefault) {
      d.target = k, said = k == 3 ? idioma::tr("Adaptativo") : idioma::tr(k == 0 ? "Multiplicador" : "Refresco") + std::string(k == 2 ? " / 2" : "");
    } else {
      return;
    }
    const bool ok = fgdefaults::store(false, g_screenKey, d);
    g.aviso = ok ? idioma::trf("Juegos (por defecto): {}", {said}) : idioma::trf("no se pudo guardar: {}", {fgdefaults::path()});
    std::printf("[fg] games' default · model %s, %s x%d, %s, %s (this monitor: %s) · %s\n", fgdefaults::word(d.model), d.on ? "on" : "off", d.multiplier,
                fgdefaults::presentWord(d.present), fgdefaults::targetWord(d.target), g_screenKey.c_str(), fgdefaults::path().c_str());
    std::fflush(stdout);
    g_fgVideoMirarYa = true;
    leerFg(g);
    ui.inputChanged = true;
    return;
  }
  /* (v1.18) over a video: the videos' generation, in serve.conf (like «Activar en vídeos» of the FG tab) */
  if (g.video) {
    std::string err;
    bool bien = false;
    if (stepLimit) {
      if ((g.videoModelo == 0 && g.generador) || g.videoObjetivo != 3) return;
      auto vd = fgdefaults::of(true, g_screenKey);
      if (!vd.screenOwn) vd.present = g.videoJit ? 2 : g.videoMailbox ? 1 : 0, vd.target = g.videoObjetivo;
      if (vd.target != 3 || !adjustLimit(vd.adaptiveFps)) return;
      bien = fgdefaults::store(true, g_screenKey, vd);
      if (!bien) err = fgdefaults::path();
      else g.videoAdaptiveFps = vd.adaptiveFps, g.aviso = limitLabel(vd.adaptiveFps);
    } else if (fila == 0 && k <= 1) {
      bien = fgmenu::editVideoPower(ui.youtube, k == 1, ui.youtube ? g.videoMult : 0, &err);
      if (bien && k == 1 && !g.generador && g.videoModelo == 0) g.videoModelo = 1;
      if (bien) g.videoPuesta = k == 1, g.aviso = idioma::tr(k == 1 ? "Generación encendida" : "Generación apagada");
    } else if (fila == 2 && k == 0) {   /* (2.7.5) x0: off, the multiplier kept (codes as the games': 0 off, m - 1 for xm) */
      bien = ajuste::fijarEnServeConf(ui.youtube ? videoprofile::kFrames : "fg_video_activo", ui.youtube ? "0" : "no", &err);
      if (bien) g.videoPuesta = false, g.aviso = idioma::tr("Generación apagada");
    } else if (fila == 2 && k >= 1 && k <= (g.videoModelo != 0 || !g.generador ? fgpacing::kWeftMost - 1 : 3)) {   /* (2.7.5) x5 and x6 with Weft */
      bien = fgmenu::editVideoPower(ui.youtube, true, k + 1, &err);
      if (bien && !g.generador && g.videoModelo == 0) g.videoModelo = 1;
      if (bien) g.videoMult = k + 1, g.videoPuesta = true, g.aviso = idioma::trf("Generación x{}", {std::to_string(k + 1)});
    } else if (fila == 1 && k <= 2) {   /* (2.6.17) who generates: MAKO FG's host or Weft, in the viewer; (3.0.12) 2 «Automático» (Weft) */
      if (k == 0 && !g.generador) return;
      bien = ajuste::fijarEnServeConf("fg_video_modelo", k == 2 ? "auto" : k == 1 ? "weft" : "mako", &err);
      if (bien) g.videoModelo = k, g.aviso = k == 2 ? std::string(idioma::tr("Automático")) + " (Weft)" : k == 1 ? "Weft" : "MAKO FG";
    } else if (fila == 6 && k <= 2) {   /* (2.6.17) and how the viewer presents Weft's frames; (3.0.12) for this monitor (fg_defaults.h) */
      fgdefaults::Scope vd = fgdefaults::of(true, g_screenKey);
      if (!vd.screenOwn) vd.present = g.videoJit ? 2 : g.videoMailbox ? 1 : 0, vd.target = g.videoObjetivo;
      vd.present = k;
      bien = fgdefaults::store(true, g_screenKey, vd);
      if (!bien) err = fgdefaults::path();
      if (bien) g.videoMailbox = k == 1, g.videoJit = k == 2, g.aviso = k == 2 ? idioma::tr("Justo a tiempo") : k == 1 ? "Mailbox" : "FIFO";
    } else if (fila == 5 && k <= 3) {   /* (2.6.17) what Weft's output keeps to: the multiplier, the screen's refresh or half of it; (3.0.12)
                                           adaptive, and for this monitor (fg_defaults.h) */
      fgdefaults::Scope vd = fgdefaults::of(true, g_screenKey);
      if (!vd.screenOwn) vd.present = g.videoJit ? 2 : g.videoMailbox ? 1 : 0, vd.target = g.videoObjetivo;
      vd.target = k;
      bien = fgdefaults::store(true, g_screenKey, vd);
      if (!bien) err = fgdefaults::path();
      if (bien) g.videoObjetivo = k, g.aviso = k == 3 ? idioma::tr("Adaptativo") : idioma::tr(k == 0 ? "Multiplicador" : "Refresco") + std::string(k == 2 ? " / 2" : "");
    } else if (fila == 3 && k <= 1) {   /* (v1.18) the videos' upscaling */
      bien = ajuste::fijarEnServeConf(ui.youtube ? videoprofile::kUpscale : "reescalado", k == 1 ? "si" : "no", &err);
      if (bien) g.reescala = k == 1, g.aviso = idioma::tr(k == 1 ? "Reescalado encendido" : "Reescalado apagado"), g_reescala.tAjustes = -10.0;
    } else if (fila == 4 && k <= 5) {   /* (v1.23) and its final resolution */
      static const char *kFinal[6] = {"pantalla", "1080", "1440", "2160", "3240", "4320"}, *kDicho[6] = {"", "1080p", "1440p", "4K", "6K", "8K"};
      bien = ajuste::fijarEnServeConf("reescalado_final", kFinal[k], &err);
      if (bien)
        g.reescalaFinal = k, g_reescala.tAjustes = -10.0,
        g.aviso = idioma::trf("Resolución final: {}", {k == 0 ? std::string(idioma::tr("Pantalla")) : std::string(kDicho[k])});
    } else {
      return;
    }
    if (!bien) g.aviso = idioma::trf("no se pudo guardar: {}", {err});
    if (stepLimit) std::printf("[fg-video] adaptive output target %d fps%s\n", g.videoAdaptiveFps, bien ? "" : " (save failed)");
    else std::printf("[fg-video] menu: %s%s\n",
                fila == 5 ? (k == 0 ? "Weft keeps to the multiplier" : k == 1 ? "Weft fills to the refresh" : k == 3 ? "Weft adapts its multiplier to the refresh" : "Weft fills to half the refresh") :
                fila == 6 ? (k == 2 ? "Weft presents in FIFO, just in time" : k == 1 ? "Weft presents in Mailbox" : "Weft presents in FIFO") : fila == 1 ? (k == 2 ? "model Automatic (Weft)" : k == 1 ? "model Weft" : "model MAKO FG") :
                fila == 4 ? "resolucion final del reescalado" : fila == 3 ? (k == 1 ? "reescalado encendido" : "reescalado apagado") : fila == 0 ? (k == 1 ? "encendida" : "apagada") : (k == 0 ? std::string("x0") : "x" + std::to_string(k + 1)).c_str(),
                bien ? "" : (" · no se pudo guardar: " + err).c_str());
    std::fflush(stdout);
    g_fgVideoMirarYa = true;
    ui.inputChanged = true;
    return;
  }
  if (g.weftKey().empty() || (stepLimit && g.modelo != 2)) return;
  /* (2.6.17) row 7, where the frames are generated: in the viewer is choosing Weft as this game's model; in the game, going back
     to the model MAKO's profile names, or to the one there is to generate with. Where the game was launched without MAKO or
     through gamescope's WSI layer (g.blocked, launch_decision.h) it is the same choice, kept for the next launch: the launcher
     reads it there */
  if (fila == 7) {
    if (k == 0) {
      fila = 1, k = 2;
    } else if (k == 1) {
      if (!g.mako || g.modelo != 2) return;
      const mako::Perfil theirs = mako::leer(g.exe);
      const bool lossless = theirs.existe ? theirs.modelo == "lossless-scaling" : !g.generador;
      fila = 1, k = lossless && g.lsfg ? 0 : g.generador ? 1 : g.lsfg ? 0 : -1;
      if (k < 0) {   /* nothing to generate with yet: Weft is left, and the game's section offers to install MAKO FG */
        weftprofile::Game w = weftprofile::of(g.exe, g_screenKey);
        w.selected = false;
        if (!weftprofile::store(g.exe, w)) g.aviso = idioma::trf("no se pudo guardar: {}", {weftprofile::path()});
        else g.aviso.clear();
        std::printf("[weft] %s · frames are generated in the game again, with nothing to generate with there yet · %s\n", g.exe.c_str(), weftprofile::path().c_str());
        std::fflush(stdout);
        g_fgVideoMirarYa = true;
        leerFg(g);
        ui.inputChanged = true;
        return;
      }
    } else {
      return;
    }
  }
  /* (2.6.17) Weft as this game's model (weft_profile.h): choosing it, its own rows while it is the model, and leaving it.
     Choosing it turns MAKO's generation off in the game's profile and touches nothing else there; going back to LSFG or MAKO
     FG leaves MAKO's generation as Weft's was (on or off) and goes on below, where the model is written as always */
  bool weftLeft = false, weftWasOn = false;
  fgnext::Verdict leaving;       /* (3.2.18) leaving Weft for a generator in the game: when it can start */
  weftprofile::Game wasRunning;  /* and Weft's line as it was, which goes on until the game closes if the other one has to wait */
  if ((fila == 1 && k == 2) || g.modelo == 2) {
    // A local preset can change generators while the menu is open.
    weftprofile::Game w = ui.guestGameDepth ? syncGuestWeft(ui) : weftprofile::of(g.exe, g_screenKey);
    if ((g.outsideOnly || !fgChoices(g).games()) && !w.selected) w.selected = true, w.on = false;
    std::string said, logged;
    if (neuralControl) {
      if (!w.selected || !w.neural.select(k)) return;
      if (!w.neural.automatic) g.neuralExpanded = false;
      said = neuralLabel(w.neural);
      logged = w.neural.automatic ? "neural target " + std::to_string(w.neural.target) + "p" : "manual neural resolution";
    } else if (stepLimit) {
      if (!w.selected || w.target != 3 || !adjustLimit(w.adaptiveFps)) return;
      said = limitLabel(w.adaptiveFps);
      logged = "adaptive output target " + said;
    } else if (fila == 1 && k == 2) {
      if (g.modelo == 2) return;
      w.selected = true, w.on = g.puesta, w.multiplier = std::max(2, std::min(4, g.multiplicador));
      said = "Weft", logged = "chosen as this game's model";
    } else if (fila == 1 && k <= 1) {
      if (!g.mako || (k == 0 ? !g.lsfg : !g.generador)) return;
      /* (3.2.18) where it can never run (fg_next_launch.h: a 32-bit game, MAKO's 64-bit layer) nothing is written: the reason */
      leaving = fgnext::whenFor(k == 0 ? launchdecision::Generator::Lsfg : launchdecision::Generator::MakoFg, fgRunning(g));
      if (leaving.when == fgnext::When::Never) {
        g.aviso = idioma::tr(fgnext::reason(leaving.why));
        std::printf("[fg] %s · %s cannot run in this game (%d bits, no MAKO layer for it): nothing was changed\n", g.exe.c_str(), k == 0 ? "LSFG" : "MAKO FG", g.bits);
        std::fflush(stdout);
        ui.inputChanged = true;
        return;
      }
      wasRunning = w;
      w.selected = false, weftLeft = true, weftWasOn = w.on;
    } else if (fila == 0 && k <= 1) {
      w.on = k == 1;
      said = idioma::tr(k == 1 ? "Generación encendida" : "Generación apagada"), logged = k == 1 ? "on" : "off";
    } else if (fila == 2 && k == 0) {
      w.on = false;
      said = logged = "x0";
    } else if (fila == 2 && k <= fgpacing::kWeftMost - 1) {   /* (2.7.5) x2 to x6 */
      w.multiplier = k + 1, w.on = true;
      said = logged = "x" + std::to_string(k + 1);
    } else if (fila == 6 && k <= 2) {
      w.mailbox = k == 1, w.justInTime = k == 2, w.presentDefault = false;   /* (3.0.12) a choice now */
      said = k == 2 ? idioma::tr("Justo a tiempo") : k == 1 ? "Mailbox" : "FIFO";
      logged = k == 2 ? "FIFO, just in time" : k == 1 ? "Mailbox" : "FIFO";
    } else if (fila == 3 && k <= 3) {   /* what its output keeps to: the multiplier, the screen's refresh or half of it; (3.0.12) adaptive */
      w.target = k;
      said = k == 3 ? idioma::tr("Adaptativo") : idioma::tr(k == 0 ? "Multiplicador" : "Refresco") + std::string(k == 2 ? " / 2" : "");
      logged = k == 0 ? "keeps to the multiplier" : k == 1 ? "fills to the refresh" : k == 3 ? "adapts its multiplier to the refresh" : "fills to half the refresh";
    } else {
      return;
    }
    if (!weftprofile::store(g.weftKey(), w)) {
      g.aviso = idioma::trf("no se pudo guardar: {}", {weftprofile::path()});
      ui.inputChanged = true;
      return;
    }
    g_fgVideoMirarYa = true;
    if (!weftLeft) {
      std::string err;
      if (fila == 1 && g.mako) {
        const mako::Perfil theirs = mako::leer(g.exe);
        if (theirs.existe && theirs.puesta) mako::fijar(g.exe, {{"frame_generation_enabled", "false"}}, &err);
      }
      g.aviso = idioma::trf("{}: lo hace Weft, en el visor", {said});
      std::printf("[weft] %s · %s · %s%s\n", g.weftKey().c_str(), logged.c_str(), weftprofile::path().c_str(),
                  err.empty() ? "" : (" · MAKO did not take its generation off: " + err).c_str());
      if (fila == 1) {   /* (3.2.18) Weft starts now: nothing waits, and what MAKO's generation had turned off in this game goes back */
        fgnext::clear(g.exe);
        const fgnext::Settled back = fgnext::settle(g.appid, launchdecision::Generator::Weft);
        if (const std::string more = fgnext::said(back, idioma::tr); !more.empty()) {
          g.aviso += ". " + more;
          std::printf("[fg] %s · what MAKO's generation had turned off in game %s is put back (Integraciones, for its next launch)\n", g.exe.c_str(), g.appid.c_str());
        }
      }
      std::fflush(stdout);
      leerFg(g);
      ui.inputChanged = true;
      return;
    }
  }
  if (!g.mako) return;
  static const int kFlujo[4] = {50, 75, 85, 100};
  const int multAntes = g.multiplicador;
  std::map<std::string, std::string> c;
  std::string que, dicho;   /* what goes to the log (in Spanish) and what goes in the menu's footer (in the interface's language) */
  /* changing the model is valid on opening the game again (MAKO's documents mark it «restart»); the rest, live. MEASURED on
     27 Nov with vkcube and LSFG: x2 → x3 went from 120 to 180 frames per second without restarting, and turning it on with
     the game running, from 240 real ones without generating to 60 + 60 generated (with frame_generation_provisioned, which
     goes in the profile) */
  const bool alReabrir = fila == 1 || fila == 6;
  if (fila == 0) {
    c["frame_generation_enabled"] = k == 1 ? "true" : "false";
    /* (v1.27) what is turned on here is left adaptive, without asking (Rodolfo: «haz lo que consideres para hacerlo mas
       simple»): the game gives its frames and MAKO generates the missing ones up to the refresh, at most the multiplier */
    if (k == 1)
      for (const auto &kv : clavesAdaptativa(g.multiplicador, g.hzPantalla)) c[kv.first] = kv.second;
    que = k == 1 ? "encendida" : "apagada";
    dicho = idioma::tr(k == 1 ? "Generación encendida" : "Generación apagada");
  } else if (fila == 1 && k <= 1) {
    if (k == 0 ? !g.lsfg : !g.generador) return;
    c["frame_generation_model"] = k == 0 ? "'lossless-scaling'" : "'mako-fg'";
    que = dicho = k == 0 ? "LSFG" : "MAKO FG";
    if (weftLeft) {   /* (2.6.17) coming back from Weft: MAKO generates if Weft was generating */
      c["frame_generation_enabled"] = weftWasOn ? "true" : "false";
      if (weftWasOn)
        for (const auto &kv : clavesAdaptativa(g.multiplicador, g.hzPantalla)) c[kv.first] = kv.second;
    }
  } else if (fila == 2 && k == 0) {   /* (v1.53) x0: off, and the multiplier it had stays */
    c["frame_generation_enabled"] = "false";
    que = dicho = "x0";
  } else if (fila == 2 && k <= 3) {
    c["multiplier"] = std::to_string(k + 1);
    c["frame_generation_enabled"] = "true";
    for (const auto &kv : clavesAdaptativa(k + 1, g.hzPantalla)) c[kv.first] = kv.second;   /* (v1.27) and it is the adaptive one's cap */
    que = dicho = "x" + std::to_string(k + 1);
  } else if (fila == 3 && k <= 3) {
    char b[16];
    std::snprintf(b, sizeof b, "%.2f", kFlujo[k] / 100.0);
    c["flow_scale"] = b;
    que = "flujo " + std::to_string(kFlujo[k]) + " %";
    dicho = idioma::trf("Flujo {} %", {std::to_string(kFlujo[k])});
  } else if (fila == 4 && k <= 1) {
    c["performance_mode"] = k == 1 ? "true" : "false";
    que = k == 1 ? "modo rendimiento" : "sin modo rendimiento";
    dicho = idioma::tr(k == 1 ? "Modo rendimiento" : "Sin modo rendimiento");
  } else if (fila == 6 && k <= 1) {   /* (v1.52) how MAKO presents */
    c["mailbox_presentation_compatibility"] = k == 1 ? "true" : "false";
    que = dicho = k == 1 ? "Mailbox" : "FIFO";
  } else {
    return;
  }
  /* a new profile carries the rest too, as seen in the menu */
  if (!mako::leer(g.exe).existe) {
    char b[16];
    std::snprintf(b, sizeof b, "%.2f", g.flujo / 100.0);
    c.emplace("frame_generation_enabled", g.puesta ? "true" : "false");
    c.emplace("multiplier", std::to_string(g.multiplicador));
    c.emplace("flow_scale", b);
    c.emplace("performance_mode", g.rendimiento ? "true" : "false");
    c.emplace("frame_generation_model", g.modelo == 0 ? "'lossless-scaling'" : "'mako-fg'");
    for (const auto &kv : clavesAdaptativa(fila == 2 && k > 0 ? k + 1 : g.multiplicador, g.hzPantalla)) c.emplace(kv.first, kv.second);   /* (v1.27) it is born adaptive */
  }
  /* (3.2.18) when it starts in the game as it runs (fg_next_launch.h). Where it has to wait and MAKO's layer is nevertheless in
     the running game (one launched by hand through gamescope's WSI layer), its generation is NOT turned on in the profile MAKO
     re-reads live: that hung NINJA GAIDEN 2 on 4 Dec. The game remembers it on (fg_memory.h), and the launcher puts it in the
     profile before the next launch */
  const mako::Perfil theirsNow = mako::leer(g.exe);
  const launchdecision::Generator wanted = (fila == 1 ? k == 0 : theirsNow.existe ? theirsNow.modelo == "lossless-scaling" : g.modelo == 0)
                                               ? launchdecision::Generator::Lsfg : launchdecision::Generator::MakoFg;
  const fgnext::Verdict when = weftLeft ? leaving : fgnext::whenFor(wanted, fgRunning(g));
  const auto power = c.find("frame_generation_enabled");
  const bool touchesPower = power != c.end();
  const bool wantsOn = touchesPower ? power->second == "true" : theirsNow.existe && theirsNow.puesta;
  if (when.when == fgnext::When::Never && wantsOn && touchesPower) {
    g.aviso = idioma::tr(fgnext::reason(when.why));
    ui.inputChanged = true;
    return;
  }
  const bool heldBack = when.when == fgnext::When::NextLaunch && g.enJuego && touchesPower && wantsOn;
  if (heldBack) c.erase("frame_generation_enabled");
  std::string err;
  if (c.empty() || mako::fijar(g.exe, c, &err)) {
    if (fila == 0 || fila == 2) fgmem::store(g.exe, fila == 0 ? k == 1 : k > 0);   /* (v1.49) this game remembers it */
    if (weftLeft) fgmem::store(g.exe, weftWasOn);
    const bool waits = when.when == fgnext::When::NextLaunch;
    g.aviso = waits ? idioma::trf("{}: guardado para el siguiente inicio del juego", {dicho})
              : alReabrir ? idioma::trf("{}: guardado; vale al volver a abrir el juego", {dicho})
                          : idioma::trf("{}: guardado en el perfil de MAKO de {}", {dicho, g.exe});
    std::printf("[fg] %s · %s · %s%s\n", g.exe.c_str(), que.c_str(), mako::rutaConf().c_str(),
                heldBack ? " · not turned on in the profile now: MAKO's layer is in a game it cannot generate in as it runs" : "");
    /* (3.2.18) it waits for the next launch: noted with this run of the game, and Weft's line as it was, so that the viewer goes
       on generating until the game closes. Said once where the change was made, and the menu's footer keeps the reason */
    if (waits && weftLeft && g.gamePid > 0) {
      fgnext::Pending p;
      p.exe = g.exe, p.appid = g.appid, p.pid = g.gamePid, p.start = g.gameStart, p.wants = wanted, p.why = when.why;
      p.running = wasRunning, p.weftRuns = wasRunning.selected;
      const bool noted = fgnext::mark(p);
      ui.extraInfo = idioma::trf("{} empezará la próxima vez que abras el juego", {dicho}) +
                     (noted && wasRunning.selected && wasRunning.on ? std::string(" · ") + idioma::tr("mientras, Weft sigue generando") : std::string());
      ui.extraHasta = glfwGetTime() + 9.0;
      std::printf("[fg] %s · %s waits for the game's next launch (%s)%s\n", g.exe.c_str(), launchdecision::name(wanted),
                  when.why == fgnext::Why::MakoNotLoaded ? "launched without MAKO's layer" : when.why == fgnext::Why::WsiHdr ? "launched with gamescope's HDR, on its WSI layer"
                  : when.why == fgnext::Why::WsiNeuralForge ? "launched on gamescope's WSI layer, with Neural Forge" : "launched on gamescope's WSI layer",
                  noted && wasRunning.selected && wasRunning.on ? "; Weft goes on generating until it closes" : "");
    }
    /* (3.2.18) and what that generator cannot work with in this game goes off, or back when it no longer generates there */
    if (weftLeft || touchesPower) {
      const fgnext::Settled held = fgnext::settle(g.appid, wantsOn ? wanted : launchdecision::Generator::None);
      if (const std::string more = fgnext::said(held, idioma::tr); !more.empty()) {
        if (!waits) g.aviso += ". " + more;   /* while it waits, the menu's footer keeps saying it (Fg::heldHdr) */
        std::printf("[fg] %s · game %s: %s (Integraciones; its Steam line is written when Steam closes)\n", g.exe.c_str(), g.appid.c_str(),
                    !held.off.empty() ? "its HDR is turned off while MAKO generates in it" : "its HDR is put back as it was");
      }
    }
  } else {
    g.aviso = idioma::trf("MAKO no lo aceptó: {}", {err});
    std::printf("[fg] %s · %s: MAKO no lo acepto: %s\n", g.exe.c_str(), que.c_str(), err.c_str());
  }
  std::fflush(stdout);
  /* (v1.18) with LSFG, its DLL is noted in MAKO's conf.toml (Rodolfo: «que si esta instalado se asigne el dll
     automaticamente») */
  if (fila == 1 && k == 0 && err.empty()) {
    bool escrita = false;
    std::string errDll;
    const std::string dll = mako::asegurarDll(&escrita, &errDll);
    if (escrita) std::printf("[fg] la DLL de Lossless Scaling queda apuntada en [global] de MAKO: %s\n", dll.c_str());
    else if (!errDll.empty()) std::printf("[fg] no se pudo apuntar la DLL de Lossless Scaling: %s\n", errDll.c_str());
    std::fflush(stdout);
  }
  leerFg(g);
  /* (v1.18) and the flow and the performance mode, by themselves (fgauto.h): on choosing a multiplier or turning the
     generation on */
  /* (changing the model is valid on opening the game again: there is nothing to measure there now) */
  if (g_fgAutoOn && err.empty() && ((fila == 0 && k == 1) || (fila == 2 && k > 0))) fgAutoTrasElegir(ui, fila == 2 && multAntes == k + 1);
  ui.inputChanged = true;
}

/* (v1.69) the frame generation menu, out of the right edge or back into it (edge_menu.h).
   (v1.45) Over a game a click on it would make the viewer the active window, the loop would give the focus back to the game and the
   game would catch the mouse again: the menu stayed open and out of reach (Rodolfo: «se pierde el foco del mismo, se va al juego»).
   With the veil the mouse is the menu's and the game goes on being the active one; the loop returns it when the menu closes, however it
   closes. Without the veil it does not come out */
static void fgMenu(VkUi &ui, bool open, const char *source, bool left = false) {
  Hud::State &st = ui.hud.state();
  if (st.menuFg == open) return;
  if (open && !ui.robando && viewerGame(ui)) {
    robarCursor(ui, "frame generation menu", true);
    if (!ui.robando) return;
    ui.menuTookMouse = true;
  }
  st.menuFg = open;
  ui.inputChanged = true;
  if (open) {
    st.menuNormal = st.menuRendimiento = false;
    st.gpu.left = left && st.gpu.available;
    if (st.gpu.left) {
      st.gpu.notice.clear();
      readGpuMenu(st.gpu);
    } else leerFg(st.fg);
  }
  std::printf("[fg] frame generation menu %s (%s)\n", open ? "open" : "closed", source);
  std::fflush(stdout);
}

static void atajoHub(VkUi &ui, const std::string &accion, const char *origen);
void applyHit(VkUi &ui, Hud::Hit hit) {
  Hud::State &st = ui.hud.state();
  WeaveTuning &t = ui.tune;
  /* (v1.18) the frame generation menu: its options go to the MAKO profile (or to the videos' settings), and a click elsewhere closes
     it. (v1.69) it comes out of the right edge (fgMenu) */
  if (hit >= Hud::HitFgFondo && hit <= Hud::HitFgOpcionFin) ui.edge.moved = glfwGetTime();   /* (v1.69) a click is using it too */
  if (hit >= Hud::HitFgOpcion0 && hit <= Hud::HitFgOpcionFin) {
    const int n = (int)hit - (int)Hud::HitFgOpcion0;
    /* (2.6.17) one in grey is in the menu to say why it cannot be chosen (the gamepad's ring reaches it): it does nothing */
    if (!ui.hud.fgOptionEnabled(n / 8, n % 8)) return;
    /* (2.7.5) the multiplier row's first button is generation's power: off and on again at the multiplier kept */
    if (n / 8 == 2 && n % 8 == 0) {
      const bool on = st.fg.video ? st.fg.videoPuesta : st.fg.scope == 1 ? st.fg.defOn : st.fg.puesta;
      aplicarFg(ui, 0, on ? 0 : 1);
    }
    else aplicarFg(ui, n / 8, n % 8);
    return;
  }
  if (hit == Hud::HitFgFondo) return;
  if (st.menuFg) st.menuFg = false, ui.inputChanged = true;
  switch (hit) {
#if defined(__linux__) && defined(HAVE_CAPTURE) && defined(HAVE_OPENCV) && defined(HAVE_WAYLAND_WM)
    case Hud::HitPoseCapture:
      togglePoseCapture(ui);
      break;
#endif
    case Hud::HitExpandPill:
      ui.hud.showOverlay();
      ui.presentacionHecha = ui.inputChanged = true;
      return;
    case Hud::Hit3D:
      ui.modoTocado = true;
      ui.hud.toggle3D();
      printTuning(ui, "3D/2D");
      break;
    /* there is no layer button any more: the pill is hidden with Ctrl+Shift+F1 or with `ctl pill` */
    case Hud::HitDepth:
    case Hud::HitPopout:
      ui.dragging = hit;
      break;
    case Hud::HitPeli:
      /* (v1.18) «Movie Mode»: it is set or removed; what it does is in the viewer's loop, where it is drawn */
      /* (v1.18, «probar ambos») three steps: set (the frames at a fixed pace, the monitor as it is) → set with the monitor
         at 119.88 Hz (the loop changes it; if there is no such mode, it says so and stays in the first one) → removed */
      if (!ui.peli) ui.peli = true, ui.peliHz = false;
      else if (!ui.peliHz && !(entornoOdyssey("ODYSSEYVK_PELI_HZ") && entornoOdyssey("ODYSSEYVK_PELI_HZ")[0] == '0')) ui.peliHz = true;
      else ui.peli = false, ui.peliHz = false;
      ui.extraInfo = !ui.peli ? idioma::tr("Movie Mode quitado: el visor vuelve a su ritmo")
                              : ui.peliHz ? idioma::tr("Movie Mode: el monitor, al ritmo de la película") : idioma::tr("Movie Mode: el visor dibuja al ritmo de la película");
      ui.extraHasta = glfwGetTime() + 5.0;
      std::printf("[pelicula] Movie Mode %s\n", !ui.peli ? "quitado" : ui.peliHz ? "puesto, y el monitor a un multiplo del ritmo de la pelicula"
                                                                                 : "puesto: el visor dibuja al ritmo del video, a paso fijo");
      std::fflush(stdout);
      break;
    case Hud::HitModoRed:
      /* (v1.45) over a game with the layer, each click goes to the next. (v1.48) Native → DLSS → Neural → Performance → Native
         (Rodolfo: «que sea en orden nativa, dlss y neural»); with the OEM mode on, the first one only takes it off */
      ui.fromMemory = false;
      if (st.depthSource == depthmem::kOem) ui.oemAsked = 2;
      else if (st.depthSource > 0 && !st.rendimiento && st.depthSource != depthmem::kNeural) ui.depthSourceAsked = depthmem::nextSource(st.depthSource);
      else if (st.depthSource > 0 && st.rendimiento) ui.modoRedPedido = 2, ui.depthSourceAsked = depthmem::kNative;
      else ui.modoRedPedido = st.rendimiento ? 2 : 1;   /* the Neural | Rendimiento switch goes to the other end */
      break;
    case Hud::HitOemPill:
      if (ui.outsideOnly) break;   /* (v1.48) the OEM mode: its notice first; clicked again, off */
      ui.fromMemory = false;
      ui.oemAsked = st.depthSource == depthmem::kOem ? 2 : 1;
      break;
    case Hud::HitOemYes: if (!ui.outsideOnly) ui.oemAnswer = 1; break;
    case Hud::HitOemNo: ui.oemAnswer = 2; break;
    case Hud::HitRed:
      ui.redPedida = (st.red == 1) ? 2 : 1;   /* the button goes from one network to the other */
      break;
    case Hud::HitAskSbs:
      st.ask = false;
      t.topBottom = false;
      st.weaveOn = true;
      printTuning(ui, "lado a lado");
      break;
    case Hud::HitAskTop:
      st.ask = false;
      t.topBottom = true;
      st.weaveOn = true;
      printTuning(ui, "arriba/abajo");
      break;
    case Hud::HitAskFlat:
      st.ask = false;
      st.weaveOn = false;
      printTuning(ui, "2D plano");
      break;
    case Hud::HitAskConv:
      st.ask = false;
      ui.convWant = true;   /* the viewer's loop turns the converter on (it needs the ONNX network) */
      ui.pidioNormal = true;
      printTuning(ui, "video normal a 3D");
      break;
    case Hud::HitAskDont:
      st.remember = !st.remember;
      break;
    case Hud::HitAskClose:
      /* closing without choosing is staying in 2D: the «2D plano» tile no longer exists (v0.78) */
      st.ask = false;
      st.weaveOn = false;
      printTuning(ui, "2D plano");
      break;
    case Hud::HitPreajuste1:
    case Hud::HitPreajuste2:
    case Hud::HitPreajuste3:
      ui.preajustePedido = (int)hit - (int)Hud::HitPreajuste1;   /* the loop applies it: it has the network and the lattice */
      break;
    case Hud::HitFocoAuto:
      st.menuNormal = !st.menuNormal;   /* the chip's button opens and closes its menu */
      break;
    case Hud::HitNormalAuto:
    case Hud::HitNormalManual:
      ui.focoPedido = hit == Hud::HitNormalAuto ? 1 : 2;   /* the loop attends to it: it has the network and the values */
      break;
    case Hud::HitRendimientoMenu:
      /* the bolt's button: opens and closes the performance mode's menu */
      st.menuRendimiento = !st.menuRendimiento;
      std::printf("[rendimiento] menu del rayo %s\n", st.menuRendimiento ? "abierto" : "cerrado");
      std::fflush(stdout);
      break;
    case Hud::HitParallaxOff:
    case Hud::HitParallaxHorizontal:
    case Hud::HitParallaxBoth:
    case Hud::HitParallaxSteady: {
      if (st.parallaxAxes < 0 || (!st.menuNormal && !st.menuRendimiento)) break;
      const bool video = ui.motionVideo;
      const auto &policy = video ? ui.motionSettings.video : ui.motionSettings.game;
      auto displayed = policy;
      displayed.axes = (parallaxaxes::Axes)st.parallaxAxes;
      const auto values = parallaxaxes::change(video, displayed, (int)hit - (int)Hud::HitParallaxOff);
      if (values.empty()) break;
      std::string error;
      if (ajuste::fijarEnServeConf(values, &error)) {
        ui.motionSettings.update(values);
        st.parallaxAxes = (int)policy.axes;
        st.parallaxSteady = policy.steady;
      } else {
        ui.extraInfo = idioma::trf("no se pudo guardar: {}", {error});
        ui.extraHasta = glfwGetTime() + 3.0;
      }
      ui.inputChanged = true;
      break;
    }
    case Hud::HitReliefPreset1:   /* (v1.68) the loop attends to it: it knows whose they are */
    case Hud::HitReliefPreset2:
    case Hud::HitReliefPreset3:
      ui.reliefPresetAsked = (int)hit - (int)Hud::HitReliefPreset1;
      break;
    case Hud::HitReliefStrength:
    case Hud::HitReach:   /* (v1.50) the margin of reach over a video, and the head's parallax */
    case Hud::HitHeadParallax:
    case Hud::HitRendMezcla:
    case Hud::HitRendFuerza:
    case Hud::HitRendAlcance:
    case Hud::HitRendParalaje:
      /* a slider of the bolt's menu: the click already sets the value, and dragging follows it */
      ui.dragging = hit;
      ui.hud.dragTo(hit, (float)ui.mx, (float)ui.my);
      break;
    case Hud::HitModoNormal:
    case Hud::HitModoDividido:
    case Hud::HitModoSuave: {
      ui.modoTocado = true;
      /* the pill's icon buttons: changing the kind of 3D without leaving the video. The real change (turning the converter
         on or off, giving it the whole image or only the left one) is made by the viewer's loop, which is the one that has
         the network. */
      /* the split video button sets it smoothed, unless the program's settings say otherwise (v0.84). HitModoSuave no
         longer has a button: it stays for the test by name. */
      const int modo = hit == Hud::HitModoNormal ? 1
                       : (hit == Hud::HitModoSuave ? 3 : (ui.suavizadoAuto ? 2 : (ui.suavizado ? 3 : 2)));
      if (st.modo3d == modo && st.weaveOn) {   /* it was already in that one */
        /* (v1.18) clicking «Dividido» again: the two images' aspect ratio, by hand (apretado.h). Rodolfo: «y
           este ovalado», with a video that says nowhere that its halves come unsqueezed */
        if (hit == Hud::HitModoDividido) {
          ui.proporcionMano = (ui.proporcionMano + 1) % 3;
          static const char *kProp[] = {"Vídeo dividido: la proporción, automática", "Vídeo dividido: cada imagen a su tamaño, sin estirar",
                                        "Vídeo dividido: cada imagen estirada al ancho"};
          ui.extraInfo = idioma::tr(kProp[ui.proporcionMano]);
          ui.extraHasta = glfwGetTime() + 4.0;
          std::printf("[proporcion] a mano desde la pastilla: %s\n",
                      ui.proporcionMano == 0 ? "automatica" : ui.proporcionMano == 1 ? "las imagenes vienen sin apretar" : "las imagenes vienen apretadas");
          std::fflush(stdout);
        }
        break;
      }
      st.ask = false;
      st.weaveOn = true;
      t.topBottom = false;
      ui.modoPedido = modo;
      if (modo == 2) {
        /* the two sliders go back to what suits a video that already brings its two images: without a push */
        st.depth = 50;
        st.popout = 0;
      }
      /* the split one is always stored as `sbs`: whether it comes out smoothed is decided by the settings */
      static const char *kClave[] = {"", "conv", "sbs", "sbs"};
      static const char *kNombre[] = {"", "video normal (2D a 3D)", "video dividido (lado a lado, su propio relieve)",
                                      "video dividido suavizado (una imagen y el relieve del conversor)"};
      static const char *kAviso[] = {"", "vídeo normal", "vídeo dividido: el relieve del propio vídeo",
                                     "vídeo dividido suavizado: el relieve lo pone el conversor"};
      ui.modoElegido = kClave[modo];
      ui.extraInfo = idioma::tr(kAviso[modo]);
      ui.extraHasta = glfwGetTime() + 4.0;
      std::printf("[formato] desde la pastilla: %s\n", kNombre[modo]);
      std::fflush(stdout);
      /* if this application was noted so as not to ask, it stays noted with the new kind */
      if (st.recordar && ui.opts && !ui.opts->recordarApp.empty()) {
        std::string e;
        if (ajuste::pedirRecordar(ui.opts->recordarApp, ui.modoElegido, &e))
          std::printf("[recordar] %s: %s\n", ui.opts->recordarApp.c_str(), ui.modoElegido.c_str());
        else
          std::fprintf(stderr, "[recordar] %s\n", e.c_str());
      }
      break;
    }
    /* (v1.18) the pill of a screen without 3D: the same as its shortcuts */
    case Hud::HitP2dCerrar:
      std::printf("[pastilla] sin 3D: cerrada con su aspa, el juego se queda como estaba\n");
      std::fflush(stdout);
      ui.quit = true;
      break;
    case Hud::HitP2dEfectos: atajoHub(ui, "efectos", "pastilla"); break;
    case Hud::HitP2dRend: atajoHub(ui, "rendimiento-sh", "pastilla"); break;
    case Hud::HitP2dFg: atajoHub(ui, "fg", "pastilla"); break;
    case Hud::HitP2dFgMenos: atajoHub(ui, "fg-", "pastilla"); break;
    case Hud::HitP2dFgMas: atajoHub(ui, "fg+", "pastilla"); break;
    case Hud::HitEffectsEditor:
      abrirPanelDeAjustes(&ui, SettingsPage::Effects);
      break;
    case Hud::HitEngranaje: {
      /* the pill's gear: the settings panel, on top of the video */
      abrirPanelDeAjustes(&ui);
      std::printf("[pastilla] engranaje: el panel de ajustes\n");
      std::fflush(stdout);
      break;
    }
    case Hud::HitFpsToggle:
      ui.fpsFromPill = st.fpsToggleOn ? 0 : 1;
      st.fpsToggleOn = ui.fpsFromPill == 1;
      ui.inputChanged = true;
      break;
    case Hud::HitRecordar: {
      /* the «do not ask again» checkbox, inside the video: the service collects the message */
      if (!ui.opts || ui.opts->recordarApp.empty()) break;
      const std::string &app = ui.opts->recordarApp;
      const bool quiere = !st.recordar;
      std::string e;
      if (!ajuste::pedirRecordar(app, quiere ? ui.modoElegido : std::string("no"), &e)) {
        std::fprintf(stderr, "[recordar] %s\n", e.c_str());
        ui.extraInfo = idioma::tr("no se pudo guardar la elección");
      } else {
        st.recordar = quiere;
        ui.extraInfo = idioma::trf(quiere ? "{} pasa directo al 3D, sin preguntar" : "la próxima vez se vuelve a preguntar por {}", {app});
        std::printf("[recordar] %s: %s\n", app.c_str(), quiere ? ui.modoElegido.c_str() : "se vuelve a preguntar");
        std::fflush(stdout);
      }
      ui.extraHasta = glfwGetTime() + 6.0;
      break;
    }
    default:
      break;
  }
}

/* The compositor tells us when this window has the focus again. If we left with Tab, here is where the lens, the scaler and
   the panel's 3D mode have to be turned on again. */
void onFocusVK(GLFWwindow *win, int enfocado) {
  VkUi *ui = (VkUi *)glfwGetWindowUserPointer(win);
  if (!ui) return;
  ui->inputChanged = true;
  if (enfocado && ui->entregada) ui->recuperar = true;
}

/* We tell the hub that the minimisation is ours (Tab), so that it does not bring the window back. The hub also looks at
   whether this process is still alive, so a slammed door halfway does not leave the notice for ever. While that file does
   not exist, a minimised viewer window is an accident. */
void escribirEntregada() {
  std::ofstream os(rutaEstadoOdyssey("entregada"), std::ios::trunc);
  if (os) os << (long)::getpid() << "\n";
}
void borrarEntregada() {
  std::error_code ec;
  std::filesystem::remove(rutaEstadoOdyssey("entregada"), ec);
}

/* The hub's shortcuts (by default Ctrl+Shift+1 3D · 3/4 support plane · 5/6 relief · 7/8 size of the pill · F1, and 2 out
   of habit, hiding or showing the pill; since v1.09 they are changed in the panel). They arrive through two paths: the key,
   when the viewer has the keyboard, and the desktop's global shortcut (v0.75, atajos.h), when the video or the game has it.
   `accion` is its name in kglobalaccel ("3d", "prof+", ...). */
/* (2.7.5) a shortcut's toast: the pill's info line for three seconds. With the pill hidden it comes out by itself, without
   taking the mouse from the game, and hides again after its five seconds; Full 3D has no pill (the service tells the desktop) */
static void avisoAtajo(VkUi &ui, const std::string &said) {
  ui.extraInfo = said;
  ui.extraHasta = glfwGetTime() + 3.0;
  if (!(ui.opts && ui.opts->desktop) && !ui.hud.overlayVisible()) ui.hud.showOverlay();
  ui.inputChanged = true;
}

static void atajoHub(VkUi &ui, const std::string &accion, const char *origen) {
  const char *tag = nullptr;
  if (accion == "3d") { ui.hud.toggle3D(); tag = "3D/2D"; }
  /* (v1.38) the mouse to the pill: it is shown if it was hidden, and over a game it takes the mouse (the game keeps the
     keyboard). Already taken, the veil goes on top again, in case another layer got in between */
  else if (accion == "raton") {
    /* (v1.45) with the FPS box up over a game, the shortcut takes the mouse and leaves the pill hidden: it comes out on
       taking the mouse to its corner, by the box; pressed again it gives the mouse back. Without the box, the pill comes out
       directly (Rodolfo: «que si hay fps counter activo el control space lo tenga en foco para que se pueda activar el hud por
       cercania, que el atajo solo muestre el hub y pill directo si no hay fps counter»). Over a video the mouse is already free */
    /* (v1.59) taken with its key, the cursor starts in the middle of the screen (Rodolfo: «when I press the focus key for the mouse, can it
       appear in the center?») */
    struct Centre {
      VkUi &ui;
      ~Centre() { ui.mouseToCentre = false; }
    } centre{ui};
    ui.mouseToCentre = true;
    if (!ui.hud.overlayVisible() && viewerGame(ui) && ui.hud.cuadroFps()) {
      if (ui.robando) {
        ui.mouseForHub = false;
        ui.hud.state().menuFg = false;
        devolverCursor(ui, origen);
      } else {
        robarCursor(ui, origen);
        ui.mouseForHub = ui.robando;
        ui.mouseForHubAt = glfwGetTime();
        std::printf("[raton] %s: the FPS box is up, the pill comes out on taking the mouse to its corner\n", origen);
      }
    } else if (!ui.hud.overlayVisible()) cambioCapa(ui, true, origen);
    else if (!ui.robando) robarCursor(ui, origen);
#ifdef HAVE_WAYLAND_WM
    else if (ui.velo && ui.conVelo) {
      ui.velo->quitarVelo();
      ui.conVelo = ui.velo->ponSoloVelo();
      ui.robadoMirar = glfwGetTime() + 0.6;
      std::printf("[raton] %s: the veil goes on top again%s\n", origen, ui.conVelo ? "" : " (it could not be put)");
    }
#endif
    ui.inputChanged = true;
    std::fflush(stdout);
    return;
  }
  else if (accion == "capa" || accion == "capa2" || accion == "capa3") cambioCapa(ui, !ui.hud.overlayVisible(), origen);
  /* (v1.18) a game's: Del changes the depth (DLSS or the chosen model), End turns MAKO's generation on or off and PgUp/PgDn
     raise or lower its multiplier, in the game's MAKO profile (like the box's menu) */
  else if (accion == "modelo") {
    ui.alternarModelo = true;
    return;
  } else if (accion == "fg" || accion == "fg+" || accion == "fg-") {
    Hud::State::Fg &g = ui.hud.state().fg;
    if ((!g.mako && g.modelo != 2) || g.weftKey().empty()) {   /* (2.7.5) Weft, the viewer's own, needs no MAKO */
      std::printf("[fg] %s: neither MAKO nor Weft, or no game below (%s)\n", accion.c_str(), origen);
      std::fflush(stdout);
      return;
    }
    const bool quiere = !g.puesta;
    /* (2.7.5) as the menu's row: End is its power button and PgUp/PgDn move between x2 and x6 (x4 with MAKO); off, they turn
       generation on at the multiplier kept */
    const int kNow = std::max(1, g.multiplicador - 1);
    const int k = !g.puesta ? std::min(kNow, g.modelo == 2 ? fgpacing::kWeftMost - 1 : 3)
                            : std::max(1, std::min(g.modelo == 2 ? fgpacing::kWeftMost - 1 : 3, kNow + (accion == "fg+" ? 1 : -1)));
    /* (v1.27) with the multiplier already at its cap (or at its floor) the key writes nothing. MEASURED in their log of 30
       Nov: with x4 set, the raise key repeated rewrote the profile ten times in two seconds; each one reloaded MAKO
       («updated configuration in place») and started the flow's test again */
    if (accion == "fg") aplicarFg(ui, 0, quiere ? 1 : 0);
    else if (k != kNow || !g.puesta) aplicarFg(ui, 2, k);
    /* what was left in the profile (aplicarFg reads it again); if MAKO did not accept it, its reason */
    const bool hecho = accion == "fg" ? g.puesta == quiere : g.puesta && g.multiplicador - 1 == k;
    ui.extraInfo = !hecho && !g.aviso.empty() ? g.aviso
                   : accion == "fg"           ? std::string(idioma::tr(g.puesta ? "Generación encendida" : "Generación apagada"))
                                              : idioma::trf("Generación x{}", {std::to_string(g.puesta ? g.multiplicador : 0)});
    avisoAtajo(ui, ui.extraInfo);
    tag = "generacion";
  }
  // The panel and the flat viewer share the depth policy in serve.conf.
  else if (accion == "rendimiento-sh") {
    const bool a = !shaderhub::rendimiento();
    std::string err;
    const bool ok = ajuste::fijarEnServeConf("shaderhub_rendimiento", a ? "si" : "no", &err);
    ui.extraInfo = ok ? std::string(idioma::tr(!shaderhub::kDepthConverter ? "Esta compilación no incluye el conversor de profundidad."
                                             : a ? "Profundidad de la imagen" : "Profundidad disponible para los efectos"))
                      : idioma::trf("no se pudo guardar: {}", {err});
    ui.extraHasta = glfwGetTime() + 3.0;
    std::printf("[shaderhub] performance mode %s (%s)%s\n", a ? "on" : "off", origen, ok ? "" : err.c_str());
    std::fflush(stdout);
    return;
  }
  /* (v1.18) the general switch of the effects valid for the game (its own, or everyone's), like its tab's; the viewer
     notices within half a second and the pill says so. (2.7.5) Meta+Shift+E, and on the desktop too (shortcut_toggles.h) */
  else if (accion == "efectos" || accion == "neural") {
    const bool desktop = ui.opts && ui.opts->desktop;
    static const char *forzado = entornoOdyssey("ODYSSEYVK_EFECTOS_JUEGO");   /* the tests, as in the loop */
    if (!desktop && !forzado && ui.esJuego < 0) {
      std::printf("[efectos] shortcut %s: what is below is not known yet (%s)\n", accion.c_str(), origen);
      std::fflush(stdout);
      return;
    }
    const auto content = desktop ? shortcuttoggles::Content::Desktop
                         : (forzado || ui.gameRelief()) ? shortcuttoggles::Content::Game : shortcuttoggles::Content::Video;
    const std::string app = forzado ? (std::string(forzado) == "todos" ? std::string() : std::string(forzado)) : ui.effectProfile();
    /* (2.7.7) neural rendering on the screen where the key is pressed: when that is another viewer's screen (the Full 3D
       desktop while this one shows a video on the CRT, or the other way round), that viewer's pass */
    const neuralviewer::Claim *there = nullptr;
    std::vector<neuralviewer::Claim> claims;
    if (accion == "neural") {
      claims = neuralviewer::claimsNow();
      there = shortcuttoggles::neuralTarget(claims, kwinout::activeOutput(), g_pantallaVisor);
    }
    const shortcuttoggles::Result r = accion == "efectos" ? shortcuttoggles::toggleEffects(content, app)
                                      : there             ? shortcuttoggles::toggleNeuralOf(*there)
                                                          : shortcuttoggles::toggleNeural(content, app, g_neuralScreenKey);
    avisoAtajo(ui, r.said);
    std::printf("[efectos] shortcut (%s): %s\n", origen, r.log.c_str());
    std::fflush(stdout);
    return;
  }
  else if (accion == "depthcompact" && !(ui.opts && ui.opts->desktop)) {
    ui.compactDepth = !ui.compactDepth;
    ui.inputChanged = true;
  }
  else if (accion == "verprof" || accion == "depthcompact") {
    const bool desktop = ui.opts && ui.opts->desktop;
    if (desktop) ui.compactDepth = false;
    ui.verProfundidad = !ui.verProfundidad;
    ui.depthDivider.hideCursor();
    ui.inputChanged = true;
    if (!desktop) g_fotoMapa = ui.verProfundidad;
    std::printf("[depuracion] depth view %s (%s)\n", ui.verProfundidad ? "on" : "off", origen);
  }
  /* in the performance mode there is no Depth or Pop-out: the bolt's menu sets the separation */
  else if (ui.hud.state().rendimiento && (accion == "prof-" || accion == "prof+" || accion == "relieve-" || accion == "relieve+")) {
    std::printf("[rendimiento] %s no hace nada en el modo rendimiento (%s): la separacion la pone el menu del rayo\n",
                accion.c_str(), origen);
    std::fflush(stdout);
    return;
  }
  /* in Auto, Depth and Pop-out are not there: the viewer computes them (the saliency's plane and pop-out) */
  else if (ui.hud.state().focoVisible && ui.hud.state().focoAuto &&
           (accion == "prof-" || accion == "prof+" || accion == "relieve-" || accion == "relieve+")) {
    std::printf("[foco] %s no hace nada en Auto (%s): el plano y la salida se calculan solos\n", accion.c_str(), origen);
    std::fflush(stdout);
    return;
  }
  else if (accion == "prof-") { ui.hud.nudgeDepth(-5); tag = "profundidad -"; }
  else if (accion == "prof+") { ui.hud.nudgeDepth(+5); tag = "profundidad +"; }
  else if (accion == "relieve-") { ui.hud.nudgePopout(-5); tag = "relieve -"; }
  else if (accion == "relieve+") { ui.hud.nudgePopout(+5); tag = "relieve +"; }
  /* size of the pill. The panel changes scale on going to 3D mode (it stays at 1) and a different size suits each person,
     so it can be moved live. */
  else if (accion == "pastilla-" || accion == "pastilla+") {
    const float sc = ui.hud.scale() + (accion == "pastilla+" ? 0.25f : -0.25f);
    const float fija = sc < 0.5f ? 0.5f : (sc > 3.0f ? 3.0f : sc);
    ui.hud.setScale(fija);
    std::printf("[pastilla] tamano x%.2f (%s)\n", (double)fija, origen);
  } else {
    return;
  }
  ui.inputChanged = true;
  if (tag) printTuning(ui, tag);
  std::fflush(stdout);
}

/* ---- (1.98) the controller (gamepad.h) ----
   The central button opens the hub over the game or the video with its focus ring, and the controller is the hub's until it closes:
   the game gets nothing meanwhile (Gamepads::grab) and gets it back on closing, once nothing is held. Its frame generation menu
   comes out with it, at the right edge, when it has something to offer (MAKO in a game, or a video). The settings panel opened
   from it (A on the gear, or Menu) is another process that reads the controller itself: the viewer lets it go meanwhile. */
static bool settingsPanelOpen() {
  long pid = 0;
  if (FILE *f = std::fopen(ajuste::rutaPanel().c_str(), "re")) {
    if (std::fscanf(f, "%ld", &pid) != 1) pid = 0;
    std::fclose(f);
  }
  return pid > 0 && hubidentity::ownsProcess(pid);
}

/* the frame generation menu, out with the hub when it has options (MAKO, or a video's), and not under the pill's own menus */
static void padFgMenu(VkUi &ui) {
  Hud::State &st = ui.hud.state();
  const bool want = st.pad && !st.menuNormal && !st.menuRendimiento && !st.ask && !st.oemAsk && !g_ajenas.menuVkd &&
                    controllerFrameGenAvailable(ui);
  if (want == st.menuFg) return;
  st.menuFg = want;
  if (want) st.gpu.left = false, leerFg(st.fg);
  ui.inputChanged = true;
}

static void showGameGuide(VkUi &ui) {
  const auto view = ui.gameGuide.view();
#ifdef HAVE_WAYLAND_WM
  std::array<float, 3> tone{};
  ui.hud.cursorAccent(tone.data());
  ui.gameGuideLayer.show(ui.gameGuideInViewer ? pad::GameGuideView::Hidden : view, g_pantallaVisor, tone);
#else
  ui.gameGuideInViewer = true;
#endif
  ui.hud.state().padGameGuide = ui.gameGuideInViewer ? view : pad::GameGuideView::Hidden;
  ui.inputChanged = true;
}

static void resetGameGuide(VkUi &ui) {
  const auto previous = ui.gameGuide.view();
  ui.gameGuide.reset();
  if (previous == pad::GameGuideView::Hidden) return;
  if (previous == pad::GameGuideView::Expanded) {
    foldControllerGuide(ui);
    ui.padGive = true;
  }
  showGameGuide(ui);
}

static void padOpen(VkUi &ui, const char *source) {
  Hud::State &st = ui.hud.state();
  if (!st.overlayOn) {
    ui.padOpening = true;
    cambioCapa(ui, true, source);
    ui.padOpening = false;
  }
  if (st.overlayOn) ui.hud.showOverlay();  // Promote a pointer preview without taking the game cursor.
  resetGameGuide(ui);
  readControllerGuide(ui);
  st.pad = true;
  st.padPointer = false;
  st.padConfirmEast = ui.padEast;
  ui.padGive = false;
  ui.hud.padHome();
  padFgMenu(ui);
  if (ui.pads) ui.pads->grab(true);
  if (!ui.padVolume) {
    ui.padVolume = std::make_unique<VirtualInput>();
    std::string error;
    if (!ui.padVolume->open(&error)) std::fprintf(stderr, "[gamepad] could not set up volume keys: %s\n", error.c_str());
  }
  ui.inputChanged = true;
  std::printf("[mando] %s: the hub opens with the controller (%s)\n", source, ui.pads ? ui.pads->names().c_str() : "-");
  std::fflush(stdout);
}

static void padClose(VkUi &ui, const char *source) {
  Hud::State &st = ui.hud.state();
  if (st.pad) foldControllerGuide(ui);
  st.menuNormal = st.menuRendimiento = st.menuFg = false;
  st.pad = false;
  st.padPointer = false;
  ui.dragging = Hud::HitNone;
  ui.padGive = true;
  if (st.overlayOn) cambioCapa(ui, false, source);
  ui.inputChanged = true;
  std::printf("[mando] %s: the hub closes, the controller goes back to the game once nothing is held\n", source);
  std::fflush(stdout);
}

/* the settings panel, from the controller: it takes it (it reads it itself) */
static void padSettings(VkUi &ui, bool openEffects = false, bool circular = false) {
  resetGameGuide(ui);
  ui.resumePadPill = ui.hud.state().pad && !circular;
  if (ui.hud.state().pad) foldControllerGuide(ui);
  ui.padToPanel = true, ui.padPanelSeen = false;
  ui.padToPanelAt = glfwGetTime();
  ui.padGive = true;
  ui.hud.state().pad = ui.hud.state().padPointer = false;
  ui.dragging = Hud::HitNone;
  ui.hud.state().menuFg = false;
  abrirPanelDeAjustes(&ui, openEffects ? SettingsPage::Effects : circular ? SettingsPage::Launcher : SettingsPage::Hub, true);
  std::printf("[mando] the %s panel takes the controller\n", circular ? "circular launcher" : openEffects ? "effects" : "settings");
  std::fflush(stdout);
}

static bool viewerOwnsGuide(const VkUi &ui) {
  return !ui.steamGuide && (!ui.serviceGuide || ui.hud.state().pad);
}

static bool videoBackTarget(VkUi &ui, const std::string &source) {
  if (!ui.managedVideo || !ui.opts || ui.opts->desktop || ui.opts->noHud || ui.exitVideo ||
      ui.entregar || ui.entregada || source.empty() || source != ui.opts->captureUuid) return false;
#ifdef HAVE_WAYLAND_WM
  WindowInfo window;
  return monitorVentanas(ui) && ui.wm.find(source, window) && window.usable() && seguroNoJuego(ui);
#else
  return false;
#endif
}

static void requestControllerPill(VkUi &ui, const std::string &action) {
  if (action == "fps") {
    applyHit(ui, Hud::HitFpsToggle);
  } else if (action.rfind("video-back", 0) == 0) {
    // The service requests an open. Only the owning viewer closes on a local press.
    if (ui.managedVideo && ui.padOn && !ui.hud.state().pad && !ui.padGive && !ui.padToPanel &&
        ui.opts && !ui.opts->desktop && !ui.opts->captureUuid.empty() && action == "video-back:" + ui.opts->captureUuid)
      ui.videoBackSource = ui.opts->captureUuid;
  } else {
    ui.padPillAsked = true;
    ui.padFrameGenAsked = action == "framegen";
  }
}

// Called after reading the adjustment file, while the viewer still owns the release.
static void releaseClosedVideoPill(VkUi &ui) {
  if (!ui.closingVideoPill || !ui.pads || !ui.pads->idle()) return;
  ui.closingVideoPill = ui.padGive = false;
  if (!ui.depthPadGrab) ui.pads->grab(false);
}

static bool hoverOpensPill(VkUi &ui) {
  if (!ui.region.hayHogar || ui.hud.overlayVisible()) return false;
  const auto &corner = ui.region.hogar;
  const bool inside = ui.mx >= 0.0 && ui.mx >= corner[0] && ui.mx <= corner[0] + corner[2] &&
                      ui.my >= corner[1] && ui.my <= corner[1] + corner[3];
  if (!inside) ui.blockPillHover = false;
  return inside && !ui.blockPillHover;
}

static void padEvent(VkUi &ui, const pad::Event &e, double now) {
  Hud::State &st = ui.hud.state();
  /* the central button, on letting it go: the game and Steam saw the whole press that opens the hub, and none of the one that closes it.
     Not when it was a chord (another button went down meanwhile: Steam's) */
  if (e.button == pad::Effects && e.kind == pad::Event::Release && st.effectsButton) {
    padSettings(ui, true);
    return;
  }
  if (viewerOwnsGuide(ui) && ui.guideTap.step(e)) {
    padSettings(ui, false, true);
    return;
  }
  if (!st.pad) {
    if (viewerGame(ui) && !st.compactDepthCard && ui.gameGuide.step(e, now)) {
      const bool expanded = ui.gameGuide.view() == pad::GameGuideView::Expanded;
      st.padGuideCollapsed = !expanded;
      padguide::remember(controllerGuidePath(ui), !expanded);
      ui.padGive = !expanded;
      if (expanded && ui.pads) ui.pads->grab(true);
      showGameGuide(ui);
    }
    return;
  }
  if (e.button == pad::Guide) return;
  if (e.kind == pad::Event::Release) {
    if (st.padPointer && e.button == pad::A) ui.dragging = Hud::HitNone;
    return;
  }
  const bool again = e.kind == pad::Event::Repeat;
  ui.inputChanged = true;
  switch (e.button) {
    case pad::Up:
    case pad::Down:
    case pad::Left:
    case pad::Right: {
      st.padPointer = false;
      ui.dragging = Hud::HitNone;
      const int dx = e.button == pad::Left ? -1 : e.button == pad::Right ? 1 : 0, dy = e.button == pad::Up ? -1 : e.button == pad::Down ? 1 : 0;
      Hud::PadTarget t;
      /* left and right on a slider move it (up and down go on to the next control) */
      if (dx != 0 && ui.hud.padCurrent(&t) && t.slider) ui.hud.padSlide(dx);
      else ui.hud.padMove(dx, dy);
      break;
    }
    case pad::A: {
      Hud::PadTarget t;
      if (again) break;
      if (st.padPointer) {
        ui.mx = st.padPointerX * ui.hud.scale();
        ui.my = st.padPointerY * ui.hud.scale();
        t.hit = ui.hud.hit((float)ui.mx, (float)ui.my);
      } else if (!ui.hud.padCurrent(&t) || t.slider) break;
      if (t.hit == Hud::HitEngranaje || t.hit == Hud::HitEffectsEditor) {
        padSettings(ui, t.hit == Hud::HitEffectsEditor);
        break;
      }
      /* the cross: the viewer leaves, and the controller goes back to the game on closing it (once A is let go) */
      std::printf("[mando] A: hit %d\n", (int)t.hit);
      std::fflush(stdout);
      applyHit(ui, t.hit);   /* what a click there does; a click outside the frame generation menu closes it: it comes back */
      padFgMenu(ui);
      break;
    }
    case pad::B:
      if (again) break;
      if (st.menuNormal || st.menuRendimiento) {   /* back: the open menu closes and the focus goes to its button */
        st.padHit = (int)(st.menuRendimiento ? Hud::HitRendimientoMenu : Hud::HitFocoAuto), st.padItem = -1, st.padSub = 0;
        st.menuNormal = st.menuRendimiento = false;
        padFgMenu(ui);
      } else if (st.oemAsk) {
        ui.oemAnswer = 2;   /* the OEM mode's notice: its no */
      } else {
        padClose(ui, "B");
      }
      break;
    case pad::LB:
    case pad::RB: {
      if (again) break;
      const int direction = e.button == pad::RB ? 1 : -1;
      if (st.fg.video) {   /* (2.7.5) as PgUp/PgDn: x2 to x6 (x4 with MAKO FG); off, on at the multiplier kept */
        const int most = st.fg.videoModelo != 0 || !st.fg.generador ? fgpacing::kWeftMost : 4;
        const int next = st.fg.videoPuesta ? std::clamp(st.fg.videoMult + direction, 2, most) : std::clamp(st.fg.videoMult, 2, most);
        if (next != st.fg.videoMult || !st.fg.videoPuesta) aplicarFg(ui, 2, next - 1);
      } else if (st.fg.controllerMenu()) {   /* (2.7.5) and with Weft: up to x6 */
        atajoHub(ui, direction > 0 ? "fg+" : "fg-", "gamepad");
      } else {
        ui.hud.padGroup(direction);
      }
      break;
    }
    case pad::View:
      if (!again) {
        st.padGuideCollapsed = !st.padGuideCollapsed;
        padguide::remember(controllerGuidePath(ui), st.padGuideCollapsed);
      }
      break;
    case pad::Menu:
      if (!again && st.engranaje) padSettings(ui);
      break;
    default:
      break;
  }
}

static bool depthPadStep(VkUi &ui, const std::vector<pad::Event> &events, bool active, bool panel, double now) {
  auto &divider = ui.depthDivider;
  auto &pads = *ui.pads;
  const bool pill = ui.hud.state().pad;
  if (!active) {
    if (divider.cursor) {
      divider.hideCursor();
      ui.inputChanged = true;
    }
    ui.depthPadReady = false;
    ui.depthPadAt = -1.0;
    if (!ui.depthPadGrab) return false;
    // Keep the closing B away from the source. An opening panel takes precedence.
    if (!panel && !pads.idle()) return true;
    ui.depthPadGrab = false;
    if (!pill) pads.grab(false);
    pads.settle();
    return true;
  }
  if (!pill && !ui.depthPadGrab && pads.count() && !pads.takenElsewhere()) {
    ui.depthPadGrab = true;
    pads.grab(true);
  }
  if (!pads.ownsGrab() || !(pill || ui.depthPadGrab)) {
    ui.depthPadReady = false;
    ui.depthPadAt = -1.0;
    if (divider.cursor) {
      divider.hideCursor();
      ui.inputChanged = true;
    }
    return true;
  }
  if (!ui.depthPadReady) {
    ui.depthPadReady = true;
    ui.depthPadAt = now;
    pads.settle();
    return true;
  }
  const auto before = divider;
  const float width = ui.fbW / ui.hud.scale(), height = ui.fbH / ui.hud.scale();
  for (const auto &event : events) {
    if (event.button == pad::B && event.kind == pad::Event::Press) {
      ui.verProfundidad = ui.compactDepth = false;
      g_fotoMapa = false;
      divider.hideCursor();
      ui.inputChanged = true;
      return true;
    }
    if (!ui.depthPointer.active && ui.verProfundidad && event.button == pad::A && event.kind != pad::Event::Repeat)
      divider.hold(event.kind == pad::Event::Press, width);
  }
  if (ui.verProfundidad && !ui.depthPointer.active) {
    float lx = 0, ly = 0, lt = 0, rt = 0;
    pads.leftStick(&lx, &ly);
    pads.triggers(&lt, &rt);
    divider.step(lx, ly, lt, rt, (float)(now - ui.depthPadAt), width, height);
  }
  ui.depthPadAt = now;
  if (divider != before) ui.inputChanged = true;
  return true;
}

static void padStep(VkUi &ui, double now, bool capturingMonitor, bool diagnostics, bool normalControls) {
  Hud::State &st = ui.hud.state();
  if (!ui.padOn) {
    ui.videoBackSource.clear();
    ui.closingVideoPill = false;
    ui.depthPadGrab = ui.depthPadReady = false;
    ui.depthPadAt = -1.0;
    ui.depthDivider.hideCursor();
    ui.guideTap = {};
    resetGameGuide(ui);
    if (ui.pads) {
      if (st.pad) padClose(ui, "the controller mode was turned off");
      ui.pads.reset();   /* closing them lets go of the grab */
      if (ui.managedVideo) ui.padGive = false;
    }
    return;
  }
  if (!ui.pads) {
    ui.pads = std::make_unique<Gamepads>();
    ui.pads->leftStickArrows(false);
    ui.pads->confirmEast(ui.padEast);
  }
  if (now >= ui.readGamepadProfilesAt) {
    ui.gamepadProfiles = padprofiles::load();
    ui.readGamepadProfilesAt = now + 1.0;
  }
  const auto view = st.fg.video || !ui.videoBackSource.empty() || (ui.managedVideo && seguroNoJuego(ui)) ? padprofiles::Video :
                    viewerGame(ui) ? padprofiles::Game : padprofiles::Desktop;
  ui.pads->setBindings(st.pad || !ui.videoBackSource.empty() ? ui.gamepadProfiles[view] : pad::Bindings());
  if (st.padGuideBindings.input != ui.pads->bindings().input) {
    st.padGuideBindings = ui.pads->bindings();
    ui.inputChanged = true;
  }
  // poll() can acquire a previously busy device. Only the next batch is
  // known to have been read entirely under the viewer's exclusive grab.
  const bool ownedVideoPill = st.pad && ui.managedVideo && ui.pads->ownsGrab();
  std::vector<pad::Event> evs;
  ui.pads->poll(now, evs);
  const auto family = ui.pads->family(st.padFamily);
  if (family != st.padFamily) {
    st.padFamily = family;
    ui.inputChanged = true;
  }
  if (ui.closingVideoPill) return;  // Poll through release; drain the command channel before ungrabbing.
  const bool connected = ui.pads->count() > 0;
  if (!connected) evs.clear();
  if (!connected || !viewerOwnsGuide(ui)) ui.guideTap = {};
  if (!connected || !viewerGame(ui) || diagnostics || st.compactDepthCard) resetGameGuide(ui);
  if (ui.gameGuideInViewer != capturingMonitor) {
    ui.gameGuideInViewer = capturingMonitor;
    if (ui.gameGuide.view() != pad::GameGuideView::Hidden) showGameGuide(ui);
  }
  // The panel can exit after poll() has already read the tap that closed it.
  static double looked = -1.0;
  static bool panel = false;
  const bool wasPanel = panel;
  if (now - looked >= 0.25) looked = now, panel = settingsPanelOpen();
  {
    // While the circular launcher is open, the FPS box and the guide fade under its disc as it is carried over them.
    static double coverLooked = -1.0;
    if ((panel || st.launcherCover.on) && now - coverLooked >= 0.08) {
      coverLooked = now;
      padlauncher::Area area;
      Hud::State::LauncherCover cover;
      if (panel && launcherArea(&area)) cover = {true, area.x, area.y, area.radius};
      if (!(cover == st.launcherCover)) st.launcherCover = cover, ui.inputChanged = true;
      /* (3.1.2) the depth map under the wheel is left as it is (wheel_capture.h): 3.0.42 flattened a box there, but the map is remade
         every few frames from this area read every 80 ms, so over a game the flat box trailed the carried wheel by 50 to 130 ms */
      static_assert(!wheelcapture::kFlattenDepthUnderWheel, "the wheel is a layer above the picture, never part of its depth");
    }
  }
#ifdef HAVE_WAYLAND_WM
  /* (3.0.14) the wheel's pulse, once per game start, a moment after the game is in front (wheel_pulse.h): only with a controller, with the
     central button ours (not Steam's) and nothing of ours open; it goes at the first controller input, and it is not shown over the pill
     or the FPS box */
  if (!viewerGame(ui)) ui.wheelPulseArmed = -1.0, ui.wheelPulseDone = false;
  else if (ui.wheelPulseArmed < 0.0) ui.wheelPulseArmed = now;
  if (ui.wheelPulse.playing() && (!evs.empty() || st.pad || panel || !viewerGame(ui))) ui.wheelPulse.stop();
  if (!ui.wheelPulseDone && connected && viewerGame(ui) && !ui.steamGuide && !st.pad && !panel && !diagnostics && !st.compactDepthCard &&
      now - ui.wheelPulseArmed >= wheelpulse::kDelay) {
    ui.wheelPulseDone = true;
    if (wheelpulse::due()) {
      std::string key = pantallas::keyOf(g_pantallaVisor);
      if (key.empty()) key = g_pantallaVisor.empty() ? "default" : g_pantallaVisor;
      padlauncher::Position where;
      launcherPosition(key, &where);
      const float k = std::max(0.25f, ui.hud.scale()), W = (float)ui.hud.canvasW(), H = (float)ui.hud.canvasH();
      const wheelpulse::Box box = wheelpulse::pulseBox(wheelpulse::launcherBox(where.x, where.y, W / k, H / k));
      float px = 0, py = 0, pw = 0, ph = 0, fx = 0, fy = 0, fw = 0, fh = 0;
      const bool pill = ui.hud.pillBounds(&px, &py, &pw, &ph), fps = ui.hud.fpsBoxBounds(&fx, &fy, &fw, &fh);
      const float bx = box.x * k, by = box.y * k, bd = box.d * k;
      if (box.d > 0.0f && !(pill && wheelpulse::overlaps(bx, by, bd, bd, px, py, pw, ph)) && !(fps && wheelpulse::overlaps(bx, by, bd, bd, fx, fy, fw, fh))) {
        std::array<float, 3> tone{};
        ui.hud.cursorAccent(tone.data());
        ui.wheelPulse.play(g_pantallaVisor, tone, where.x, where.y);
        if (!entornoOdyssey("ODYSSEYVK_WHEEL_PULSE")) wheelpulse::setShown(wheelpulse::shown() + 1);
        std::printf("[mando] the wheel's pulse at %.2f,%.2f on %s (game start %d of %d)\n", (double)where.x, (double)where.y, key.c_str(),
                    wheelpulse::shown(), wheelpulse::kTimes);
      } else {
        std::printf("[mando] the wheel's pulse would cover the pill or the FPS box: not shown\n");
      }
      std::fflush(stdout);
    }
  }
#endif
  if (panel && ui.padToPanel) ui.padPanelSeen = true;
  const bool starting = ui.padToPanel && !ui.padPanelSeen && now - ui.padToPanelAt < 3.0;
  const std::string backSource = std::exchange(ui.videoBackSource, {});
  const bool openVideo = !backSource.empty() && connected && !panel && !ui.padToPanel && !diagnostics &&
                         !st.pad && !ui.padGive && videoBackTarget(ui, backSource);
  if ((ui.padPillAsked && !panel) || openVideo) {
    ui.padPillAsked = ui.padToPanel = ui.padPanelSeen = false;
    ui.resumePadPill = false;
    ui.guideTap = {};
    evs.clear();
    ui.pads->settle();
    if (openVideo) {
      st.fg.video = true;
      st.menuNormal = st.menuRendimiento = false;
    }
    padOpen(ui, openVideo ? "video Back" : "circular launcher");
    if (openVideo) {
      ui.videoGuidePreference = st.padGuideCollapsed;
      st.padGuideCollapsed = st.menuFg || *ui.videoGuidePreference;
    }
    if (ui.padFrameGenAsked || openVideo) {
      ui.padFrameGenAsked = false;
      ui.padFocusFrameGen = st.menuFg;
    }
  } else if (panel || starting) {
    ui.guideTap = {};
    resetGameGuide(ui);
    if (st.pad) {   /* a panel opened by the mouse: it answers the central button itself */
      foldControllerGuide(ui);
      st.pad = st.padPointer = false;
      ui.padGive = true;
    }
    evs.clear();
  } else if (ui.padToPanel || wasPanel) {
    ui.padToPanel = ui.padPanelSeen = false;
    ui.guideTap = {};
    evs.clear();
    ui.pads->settle();
    if (ui.resumePadPill && st.overlayOn) {
      readControllerGuide(ui);
      st.pad = true;
      st.padConfirmEast = ui.padEast;
      ui.padGive = false;
      ui.pads->grab(true);
      padFgMenu(ui);
      std::printf("[mando] back from the settings panel: the hub has the controller again\n");
      std::fflush(stdout);
    }
    ui.resumePadPill = false;
    ui.inputChanged = true;
  }
  if (ui.padGive && ui.pads->idle()) {
    ui.padGive = false;
    if (!ui.depthPadGrab) ui.pads->grab(false);
  }
  if (st.pad && ui.managedVideo && seguroNoJuego(ui)) {
    if (!ownedVideoPill || !ui.pads->ownsGrab()) {
      if (ui.pads->ownsGrab()) ui.pads->settle();
      return;
    }
    if (ui.pads->bindings().input != ui.gamepadProfiles[padprofiles::Video].input) return;
    for (const auto &event : evs) {
      if (event.kind != pad::Event::Press || (event.button != pad::View && event.button != pad::B)) continue;
      ui.guideTap = {};
      ui.padFocusFrameGen = false;
      ui.closingVideoPill = ui.blockPillHover = true;
      ui.edge.armed = false;
      padClose(ui, event.button == pad::View ? "video Back" : "B");
      return;
    }
  }
  if (depthPadStep(ui, evs, diagnostics && !panel && !starting && !ui.padGive, panel || starting, now)) return;
  if (!normalControls) return;
  float lt = 0.0f, rt = 0.0f;
  if (st.pad && !panel && !starting) ui.pads->triggers(&lt, &rt);
  const int volume = rt >= 0.75f && rt > lt + 0.08f ? 1 : lt >= 0.75f && lt > rt + 0.08f ? -1 : 0;
  if (volume && ui.padVolume && (volume != ui.padVolumeDirection || now >= ui.padVolumeNext)) {
    ui.padVolume->tap(volume > 0 ? KEY_VOLUMEUP : KEY_VOLUMEDOWN);
    ui.padVolumeNext = now + (volume != ui.padVolumeDirection ? 0.38 : 0.16);
  }
  ui.padVolumeDirection = volume;
  const double dt = ui.padPointerAt >= 0.0 ? std::min(0.05, now - ui.padPointerAt) : 0.0;
  ui.padPointerAt = now;
  if (st.pad && dt > 0.0) {
    float x = 0.0f, y = 0.0f;
    ui.pads->leftStick(&x, &y);
    const float tilt = std::hypot(x, y);
    if (tilt > 0.18f) {
      const float scale = ui.hud.scale();
      if (!st.padPointer) {
        Hud::PadTarget item;
        const bool focused = ui.hud.padCurrent(&item);
        st.padPointerX = focused ? item.x + item.w * 0.5f : ui.fbW * 0.5f / scale;
        st.padPointerY = focused ? item.y + item.h * 0.5f : ui.fbH * 0.5f / scale;
        st.padPointer = true;
      }
      const float travel = (std::min(tilt, 1.0f) - 0.18f) / 0.82f;
      const float distance = (float)dt * (60.0f + 1300.0f * travel * travel) / tilt;
      st.padPointerX = std::clamp(st.padPointerX + x * distance, 0.0f, ui.fbW / scale);
      st.padPointerY = std::clamp(st.padPointerY + y * distance, 0.0f, ui.fbH / scale);
      ui.mx = st.padPointerX * scale;
      ui.my = st.padPointerY * scale;
      ui.hud.setMouse((float)ui.mx, (float)ui.my);
      if (ui.dragging != Hud::HitNone) ui.hud.dragTo(ui.dragging, (float)ui.mx, (float)ui.my);
      ui.inputChanged = true;
    }
  }
  for (const pad::Event &e : evs) {
    padEvent(ui, e, now);
    if (ui.padToPanel) break;
  }
}

/* reads serve.conf's shortcuts (v1.09): the local key's map and the pill's line */
static void cargaAtajos(VkUi &ui) {
  ui.atajosPuestos.clear();
  for (const auto &par : atajos::combos())
    if (!par.second.empty()) ui.atajosPuestos[par.second] = par.first;   /* (v1.80) */
  ui.hud.state().teclas = atajos::renglonPastilla(ui.hud.state().legado);
  ui.hud.state().teclasRendimiento = atajos::renglonPastilla(ui.hud.state().legado, true);
  {   /* (v1.39) for the FPS box; without the global shortcuts the key does not arrive from the game */
    const auto keys = atajos::combos();
    const auto it = keys.find("raton");
    const char *off = entornoOdyssey("ODYSSEYVK_ATAJOS");
    ui.hud.state().mouseKey = (off && off[0] == '0') || it == keys.end() ? std::string() : it->second;
    ui.inputChanged = true;
  }
}

/* GLFW's key written like the shortcuts ("Ctrl+Shift+K"); empty if it is not one of the valid ones */
static std::string comboDeGlfw(int key, int mods) {
  std::string t;
  if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) t = std::string(1, (char)('A' + key - GLFW_KEY_A));
  else if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9) t = std::string(1, (char)('0' + key - GLFW_KEY_0));
  else if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F24) t = "F" + std::to_string(key - GLFW_KEY_F1 + 1);   /* F13..F24 since 1.12 */
  else if (key == GLFW_KEY_LEFT) t = "Left";
  else if (key == GLFW_KEY_RIGHT) t = "Right";
  else if (key == GLFW_KEY_UP) t = "Up";
  else if (key == GLFW_KEY_DOWN) t = "Down";
  else if (key == GLFW_KEY_PAGE_UP) t = "PgUp";
  else if (key == GLFW_KEY_PAGE_DOWN) t = "PgDown";
  else if (key == GLFW_KEY_HOME) t = "Home";
  else if (key == GLFW_KEY_END) t = "End";
  else if (key == GLFW_KEY_INSERT) t = "Insert";
  else if (key == GLFW_KEY_DELETE) t = "Delete";
  else if (key == GLFW_KEY_SPACE) t = "Space";
  else if (key == GLFW_KEY_PAUSE) t = "Pause";          /* v1.12: the PB one and company */
  else if (key == GLFW_KEY_PRINT_SCREEN) t = "Print";
  else if (key == GLFW_KEY_SCROLL_LOCK) t = "ScrollLock";
  else if (key == GLFW_KEY_MENU) t = "Menu";
  else if (key >= 0x21 && key <= 0x7e) t = std::string(1, (char)key);   /* the signs: their US position */
  else return "";
  std::string c;
  if (mods & GLFW_MOD_CONTROL) c += "Ctrl+";
  if (mods & GLFW_MOD_ALT) c += "Alt+";
  if (mods & GLFW_MOD_SHIFT) c += "Shift+";
  if (mods & GLFW_MOD_SUPER) c += "Meta+";
  return c + t;
}

/* Closes the settings panel (`spatialhub settings`) if it is open: its process leaves its number in a file. Esc and the
   viewer's exit call it, so that the panel is not left alone on screen. */
static void cerrarPanelDeAjustes() {
  FILE *f = std::fopen(ajuste::rutaPanel().c_str(), "re");
  if (!f) return;
  long pid = 0;
  if (std::fscanf(f, "%ld", &pid) != 1) pid = 0;
  std::fclose(f);
  if (hubidentity::ownsProcess(pid)) ::kill((pid_t)pid, SIGTERM);
}

static void sacarDePantallaCompleta(const std::string &uuid) {
#ifdef HAVE_WAYLAND_WM
  WindowMonitor wm;
  std::string err;
  if (!wm.open(&err)) return;
  wm.settle();
  if (wm.setState(uuid, WindowInfo::Fullscreen, false, &err)) {
    wm.flush();
    wm.waitAndDispatch(60);
    std::printf("[tecla] ESC: el video sale tambien de pantalla completa\n");
  } else {
    std::printf("[tecla] ESC: no se pudo sacar al video de pantalla completa: %s\n", err.c_str());
  }
  std::fflush(stdout);
#else
  (void)uuid;
#endif
}

void onKeyVK(GLFWwindow *win, int key, int, int action, int mods) {
  if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
  VkUi *ui = (VkUi *)glfwGetWindowUserPointer(win);
  if (!ui) return;
  ui->inputChanged = true;
  if (key == GLFW_KEY_ESCAPE) {
    if (ui->exitVideo) return;
    cerrarPanelDeAjustes();   /* Esc leaves everything: the settings panel too if it is open */
    /* (v1.18) over a game, Esc is the game's (Rodolfo: «escape cierra el overlay, solo quiero que se cierre con escape si
       escape cierra el juego»). It only reaches the viewer if it kept the keyboard (a click on the pill or the box): the
       menus are closed, the keyboard goes back to the game and the 3D goes on; it only ends when the game's window
       closes */
    if (viewerGame(*ui)) {
      Hud::State &st = ui->hud.state();
      st.menuFg = st.menuNormal = st.menuRendimiento = false;
      if (st.oemAsk) ui->oemAnswer = 2;   /* (v1.48) the OEM mode's notice: its no */
      devolverCursor(*ui, "Esc");
      std::printf("[tecla] ESC sobre un juego: el 3D sigue y el teclado vuelve al juego\n");
      std::fflush(stdout);
      return;
    }
    /* ESC takes the video out of full screen too (v0.77, Rodolfo asked for it): before, with the keyboard in the viewer, it
       only closed the 3D and the video was still full screen. */
    if (ui->opts && !ui->opts->captureUuid.empty()) sacarDePantallaCompleta(ui->opts->captureUuid);
    if (ui->opts && ui->opts->desktopReturn && !ui->opts->desktop) {
      ui->exitVideo = true;
      return;
    }
    ui->quit = true;
    glfwSetWindowShouldClose(win, GLFW_TRUE);
    return;
  }
  /* Tab: handing the screen over. We are a full-screen window on top of everything, so the only way to use the mouse on the
     browser is for us to leave: we minimise ourselves and turn the panel's 3D off. On looking at this window again
     (Meta+Alt+Tab or the task bar) the loop sets the 3D again. ESC is still the definitive way out. */
  if (key == GLFW_KEY_TAB) {
    if (!ui->entregada && !ui->entregar) ui->entregar = true;
    return;
  }
  /* (v1.12) also a single key if it was given to a shortcut in the panel: it rules over the viewer's (P, C, PB...), which
     is only valid if it belongs to no shortcut. It goes before PB's: if Pause was given to a shortcut, the shortcut
     rules */
  {
    const auto it = ui->atajosPuestos.find(comboDeGlfw(key, mods));
    if (it != ui->atajosPuestos.end()) {
      atajoHub(*ui, it->second, "tecla");
      return;
    }
  }
  /* PB (Pause / Break): the pill always in sight. If it is hidden it comes back, and if the window manager minimised us we
     bring ourselves back. When the video has the focus this key does not reach us: there the hub answers it with `ctl
     aparece`, which can be tied to the same key as a global shortcut of the desktop. */
  if (key == GLFW_KEY_PAUSE) {
    const bool estabaCiega = !ui->hud.overlayVisible();
    ui->hud.showOverlay();
    if (glfwGetWindowAttrib(win, GLFW_ICONIFIED)) glfwRestoreWindow(win);
    glfwFocusWindow(win);
    ui->inputChanged = true;
    std::printf("[tecla] PB: %s\n", estabaCiega ? "la pastilla vuelve a la vista"
                                                : "la pastilla ya estaba a la vista, ventana al frente");
    std::fflush(stdout);
    return;
  }
  /* official hub shortcuts: Ctrl+Shift+1 3D · 3/4 depth · 5/6 relief and 7/8, which are ours: shrinking or enlarging the
     pill. Hiding or showing the pill is Ctrl+Shift+F1; Ctrl+Shift+2 was the key of the button that is gone and is still
     valid out of habit. Neither of them clashes with the desktop: what KWin has assigned is Ctrl+F1 (changing desktops) and
     Meta+F1, not Ctrl+Shift+F1. The browser does not ask for F1 with Ctrl+Shift either. */
  if ((mods & GLFW_MOD_CONTROL) && (mods & GLFW_MOD_SHIFT)) return;   /* Ctrl+Shift without a shortcut: nothing */
  /* P or the play key: pausing and resuming the browser's video without removing the layer. It is needed because the viewer
     keeps the screen's keyboard and mouse. */
  if (key == GLFW_KEY_P || key == GLFW_KEY_SPACE) {
    if (!ui->media || !ui->media->playerFound()) {
      std::printf("[video] no hay ningun reproductor MPRIS en sesion: el navegador tendra que"
                  " pausarse a mano, o pulsar Tab para quedarse con el raton y el navegador)\n");
      return;
    }
    std::string antes, despues, e;
    ui->media->status(&antes);
    if (!ui->media->playPause(&e)) {
      std::printf("[video] el reproductor no acepto la pausa: %s\n", e.c_str());
      return;
    }
    ui->media->status(&despues);
    const bool pausado = despues.empty() ? (antes != "Paused") : (despues == "Paused" || despues == "Stopped");
    ui->mediaPausaManual = pausado;
    ui->estadoVideo = pausado ? " · video en pausa" : " · video en marcha";
    ui->extraHasta = glfwGetTime() + 8.0;
    std::printf("[video] %s (%s) · otra vez P para %s\n", pausado ? "pausado" : "en marcha",
                ui->media->playerName().c_str(), pausado ? "reanudar" : "pausar");
    std::fflush(stdout);
    return;
  }
  /* M: changing the video's format without leaving the session. It is the key that saves the day when "side by side" was
     chosen over a video that does not really have two images: each eye ends up seeing half the screen enlarged twofold,
     that is, a huge image cropped by the edges. The cycle's three states are side by side, top and bottom, and flat 2D (the
     video as it is). */
  if (key == GLFW_KEY_C) {
    if (ui->hud.state().legado) {
      std::printf("[legado] en modo de legado no se sacan dos vistas de una: no hay conversor que"
                  " encender ni apagar\n");
      std::fflush(stdout);
      return;
    }
    ui->modoTocado = true;
    ui->convToggle = true;   /* the viewer's loop turns the converter on or off */
    return;
  }
  /* R: the signs and subtitles rest (or not) on the screen's plane. It is to compare on the panel without rebuilding: with
     the support on, the text stays still when the head moves. */
  if (key == GLFW_KEY_R) {
    ui->textoToggle = true;
    return;
  }
  if (key == GLFW_KEY_M) {
    ui->modoTocado = true;
    Hud::State &st = ui->hud.state();
    if (!st.weaveOn) {
      st.weaveOn = true;
      ui->tune.topBottom = false;
      ui->fmtInfo = " · lado a lado";
      std::printf("[formato] lado a lado (dos imagenes una al lado de otra)\n");
    } else if (!ui->tune.topBottom) {
      ui->tune.topBottom = true;
      ui->fmtInfo = " · arriba y abajo";
      std::printf("[formato] arriba y abajo (dos imagenes una sobre otra)\n");
    } else {
      st.weaveOn = false;
      std::printf("[formato] 2D plano: el video se ve tal cual, sin relieve\n");
    }
    std::fflush(stdout);
    printTuning(*ui, "formato");
    return;
  }
  /* 1 and 2 without modifiers: changing the converter's depth network. 1 is Samsung's (mde_large.onnx, the one its program
     uses) and 2 ours (Depth Anything). It can be done live: the loop changes the network when the estimation's thread is
     free. In legacy mode there is no network to choose: there the video already arrives with its two views. */
  if (key == GLFW_KEY_1 || key == GLFW_KEY_2) {
    if (ui->hud.state().legado) {
      std::printf("[legado] en modo de legado no hay red de profundidad que cambiar\n");
      std::fflush(stdout);
      return;
    }
    ui->redPedida = key == GLFW_KEY_1 ? 1 : 2;
    return;
  }
  /* The T key was removed (v0.54): turning the tracking off is not offered. If the camera is open, what it measures rules;
     if it is not found, the lattice stays in the factory pose and the pill says so. */
  const char *tag = nullptr;
  if (ui->hud.state().legado) {
    /* the lattice's fine keys (phase, pitch, crosstalk, conv, samples...) do not go in legacy mode: there the lattice works
       with the factory numbers. It is announced only once per session. */
    static bool avisado = false;
    if (tuningKey(ui->tune, key, &tag, mods) && tag && !avisado) {
      avisado = true;
      std::printf("[legado] la tecla de `%s` no se usa en modo de legado: ahi la trama lleva los numeros"
                  " de fabrica (se apaga el modo en la ventana de ajustes, pestana General)\n", tag);
      std::fflush(stdout);
    }
    return;
  }
  if (tuningKey(ui->tune, key, &tag, mods)) {
    if (key == GLFW_KEY_0 || key == GLFW_KEY_9) ui->convBase = ui->tune.conv; /* the key wins over the slider */
    if (tag) printTuning(*ui, tag);
  }
}

/* How far to separate the left view from the right one according to the "3D Salida" slider. The new travel is the Samsung
   program's budget, measured from its config: +12.67 px per eye outwards and 9.98 px inwards (fraction of the width), that
   is ~22.6 px of separation between the eyes with the slider at 50 and 3840 px of width. The old travel reached ~65 px, 2.9
   times more; ODYSSEYVK_RELIEVE=2.9 brings it back. */
[[maybe_unused]] bool topesPorOjoActivos() {
  const char *e = entornoOdyssey("ODYSSEYVK_TOPE");
  return !e || e[0] != '0';
}

[[maybe_unused]] float gananciaRelieve(int popout) {
  static const float escala = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_RELIEVE");
    return e ? (float)std::atof(e) : 1.0f;
  }();
  return (0.00104f + (float)popout / 100.0f * 0.00972f) * escala;
}

/* GLFW gives the mouse's position in the window's logical points, but the interface is drawn on the canvas of the panel's
   real pixels. With the panel in normal mode (scale 1.5) they are different measures: without this step the clicks fall
   above what is seen. */
void pointerScale(GLFWwindow *win, const VkUi *ui, float &kx, float &ky) {
  int lw = 0, lh = 0;
  glfwGetWindowSize(win, &lw, &lh);
  kx = lw > 0 && ui->fbW > 0 ? (float)ui->fbW / (float)lw : 1.0f;
  ky = lh > 0 && ui->fbH > 0 ? (float)ui->fbH / (float)lh : 1.0f;
}

#ifdef HAVE_WAYLAND_WM
/* the compositor is needed to create the region. GLFW is already connected to the compositor, so we ask that same
   connection for the manager; the registry is released at once and the manager stays valid. */
void alRegistrar(void *dat, struct wl_registry *reg, uint32_t id, const char *iface, uint32_t ver) {
  RegionEntrada *re = (RegionEntrada *)dat;
  if (!re->comp && !std::strcmp(iface, "wl_compositor"))
    re->comp = (struct wl_compositor *)wl_registry_bind(reg, id, &wl_compositor_interface, ver > 1u ? 1u : ver);
#ifdef HAVE_PLASMA_SHELL
  if (!re->shell && !std::strcmp(iface, "org_kde_plasma_shell"))
    re->shell = (struct org_kde_plasma_shell *)wl_registry_bind(reg, id, &org_kde_plasma_shell_interface, std::min({ver, 5u, (uint32_t)org_kde_plasma_shell_interface.version}));
#endif
}
void alQuitarRegistro(void *, struct wl_registry *, uint32_t) {}
const struct wl_registry_listener oyenteDelRegistro = {alRegistrar, alQuitarRegistro};
#endif

/* (2.0) Full 3D mode's window goes where the on screen displays go: above the panels, the notifications and what is at full screen with the focus
   (a video's player), and it never takes the keyboard. MEASURED on 1 Dec in a separate KWin 6.8: as a window that is always on top, a full screen
   one with the focus covered it. `x`, `y`: where the screen starts, in the desktop's points. False: the compositor does not offer it */
bool placeOverDesktop(RegionEntrada *re, int x, int y) {
#if defined(HAVE_WAYLAND_WM) && defined(HAVE_PLASMA_SHELL)
  if (!re->shell || !re->surf) return false;
  re->place = org_kde_plasma_shell_get_surface(re->shell, re->surf);
  if (!re->place) return false;
  org_kde_plasma_surface_set_role(re->place, ORG_KDE_PLASMA_SURFACE_ROLE_ONSCREENDISPLAY);
  org_kde_plasma_surface_set_position(re->place, x, y);
  if (org_kde_plasma_surface_get_version(re->place) >= 2) org_kde_plasma_surface_set_skip_taskbar(re->place, 1);
  if (org_kde_plasma_surface_get_version(re->place) >= 5) org_kde_plasma_surface_set_skip_switcher(re->place, 1);
  return true;
#else
  (void)re, (void)x, (void)y;
  return false;
#endif
}

/* (2.0) back to where the screen starts, when KWin moved it (desk3d::Session::misplaced). The same place again is not heard: KWin moves the
   window only when the place it is told changes. So it goes one point off and back, in the same breath */
bool placeAgain(RegionEntrada *re, int x, int y) {
#if defined(HAVE_WAYLAND_WM) && defined(HAVE_PLASMA_SHELL)
  if (!re->place) return false;
  org_kde_plasma_surface_set_position(re->place, x, y + 1);
  org_kde_plasma_surface_set_position(re->place, x, y);
  if (struct wl_display *dpy = glfwGetWaylandDisplay()) wl_display_flush(dpy);
  return true;
#else
  (void)re, (void)x, (void)y;
  return false;
#endif
}

void abrirRegionEntrada(GLFWwindow *win, RegionEntrada *re) {
#ifdef HAVE_WAYLAND_WM
#ifdef GLFW_PLATFORM_WAYLAND
  if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) return;  /* viewer on X11: there are no regions there */
#else
  /* (2.0) GLFW 3.3 (Ubuntu 24.04, Mint 22, Pop!_OS) has no glfwGetPlatform: its Wayland build is the one with a Wayland display */
  if (!glfwGetWaylandDisplay()) return;
#endif
  re->surf = glfwGetWaylandWindow(win);
  struct wl_display *dpy = glfwGetWaylandDisplay();
  if (!re->surf || !dpy) return;
  struct wl_registry *reg = wl_display_get_registry(dpy);
  if (!reg) return;
  wl_registry_add_listener(reg, &oyenteDelRegistro, re);
  wl_display_roundtrip(dpy);
  wl_registry_destroy(reg);
  re->activo = re->comp != nullptr;
  if (!re->activo)
    std::fprintf(stderr, "[raton] el compositor no dio wl_compositor: el visor seguira tragando los clics\n");
#else
  (void)win;
  (void)re;
#endif
}

/* the box is in pixels of the canvas; the input region is measured in the window's logical space (the one the desktop and
   the mouse see), which is the canvas divided by the scale */
void cajaEnLogico(float kx, float ky, float px, float py, float pw, float ph, int out[4]) {
  out[0] = (int)std::floor(px / kx);
  out[1] = (int)std::floor(py / ky);
  out[2] = (int)std::ceil(pw / kx);
  out[3] = (int)std::ceil(ph / ky);
}

void aplicarRegionEntrada(GLFWwindow *win, RegionEntrada *re, VkUi *ui, bool dejarPasar) {
#ifdef HAVE_WAYLAND_WM
  if (!re->activo) return;
  /* while dragging a slider we need to keep the whole mouse, otherwise the pointer leaves the box halfway through the drag
     and the slider stays put */
  const bool desktop = ui->opts && ui->opts->desktop;   /* (2.0) Full 3D mode: nothing of it can be clicked, all the mouse goes through */
  const bool pleno = ui->depthPointer.active || (!desktop && (!dejarPasar || ui->dragging != Hud::HitNone));
  float kx = 1.0f, ky = 1.0f;
  pointerScale(win, ui, kx, ky);
  int cajas[8][4];
  int rotatedPill = -1, rotatedMenu = -1;
  int n = 0;
  const Hud::State &st = ui->hud.state();
  float px = 0.0f, py = 0.0f, pw = 0.0f, ph = 0.0f;
  if (!pleno && ui->hud.pillBounds(&px, &py, &pw, &ph)) {
    if (ui->hud.layout[hudlayout::Controls].degrees % 90) rotatedPill = n;
    cajaEnLogico(kx, ky, px, py, pw, ph, cajas[n]);
    n++;
  }
  if (!pleno && st.ask && n < 2 && ui->hud.askBounds(&px, &py, &pw, &ph)) {
    cajaEnLogico(kx, ky, px, py, pw, ph, cajas[n]);
    n++;
  }
  re->hayHogar = false;
  /* With the pill hidden (Ctrl+Shift+2) there was no box left in the region: without a region not one movement of the
     pointer arrives, and whoever hid it from the video (which has the focus) no longer had a way to bring it back. We leave
     the right tip of its usual place clickable: the pointer that enters there brings it back, and the click also gives the
     keyboard back to the viewer. */
  if (!pleno && !desktop && n == 0 && ui->hud.huecoDeLaPastilla(&px, &py, &pw, &ph)) {
    re->hogar[0] = px;
    re->hogar[1] = py;
    re->hogar[2] = pw;
    re->hogar[3] = ph;
    re->hayHogar = true;
    cajaEnLogico(kx, ky, px, py, pw, ph, cajas[n]);
    n++;
  }
  /* (v1.45) with the mouse taken for the corner (mouseForHub), the window hears everything and has no box, but the corner is
     still the door: the pill comes out on entering it */
  if (pleno && ui->mouseForHub && !ui->hud.overlayVisible() && ui->hud.huecoDeLaPastilla(&px, &py, &pw, &ph)) {
    re->hogar[0] = px, re->hogar[1] = py, re->hogar[2] = pw, re->hogar[3] = ph;
    re->hayHogar = true;
  }
  if (!pleno && n < 4 && ui->hud.oemAskBounds(&px, &py, &pw, &ph)) {   /* (v1.48) the OEM mode's notice */
    cajaEnLogico(kx, ky, px, py, pw, ph, cajas[n]);
    n++;
  }
  /* (v1.18) after the hidden pill's corner (which only goes without other boxes): the frame generation menu and (v1.69) the strip of
     the right edge that brings it out. One point more to the right: the box is rounded and the mouse stops at the very edge. The FPS
     box is no longer here: the clicks go through it */
  if (desktop) n = 0;
  if (desktop && ui->hud.poseCaptureBounds(&px, &py, &pw, &ph)) {
    cajaEnLogico(kx, ky, px, py, pw, ph, cajas[n]);
    ++n;
  }
  if (!pleno && !desktop && n < 5 && ui->hud.menuFgBounds(&px, &py, &pw, &ph)) {
    if (ui->hud.layout[st.gpu.left ? hudlayout::Gpu : hudlayout::Frames].degrees % 90) rotatedMenu = n;
    cajaEnLogico(kx, ky, px, py, pw + kx, ph, cajas[n]);
    n++;
  }
  const int withoutStrip = n;
  if (!pleno && !desktop && n < 6 && ui->hud.fgStripBounds(&px, &py, &pw, &ph)) {
    cajaEnLogico(kx, ky, px, py, pw + kx, ph, cajas[n]);
    n++;
  }
  if (!pleno && !desktop && n < 7 && ui->hud.fgStripBounds(&px, &py, &pw, &ph, true)) {
    cajaEnLogico(kx, ky, px, py, pw + kx, ph, cajas[n++]);
  }
  if (!pleno && st.depthDiagnostic) {
    const float radius = depthdiag::kGrabRadius * ui->hud.scale();
    cajaEnLogico(kx, ky, ui->depthDivider.position * ui->fbW - radius, 0, 2 * radius, ui->fbH, cajas[n++]);
  }
  std::string firma;
  char pedazo[48];
  if (pleno) firma = "la ventana entera";
  for (int i = 0; i < n; i++) {
    std::snprintf(pedazo, sizeof pedazo, " %d,%d %dx%d", cajas[i][0], cajas[i][1], cajas[i][2], cajas[i][3]);
    firma += pedazo;
  }
  if (!desktop && rotatedPill >= 0) firma += " P" + std::to_string(ui->hud.layout[hudlayout::Controls].degrees);
  if (!desktop && rotatedMenu >= 0) firma += " M" + std::to_string(ui->hud.layout[st.gpu.left ? hudlayout::Gpu : hudlayout::Frames].degrees);
  if (firma == re->firma) return;  /* without a change of size the compositor is not talked to each frame */
  if (pleno) {
    wl_surface_set_input_region(re->surf, nullptr);  /* a region without borders: the window hears everything */
  } else {
    struct wl_region *r = wl_compositor_create_region(re->comp);
    if (!r) return;
    for (int i = 0; i < n; i++) {
      if (!desktop && (i == rotatedPill || i == rotatedMenu)) {
        ui->hud.rotatedInput(i == rotatedMenu,kx,ky,[&](int x,int y,int w,int h) { wl_region_add(r,x,y,w,h); });
      } else wl_region_add(r, cajas[i][0], cajas[i][1], cajas[i][2], cajas[i][3]);
    }
    wl_surface_set_input_region(re->surf, r);  /* empty box = nothing is clicked here: everything goes through */
    wl_region_destroy(r);
  }
  wl_surface_commit(re->surf);  /* the region is applied with the surface's next commit */
  re->firma = firma;
  std::printf("[raton] %s · region de entrada:%s\n",
              pleno ? (dejarPasar ? "arrastrando: el raton se queda en el visor"
                                  : ui->robando ? "la pastilla le quito el cursor al juego: el raton entero es del visor"
                                  : ui->oyeClicFuera ? "la pastilla esta a la vista: un clic fuera de ella la oculta"
                                                : "el visor se queda todos los clics (--no-mouse-passthrough)")
                    : (re->hayHogar ? (n > withoutStrip ? "controls hidden, only the configured reveal strips are active"
                                                        : "controls hidden, only the control bar reveal strip is active")
                                    : (n ? "el raton atraviesa el visor fuera de la pastilla"
                                         : "sin pastilla ni aviso: el raton pasa entero")),
              firma.empty() ? " ninguna" : (" " + firma).c_str());
  if (!re->avisoImpreso) {
    re->avisoImpreso = true;
    std::printf("          el teclado se queda con la ventana activa: clic en el video y manda el video, clic\n"
                "          en la pastilla y el mando vuelve al visor\n");
  }
  std::fflush(stdout);
#else
  (void)win;
  (void)re;
  (void)ui;
  (void)dejarPasar;
#endif
}

void onCursorVK(GLFWwindow *win, double x, double y) {
  VkUi *ui = (VkUi *)glfwGetWindowUserPointer(win);
  if (!ui) return;
  float kx = 1.0f, ky = 1.0f;
  pointerScale(win, ui, kx, ky);
  x *= kx;
  y *= ky;
  bool dentro = x >= 0 && y >= 0 && x < (double)ui->fbW && y < (double)ui->fbH;
  if (std::getenv("ODYSSEY_CONV")) {
    static double ultimo = 0.0;
    double t = glfwGetTime();
    if (t - ultimo > 0.2) {
      ultimo = t;
      std::printf("[tarjeta] puntero %.0f,%.0f\n", x, y);
      std::fflush(stdout);
    }
  }
  (void)dentro;
  ui->mx = x;
  ui->my = y;
  ui->inputChanged = true;
  ui->hud.setMouse((float)x, (float)y);
  if (ui->verProfundidad && ui->depthPointer.active) {
    const float scale = ui->hud.scale();
    ui->depthPointer.move(ui->depthDivider, (float)x / scale, ui->fbW / scale);
    return;
  }
  if (ui->dragging != Hud::HitNone) ui->hud.dragTo(ui->dragging, (float)x, (float)y);
}

void onEnterVK(GLFWwindow *win, int entered) {
  VkUi *ui = (VkUi *)glfwGetWindowUserPointer(win);
  if (!ui) return;
  /* (v1.69) the leave of this window may be read after the veil's enter, which comes through another connection: the mouse is on the veil */
#ifdef HAVE_WAYLAND_WM
  if (!entered && ui->robando && ui->conVelo && ui->velo && ui->velo->ratonEnVelo()) return;
  /* (v1.69) GLFW (3.5) says where the mouse enters, except if it is the very point where it last was: thrown twice against the right
     edge at the same height, nothing said it was there */
  if (entered && ui->mx < 0.0 && !(ui->robando && ui->conVelo)) {
    int major = 0, minor = 0, rev = 0;
    glfwGetVersion(&major, &minor, &rev);
    double x = -1.0, y = -1.0;
    glfwGetCursorPos(win, &x, &y);
    if ((major > 3 || minor >= 5) && x >= 0.0 && y >= 0.0) onCursorVK(win, x, y);
  }
#endif
  /* with the input region the pointer "leaves" the window as soon as it goes off the pill: if we do not clear the position,
     the button stays highlighted even though the mouse is handling the video */
  if (!entered && ui->dragging == Hud::HitNone) {
    ui->mx = ui->my = -1.0;
    ui->hud.setMouse(-1.0f, -1.0f);
    ui->inputChanged = true;
  }
  if (!std::getenv("ODYSSEY_CONV")) return;
  std::printf("[tarjeta] el puntero %s la ventana (ahora %.0f,%.0f)\n", entered ? "entra en" : "sale de",
              ui ? ui->mx : -1.0, ui ? ui->my : -1.0);
  std::fflush(stdout);
}

void onButtonVK(GLFWwindow *win, int button, int action, int) {
  VkUi *ui = (VkUi *)glfwGetWindowUserPointer(win);
  if (ui && button == GLFW_MOUSE_BUTTON_RIGHT) {
    if (action != GLFW_PRESS) return;
    const Hud::Hit h = ui->hud.hit((float)ui->mx, (float)ui->my);
    /* (v1.45) on the depth capsule, over a game (Rodolfo: «que click derecho cambia el Depth mode»): (v1.48) Native → DLSS →
       Neural → Native; from the performance mode or the OEM one, to Native */
    if (h == Hud::HitModoRed && ui->hud.state().depthSource > 0 && !ui->hud.state().oemAsk) {
      ui->fromMemory = false;
      const Hud::State &stR = ui->hud.state();
      ui->inputChanged = true;
      if (stR.rendimiento) ui->modoRedPedido = 2, ui->depthSourceAsked = depthmem::kNative;
      else ui->depthSourceAsked = depthmem::nextSource(stR.depthSource);
    }
    return;
  }
  if (!ui || button != GLFW_MOUSE_BUTTON_LEFT) return;
  ui->inputChanged = true;
  if (action == GLFW_RELEASE) {
    ui->depthPointer.active = false;
    ui->dragging = Hud::HitNone;
    return;
  }
  Hud::Hit hit = ui->hud.hit((float)ui->mx, (float)ui->my);
  if (hit == Hud::HitNone && ui->hud.state().depthDiagnostic && ui->verProfundidad) {
    const float scale = ui->hud.scale();
    if (ui->depthPointer.press(ui->depthDivider, (float)ui->mx / scale, ui->fbW / scale)) return;
  }
  /* with the cursor taken away from the game, a click outside the pill (and its menu) gives it back: the pill leaves, the
     settings panel too if it was open, and the game becomes the active one again */
  if (clicFuera(*ui, hit, ui->mx, ui->my)) return;
  if (std::getenv("ODYSSEY_CONV")) {   /* look at where the pointer falls: debugging the card */
    float bx = 0, by = 0, bw = 0, bh = 0;
    ui->hud.askBounds(&bx, &by, &bw, &bh);
    std::printf("[tarjeta] puntero %.0f,%.0f escala %.2f golpe %d panel %.0f,%.0f %.0fx%.0f\n", ui->mx, ui->my,
                ui->hud.scale(), (int)hit, bx, by, bw, bh);
    std::fflush(stdout);
  }
  applyHit(*ui, hit);
}

bool loadCorrections(const ViewerOpts &opts, std::vector<uint8_t> &a, int &aw, int &ah, std::vector<uint8_t> &b,
                     int &bw, int &bh) {
#ifdef HAVE_PNG
  if (opts.corrA.empty() || opts.corrB.empty()) return false;
  std::vector<uint8_t> ra, rb;
  if (!pngLoadRGBA(opts.corrA, aw, ah, ra) || !pngLoadRGBA(opts.corrB, bw, bh, rb)) {
    std::fprintf(stderr, "[aviso] no se pudieron leer los mapas de corrección\n");
    return false;
  }
  a.assign((size_t)aw * (size_t)ah, 0);
  b.assign((size_t)bw * (size_t)bh, 0);
  for (size_t i = 0; i < a.size(); i++) a[i] = ra[i * 4];    /* red channel of a greyscale PNG */
  for (size_t i = 0; i < b.size(); i++) b[i] = rb[i * 4];
  /* Map A is a PHASE (255 = one whole turn of the lens, the shader does fract), and at the factory the values just below 0
     wrapped around: Rodolfo's unit brings 311 points at 254-255 right next to 0-1 on the left edge (x 0..135, and
     1552..1903 of the panel). With nearest reading that would not matter (255 = 0 after fract), but the sampler
     interpolates: on the border between 0 and 255 it comes out ~0.5 turns, half a phase the wrong way round, and a stain of
     odd edges with one eye's pattern is seen (v0.59). Away from there the map does not exceed ~60, so everything in the top
     half (>= 192) is a wrapped negative and is read as 0: the error is 2/255 of a turn at most. Map B is not touched: that
     one is centred at 127 and is not a phase. */
  size_t vueltas = 0;
  for (uint8_t &v : a)
    if (v >= 192) { v = 0; vueltas++; }
  if (vueltas)
    std::printf("[correccion] mapa A: %zu puntos dados la vuelta (>= 192) leidos como 0\n", vueltas);
  return true;
#else
  (void)opts; (void)a; (void)aw; (void)ah; (void)b; (void)bw; (void)bh;
  return false;
#endif
}

/* Reading a stored depth map (P5, the one the viewer itself writes with --dump). Only the workshop uses it, to measure the
   relief with a map we already know instead of waiting for the network. */
bool leerPgm(const std::string &ruta, int &w, int &h, std::vector<uint8_t> &gr, std::string *err) {
  FILE *f = std::fopen(ruta.c_str(), "rb");
  if (!f) {
    if (err) *err = "no se puede abrir " + ruta;
    return false;
  }
  char magic[3] = {0, 0, 0};
  if (std::fread(magic, 1, 2, f) != 2 || magic[0] != 'P' || magic[1] != '5') {
    std::fclose(f);
    if (err) *err = ruta + " no es un PGM binario (P5)";
    return false;
  }
  int val[3] = {0, 0, 0};   /* width, height, maximum level */
  int n = 0;
  while (n < 3) {
    int c = std::fgetc(f);
    if (c == EOF) break;
    if (c == '#') { while (c != '\n' && c != EOF) c = std::fgetc(f); continue; }
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
      if (val[n] != 0 || n > 0) n++;      /* a number was already open: it is taken as closed */
      continue;
    }
    if (c < '0' || c > '9') continue;
    val[n] = val[n] * 10 + (c - '0');
  }
  const int maxv = n >= 3 ? val[2] : 255;
  w = n >= 1 ? val[0] : 0;
  h = n >= 2 ? val[1] : 0;
  if (w <= 0 || h <= 0 || (maxv != 255 && maxv != 65535)) {
    std::fclose(f);
    if (err) *err = "cabecera rara en " + ruta;
    return false;
  }
  const size_t n_pix = (size_t)w * (size_t)h;
  gr.assign(n_pix, 0);
  size_t leidos = 0;
  if (maxv == 255) {
    leidos = std::fread(gr.data(), 1, n_pix, f);
  } else {
    /* 16 bits: the high byte is enough for us, which is the one the viewer uses (R8 map) */
    std::vector<uint8_t> crudos(n_pix * 2);
    leidos = std::fread(crudos.data(), 1, crudos.size(), f) / 2;
    for (size_t i = 0; i < leidos; i++) gr[i] = crudos[i * 2];
  }
  std::fclose(f);
  if (leidos != n_pix) {
    if (err) *err = "leidos " + std::to_string(leidos) + " puntos de " + std::to_string(n_pix) + " en " + ruta;
    return false;
  }
  return true;
}

}  // namespace

#ifdef HAVE_CAPTURE
/* State of the captured window as the compositor sees it: it serves to tell two different failures apart when the image
   freezes (the window stopped being visible, versus the PipeWire flow having stopped). */
/* A browser (Gecko or Chromium) paints at the pace of the sync the compositor gives it: if we cover it completely it stops
   receiving it and stops. Ordinary players do not depend on that notice, so it only makes sense to give it for browsers. */
static bool pareceNavegador(const std::string &estado) {
  static const char *nombres[] = {"firefox", "zen", "chrom", "brave", "opera", "edge", "vivaldi", "thunderbird"};
  for (const char *n : nombres)
    if (estado.find(n) != std::string::npos) return true;
  return false;
}

static bool pareceReproductor(const std::string &estado) {
  static const char *nombres[] = {"mpv", "vlc", "haruna", "celluloid", "totem", "smplayer", "kodi", "clapper",
                                  "dragon", "elisa", "mplayer", "stremio", "jellyfin", "plex"};
  for (const char *n : nombres)
    if (estado.find(n) != std::string::npos) return true;
  return false;
}

/* (v1.70) `open`: a connection that is already there and up to date. Opening one waits 150 ms for the compositor, and in the middle of a
   session that is 25 refreshes with the same picture: MEASURED in the log, «hueco max 152 ms» each time the flow stopped (the video
   paused), and with ShaderBeam the beam standing still */
static std::string estadoVentana(const std::string &uuid, bool *viva, WindowMonitor *open = nullptr) {
  if (viva) *viva = true;
#ifdef HAVE_WAYLAND_WM
  WindowMonitor own;
  std::string err;
  if (!open) {
    if (!own.open(&err)) return "sin acceso al compositor: " + err;
    own.settle();
  }
  WindowMonitor &wm = open ? *open : own;
  WindowInfo w;
  if (!wm.find(uuid, w)) {
    if (viva) *viva = false;
    return "la ventana ya no existe";
  }
  return w.appId + " · " + WindowInfo::stateList(w.states) + " · " + std::to_string(w.w) + "x" + std::to_string(w.h);
#else
  (void)uuid;
  return {};
#endif
}
#endif

/* (v1.18) ShaderBeam, the dump's measurement (with --dump and the beam on): it paints with the real shader, one by one, the
   refreshes of a few cycles of the CRT that end exactly on a refresh (2.75 → 4 cycles = 11 refreshes), and says by strips
   of the screen how much light each refresh gives and how much they all give together, in linear light, against the lattice
   without the beam. What has to come out (the original's arithmetic): each refresh lights mostly the strip where the beam
   is, and the refreshes' average is the gain times the usual light, EVEN from top to bottom (without bands: «seamless»). It
   stores the first three refreshes as -shaderbeam-K.png */
static void medirHaz(VkWeave &wv, const std::string &base, int fbW, int fbH) {
  haz::Ajustes aj = wv.hazAjustes();
  aj.depura = false;   /* the measurement is of the whole beam: with the debug view half the screen goes without it */
  const float N = wv.hazRefrescos();
  const double hzPanel = wv.hazHzPanel() > 0.0 ? wv.hazHzPanel() : (double)N * aj.hz;   /* (v1.25) */
  int ciclos = 1;
  double mejor = 1e9;
  for (int c = 1; c <= 8; c++) {
    const double d = std::fabs((double)c * N - std::floor((double)c * N + 0.5));
    if (d < mejor - 1e-6) mejor = d, ciclos = c;
  }
  const int K = std::max(1, (int)std::floor((double)ciclos * N + 0.5));
  const int B = 8;   /* strips from top to bottom */
  const double g = aj.porSiSolo() ? -haz::kExactGamma : haz::gammaDelShader(aj.gamma);   /* (3.1.2) as hazAlUbo */
  auto lineal = [g](uint8_t v) {
    const double c = v / 255.0;
    if (g < 0.0) return std::pow(c, -g);
    return c > 0.04045 ? std::pow(c / 1.055 + 0.055 / 1.055, g) : c / 12.92;
  };
  auto franjas = [&](const std::vector<uint8_t> &px, std::vector<double> &out) {
    out.assign(B, 0.0);
    std::vector<long> n(B, 0);
    for (int y = 0; y < fbH; y += 3)
      for (int x = 0; x < fbW; x += 5) {
        const size_t q = ((size_t)y * fbW + x) * 4;
        out[(size_t)(y * B / fbH)] += (lineal(px[q]) + lineal(px[q + 1]) + lineal(px[q + 2])) / 3.0;
        n[(size_t)(y * B / fbH)]++;
      }
    for (int b = 0; b < B; b++) out[b] /= std::max(1L, n[b]);
  };
  std::string err;
  /* the usual one: the same lattice without the beam */
  haz::Ajustes sin = aj;
  sin.puesto = false;
  wv.ponerHaz(sin, 0.0);
  std::vector<uint8_t> px;
  std::vector<double> fSin, f, suma(B, 0.0);
  if (!wv.grab(px, &err)) {
    std::fprintf(stderr, "[shaderbeam] medida: %s\n", err.c_str());
    return;
  }
  franjas(px, fSin);
  wv.ponerHaz(aj, hzPanel);
  std::printf("[shaderbeam] medida: %d refrescos (%d ciclos del CRT de %.3f), %d franjas de arriba abajo, luz lineal\n", K,
              ciclos, (double)N, B);
  for (int k = 0; k < K; k++) {
    wv.hazFijarRefresco(k);
    if (!wv.grab(px, &err)) {
      std::fprintf(stderr, "[shaderbeam] medida: %s\n", err.c_str());
      break;
    }
    if (k < 3) glPngSave(base + "-shaderbeam-" + std::to_string(k) + ".png", fbW, fbH, px.data());
    franjas(px, f);
    std::string fila;
    char t[32];
    for (int b = 0; b < B; b++) {
      suma[b] += f[b];
      std::snprintf(t, sizeof t, " %5.2f", fSin[b] > 1e-6 ? f[b] / fSin[b] : 0.0);
      fila += t;
    }
    std::printf("[shaderbeam]   refresco %2d (haz en %.2f):%s\n", k, (double)haz::fase((uint64_t)k, N).raster, fila.c_str());
  }
  wv.hazFijarRefresco(-1);
  std::string fila;
  double peor = 0.0, media = 0.0;
  for (int b = 0; b < B; b++) {
    const double r = fSin[b] > 1e-6 ? suma[b] / K / fSin[b] : 0.0;
    char t[32];
    std::snprintf(t, sizeof t, " %5.3f", r);
    fila += t;
    media += r / B;
  }
  for (int b = 0; b < B; b++) {
    const double r = fSin[b] > 1e-6 ? suma[b] / K / fSin[b] : 0.0;
    peor = std::max(peor, std::fabs(r - media));
  }
  /* what has to come out: the gain with the beam; with plain BFI, the lit refreshes out of them all */
  double esperado = aj.ganancia;
  if (aj.modo == haz::BfiSimple) {
    int encendidos = 0;
    for (int k = 0; k < K; k++) encendidos += haz::fase((uint64_t)k, N).cicloNuevo ? 1 : 0;
    esperado = (double)encendidos / K;
  }
  std::printf("[shaderbeam]   media de los %d:%s · media %.3f (tiene que dar %.3f) · la franja que mas se aparta %.3f\n", K,
              fila.c_str(), media, esperado, peor);
  std::fflush(stdout);
}

#ifdef HAVE_CAPTURE
namespace {
class CaptureFrameTrace {
public:
  explicit CaptureFrameTrace(WindowCapture &capture) : capture_(capture) {}
  ~CaptureFrameTrace() { flush("session-end"); }

  void begin(frame_trace::Event event, const char *name, frame_trace::Time at) {
    auto &entry = entries_[event];
    frame_trace::Publication previous;
    const auto boundary = capture_.armFrameTrace(event, at, &previous);
    if (entry.name) report(entry, previous, "superseded");
    entry = {};
    entry.name = name;
    entry.transition.boundary = boundary;
  }

  void accept(frame_trace::Capture frame) {
    const auto now = frame_trace::Clock::now();
    for (auto &entry : entries_)
      if (entry.name) entry.transition.accept(frame, now);
  }

  void present(const frame_trace::Presented &frame) {
    const bool seen = history_.repeated(frame);
    for (auto &entry : entries_)
      if (entry.name) entry.transition.present(frame, seen);
  }

  void expire(double now) {
    if (now < nextCheck_) return;
    nextCheck_ = now + 0.05;
    for (unsigned i = 0; i < entries_.size(); ++i)
      if (entries_[i].name && frame_trace::Clock::now() - entries_[i].transition.boundary.start >= std::chrono::seconds(5))
        finish(static_cast<frame_trace::Event>(i), "elapsed");
  }

  void flush(const char *reason) {
    for (unsigned i = 0; i < entries_.size(); ++i)
      finish(static_cast<frame_trace::Event>(i), reason);
  }

private:
  struct Entry { const char *name = nullptr; frame_trace::Transition transition; };

  void finish(frame_trace::Event event, const char *reason) {
    auto &entry = entries_[event];
    if (!entry.name) return;
    report(entry, capture_.finishFrameTrace(event), reason);
    entry.name = nullptr;
  }

  static void report(const Entry &entry, const frame_trace::Publication &first, const char *reason) {
    const auto &sample = entry.transition;
    const auto ms = [&](frame_trace::Time at) {
      return at == frame_trace::Time{} ? -1.0 : std::chrono::duration<double, std::milli>(at - sample.boundary.start).count();
    };
    std::printf("[frame trace] %s %s baseline=%llu received_ms=%.2f published_ms=%.2f received_seq=%llu "
                "accepted_ms=%.2f accepted_seq=%llu presented_ms=%.2f presented_seq=%llu generated_ms=%.2f "
                "new=%u repeated=%u old=%u generated=%u other_generated=%u unknown=%u\n",
                entry.name, reason, (unsigned long long)sample.boundary.sequence,
                ms(first.frame.received), ms(first.published), (unsigned long long)first.frame.sequence,
                ms(sample.accepted), (unsigned long long)sample.acceptedSequence,
                ms(sample.presented), (unsigned long long)sample.presentedSequence, ms(sample.firstGenerated),
                sample.fresh, sample.repeated, sample.old, sample.generated, sample.otherGenerated, sample.unknown);
    std::fflush(stdout);
  }

  std::array<Entry, frame_trace::EventCount> entries_;
  WindowCapture &capture_;
  frame_trace::History history_;
  double nextCheck_ = 0.0;
};
}  // namespace
#endif

int runViewerVk(const ViewerOpts &initialOpts, SourceKind kind) {
#ifdef HAVE_CAPTURE
  const char *traceSetting = std::getenv("SPATIALHUB_FRAME_TRACE");
  const bool traceFrames = kind == SourceKind::Capture && traceSetting && std::strcmp(traceSetting, "1") == 0;
  const auto viewerStarted = traceFrames ? frame_trace::Clock::now() : frame_trace::Time{};
#endif
  ViewerOpts opts = initialOpts;
  panelhandoff::Fd panelChannel(panelhandoff::inheritedChannel());
  panelhandoff::Fd progressChannel(panelhandoff::inheritedChannel(desktopprogress::kName));
  opts.desktopReturn = opts.desktopReturn && panelChannel.get() >= 0;
  const bool managedCapture = kind == SourceKind::Capture && std::getenv("ODYSSEYVK_SERVE_VIEWER");
  const bool managedVideo = std::getenv("ODYSSEYVK_SERVE_VIDEO") != nullptr;
  [[maybe_unused]] const bool managedGame = managedCapture && !managedVideo && !opts.desktop;
  const bool deferOptics = managedCapture && !opts.no3d && !opts.noLens && !opts.legado;
  std::signal(SIGTERM, onTermSignal);
  std::signal(SIGINT, onTermSignal);
  if (managedCapture && !opts.desktop) std::signal(SIGUSR1, onTermSignal);
  const bool coordinateVideoCover = deferOptics && !opts.desktop &&
      panelhandoff::notify(panelChannel.get(), panelhandoff::Control::WaitForVideoFrame);
  marcaArranque("hasta el visor");
  std::string sock = ensureWaylandEnv();
  if (sock.empty())
    std::fprintf(stderr, "[aviso] no se detecta sesion Wayland (WAYLAND_DISPLAY vacio): glfw puede fallar\n");
  else
    std::printf("[sesion] Wayland %s\n", sock.c_str());

  ::setenv("GLFW_APPLICATION_ID", hubidentity::kAppId, 1);
  glfwSetErrorCallback(vkGlfwError);
  if (!glfwInit()) {
    std::fprintf(stderr, "[error] glfwInit fallo\n");
    return 1;
  }
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
  glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
  if (opts.borderless) {
    /* KWin 6.8 stops repainting a full-screen window when ANOTHER window, full screen too, covers it completely: with a
       browser (YouTube) the frame flow dries up after a few seconds and the lattice freezes. So as not to cause that, here
       the window is created borderless and maximised: it takes the whole output without the compositor's fullscreen state,
       and `floating` (KeepAbove) to stay on top. */
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_FLOATING, GLFW_TRUE);
  }

  if (!opts.output.empty() && !pickMonitor(opts.output, true)) {
    std::fprintf(stderr, "[panel] Selected output %s is not available\n", opts.output.c_str());
    glfwTerminate();
    return opts.desktop && std::getenv("ODYSSEYVK_FULL3D_TAKE_PANEL") ? kPanelTakeoverFailed : 1;
  }
  Rig rig;
  if (opts.desktop && std::getenv("ODYSSEYVK_FULL3D_TAKE_PANEL")) {
    std::string err;
    if (!rig.takeFromVideo(opts, panelChannel.get(), err)) {
      std::fprintf(stderr, "[full3d] could not take over the video panel: %s\n", err.c_str());
      glfwTerminate();
      return kPanelTakeoverFailed;
    }
    panelChannel.reset();
  } else {
    rig.bringUp(opts, deferOptics);
  }
  if (rig.blocked()) {
    glfwTerminate();
    return rig.lensAway() ? kLensAway : 1;   /* (3.5.10) the lens board is not Linux's: the service knows it is not a crash */
  }
  /* (v1.66) the window in HDR10 only serves with the screen in HDR and in 3D: with an SDR screen it would be the desktop that mixes the
     channels when converting it */
  if (entornoOdyssey("ODYSSEYVK_HDR10") && opts.no3d && opts.noLens) {
    std::printf("[hdr10] without 3D: drawing as always\n");
    ::unsetenv("ODYSSEYVK_HDR10");
    ::unsetenv("ODYSSEY3D_HDR10");
  }
  /* (2.7.5) with the screen in SDR the window is drawn as always, and it follows the screen when its HDR is turned on or off later
     (hdr_watch.h): what HDR10 needs (the surface's colour spaces, the panel's colours) is asked for anyway */
  const bool hdrChosen = entornoOdyssey("ODYSSEYVK_HDR10") != nullptr;
  if (hdrChosen && rig.panelHdr == 0) std::printf("[hdr10] the screen is not in HDR: drawing as always until it is\n");
  HdrWatch hdrWatch;
  glfwPollEvents(); /* so that GLFW sees the panel's mode change */
#if defined(HAVE_CAPTURE) && defined(HAVE_OPENCV)
  gaze::Calibration gazeCalibration;
  const std::string gazeSetting = [&] {
    const auto conf = ajuste::leerServeConf();
    const auto entry = conf.find("full3d_mirada");
    return entry == conf.end() ? std::string{} : entry->second;
  }();
  bool gazeProbe = gazeSetting == "calibrar";
  bool gazeOn = gazeCalibration.read(gazeSetting);
#endif
#ifdef HAVE_CAPTURE
  /* (v1.12) The window's capture is asked for right away, as soon as the panel is set, and a thread pumps it while the rest
     is done (the window, Vulkan, the network, the camera). Before, it was asked for almost at the end and the viewer waited
     ~0.8 s for the compositor's first frame (MEASURED on their panel: 770-806 ms, the longest step of the start's ~2.2 s).
     The thread is stopped and joined before the loop, which pumps it from there on; if the viewer leaves earlier because of
     an error, it stops by itself. */
  WindowCapture cap(true);
  CaptureFrameTrace frameTrace(cap);
  if (traceFrames) frameTrace.begin(frame_trace::Startup, opts.desktop ? "startup-desktop" : "startup-window", viewerStarted);
  const bool forceMemoryCapture = entornoOdyssey("ODYSSEYVK_CAPTURA_MEMORIA") != nullptr;
  const char *modifierOverride = entornoOdyssey("ODYSSEYVK_CAPTURA_MODIFICADORES");
  const bool flatCapture = opts.no3d && opts.noLens && opts.noScaler;
  const bool offerCaptureModifiers = kind == SourceKind::Capture && !opts.desktop && !forceMemoryCapture &&
      !(modifierOverride && modifierOverride[0] == '0') && (flatCapture || (modifierOverride && modifierOverride[0] == '1'));
  if (forceMemoryCapture) cap.soloMemoria(true);
  bool captureRequested = false;
  std::string capErr;
  // The startup thread owns the capture connection until stop() joins it.
  struct CaptureStartupPump {
    std::atomic<bool> cancelled{false};
    std::thread thread;
    void start(WindowCapture &capture, std::function<bool()> open) {
      thread = std::thread([this, &capture, open = std::move(open)] {
        if (!open()) return;
        while (!cancelled.load()) {
          capture.pump();
          pollfd p{capture.fd(), POLLIN, 0};
          if (p.fd < 0) return;
          ::poll(&p, 1, 5);
        }
      });
    }
    void stop() {
      cancelled = true;
      if (thread.joinable()) thread.join();
    }
    ~CaptureStartupPump() { stop(); }
  };
  desk3d::Options deskOptions;
  int deskBackdrop = desk3d::kPlain;   /* the wallpaper of its monitor, in 3D */
  std::unique_ptr<wallpaper::DisplayWatch> deskWallpaperDisplays;
  wallpaper::DisplayKeys deskWallpaperKeys;
  wallpaper::Choice deskWallpaper;
  std::string deskVideo;               /* and the video of two images, if that is what it is */
  bool deskLoop = true;
  std::unique_ptr<wallpaper::Activity> saverActivity;
  std::unique_ptr<screenlock::Watch> deskLock;
  bool deskMediaLocked = false;
  desktopprogress::Reporter smokeDesktop;
  bool desktopPresented = false;
  std::atomic<bool> saverVisible{false};
  desk3d::Session desk;
  WallVideo wallVideo([&] {
    return !deskLock->blocksPlayback() && !desk.backgroundPaused() && (saverVisible.load() || !desk.saverPresent());
  });
  auto setSaverVisible = [&](bool visible) {
    if (saverVisible == visible) return;
    saverVisible = visible;
    saverActivity->set(visible);
    std::printf("[full3d] the screen saver %s\n", visible ? "comes out" : "goes in");
    std::fflush(stdout);
  };
  auto hideDesktopMedia = [&] {
    wallVideo.audio(false, 0);
    wallVideo.pause(true);
    setSaverVisible(false);
  };
  /* its screen saver, in 3D: the choice, whether it is out, and how long the computer has not been used */
  screensavers::Choice deskSaver;
  bool saverRequested = false;
  IdleWatch deskIdle;
  bool deskFondos = false;   /* (1.98) «Fondos y salvapantallas», in Ajustes: without it, nothing of this */
  auto wallpaperNow = [&] {
    deskWallpaper = wallpaper::of(deskWallpaperKeys);
    if (!deskFondos) {
      deskVideo.clear();
      return (int)desk3d::kPlain;
    }
    const wallpaper::Choice &c = deskWallpaper;
    deskVideo = c.on && c.mode == wallpaper::kVideo && wallpaper::isStereo(c) && WallVideo::available() ? c.file : std::string();
    deskLoop = c.loop;
    const int b = desk3d::backdropOf(c.on, c.mode);
    return b == desk3d::kMoving && !deskVideo.empty() ? (int)desk3d::kStereo : b;   /* the network has nothing to do with it */
  };
  auto startDesktop = [&](bool placeWindow = true) {
    if (!deskLock) deskLock = std::make_unique<screenlock::Watch>();
    deskMediaLocked = false;
    saverActivity = std::make_unique<wallpaper::Activity>(wallpaper::saverActivityName(opts.output));
    deskWallpaperDisplays.reset();
    deskWallpaperDisplays = std::make_unique<wallpaper::DisplayWatch>(opts.output);
    deskWallpaperDisplays->update(deskWallpaperKeys);
    const auto conf = ajuste::leerServeConf();
    deskOptions = desk3d::options(conf);
    deskFondos = !conf.count("fondos") || conf.at("fondos") != "no";   /* (2.2) on unless it was turned off */
    desk.performance(conf.count("exp_sin_red") && desk3d::performanceDepth(conf.at("exp_sin_red")));   /* (2.6.17) before its network opens */
    deskBackdrop = wallpaperNow();
#ifdef HAVE_OPENCV
    desk.gazeTilt(gazeOn || deskOptions.angularMotion);
#endif
    if (!desk.start(opts.output, !opts.modelPath.empty() ? opts.modelPath : fileExists(rutaRedNuestra()) ? rutaRedNuestra() : std::string(),
                    opts.convGpu, &capErr, placeWindow))
      return false;
    desk.choose(deskOptions, deskLock->blocksPlayback() ? desk3d::kPlain : deskBackdrop);
    std::printf("[full3d] depth %d %%, head %d %%, videos %s, wallpaper %d\n", deskOptions.depth, deskOptions.head, deskOptions.videos ? "with theirs" : "flat", deskBackdrop);
    std::string idleErr;
    if (!deskIdle.open(&idleErr)) std::fprintf(stderr, "[full3d] no screen saver by itself: %s\n", idleErr.c_str());
    return true;
  };
  if (opts.desktop && !startDesktop()) {
    std::fprintf(stderr, "[full3d] %s\n", capErr.c_str());
    rig.rateOwed = !monitorHzBack(), rig.shutDown();
    glfwTerminate();
    return 1;
  }
  bool monitorVideo = false, videoCaptureChanging = false;
  auto askCapture = [&](std::string *e) {
    if (opts.desktop || monitorVideo) return cap.startOutput(!opts.output.empty() ? opts.output : rig.output, e);
    return cap.start(opts.captureUuid, e);
  };
  CaptureStartupPump startupCapture;
  const auto startWindowCapture = [&] {
    const auto started = std::chrono::steady_clock::now();
    captureRequested = cap.start(opts.captureUuid, &capErr);
    if (captureRequested) marcaArranque("pedir la captura");
    std::printf("[capture startup] window request %s in %.1f ms\n", captureRequested ? "sent" : "failed",
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    return captureRequested;
  };
  if (kind == SourceKind::Capture && !opts.desktop && !offerCaptureModifiers)
    startupCapture.start(cap, startWindowCapture);
#endif

  GLFWmonitor *mon = pickMonitor(opts.output.empty() ? rig.output : opts.output, !opts.output.empty());
  if (!mon) {
    std::fprintf(stderr, "[error] no hay ninguna salida de pantalla\n");
    rig.rateOwed = !monitorHzBack(), rig.shutDown();
    glfwTerminate();
    return 1;
  }
  const GLFWvidmode *vm = glfwGetVideoMode(mon);
  int W = opts.w > 0 ? opts.w : (vm ? vm->width : 3840);
  int H = opts.h > 0 ? opts.h : (vm ? vm->height : 2160);
  int hz = refreshOf(mon, opts.hz);
  g_hzPanel = hz > 0 ? (double)hz : 0.0;
  std::printf("[pantalla] %s %dx%d@%d Hz\n", glfwGetMonitorName(mon), W, H, hz);
  g_pantallaVisor = glfwGetMonitorName(mon);
  g_beamDesktopVrr = rig.panelApplied && rig.saved.name == g_pantallaVisor ? rig.saved.vrr : std::string();
  const BeamRefreshPolicy desktopRefresh = beamRefreshPolicy(g_beamDesktopVrr);
  BeamDisplayWatch beamDisplay;
  BeamDisplay effectDisplay;
  bool beamNeedsRefresh = true;
  bool mediaEffectsAllowed = false;
  if (kind == SourceKind::Capture) beamDisplay.poll(g_pantallaVisor);

  /* the app_id, said by us (v1.11): without this KWin takes it from /proc/<pid>/exe, and with `setcap` on the binary the
     process cannot be read (not dumpable). MEASURED 26 Nov: the service did not find the viewer's window, did not lower the
     game and the game stayed on top of the 3D. */
#ifdef GLFW_WAYLAND_APP_ID
  glfwWindowHintString(GLFW_WAYLAND_APP_ID, hubidentity::kAppId);
#else
  // Older GLFW uses the executable name as the window class.
  std::printf("[ventana] GLFW %d.%d cannot give the window its app_id: KWin takes it from the executable\n", GLFW_VERSION_MAJOR, GLFW_VERSION_MINOR);
#endif
  /* (v1.17) without auto-iconify: GLFW minimised the viewer on losing the focus (on opening the panel, which keeps the
     keyboard, or on the video being activated), and on bringing it back the swapchain and the capture were redone and the
     browser paused the video. MEASURED in a separate KWin: see «el video quedo activo encima del visor» in main.cpp */
  glfwWindowHint(GLFW_AUTO_ICONIFY, GLFW_FALSE);
  /* (2.0) Full 3D mode's, as large as its screen in the desktop's points, without asking for full screen (see placeOverDesktop) */
  int deskX = 0, deskY = 0;
  bool overDesktop = false;
  bool gameOverlay = false;
#ifdef HAVE_CAPTURE
  desk3d::Display deskScreen;
  if (opts.desktop) desk3d::Session::where(opts.output, deskScreen);
#endif
#if defined(HAVE_CAPTURE) && defined(HAVE_PLASMA_SHELL)
  const bool tryGameOverlay = managedGame && coordinateVideoCover && !opts.windowed && !opts.borderless;
  if ((opts.desktop && !deskScreen.connector.empty()) || (tryGameOverlay && desk3d::Session::where(g_pantallaVisor, deskScreen))) {
    const char *e = entornoOdyssey("ODYSSEYVK_FULL3D_PLACE");   /* workshop: 0 = at full screen and always on top */
    gameOverlay = tryGameOverlay;
    overDesktop = gameOverlay || !(e && e[0] == '0');
    deskX = deskScreen.x, deskY = deskScreen.y;
  }
  if (overDesktop) glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
  /* (2.4.1) hidden until it has its place (placeOverDesktop): shown at once, KWin put it first on the screen that was active, and on a smaller
     one (the CRT, 1920x1440) it cut it to fit, and that size stayed when it went over the 3D one (see desk_session.cpp, lookAfterOwn) */
  if (overDesktop) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  GLFWwindow *win = overDesktop ? glfwCreateWindow(deskScreen.w, deskScreen.h, hubidentity::kProductName, nullptr, nullptr)
                                : glfwCreateWindow(W, H, hubidentity::kProductName, (opts.windowed || opts.borderless) ? nullptr : mon, nullptr);
#else
  GLFWwindow *win = glfwCreateWindow(W, H, hubidentity::kProductName, (opts.windowed || opts.borderless) ? nullptr : mon, nullptr);
#endif
  glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);   /* (2.4.1) the hint stays for the windows after it */
  marcaArranque("ventana");
  if (!win) {
    const char *desc = nullptr;
    int code = glfwGetError(&desc);
    std::fprintf(stderr, "[error] no se pudo crear la ventana (glfw %d): %s\n", code, desc ? desc : "?");
    rig.rateOwed = !monitorHzBack(), rig.shutDown();
    glfwTerminate();
    return 1;
  }
  if (!opts.windowed && !opts.borderless && !overDesktop) glfwSetWindowMonitor(win, mon, 0, 0, W, H, hz);
  if (opts.borderless) {
    /* maximised is no good: Plasma's panel keeps a strip and the window would end up 42 px lower, so we put it at the
       output's origin with the mode's size. */
    int mx = 0, my = 0, mw = 0, mh = 0;
    glfwGetMonitorWorkarea(mon, &mx, &my, &mw, &mh);
    if (opts.posX || opts.posY) { mx = opts.posX; my = opts.posY; }
    glfwSetWindowPos(win, mx, my);
    std::printf("[ventana] sin bordes en (%d,%d), area util de la salida %dx%d\n", mx, my, mw, mh);
  }
  int fbW = 0, fbH = 0;
  glfwGetFramebufferSize(win, &fbW, &fbH);
  if (overDesktop) fbW = W, fbH = H;   /* the mode's points: the window's viewport takes them to its size, pixel by pixel */
  float sx = 1.0f, sy = 1.0f;
  glfwGetWindowContentScale(win, &sx, &sy);
  /* what matters is that the CANVAS measures what the panel's mode does; the desktop's scale does not matter (v0.76): at
     1.5 the window is 2560x1440 logical and the canvas the panel's 3840x2160 points */
  if (fbW != W || fbH != H)
    std::fprintf(stderr,
                 "[aviso] el lienzo de la ventana es %dx%d (escala de contenido %.2f) y el modo %dx%d: la trama "
                 "necesita pixel a pixel.\n",
                 fbW, fbH, sx, W, H);

  if (opts.windowed && !(opts.w > 0) && fbW > W && sx > 1.01f) {
    /* On the desktop the panel is at content scale 1.5 while we do not take it, and the window of the mode's size comes out
       1.5 times LARGER than the screen: only one corner is seen and from the pattern's disparity ladder the squares on the
       right disappear (that is what was seen as «se ven solo los ultimos cuadros»). We ask for the mode's size in LOGICAL
       points, which multiplied by the scale give pixel by pixel again. Only in the workshop window: in the real session the
       panel stays at scale 1 and this is not entered. */
    const int lw = (int)std::lround((float)W / sx), lh = (int)std::lround((float)H / sy);
    glfwSetWindowSize(win, lw, lh);
    glfwPollEvents();
    glfwGetFramebufferSize(win, &fbW, &fbH);
    std::printf("[ventana] ventana de taller ajustada a %dx%d logicos: el lienzo ahora %dx%d (escala %.2f)\n",
                lw, lh, fbW, fbH, sx);
  }

  VkUi ui;
  ui.managedVideo = managedCapture && managedVideo;
  ui.fbW = fbW;
  ui.fbH = fbH;
  /* The viewer's interface is measured in the panel's PHYSICAL pixels, not in the desktop's logical points. On setting the
     3D mode the panel stays at scale 1 (the desktop's 150% scale goes away with mode 2), and if the interface's scale comes
     from the logical size, in 3D it comes out at 1.0: the pill is seen at half the comfortable height. Measuring it in
     physical pixels the pill always measures the same, with the panel in mode 2 or in mode 3. The hub's card is measured in
     logical points, because that one lives on the desktop and not on top of the panel in 3D. */
  {
    int lw = 0, lh = 0;
    glfwGetWindowSize(win, &lw, &lh);
    if (lh <= 0) lh = (int)std::lround((float)fbH / std::max(0.25f, sx));
    ui.logH = lh;
    std::printf("[ventana] lienzo %dx%d fisicos, ventana logica %dx%d: la interfaz se dibuja a %.2f veces\n",
                fbW, fbH, lw, lh, std::max(1.0, std::min(2.0, (double)fbH / 1080.0)));
  }
  ui.win = win;
  ui.rig = &rig;
  ui.opts = &opts;
  ui.tune.weave = !opts.no3d;
  ui.tune.topBottom = opts.topBottom;
  ui.tune.align = (float)opts.align;
  ui.tune.pitch = (float)opts.pitch;
  ui.tune.filterSlope = (float)opts.filtro;
  if (const char *e = entornoOdyssey("ODYSSEYVK_UN_OJO")) ui.tune.unOjo = std::atoi(e);   /* workshop: the B key's pattern from the start */
  ui.tune.planos = (float)opts.planos;   /* two planes: 0 = the usual continuous relief */
  ui.tune.muestras = opts.muestras;      /* samples between the two sheets */
  if (opts.apoyo >= 0.0) {
    /* the support written in the command line (--support-plane 0..1) is set on the panel's lever: there the loop itself sees it
       changed, announces it once and uses it as the reference plane */
    ui.hud.state().depth = (int)std::lround(opts.apoyo * 100.0);
    std::printf("[taller] plano de apoyo forzado a %.2f (la palanca 3D Depth queda en %d)\n", opts.apoyo,
                (int)std::lround(opts.apoyo * 100.0));
  }
  if (opts.relieve >= 0) {
    /* "3D Salida" written in the command line: without relief the depth map moves nothing, and to measure with the
       workshop's fixed map it has to be possible to set it by hand (the same as 5/6) */
    ui.hud.state().popout = opts.relieve;
    std::printf("[taller] relieve forzado a %d (3D Salida; 50 es lo que trae el programa de Samsung)\n",
                opts.relieve);
  }
  if (!opts.mapaFijo.empty() && opts.apoyo < 0.0)
    std::printf("[taller] with --fixed-map also pass --support-plane 0..1: without a network nothing knows where the "
                "screen plane goes, so it is put in the middle of the range (0.50)\n");
  /* The even compensation of the crosstalk (`crosstalk_base` in serve.conf, v0.83). By default it is 0.0128535: 1.3 % of
     the other eye's image is subtracted. If the lens lets through more than that, the excess is seen as a ghost, set apart
     by whatever the video separates its two images there. */
  if (const char *e = entornoOdyssey("ODYSSEYVK_CROSSTALK_BASE")) {
    std::string num = e;
    for (char &c : num)
      if (c == ',') c = '.';
    const double v = std::atof(num.c_str());
    if (v >= 0.0 && v <= 0.25) {
      ui.tune.xtalkFac = (float)v;
      std::printf("[trama] compensacion pareja de la diafonia: %.4f (de fabrica 0,0129)\n", v);
    }
  }
  ui.hud.state().weaveOn = ui.tune.weave;
  /* The "which format does the video have" card is only of use if nobody chose it before: if the hub or the command line
     already said it (--sbs, --tb, --2d), we do not paint it again on top of the video. */
  ui.hud.state().ask = (kind == SourceKind::Capture) && !opts.noHud && !opts.fmtGiven;
  if (!opts.noHud && !opts.desktop) ui.hud.showOverlay(Hud::PillEntry::Startup);
  else ui.hud.state().overlayOn = false;
  /* the «do not ask again» checkbox only comes out if the service said which application the video is of */
  ui.hud.state().recordarVisible = !opts.recordarApp.empty() && !opts.recordarModo.empty();
  ui.modoElegido = !opts.recordarModo.empty() ? opts.recordarModo
                   : (opts.suave ? "suave" : (opts.conver ? "conv" : (opts.topBottom ? "tb" : "sbs")));
  ui.hud.state().recordar = opts.recordado;
  ui.suavizado = opts.suavizado;
  ui.suavizadoAuto = opts.suavizadoAuto;
  ui.hud.state().engranaje = !opts.noHud;
  /* (v1.18) without 3D (`--2d` without a lens or scaler, over a captured window): the pill of the effects and the
     generation */
  ui.hud.state().pastilla2D = kind == SourceKind::Capture && opts.no3d && opts.noLens && opts.noScaler;
  ui.hud.state().suavizado = opts.suavizado;
  ui.hud.state().ratonLibre = !opts.noPassthrough;
  /* size of the pill asked for by hand (--ui-scale); live it is adjusted with Ctrl+Shift+7 / 8 */
  if (opts.uiScale > 0.25f) {
    ui.hud.setScale(opts.uiScale);
    std::printf("[pastilla] tamano fijo x%.2f (Ctrl+Shift+7 mas pequena, Ctrl+Shift+8 mas grande)\n",
                opts.uiScale);
  }
  /* the legacy mode may come from the start (`--legacy`, the hub passes it with `legado = si` in serve.conf) or be sent
     live with `ctl legacy`. In both cases the pill shrinks. */
  ui.hud.state().legado = opts.legado;
  if (opts.legado) {
    std::printf("[legado] modo de legado desde el arranque: la trama lleva los numeros de fabrica, no"
                " hay conversor de video normal y la pastilla sale sencilla\n");
    std::fflush(stdout);
  }
  glfwSetWindowUserPointer(win, &ui);
  glfwSetKeyCallback(win, onKeyVK);
  glfwSetCursorPosCallback(win, onCursorVK);
  glfwSetCursorEnterCallback(win, onEnterVK);
  glfwSetMouseButtonCallback(win, onButtonVK);
  glfwSetWindowFocusCallback(win, onFocusVK);
  abrirRegionEntrada(win, &ui.region);
  if (overDesktop && !placeOverDesktop(&ui.region, deskX, deskY)) {
    std::printf("[ventana] the compositor does not offer an on-screen display: using a fullscreen viewer\n");
    overDesktop = false;
    gameOverlay = false;
    glfwSetWindowMonitor(win, mon, 0, 0, W, H, hz);
  }
#if defined(HAVE_CAPTURE) && defined(HAVE_PLASMA_SHELL)
  if (gameOverlay && !panelhandoff::notify(panelChannel.get(), panelhandoff::Control::GameOverlayPlaced)) {
    std::fprintf(stderr, "[transition] Could not coordinate the game overlay; the display stays in 2D\n");
    rig.rateOwed = !monitorHzBack(), rig.shutDown();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 1;
  }
  if ((opts.desktop || tryGameOverlay) && !glfwGetWindowAttrib(win, GLFW_VISIBLE)) glfwShowWindow(win);
#endif
#ifdef HAVE_CAPTURE
  if (opts.desktop && overDesktop) {
    // Wait for KWin to exclude the viewer before capturing the output. It can do this while Vulkan starts.
    startupCapture.start(cap, [&] {
      while (!startupCapture.cancelled && !desk.leftOut() && !desk.screenGone())
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
      if (startupCapture.cancelled || !desk.leftOut() || desk.screenGone()) return false;
      captureRequested = askCapture(&capErr);
      if (captureRequested) std::printf("[full3d] requested capture of %s during renderer startup\n", opts.output.c_str());
      else cap.stop();   // The main loop can retry if the output was temporarily unavailable.
      return captureRequested;
    });
  }
#endif
  /* visible cursor, as in the official hub */
  GLFWcursor *arrow = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
  if (arrow) glfwSetCursor(win, arrow);

  /* ---- Vulkan: instance with the extensions GLFW asks for, surface, device, swapchain ---- */
  std::string err;
  uint32_t nec = 0;
  const char **glfwExts = glfwGetRequiredInstanceExtensions(&nec);
  std::vector<const char *> instExts;
  for (uint32_t i = 0; i < nec; i++) instExts.push_back(glfwExts[i]);
  instExts.push_back("VK_KHR_get_surface_capabilities2");
  if (const char *e = entornoOdyssey("ODYSSEYVK_HDR10"); e && e[0] != '0') {   /* (v1.66) the HDR10 formats of a surface */
    uint32_t n = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> have(n);
    vkEnumerateInstanceExtensionProperties(nullptr, &n, have.data());
    for (const VkExtensionProperties &x : have)
      if (!std::strcmp(x.extensionName, "VK_EXT_swapchain_colorspace")) instExts.push_back("VK_EXT_swapchain_colorspace");
  }

  VkDev dev;
  /* (2.7.5) the neural plugin's viewer module, if it is installed (neural_stage.h): it says what this device needs before
     the device is made, and stops before the device goes */
  NeuralStage neuralStage;
  /* (2.8.0) the stages a frame goes through and who provides each, plugins' viewer modules among them (viewer_stages.h) */
  std::printf("[viewer] stages: %s\n", viewerstages::describe(viewerstages::table(plugins::installed(), plugins::choices())).c_str());
  if (!dev.init(instExts, &err)) {
    std::fprintf(stderr, "[error] Vulkan: %s\n", err.c_str());
    glfwDestroyWindow(win);
    rig.rateOwed = !monitorHzBack(), rig.shutDown();
    glfwTerminate();
    return 1;
  }
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  if (glfwCreateWindowSurface(dev.instance(), win, nullptr, &surface) != VK_SUCCESS) {
    std::fprintf(stderr, "[error] GLFW no pudo crear la superficie Vulkan de la ventana\n");
    glfwDestroyWindow(win);
    rig.rateOwed = !monitorHzBack(), rig.shutDown();
    glfwTerminate();
    return 1;
  }
  /* (v1.18) on the card that gives the 3D monitor's output (see VkDev::createDevice) */
  if (!opts.desktop && ui.esJuego < 0) sobreJuego(ui);
  const auto &connector = opts.output.empty() ? rig.output : opts.output;
  const std::string outputPci = ui.guestGameDepth ? guestgpu::connectedOutput(connector) : pciDeConector(connector);
  std::string pciMonitor = outputPci;
  if (ui.guestGameDepth && pciMonitor.empty()) pciMonitor = compositorcard::compositorCardPci();
  /* (v1.18) Without 3D (the pill of an ordinary screen: `--2d` without a lens or scaler) the compositor's card rules and
     not the screen's: what is captured are the compositor's frames, and they are only imported on its card. MEASURED on 28
     Nov on Rodolfo's machine (DP-7 on the RTX 5080, the compositor on the RTX 4090): the flat viewer on the 5080 opened and
     painted the pill, and each captured frame failed with «vkAllocateMemory (DMA-BUF sin modificador): sin memoria de
     dispositivo» («fuente 0.0/s»). In 3D it is not touched: there each woven frame has to come out of the monitor's card */
  /* (2.6.20) The compositor's card as the compositor reports it (linux-dmabuf main device), not boot_vga: KWin breaks ties by
     PCI path and keeps the card it started on, so boot_vga named the wrong card on Rodolfo's computer */
  if (!ui.guestGameDepth && kind == SourceKind::Capture && opts.no3d && opts.noLens && opts.noScaler)
    if (const std::string principal = compositorcard::compositorCardPci(); !principal.empty() && principal != pciMonitor) {
      std::printf("[vulkan] sin 3D: el visor va en la tarjeta del compositor (%s) y no en la de la pantalla (%s): ahi se importan los cuadros capturados\n",
                  principal.c_str(), pciMonitor.empty() ? "?" : pciMonitor.c_str());
      pciMonitor = principal;
    }
  /* (2.6.20) Offload, «ShaderBeam» (offload.h). Rodolfo: «que en ambos casos unicamente se corran en la tarjeta opuesta a la
     que hace el render actual». The beam is the last step of the weave, on every refresh, so it only leaves the card that
     draws together with the whole viewer: with it chosen for this monitor, and ShaderBeam on here, the viewer's device is
     opened on the opposite card. Each real frame then crosses once to it and each finished picture once to the card the
     monitor hangs from, which only shows it. Decided here, when the viewer starts: it cannot change cards later */
  const std::string offloadOutput = opts.output.empty() ? rig.output : opts.output;
  const std::string offloadKey = pantallas::keyOf(offloadOutput);
  g_screenKey = offloadKey;   /* (3.0.12) the frame generation's defaults of this monitor (fg_defaults.h) */
  const std::string displayCard = pciMonitor;   /* the monitor's card (the compositor's, without 3D: see above) */
  {
    const std::vector<offload::Card> cards = integ::offloadCards();
    const auto config = integ::cargar();
    bool beamHere = false, beamOn = false;
    for (const pantallas::Pantalla &p : pantallas::lista())
      if (p.conector == offloadOutput) beamHere = pantallas::digitalFlatPanelForBeam(p);
    ui.hud.state().gpu.beam = beamHere && !ui.guestGameDepth;
    std::string launchApp = ui.effectProfile();
    if (!ui.guestGameDepth && launchApp.empty() && opts.recordarApp.rfind("steam_app_", 0) == 0) launchApp = opts.recordarApp.substr(10);
    ui.hud.state().gpu.shield = !opts.desktop && integ::effectsViewerOnly(config, launchApp);
    auto chosen = ui.hud.state().gpu.shield ? offload::viewerOnly() : offload::of(offloadKey);
    if (ui.guestGameDepth) chosen = guestgpu::onDisplay(chosen);
    if (beamHere && chosen[offload::kBeam] == offload::kOther) {
      if ((!launchApp.empty() || ui.guestGameDepth) && !opts.desktop) beamOn = efectos::cargar(launchApp).haz.forOutput(false).puesto;
      else for (const char *app : {opts.desktop ? efectos::kDesktop : efectos::kVideos, opts.desktop ? efectos::kDesktop : ""})
        beamOn = beamOn || efectos::cargar(app).haz.forOutput(false).puesto;
    }
    /* (3.0.28) what draws: «Tarjeta de render» (integ::renderCard: the card games are drawn on, the monitor's when none is
       chosen). Automatic never moves the viewer; «Visor completo» chosen on the other card does, and so does ShaderBeam chosen
       there while it is on for this screen (as since 2.6.20). For the desktop the compositor's card is not guessed here */
    offload::Load load;
    load.beam = beamOn, load.beamApplies = beamHere;
    const auto drawing = ui.guestGameDepth ? ui.guestRenderPci : integ::renderCard(launchApp.empty() ? config.todos : integ::efectivo(config, launchApp));
    const offload::Plan plan = offload::plan(cards, drawing, displayCard, chosen, load);
    if (chosen[offload::kBeam] == offload::kOther && plan.second && !plan.viewerMoves)
      std::printf("[offload] ShaderBeam was chosen on the other card for this monitor, but %s: the viewer stays on the card of the monitor\n",
                  beamHere ? "ShaderBeam is off in its settings" : "ShaderBeam is not for this kind of screen");
    if (plan.viewerMoves) {
      std::printf("[offload] %s: the viewer opens on the %s at %s (%s), %s. Each real frame crosses once to it and each finished picture once "
                  "to the card of the monitor (%s), which only shows it\n",
                  chosen[offload::kViewer] == offload::kOther ? "Visor completo" : "ShaderBeam", plan.card.name.c_str(), plan.card.pci.c_str(),
                  offload::linkText(plan.card).c_str(), plan.already ? "the render card" : "the card that is not the monitor's", displayCard.c_str());
      if (plan.warn)
        std::printf("[offload] warning: the %s is on a narrow link (%s; read now: %s). Not recommended: every picture crosses through it\n",
                    plan.slow.name.c_str(), offload::linkText(plan.slow).c_str(), offload::measuredText(plan.slow).c_str());
      pciMonitor = plan.card.pci;
    }
    std::fflush(stdout);
  }
  neuralStage.attach(dev);
  if (!dev.createDevice({"VK_KHR_swapchain"}, surface, &err, -1, pciMonitor)) {
    std::fprintf(stderr, "[error] dispositivo Vulkan: %s\n", err.c_str());
    vkDestroySurfaceKHR(dev.instance(), surface, nullptr);
    glfwDestroyWindow(win);
    rig.rateOwed = !monitorHzBack(), rig.shutDown();
    glfwTerminate();
    return 1;
  }
  depthdevice::viewer.store(depthdevice::pciId(dev.pci().c_str()));
  std::printf("[vulkan] %s · %s · cola de prioridad %s%s%s\n", dev.deviceName().c_str(),
              dev.hasDmaBufImport() ? "dma-buf disponible" : "sin dma-buf", dev.prioridad().c_str(),
              dev.prioridadNota().empty() ? "" : " · ", dev.prioridadNota().c_str());
  if (pciMonitor != displayCard) {   /* (2.6.20) Offload: the opposite card was asked for */
    if (dev.pci() == pciMonitor) {
      g_offloadViewer = dev.deviceName();
    } else {
      /* a card that cannot present on this monitor's surface is not taken (VkDev::createDevice): the one it gave rules */
      std::printf("[offload] the card at %s cannot present on this monitor: the viewer stays on %s\n", pciMonitor.c_str(),
                  dev.pci().empty() ? dev.deviceName().c_str() : dev.pci().c_str());
      pciMonitor = dev.pci().empty() ? displayCard : dev.pci();
    }
    std::fflush(stdout);
  }
#ifdef HAVE_CAPTURE
  // Start ShaderHub with the device's modifiers in the first request.
  if (offerCaptureModifiers) {
    const auto modifiers = dev.modificadoresDe(VK_FORMAT_B8G8R8A8_UNORM);
    cap.modificadores(modifiers);
    std::printf("[capture startup] offering %zu DMA-BUF modifiers\n", modifiers.size());
    startupCapture.start(cap, startWindowCapture);
  }
#endif

  VkWeave wv;
  /* (3.5.6) Neural Forge's finished frames: made the first time an armed game is shown, closed before the device */
  std::unique_ptr<forgesink::Importer> forgeImporter;
  std::unique_ptr<forgesink::Source> forgeSource;
#ifdef HAVE_CAPTURE
  const auto acceptedCapture = [&](const CapturedFrame &frame, neuralviewer::Feed feed = neuralviewer::Feed::Capture, long producer = 0) {
    // Source changes matter even for captures omitted from the optional frame trace.
    neuralStage.original(opts.captureUuid, {feed, frame.sequence, producer});
    // Frame identity is also needed by presentation feedback without a trace file.
    // A held source and repeated presentations of a generated slot are one picture.
    if (!traceFrames && opts.desktop) return frame_trace::Capture{};
    const frame_trace::Capture identity{frame.sequence, frame.processingStartedAt};
    wv.identifyPendingCapture(identity);
    if (traceFrames) frameTrace.accept(identity);
    return identity;
  };
#endif
  /* (v1.18) the videos' frame generation (fgvideo.h): `fg_video` of serve.conf (0 = no, 2 to 4 = the multiplier), looked at
     every 2 s; only with a capture that is not a game. If it fails, it is turned off for the session */
  Stretch stretch;   /* (v1.70) */
  FgVideo fgVideo;
  guestgpu::Balance guestBalance;
  std::map<std::string, guestgpu::Memory> guestMemory;
  std::map<std::string, std::string> guestUuids;
  /* (3.1.4) the game's motion vectors for Weft (src/game_motion.h, capa/motion_share.h), and Fluidez › Avanzado's «Menos
     cuadros generados en giros rápidos» (`weft_motion_guard`, on unless «no»). SPATIALHUB_WEFT_MOTION=0 leaves the vectors
     out (the layer then copies none either) */
  gamemotion::Reader gameMotion;
  static const bool gameMotionOff = [] {
    const char *e = std::getenv("SPATIALHUB_WEFT_MOTION");
    return e && e[0] == '0';
  }();
  /* (3.2.22) and the game's own depth of each real frame (src/game_depth_reader.h), paired by the number its field of
     vectors carries: Weft tells what hides what by it. By default it reads what the layer is already copying for the 3D
     (nothing more is asked of the game); SPATIALHUB_WEFT_DEPTH=ask has the layer copy it for Weft alone too (3D off), and
     =0 leaves it out */
  gamedepth::Reader weftDepth;
  gamedepth::Map weftDepthMap;
  int32_t capturedDepthPid = 0;
  std::string directPidWindow;
  static const int weftDepthMode = [] {
    const char *e = std::getenv("SPATIALHUB_WEFT_DEPTH");
    return !e || !*e ? 1 : e[0] == '0' ? 0 : std::strcmp(e, "ask") == 0 ? 2 : 1;
  }();
  bool weftMotionGuard = true;
  int fgVideoMult = 0;
  bool fgVideoRoto = false;
  double fgVideoMirado = -10.0;
  /* (2.6.17) who generates: MAKO FG's host (videos only) or Weft (weft.h), which also goes over a game when it is that game's
     model (weft_profile.h); and whether the viewer presents Weft's frames in Mailbox (fg_pacing.h) */
  FgVideo::Engine fgEngine = FgVideo::Engine::Mako;
  bool fgOverGame = false, fgManualBatch = false;
  const char *gameSyncSetting = std::getenv("SPATIALHUB_WEFT_GAME_SYNC");
  const bool syncGames = !gameSyncSetting || std::strcmp(gameSyncSetting, "0") != 0;
  bool pacedGame = false;
  int weftNeuralTarget = 0;
  /* how the viewer presents Weft's frames: 0 FIFO, 1 Mailbox, 2 FIFO just in time (fg_pacing.h, JustInTime), whose clock this is */
  int fgPresent = 0;
  fgpacing::JustInTime fgJit;
  bool fgJitBroken = false;
  double fgJitHz = 0;
  /* (2.6.17) on a CRT (a screen under 100 Hz, or a 4:3 one) Weft fills to the refresh, always: a frame for each refresh, made
     for its moment, and no multiplier (fg_pacing.h, Filler). Rodolfo: «eso siempre en CRT» */
  bool fgFill = false;
  bool fgAdaptive = false;   /* (3.0.12) Weft's «Adaptativo» target (fg_pacing.h, Adaptive), and how it presents for it */
  int fgAdaptivePresent = 0;
  double fgLimitHz = 0;
  bool fgAdaptiveFill = false, fgPhysicalCrt = false, fgFullSix = false;
  int fgEvery = 1;   /* filling: a frame for each refresh, or for one in two (the target chosen on a screen that is not a CRT) */
  /* a new real frame (the one that just entered the lattice), to MAKO FG or to Weft */
  /* (2.7.5) THE NEURAL PASS (neural_stage.h), first of all on a frame that has just arrived: what it makes takes the source's
     place before frame generation is given it, so Weft's and MAKO FG's frames are generated from the edited ones and carry
     the edit along their own flow: one run of the network per SOURCE frame. What the viewer is over says whose settings
     hold: the desktop's, a video's or a game's (SPATIALHUB_NEURAL_VIEWER_CONTENT says it for a test) */
  if (neuralStage.start(dev)) wv.setNeuralStage(&neuralStage);
  {   /* (2.7.5) the screen's own settings on any screen but the 3D monitor (the CRT, a second monitor) */
    const auto displays = pantallas::lista();
    bool is3d = false;
    std::string label;
    double aspect = 0.0;
    for (const pantallas::Pantalla &p : displays)
      if (p.conector == g_pantallaVisor) {
        is3d = p.clase == pantallas::Con3D;
        label = p.rotulo();
        if (p.alto > 0) aspect = double(p.ancho) / p.alto;
      }
    const std::string key = is3d || g_pantallaVisor.empty() ? std::string() : pantallas::keyOf(g_pantallaVisor, displays);
    int wideFollow = -1;
    if (neuralfovea::ultrawide(aspect))
      wideFollow = is3d || neuralfovea::read(offloadKey, aspect).webcam ? neuralfovea::Head : neuralfovea::Depth;
    neuralStage.setScreen(key, wideFollow);
    neuralStage.viewerOnly(ui.guest != guestwin::Kind::None || ui.hud.state().gpu.shield);
    neuralStage.setOutput(g_pantallaVisor, label.empty() ? g_pantallaVisor : label, offloadKey, outputPci);
    g_neuralScreenKey = key;
    if (!key.empty()) std::printf("[neural-viewer] on %s: this screen's own sections (@%s)\n", g_pantallaVisor.c_str(), key.c_str()), std::fflush(stdout);
  }
  auto neuralContent = [&]() -> int {
    static const int forced = [] {
      const char *e = std::getenv("SPATIALHUB_NEURAL_VIEWER_CONTENT");
      return !e ? -2 : !std::strcmp(e, "desktop") ? 0 : !std::strcmp(e, "video") ? 1 : !std::strcmp(e, "game") ? 2 : -2;
    }();
    if (forced != -2) return forced;
    if (opts.desktop) return neuralviewer::Desktop;
    sobreJuego(ui);
    return ui.gameRelief() ? (int)neuralviewer::Game : ui.esJuego == 0 ? (int)neuralviewer::Video : -1;   /* -1: not known yet, nothing runs */
  };
  /* the settings, and who acts inside a game (never two neural passes on one picture): with every frame and once a turn */
  auto neuralLook = [&]() -> int {
    const int content = neuralContent();
    if (!neuralStage.running()) {
      wv.setNeuralContent(content);
      return -1;
    }
    static double pidAt = -10.0;
    static long gamePid = 0;
    const double t = glfwGetTime();
    if (ui.outsideOnly) gamePid = 0;
    else if (t - pidAt >= 1.0 || t < pidAt) pidAt = t, gamePid = depthmem::layerPid();
    static const bool nativeModel = [] {
      const char *s = std::getenv("SPATIALHUB_WEFT_NATIVE_NEURAL");
      return s && s[0] == '1';
    }();
    const bool withWeft = !nativeModel && !fgVideoRoto && fgVideoMult >= 2 && fgEngine == FgVideo::Engine::Weft;
    const bool highRateVideo = withWeft && content == neuralviewer::Video && !fgOverGame;
    // Scale only the network on the real source, before interpolation. Game
    // pacing has narrower GPU and display requirements than this option.
    const bool optimizeGame = withWeft && syncGames && weftNeuralTarget > 0 && fgOverGame && content == neuralviewer::Game;
    const VkImg *source = optimizeGame ? wv.fuenteReal() : nullptr;
    neuralStage.gameModelScale(source ? weftneural::modelScale(source->w, source->h, weftNeuralTarget) : 0.f);
    if (!highRateVideo) neuralStage.videoModelLimit(1.0f);
    else if (const VkImg *frame = wv.fuenteReal())
      neuralStage.videoModelLimit(neuralviewer::videoModelLimit(frame->w, frame->h, g_hzPanel));
    neuralStage.look(content, content == neuralviewer::Game ? (ui.effectProfile().empty() ? ui.gameKey : ui.effectProfile()) : std::string(), gamePid, t);
    const int capturedContent = kind == SourceKind::Capture && !opts.desktop ? content : -1;
    const bool budget = neuralviewer::budgetGameOriginals(capturedContent, g_directOn || g_forgeSinkOn,
                                                          neuralStage.gameHandoff() != neuraloffload::ViewerHandoff::None);
    wv.setNeuralContent(content, budget ? g_hzPanel : -1.0);
    return content;
  };
  auto neuralReal = [&](VkFormat format) {
    const int content = neuralLook();
    return content >= 0 && wv.neuralSource(content, format);
  };
  auto fgVideoReal = [&](VkFormat formato, frame_trace::Capture capture = {}, uint64_t directNs = 0) {
    capture.neuralEdited = neuralReal(formato);
    if (fgVideoMult < 2 || fgVideoRoto || !(fgOverGame ? (sobreJuego(ui) || ui.guestGameDepth) : seguroNoJuego(ui))) return;
    std::string efg;
    const VkImg *real = wv.fuenteReal();
    /* (v1.78) with ShaderBeam by itself, room for the ones made to measure (haz::madeTimes) */
    const bool byItself = wv.hazEncendido() && wv.hazAjustes().porSiSolo();
    /* (3.0.22) in Mailbox, room for the multiplier's whole count: locked to the refresh, a batch's points are all generated
       (fg_pacing.h, locked) */
    bool bien = real && fgVideo.preparar(dev, real->w, real->h, fgVideoMult, formato, &efg, byItself ? haz::kMostMade : fgPresent == 1 ? fgVideoMult : 0, fgEngine,
                                         fgFill);
    const std::vector<float> made = wv.hazPuesto() && byItself && wv.hazDrive().made ? haz::madeTimes(wv.hazDrive().into, wv.hazDrive().each) : std::vector<float>();
    /* (2.7.5) over a video, a frame that is the same picture as the one before is not a real frame (fgvideo.h) */
    if (bien) {
      fgVideo.manualBatch(fgManualBatch && made.empty() ? fgVideoMult : 0);
      if (fgFullSix) fgVideo.refreshRate(g_hzPanel);
    }
    fgVideo.watchRepeats(!fgOverGame && (!wv.hazEncendido() || wv.hazAjustes().automaticTiming() ||
                                        (wv.hazAjustes().modo == haz::Crt && haz::wholeScan(wv.hazRefrescos()))));
    /* (3.0.12) the adaptive target: the multiplier is its ceiling, the screen's refresh its target. Just in time is FIFO's pace */
    if (bien && fgEngine == FgVideo::Engine::Weft)
      fgVideo.adaptive(fgAdaptive && !fgFill, g_hzPanel, g_hzPanel, fgAdaptivePresent == 1 ? fgpacing::Present::Mailbox : fgpacing::Present::Fifo);
    /* (3.1.4) over a game, the game's field for this real frame (the newest whole one: game_motion.h, Reader::take) */
    if (bien && fgEngine == FgVideo::Engine::Weft) {
      float steps = 0.0f;
      const gamemotion::Field *field = nullptr;
      /* (3.5.6) Neural Forge's finished frames reach us 3-5 frames after the game drew them: the game's motion and depth, paired
         by time, would belong to later frames. Weft uses its own motion meanwhile (follow-up: pair through the present map) */
      static bool forgeWeftSaid = false;
      if (g_forgeSinkOn && fgOverGame && !gameMotionOff && !forgeWeftSaid) {
        forgeWeftSaid = true;
        std::printf("[forge-sink] Weft uses its own motion while Neural Forge's frames are shown\n");
        std::fflush(stdout);
      }
      if (fgOverGame && !ui.outsideOnly && !ui.guestGameDepth && !gameMotionOff && !g_forgeSinkOn) {
        const double t = glfwGetTime();
        gameMotion.poll(t, true);
        field = gameMotion.take(t, fgVideo.pace() > 0.0 ? 1.0 / fgVideo.pace() : 1.0 / 30.0, &steps);
      }
      fgVideo.gameMotion(fgOverGame, field, steps, weftMotionGuard && fgAdaptive);
      /* (3.2.22) and that frame's depth, by the number its field carries */
      const gamedepth::Map *depth = nullptr;
      if (fgOverGame && !ui.outsideOnly && !ui.guestGameDepth && !g_forgeSinkOn && weftDepthMode != 0) {
        /* The direct-frame lookup also identifies the game inside a captured Gamescope window over PipeWire. */
        const int32_t owner = !opts.desktop && !wv.mediaFuente() && opts.captureUuid == directPidWindow ? capturedDepthPid : 0;
        weftDepth.poll(glfwGetTime(), weftDepthMode == 2, owner);
        int fieldsOld = 0;
        uint64_t presents = 0;
        const uint64_t number = gameMotionOff ? 0 : gameMotion.takenDepth(owner, &fieldsOld, &presents);
        if (number && weftDepth.take(number, fieldsOld, weftDepthMap, presents)) {
          depth = &weftDepthMap;
        } else if (!number && !field && owner && (directNs || capture.sequence)) {
          const auto at = std::chrono::duration_cast<std::chrono::nanoseconds>(capture.received.time_since_epoch()).count();
          const uint64_t ns = directNs ? directNs : (at > 0 ? uint64_t(at) : 0);
          const double fps = fgVideo.pace() > 0.0 ? fgVideo.pace() : 30.0;
          if (weftDepth.takeTimed(ns, uint64_t(1.5e9 / std::clamp(fps, 15.0, 240.0)), weftDepthMap))
            depth = &weftDepthMap;
        }
      }
      fgVideo.gameDepth(depth);
    }
    if (bien) bien = fgVideo.nuevoReal(*real, glfwGetTime(), &efg, made.empty() ? nullptr : &made, capture);
    if (!bien) {
      fgVideoRoto = true;
      fgVideo.cerrar();
      wv.setFuenteGenerada(VK_NULL_HANDLE);
      if (fgEngine == FgVideo::Engine::Weft) std::printf("[weft] off for this session: %s\n", efg.c_str());
      else std::printf("[fg-video] off for this session: %s\n", efg.c_str());
      std::fflush(stdout);
    }
  };
  if (entornoOdyssey("ODYSSEYVK_HDR10")) {   /* (v1.66) the panel's colours, those of its EDID */
    float m[9];
    const std::string output = opts.output.empty() ? rig.output : opts.output;
    if (panelcolour::ofOutput(output.empty() ? conectorConEdid("G90XF") : output, m)) {
      wv.setPanelColours(m);
      std::printf("[hdr10] sRGB red, green and blue in this panel: %.3f %.3f %.3f · %.3f %.3f %.3f · %.3f %.3f %.3f\n", m[0], m[3], m[6], m[1], m[4], m[7], m[2],
                  m[5], m[8]);
    } else {
      wv.setPanelColours(panelcolour::kToBt2020);
      std::printf("[hdr10] the screen's EDID does not say its colours: converted to BT.2020\n");
    }
  }
  /* ODYSSEYVK_PRUEBA_ESCENAS=1 (workshop): the desktop's variant of the shader over a test source, to dump what Full 3D
     paints (its depth view, with --fixed-map) without a desktop session. With "media", the video that can return to the
     desktop: both sets of pipelines, drawing with the video's */
  const char *sceneTest = entornoOdyssey("ODYSSEYVK_PRUEBA_ESCENAS");
  const bool likeReturn = sceneTest && std::string_view(sceneTest) == "media";
  wv.withScenes(opts.desktop || opts.desktopReturn || sceneTest, !opts.desktop && (!sceneTest || likeReturn));
  if (hdrChosen) {
    wv.setScreenHdr(rig.panelHdr != 0);
    hdrWatch.start(opts.output.empty() ? rig.output : opts.output, rig.panelHdr);
  }
  if (!wv.init(dev, surface, fbW, fbH, &err)) {
    std::fprintf(stderr, "[error] trazador Vulkan: %s\n", err.c_str());
    vkDestroySurfaceKHR(dev.instance(), surface, nullptr);
    glfwDestroyWindow(win);
    dev.destroy();
    rig.rateOwed = !monitorHzBack(), rig.shutDown();
    glfwTerminate();
    return 1;
  }  marcaArranque("vulkan");

  wv.setPanelPixels(fbW, fbH);
  if (!std::getenv("ODYSSEYVK_LENTE")) {   /* `lente = pitch slant d n` in serve.conf */
    const auto sc = ajuste::leerServeConf();
    if (const auto it = sc.find("lente"); it != sc.end()) ::setenv("ODYSSEYVK_LENTE", it->second.c_str(), 1);
  }
  const supported::Monitor &row = *pantallas::monitorOf(opts.output.empty() ? rig.output : opts.output);
  bool lensGiven = false;
  wv.setField(lensOfThisUnit(&lensGiven, row), EyePose{opts.eyeX, opts.eyeY, opts.eyeZ});
  if (std::getenv("ODYSSEYVK_LENTE"))
    std::printf("[trama] lente = %s: %s\n", std::getenv("ODYSSEYVK_LENTE"),
                lensGiven ? "the lens of this unit" : "not understood, the one of the code goes on");
  if (!row.lensMeasured)
    std::printf("[trama] %s is on trial: nobody has measured its lens, so the weave starts from the Odyssey's numbers with a "
                "pixel of %.5f cm; `lente = pitch slant d n` in serve.conf changes them\n", row.name, row.pxPcm);

  /* converter of normal video to 3D: the depth network runs in this same thread, but only every several frames. Measured:
     some 7 milliseconds with the NVIDIA card, and the budget per frame in 3D mode is 8, so doing it every frame would sink
     the image rate. */
  /* (v1.16) what is counted and seen without ONNX Runtime too (the [fps] log line, the stutters, the FPS box, Depth and the
     support plane): before, it lived inside the network's block and without it it did not compile */
  long long convHechas = 0;
  [[maybe_unused]] depth_continuity::GameProbe gameProbe;
  [[maybe_unused]] unsigned seenMissingCuts = 0;
  [[maybe_unused]] double videoGainUntil = -1.0;
  [[maybe_unused]] long long convFallos = 0;
  [[maybe_unused]] int netRestarts = 0;         /* (3.2.40) times the network's own process was started again, and when */
  [[maybe_unused]] double netRestartAt = -1e9;
  [[maybe_unused]] GamePresentRate flatGamePresents;
  g_gamePresentFps = -1.0f;
  [[maybe_unused]] double convMs = 0.0, ultimaEstim = 0.0;
  /* measurement of the loop (ODYSSEYVK_MEDIR): times of reading the small copy and of uploading the map, and frames that
     miss a refresh */
  double medLeeMs = 0.0, medSubeMs = 0.0, medUltimo = 0.0;
  long long medLeeN = 0, medSubeN = 0, medLentos = 0;
  /* The stutters (v1.11), every 5 s in the [fps] line: whether the one that gets stuck is the game (gaps between its
     frames) or the viewer (turns whose work does not fit in a refresh, presentations that wait for the card, reading the
     small copy or uploading the map). */
  double medLeeMax = 0.0, medSubeMax = 0.0;
  double tirFuenteUlt = 0.0, tirFuenteMax = 0.0, tirTrabajoMax = 0.0, tirPresentaMax = 0.0, tirPresentaUlt = 0.0,
         tirPresentaHueco = 0.0, tirTrabajo0 = 0.0, tirRedMs = 0.0;
  long long tirFuenteN = 0, tirFuenteHuecos = 0, tirTrabajoLargos = 0, tirPresentaLargas = 0, tirRedN = 0;
  /* (v1.13) for the FPS box with the standard model (without DLSS): the game's new frames that arrive, counted without
     stopping (those above are set to 0 on each line of the log) */
  [[maybe_unused]] long long cuentaFuente = 0;   /* without the network it is not read */
  bool apoyoAuto = true;      /* A manual depth change overrides the network's support plane. */
  [[maybe_unused]] int profundidadVista = ui.hud.state().depth;   /* without the network it is not read */
  plugindepth::Observers depthObservers;
  depthObservers.open(!ui.hud.state().sin3D);
  // A flat capture only needs depth while an active effect or a preview reads it.
  const bool esShaderHub = !opts.desktop && ui.hud.state().pastilla2D;
  ui.serviceGuide = std::getenv("ODYSSEYVK_MAIN_HUB_GUIDE") != nullptr;
  bool shRend = esShaderHub && shaderhub::rendimiento();
  ui.hud.state().p2dRendimiento = shRend;
  [[maybe_unused]] bool convPendiente = false;
  /* (3.2.42) Asked for a normal video in 3D and no converter: flat 2D, never the split format. Rodolfo, 12 Dec 2026, with the
     depth network failing to open: the game remembered as «video normal a 3D» came up woven as side by side, a single picture
     cut in two and shown one half to each eye, and pressing «video normal (2D a 3D)» on the pill again left it so. Without a
     depth map there is no relief to give a 2D picture; shown as it is, it can at least be played. The 3D comes back with the
     converter (the pill's button, the C key) or with the format keys */
  ui.pidioNormal = opts.conver;
  [[maybe_unused]] auto sinConversor = [&](const char *why) {
    /* only over what was said to be a normal video: a real side by side (the C key over it), the softened split video (its
       source IS two pictures), ShaderHub's flat pill and the performance mode (depth for effects, no relief) keep their own */
    if (!ui.pidioNormal || wv.mediaFuente() || esShaderHub || shRend) return;
    ui.convInfo = false;
    if (ui.hud.state().weaveOn) {
      ui.hud.state().weaveOn = false;
      std::printf("[formato] 2D plano: no converter (%s), and a normal video woven as side by side is one picture cut in two\n", why);
      std::fflush(stdout);
    }
    ui.extraInfo = idioma::tr("sin conversor de vídeo normal: se ve en 2D plano"), ui.extraHasta = glfwGetTime() + 10.0;
#ifdef HAVE_ORT
    /* (3.6.28) ONNX Runtime is opened at run time (ort_runtime.h): when it is the library that is not there, or one older
       than this program, that is what is told, since downloading a network would not bring the converter back */
    switch (DepthNet::runtime()) {
      case DepthNet::Runtime::Missing: ui.extraInfo = idioma::tr("falta ONNX Runtime: el vídeo normal se ve en 2D plano"); break;
      case DepthNet::Runtime::TooOld: ui.extraInfo = idioma::tr("ONNX Runtime desactualizado: el vídeo normal se ve en 2D plano"); break;
      default: break;
    }
#endif
  };
#ifdef HAVE_ORT
  DepthNet red;
  red.setImageOnly(shRend);
  /* the performance mode (experimental branch): how far the relief's gain, the per-eye caps and the head's parallax are
     exaggerated without a network. By default the «medium» preset (rendimiento.h); the pill's presets change them live. */
  auto numEntorno = [](const char *nombre, float defecto, float lo, float hi) {
    const char *e = entornoOdyssey(nombre);
    std::string t = e ? e : "";
    for (char &c : t)
      if (c == ',') c = '.';
    const float v = t.empty() ? defecto : (float)std::atof(t.c_str());
    return (v >= lo && v <= hi) ? v : defecto;
  };
  const rendimiento::Preajuste &pf = rendimiento::kPreajustes[rendimiento::kDeFabrica];
  float exGanancia = numEntorno("ODYSSEYVK_SIN_RED_RELIEVE", pf.ganancia, 0.5f, 2.0f);
  float exTopes = numEntorno("ODYSSEYVK_SIN_RED_TOPES", pf.topes, 1.0f, 4.0f);
  /* with the network (experimental branch): the per-eye caps multiplied (`exp_topes_red`). MEASURED 26 Nov with the
     network's maps: with Depth at 100 and `relieve = 2,00`, at x1 85 % of the frame sticks to the inner cap and between the
     eyes there are only ~11 px of relief; at x2.75, 58 % and ~47 px; at x4, 32 % and ~71 px. With the automatic plane,
     x2.75 leaves 2 % stuck and ~81 px. */
  float exTopesRed = numEntorno("ODYSSEYVK_TOPES_RED", 1.0f, 1.0f, 4.0f);
  /* only the workshop sets it (see the reach, below); without the variable the viewer computes it */
  static const bool kTopesRedFijos = entornoOdyssey("ODYSSEYVK_TOPES_RED") != nullptr;
  double exParalaje = numEntorno("ODYSSEYVK_SIN_RED_PARALAJE", pf.paralaje, 1.0f, 4.0f);
  std::vector<uint8_t> chico, mapa;
  bool convActivo = opts.conver;
  if (esShaderHub) {
    convActivo = false, convPendiente = true;
    std::printf("[conversor] ShaderHub: waiting for a depth effect or preview\n");
    std::fflush(stdout);
  }
  /* smoothed split video from the start: the converter only sees the left image */
  wv.setMediaFuente(opts.suave && opts.conver);
  /* fine edges (v0.89), the default. `cantos = viejo` in serve.conf (ODYSSEYVK_CANTOS=viejo) goes back to the earlier
     per-eye distribution of the map, to compare on the panel. */
  if (const char *e = entornoOdyssey("ODYSSEYVK_CANTOS")) g_cantosFinos = !(e[0] == 'v' || e[0] == 'V' || e[0] == '0');
  wv.setCantosFinos(g_cantosFinos);
  /* With the fine edges the map is not widened: the 3-point dilation (22 pixels) was there so that the object did not leave
     its border behind, and in exchange it carried a strip of background along. Now the shader puts the edge in its place,
     pixel by pixel. ODYSSEYVK_DILATAR forces it (workshop). */
  if (g_cantosFinos && !entornoOdyssey("ODYSSEYVK_DILATAR")) red.setDilatar(0);
  std::printf("[conversor] cantos: %s\n",
              g_cantosFinos ? "finos (el canto del mapa se afina con el color de la imagen y cada ojo busca su vista)"
                            : "los de antes (el mapa ensanchado y repartido por ojo; `cantos = viejo`)");
  /* signs and subtitles resting on the screen's plane (ODYSSEYVK_TEXTO=0 to turn it off) */
  bool textoAncla = opts.textoPanel != 0;
  if (const char *e = entornoOdyssey("ODYSSEYVK_TEXTO"))
    textoAncla = !(e[0] == '0' || e[0] == 'n' || e[0] == 'N');
  /* Layers by depth: serve.conf's `fondo` and `frente` arrive as environment and are the starting point of the `j`/`k` keys
     (what is behind) and `u`/`i` (what is in front), so that the first keystroke goes on from what was adjusted and not
     from 1.0. */
  const auto ganArranque = [](const char *nombre, float &destino) {
    const char *e = std::getenv(nombre);
    if (!e) return;
    const float v = (float)std::atof(e);
    if (v >= 0.2f && v <= 2.0f) {
      destino = v;
      std::printf("[conversor] capa %s = %.2f\n", strstr(nombre, "FONDO") ? "fondo" : "frente", (double)v);
    }
  };
  ganArranque("ODYSSEYVK_GAN_FONDO", ui.tune.ganFondo);
  ganArranque("ODYSSEYVK_GAN_FRENTE", ui.tune.ganFrente);
  /* Push per layer (`empuje_fondo` / `empuje_frente` in serve.conf), in panel points: the same arrangement, starting point
     of the `h`/`l` keys (what is behind) and `y`/`o` (what is in front). */
  const auto empArranque = [](const char *nombre, float &destino) {
    const char *e = std::getenv(nombre);
    if (!e) return;
    const float v = (float)std::atof(e);
    if (v >= -15.0f && v <= 15.0f) {
      destino = v;
      std::printf("[conversor] empuje %s = %+.1f puntos\n",
                  strstr(nombre, "FONDO") ? "fondo" : "frente", (double)v);
    }
  };
  empArranque("ODYSSEYVK_EMP_FONDO", ui.tune.empFondo);
  empArranque("ODYSSEYVK_EMP_FRENTE", ui.tune.empFrente);
  int convSalto = 0;
  int cadaConv = opts.convEach;
   /* The network may take hundreds of ms if it lands on the CPU (when both cards are full). So as not to freeze the frame,
      the estimation runs in its own thread: here the image is only reduced on the card and the copy sent to it; the map
      comes back when it is finished and is uploaded in this thread, which is Vulkan's owner. */
   /* The network's thread. Since v0.69 it is ONE thread that lives the whole session and waits for work: before, one was
     created per estimation, and with it its OpenMP team (the guided filter and the hole filling go with `omp parallel`),
     which was put together and thrown away twenty times per second. */
   struct HiloRed {
     std::thread hilo;
     std::mutex candado;
     std::condition_variable aviso, libre;
     struct Trabajo {
       DepthNet *red = nullptr;
       std::vector<uint8_t> copia;
       int sz = 0;
       bool apoyar = false;
       float ganancia = 0.0f, apoyoFijo = -1.0f;
       bool juego = false;   /* the window is a game: the signs, with the games' rule (v1.13) */
       game_depth::GuideCapture guideCapture;
     } trabajo;
     bool hayTrabajo = false, enCurso = false, salir = false;
     std::vector<uint8_t> mapa;   /* map finished and waiting to be uploaded */
     std::vector<uint8_t> mapaRG; /* the same one, already distributed per eye and with the holes filled (v0.69) */
    int rgW = 0, rgH = 0;        /* (v1.43) its size: the map's, or the fine one's (DepthNet::fineMap) */
     std::vector<uint8_t> mascara; /* grid of detected signs, to be able to see it */
     std::vector<uint8_t> saliencia; /* this map's saliency grid (v1.12, debug view) */
     int salLado = 0;
     MemoriaTexto memoriaTexto;    /* the signs' support from one map to the next (v0.74); only the thread touches it */
     /* (v1.13, phase 3c) the game's HUD to the screen's plane: whether its mask arrives and how much it covers (only the
        thread) */
     bool hudPuesto = false;
     double hudAviso = 0.0;
     /* (3.0.16) the covered scene: its memory from one map to the next and when it was last logged (only the thread) */
     covered_depth::Memory coveredMemory;
     double coveredLogAt = 0.0;
     bool coveredLogged = false;
     int mw = 0, mh = 0;
     float textoFrac = 0.0f;      /* share of the map that rested on the screen */
     std::string error;
     float ms = 0.0f;
     bool terminado = false;
     bool ocupado = false;        /* only the viewer's thread touches it */
     ~HiloRed() {
       {
         std::lock_guard<std::mutex> g(candado);
         salir = true;
       }
       aviso.notify_all();
       if (hilo.joinable())
         hilo.join();
     }
     /* staying still until the map in the air ends: needed before changing networks */
     void esperar() {
       std::unique_lock<std::mutex> g(candado);
       libre.wait(g, [this] { return !hayTrabajo && !enCurso; });
       terminado = false;
       ocupado = false;
     }
     void bucle() {
       std::vector<uint8_t> asEstimated;
       for (;;) {
         Trabajo t;
         {
           std::unique_lock<std::mutex> g(candado);
           aviso.wait(g, [this] { return hayTrabajo || salir; });
           if (salir) return;
           t = std::move(trabajo);
           hayTrabajo = false;
           enCurso = true;
         }
         std::vector<uint8_t> m;
         std::string e;
         const bool ok = t.red->estimate(t.copia.data(), t.sz, t.sz, m, &e, t.guideCapture);
         float frac = 0.0f;
         std::vector<uint8_t> mk, sal;
         int gw = 0, gh = 0, sLado = 0;
         if (ok) t.red->rejillaSaliencia(sal, sLado);   /* 4 KB: it is always copied, it is only uploaded if it is being looked at */
         // Only the still-image fine map needs an unmodified copy. Regular
         // moving frames never compare the map with its pre-overlay values.
         const int nFoto = t.red->size();
         const uint8_t *fine = nullptr;
         int fw = 0, fh = 0;
         const bool hasFine = ok && g_cantosFinos && t.red->usandoJuego() &&
                              m.size() == size_t(nFoto) * nFoto && t.copia.size() >= m.size() * 4 &&
                              t.red->fineMap(&fine, &fw, &fh);
         if (hasFine) asEstimated = m;
         const bool foto = ok && m.size() == (size_t)nFoto * nFoto && t.copia.size() >= m.size() * 4 && g_fotoMapa.exchange(false);
         if (foto) guardaFoto("crudo.pgm", m.data(), nFoto, 1), guardaFoto("guia.ppm", t.copia.data(), nFoto, 4);
         /* (v1.33) With the game's own depth, without the signs' detector: that depth is exact and the HUD carries its
            mask. MEASURED with Stray's stored map: it took as text a box of 274 x 119 (of 2000) in the railing's corner and
            moved it up to 59 levels of 255; in their log it comes and goes, from 0 to 4.5 % of the frame.
            ODYSSEYVK_ROTULOS_JUEGO=1 leaves it as before */
         static const bool kRotulosJuego = [] {
           const char *e = entornoOdyssey("ODYSSEYVK_ROTULOS_JUEGO");
           return e && e[0] == '1';
         }();
         const bool sinRotulos = ok && t.red->usandoJuego() && !kRotulosJuego;
         if (sinRotulos) memoriaTexto = MemoriaTexto{};
         if (ok && t.apoyar && !sinRotulos && !(t.juego && hudPlano() && excludeSmallHud())) {
           /* the subtitles and any text: they go to the screen's plane so that they do not slide with the head. It is done
              here, with the same photo that generated this map. The memory is not thrown away on shot changes: a subtitle
              that crosses the cut stays still and stays resting, and the rest stops being still and leaves by itself within
              two maps. */
           frac = anclarTexto(t.copia.data(), t.sz, t.sz, m, t.red->autoPlane(), 8, &mk, &gw, &gh, &memoriaTexto,
                              t.juego, t.red->sinRed() != 0 && !t.red->usandoJuego() && !t.red->menuActive());
         }
         if (foto) guardaFoto("rotulos.pgm", m.data(), nFoto, 1);
         /* (3.0.16) THE SCENE UNDER A MENU. The game's depth is the 3D scene's, drawn before the interface: a card or a
            menu over the scene covers it in the picture but not in the depth, and what is behind the card pushed the card
            forward in its shape. MEASURED with NINJA GAIDEN 2 Black's item card (7 Dec): Ryu and the creature under the
            card's bottom half were an irregular near patch on the parchment, next to «Detalles». A near blob whose depth
            steps have no colour edge in this same frame's copy goes back to the surface around it (covered_depth.h).
            ODYSSEYVK_COVERED_DEPTH=0 leaves the game's depth as it comes */
         static const bool kCovered = [] {
           const char *e = entornoOdyssey("ODYSSEYVK_COVERED_DEPTH");
           return !(e && e[0] == '0');
         }();
         if (ok && t.juego && t.red->usandoJuego() && kCovered && m.size() == (size_t)t.red->size() * t.red->size() &&
             t.copia.size() >= m.size() * 4) {
           const covered_depth::Result cr =
               covered_depth::flattenHidden(m, t.red->size(), t.copia.data(), 4, {}, &coveredMemory);
           const double ahoraS = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
           const bool some = cr.share >= 0.005f;
           if (some != coveredLogged || (some && ahoraS - coveredLogAt > 10.0)) {
             if (some)
               std::printf("[covered] %.1f%% of the game's depth is not in the picture (%d of %d near blobs, the least "
                           "seen at %.0f%%): it goes back to the surface around it\n",
                           cr.share * 100.0f, cr.hidden, cr.blobs, cr.worstSupport * 100.0f);
             else
               std::printf("[covered] the game's depth is all in the picture again\n");
             std::fflush(stdout);
             coveredLogged = some;
             coveredLogAt = ahoraS;
           }
         } else if (!coveredMemory.weight.empty()) {
           coveredMemory = covered_depth::Memory{};
         }
         // Apply screen-space overlays last. Hidden-scene cleanup must never
         // interpret a flattened HUD patch as a piece of scene geometry.
         /* (v1.13, phase 3c) the game's HUD, with its exact mask (the layer reads the image where the game draws it): to
            the screen's plane, like a sign. Without it (another game, ODYSSEYVK_HUD=0) nothing changes */
         /* `hud_plano = no` in serve.conf (ODYSSEYVK_HUD_PLANO=0): the HUD keeps the relief of what it has behind */
         if (ok && t.juego && hudPlano() && m.size() == (size_t)t.red->size() * t.red->size()) {
           std::vector<uint8_t> hud;
           int hw = 0, hh = 0, fw = 0, fh = 0;
           const bool hay = t.red->mascaraHud(hud, hw, hh, &fw, &fh);
           const float fracHud = hay ? aplicarHud(m, t.red->size(), t.red->autoPlane(), hud, hw, hh, excludeSmallHud()) : 0.0f;
           t.red->setHudFrac(hay ? fracHud : -1.0f);
           const double ahoraS = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
           if (hay != hudPuesto || (hay && ahoraS - hudAviso > 10.0)) {
             if (hay)
               std::printf("[hud] el HUD del juego al plano de la pantalla: %.1f%% del mapa (su capa %dx%d, mascara %dx%d)\n",
                           fracHud * 100.0f, fw, fh, hw, hh);
             else
               std::printf("[hud] sin la mascara del HUD del juego\n");
             std::fflush(stdout);
             hudPuesto = hay;
             hudAviso = ahoraS;
           }
         }
         /* (v1.15) what other layers put on top of the game (vkDaedalus's whole menu, MangoHud's corner or that of
            vkDaedalus's HUD): to the screen's plane, like the HUD; otherwise they would take the scene's relief */
         if (ok && t.juego && m.size() == (size_t)t.red->size() * t.red->size()) {
           std::vector<ajenas::Zona> zs;
           {
             std::lock_guard<std::mutex> g(g_ajenasMx);
             zs = g_zonasAjenas;
           }
           if (!zs.empty()) aplanarZonas(m, t.red->size(), t.red->autoPlane(), zs);
         }
         if (foto) {
           guardaFoto("mapa.pgm", m.data(), nFoto, 1);
           std::printf("[foto] el mapa de ahora, guardado en %s (%d x %d, %s, rotulos %.1f %%)\n", rutaEstadoOdyssey("foto-mapa").c_str(), nFoto,
                       nFoto, t.red->usandoJuego() ? "profundidad del juego" : "red o imagen", frac * 100.0f);
           std::fflush(stdout);
         }
         /* and the per-eye distribution with the holes filled (before, the drawing thread did it) */
         // The viewer uploads this guide after collecting the completed job
         // and before submitting another. Keep its storage and overwrite all
         // bytes, avoiding a fresh allocation and zero fill on every map.
         auto &rg = mapaRG;
         int rw = 0, rh = 0;
         if (ok) {
           const int n = t.red->size();
           const size_t plano = (size_t)n * (size_t)n;
           rw = rh = n;
           if (hasFine && m.size() == plano && asEstimated.size() == plano) {
             /* (v1.43) the game's depth with more points, with the colours of the small copy between points; where the signs,
                the HUD or another layer changed the map, the map's */
             rw = fw, rh = fh;
             rg.resize((size_t)fw * (size_t)fh * 4);
             const uint8_t *c = t.copia.data();
 #pragma omp parallel for schedule(static)
             for (int y = 0; y < fh; y++) {
               const float v = std::max(0.0f, ((float)y + 0.5f) * (float)n / (float)fh - 0.5f);
               const int y0 = std::min(n - 1, (int)v), y1 = std::min(n - 1, y0 + 1);
               const float fy = v - (float)y0;
               for (int x = 0; x < fw; x++) {
                 const float u = std::max(0.0f, ((float)x + 0.5f) * (float)n / (float)fw - 0.5f);
                 const int x0 = std::min(n - 1, (int)u), x1 = std::min(n - 1, x0 + 1);
                 const float fx = u - (float)x0;
                 const size_t cell = (size_t)std::min(n - 1, y * n / fh) * (size_t)n + (size_t)std::min(n - 1, x * n / fw);
                 uint8_t *o = &rg[((size_t)y * (size_t)fw + (size_t)x) * 4];
                 o[0] = m[cell] != asEstimated[cell] ? m[cell] : fine[(size_t)y * (size_t)fw + (size_t)x];
                 const uint8_t *a = c + ((size_t)y0 * (size_t)n + (size_t)x0) * 4, *b = c + ((size_t)y0 * (size_t)n + (size_t)x1) * 4;
                 const uint8_t *d = c + ((size_t)y1 * (size_t)n + (size_t)x0) * 4, *e2 = c + ((size_t)y1 * (size_t)n + (size_t)x1) * 4;
                 for (int k = 0; k < 3; k++) {
                   const float top = (float)a[k] + ((float)b[k] - (float)a[k]) * fx, bot = (float)d[k] + ((float)e2[k] - (float)d[k]) * fx;
                   o[1 + k] = (uint8_t)(top + (bot - top) * fy + 0.5f);
                 }
               }
             }
           } else if (m.size() == plano && g_cantosFinos && t.copia.size() >= plano * 4) {
             /* fine edges (v0.89): the map as it is and, with it, the colour of the copy the network saw (four bytes per
                point). The shader compares the current pixel with THESE colours to decide on which side of the edge it
                falls: see afinar() in weave.frag. */
             rg.resize(plano * 4);
             depth_guide::pack(m.data(), t.copia.data(), rg.data(), plano);
           } else if (m.size() == plano) {
             rg.resize(plano * 2);
             if (hoyosActivo() && !g_cantosFinos) {
               rellenarVistas(m.data(), n, t.ganancia * (float)n,
                              t.apoyoFijo >= 0.0f ? t.apoyoFijo : t.red->autoPlane(), rg.data(), nullptr);
             } else {
               for (size_t i = 0; i < plano; i++) rg[2 * i] = rg[2 * i + 1] = m[i];
             }
           } else rg.clear();
         } else rg.clear();
         {
           std::lock_guard<std::mutex> g(candado);
           // The input remains independent of the viewer's last small image.
           // Return this allocation to the producer for its next snapshot.
           trabajo.copia.swap(t.copia);
           mascara = std::move(mk), mw = gw, mh = gh, textoFrac = frac;
           saliencia = std::move(sal), salLado = sLado;
           rgW = rw, rgH = rh;
           mapa = ok ? std::move(m) : std::vector<uint8_t>{};
           error = ok ? std::string() : e;
           ms = t.red->lastMs();
           terminado = true;
           enCurso = false;
         }
         libre.notify_all();
       }
     }
     /* `ganancia` is the converter's (screen units per map unit) and `apoyoFijo` the support plane when the user set it by
        hand (< 0 = the one the network gets from this very frame): with that the per-eye hole filling is done here, off the
        drawing thread (v0.69). */
     void arrancar(DepthNet *red, const uint8_t *chico, int sz, bool apoyar, float ganancia, float apoyoFijo,
                   bool juego, game_depth::GuideCapture guideCapture) {
       {
         std::lock_guard<std::mutex> g(candado);
         trabajo.red = red;
         trabajo.copia.assign(chico, chico + (size_t)sz * (size_t)sz * 4);
         trabajo.sz = sz;
         trabajo.apoyar = apoyar;
         trabajo.ganancia = ganancia;
         trabajo.apoyoFijo = apoyoFijo;
         trabajo.juego = juego;
         trabajo.guideCapture = guideCapture;
         hayTrabajo = true;
         terminado = false;
         error.clear();
       }
       ocupado = true;
       if (!hilo.joinable()) hilo = std::thread([this] { bucle(); });
       aviso.notify_one();
     }
     /* 0 = still working, 1 = map ready (in `fuera`), -1 = failure (in `errFuera`) */
     int recoger(std::vector<uint8_t> &fuera, float &msFuera, std::string &errFuera,
                 std::vector<uint8_t> *masc = nullptr, int *mw = nullptr, int *mh = nullptr,
                 float *frac = nullptr,
                 std::vector<uint8_t> *salFuera = nullptr, int *salLadoFuera = nullptr, int *rgWOut = nullptr, int *rgHOut = nullptr) {
       if (!ocupado)
         return 0;
       std::lock_guard<std::mutex> g(candado);
       if (!terminado)
         return 0;
       ocupado = false, terminado = false;
       msFuera = ms;
       if (!error.empty()) {
         errFuera.swap(error);
         return -1;
       }
       fuera.swap(mapa);
       if (rgWOut) *rgWOut = rgW, *rgHOut = rgH;
       if (masc)
         masc->swap(mascara);
       if (mw) *mw = this->mw, *mh = this->mh, *frac = textoFrac;
       if (salFuera) salFuera->swap(saliencia), *salLadoFuera = salLado;
       return fuera.empty() ? -1 : 1;
     }
   } hiloRed;
   uint64_t gameGuideProfile = 1;
   game_depth::GuideCapture readyGuide, submittedGuide;
   const auto currentGameView = [&]() -> game_depth::GuideCapture {
     if (opts.desktop || wv.mediaFuente() || ui.esJuego != 1 || ui.outsideOnly || ui.oemOn || red.sinRed() || !red.gameDepthWanted() ||
         gameDepthMode() != GameDepth::kNow) return {};
     game_depth::GuideCapture view{{wv.fuenteAncho(), wv.fuenteAlto()}, fuenteJuego(), gameGuideProfile};
     if (g_forgeSinkOn)   /* (3.5.6) */
       view.sourcePresent = g_forgeSourcePresent, view.sourceW = g_forgeSourceW, view.sourceH = g_forgeSourceH,
       view.sourceArrivedNs = g_forgeSourceArrivedNs;
     return view;
   };
  /* The two networks of button 1 / 2: the one the service sends (--model) and the other (--alt-model). What does not come by
     flag is filled in by convention if the file is in its folder. */
  auto anotarRed = [&](const std::string &r) {
    if (!r.empty())
      ui.rutaRed[slotRed(r)] = r;
  };
  anotarRed(opts.modelPath);
  anotarRed(opts.altModel);
  if (ui.rutaRed[2].empty() && fileExists(rutaRedNuestra()))
    ui.rutaRed[2] = rutaRedNuestra();
  /* "opts" is read-only, so the network we start with lives here. On starting Samsung's (button 1) is ALWAYS used, which is
     the one its program fitted and the one that gives the relief the panel expects; if it is not there, ours. What is
     chosen with 1 / 2 is remembered in the file but no longer rules on starting. */
  std::string modeloActivo = opts.modelPath;
  /* (v1.16) unless the service sends one (the one ticked in the panel, or Samsung's if none was ticked) */
  if (!opts.modelPath.empty() && fileExists(opts.modelPath))
    modeloActivo = opts.modelPath;
  else if (!ui.rutaRed[1].empty())
    modeloActivo = ui.rutaRed[1];
  else if (modeloActivo.empty())
    modeloActivo = ui.rutaRed[2];
  /* (v1.16) with a video, the video network if the service sends it (Rodolfo: «can we try this for videos only?»). If it
     does not open (on the CPU, or without room on the card), arrancarRed goes on with the usual one */
  // Resolve the VM profile before selecting a video model.
  const bool videoModelThere = !opts.modeloVideo.empty() && fileExists(opts.modeloVideo);
  const bool videoModelOverGame = videoModelThere && sobreJuego(ui);
  if (videoModelThere && guestwin::videoModelAllowed(videoModelOverGame, ui.guest, ui.guestVideo)) {
    std::printf("[conversor] con un video: la red de video (%s); si no abre, la de siempre\n", opts.modeloVideo.c_str());
    std::fflush(stdout);
    modeloActivo = opts.modeloVideo;
  }
  ui.hud.state().red = modeloActivo.empty() ? 2 : slotRed(modeloActivo);
  ui.hud.state().redViva = false;
  int convGpu = opts.convGpu;   /* it moves to 1 by itself if 0 is full (strata, games, ...) */
  /* (v1.18) `red = auto`: the card the network starts on, the one that won when measuring this layer or, unmeasured, the
     one from paraLaRed's rule (the secondary one). ODYSSEYVK_GPU (the tests' one) rules over everything */
  TarjetaVisor visor;
  idsDeVulkan(dev.phys(), visor.uuid, visor.pci);
  const bool redAuto = opts.redAuto && !entornoOdyssey("ODYSSEYVK_GPU");
  std::vector<DepthNet::Candidata> tarjetasVistas;   /* those of the network's engine, the last time they were looked at */
  /* (v1.18) The measurement, with the running layer: when the network's heavy part can go to more than one card (paraLaRed)
     and this layer has not been measured yet, it is tried on each one in the order A B A (the current one, the others, the
     current one again: whatever the scene changes meanwhile is shared out), each time with 8 warm-up maps (the network is
     built on the new card: Neural Forge does not count its first frames either) and 3 s of measurement, and the one that
     performs best stays. What rules, in this order: the new frames of the game or the video per second (what the network
     takes from the game, with a 5 % margin), the refreshes the viewer misses (1 per second), how busy the viewer's card
     ends up (8 points: what a game would have left) and what the network takes (10 %); in a tie, the secondary one, then
     the dedicated one and then the current one. What was measured is stored for that layer (leerTarjetasRed). It is left
     half done if it stops being valid (DLSS, the performance mode, another network, the converter off) and it starts again
     when it comes back; the third time, that layer is left until the next session. Each change of card stops the image for
     as long as the network takes to open there, like the 1 / 2 button or Neural | Rendimiento (MEASURED: 0.4 to 1.7 s) */
  struct EvalTarjeta {
    enum Fase { Nada, Calentando, Midiendo, Hecha } fase = Nada;
    bool pendiente = false;         /* the rule asks for measuring this layer */
    std::string modeloVisto;        /* the network the rule was looked at with: another network is another layer */
    std::string clave;
    std::vector<DepthNet::Candidata> cand;
    std::vector<size_t> orden;      /* indices of cand: A B A */
    size_t paso = 0;
    double desde = 0.0, ultimaMuestra = 0.0;
    long long mapas0 = 0;
    long fuente = 0, cuadros = 0, lentos = 0;
    std::vector<float> redMs;
    double ocupSum = 0.0;
    int ocupN = 0, tiradas = 0;
    struct Medida {
      bool valida = true;
      int ventanas = 0, ocupVentanas = 0;
      double fuenteS = 0, lentosS = 0, mapasS = 0, ocupada = 0;
      std::vector<float> redMs;
    };
    std::vector<Medida> med;
    std::map<std::string, int> abandonos;
    /* (v1.18) the test of each layer change: which layer, since when, and what was measured of what runs */
    std::string capaVista, capaCandidata, capaDeLaPrueba;
    double capaDesde = 0.0;
    bool primera = true, soloMedir = true;
    std::vector<float> mapaMs;
    struct Uso {
      std::string nombre;
      double suma = 0.0;
      int n = 0;
    };
    std::map<std::string, Uso> usos;   /* each card, by its key of the watching module */
  } ev;
  auto nombreDeTarjeta = [&](int gpu) {
    for (const DepthNet::Candidata &c : tarjetasVistas)
      if (c.gpu == gpu) return c.nombre + (visor.es(c) ? std::string(" (la del visor)") : std::string());
    return std::string();
  };
  /* what the state says (and the panel, next to the network): the engine and the card's name, without words to translate */
  auto descTarjeta = [&]() {
    g_netProcess = !red.ready() || red.sinRed() ? std::string() : red.ownProcess() ? "own " + std::to_string(red.workerPid()) : "viewer";   /* (3.2.40) */
    std::string s = red.device();
    if (red.enTarjeta())
      for (const DepthNet::Candidata &c : tarjetasVistas)
        if (c.gpu == red.tarjeta()) s += " · " + c.nombre;
    return s;
  };
  auto tarjetaDeSalida = [&](const std::string &modelo, int porDefecto) {
    ev.modeloVisto = modelo, ev.pendiente = false, ev.cand.clear();
    visor.juego = tarjetaDelJuego(ui);   /* (v1.18) if the game goes on a card other than the viewer's */
    visor.juegoPci = gameCardPci(ui), visor.juegoUuid = uuidOfPci(dev.instance(), visor.juegoPci);   /* (3.2.36) */
    tarjetasVistas = DepthNet::candidatas(modelo, red.ready() && red.enTarjeta() ? red.tarjeta() : -1);
    {   /* (3.2.36) and where the network must never fall by itself (its own move for lack of memory, the default card) */
      std::vector<netcard::Card> cards;
      for (const DepthNet::Candidata &c : tarjetasVistas) cards.push_back(TarjetaVisor::card(c));
      DepthNet::keepOff(netcard::forbidden(cards, visor.who()));
    }
    if (tarjetasVistas.empty()) return porDefecto;
    ev.clave = claveCapa(modelo, tarjetasVistas);
    std::string base = modelo;
    if (const size_t b = base.find_last_of('/'); b != std::string::npos) base = base.substr(b + 1);
    const std::map<std::string, std::string> medidas = leerTarjetasRed();
    if (const auto it = medidas.find(ev.clave); it != medidas.end())
      for (const DepthNet::Candidata &c : tarjetasVistas)
        if (strLower(c.id) == it->second && c.cabe && !visor.esJuego(c)) {   /* (3.2.36) a winner of another layout is not kept on the game's card */
          std::printf("[tarjeta] la red (%s) en la %s: la que gano al medir esta capa\n", base.c_str(), c.nombre.c_str());
          std::fflush(stdout);
          g_tarjetaPor = "medida";
          return c.gpu;
        }
    const std::vector<DepthNet::Candidata> cand = paraLaRed(tarjetasVistas, visor);
    if (cand.empty()) return porDefecto;
    if (cand.size() > 1 && ev.abandonos[ev.clave] < 3) ev.cand = cand, ev.pendiente = true;
    const DepthNet::Candidata &c = cand[0];
    std::string principal;
    for (const DepthNet::Candidata &t : tarjetasVistas)
      if (visor.es(t)) principal = t.nombre;
    if (!visor.juego.empty())
      std::printf("[tarjeta] el juego va en la %s (su linea de Steam) y el visor en la del monitor 3D: ninguna de las dos es la "
                  "secundaria\n", visor.juego.c_str());
    if (visor.es(c) && netcard::gameElsewhere(visor.who()))   /* (3.2.36) */
      std::printf("[tarjeta] the network's heavy part (%s) on the %s, the viewer's own: the other card draws the game and is left to it%s\n",
                  base.c_str(), c.nombre.c_str(), cand.size() > 1 ? " (it will be measured against the rest)" : "");
    else if (visor.es(c) || visor.esJuego(c))
      std::printf("[tarjeta] lo pesado de la red (%s), en la %s: es la %s, pero no hay otra con sitio%s\n", base.c_str(),
                  c.nombre.c_str(), visor.es(c) ? "del visor" : "del juego", cand.size() > 1 ? " (se medira contra las demas)" : "");
    else
      std::printf("[tarjeta] lo pesado de la red (%s), en la %s, la secundaria%s%s%s\n", base.c_str(), c.nombre.c_str(),
                  principal.empty() ? "" : "; la ", principal.c_str(),
                  principal.empty() ? "" : (cand.size() > 1 ? " dibuja el 3D (se mediran las secundarias)" : " dibuja el 3D"));
    std::fflush(stdout);
    g_tarjetaPor = visor.es(c) ? "la del visor" : "secundaria";
    return c.gpu;
  };
  /* (3.2.40) On the viewer's own card the network does not share this process while the device carries the neural plugin's
     CUDA kernel launches (net_process.h: Rodolfo's «se puso en modo 3d sbs»): it opens in a process of its own there, whoever
     chose the card (the rule, a measurement, `red = N` by hand) and whenever it moves to it */
  auto ownProcessCards = [&] {
    std::vector<int> own;
    bool launches = false;
    for (const std::string &x : dev.deviceExtensions()) launches = launches || netproc::isKernelLaunch(x);
    if (launches)
      for (const DepthNet::Candidata &c : tarjetasVistas)
        if (visor.es(c)) own.push_back(c.gpu);
    DepthNet::ownProcessOn(own);
  };
  auto arrancarRed = [&](int &gpu, std::string *e) {
    if (shRend) return red.init(modeloActivo, e);
    if (redAuto) gpu = tarjetaDeSalida(modeloActivo, gpu);
    else if (tarjetasVistas.empty()) tarjetasVistas = DepthNet::candidatas(modeloActivo), g_tarjetaPor = "a mano";
    ownProcessCards();
    if (red.init(modeloActivo, e, gpu)) return true;
    if (gpu == 0 && !DepthNet::keptOff(1)) {   /* the screen's GPU is usually busy: try the next card ((3.2.36) unless it draws the game) */
      std::fprintf(stderr, "[conversor] %s\n[conversor] trying GPU 1 (force one with --net-gpu N)\n",
                   e->c_str());
      std::fflush(stderr);
      if (red.init(modeloActivo, e, 1)) {
        gpu = 1;
        return true;
      }
    }
    /* And if the network the service asks for simply does not start (Samsung's only goes on the graphics card: on the CPU
       it hangs and aborts), we try ours, which does go on the CPU. Better a slower converter than no converter, and that
       way the viewer does not stay in two dimensions over a whim. */
    if (!ui.rutaRed[2].empty() && ui.rutaRed[2] != modeloActivo && fileExists(ui.rutaRed[2])) {
      std::fprintf(stderr, "[conversor] %s\n[conversor] se prueba con la nuestra (%s)\n", e->c_str(),
                   ui.rutaRed[2].c_str());
      std::fflush(stderr);
      if (red.init(ui.rutaRed[2], e, gpu)) {
        modeloActivo = ui.rutaRed[2];
        ui.hud.state().red = 2;
        return true;
      }
    }
    return false;
  };
  /* (v1.18) the steps of measuring the network's card (see EvalTarjeta) */
  auto decidirTarjeta = [&]() {
    struct R {
      size_t i;
      double fuente, lentos, ocup, red, mapas;
    };
    std::vector<R> rs;
    for (size_t i = 0; i < ev.cand.size(); i++) {
      EvalTarjeta::Medida &m = ev.med[i];
      if (!m.valida || m.ventanas == 0) continue;
      R x{i, m.fuenteS / m.ventanas, m.lentosS / m.ventanas, m.ocupVentanas ? m.ocupada / m.ocupVentanas : -1.0, 0.0,
          m.mapasS / m.ventanas};
      if (!m.redMs.empty()) {
        std::vector<float> v = m.redMs;
        std::nth_element(v.begin(), v.begin() + (long)(v.size() / 2), v.end());
        x.red = v[v.size() / 2];
      }
      rs.push_back(x);
    }
    ev.fase = EvalTarjeta::Hecha;
    if (rs.empty()) {
      std::printf("[tarjeta] ninguna tarjeta se pudo medir: la red se queda donde esta\n");
      std::fflush(stdout);
      return;
    }
    /* 1 = a better, -1 = b better, 0 = tie; `por`: what decided it */
    auto compara = [](const R &a, const R &b, const char **por) {
      *por = "los cuadros del juego o del video por segundo";
      if (a.fuente > b.fuente * 1.05) return 1;
      if (b.fuente > a.fuente * 1.05) return -1;
      *por = "los refrescos que pierde el visor";
      if (a.lentos + 1.0 < b.lentos) return 1;
      if (b.lentos + 1.0 < a.lentos) return -1;
      *por = "lo ocupada que queda la tarjeta del visor";
      if (a.ocup >= 0.0 && b.ocup >= 0.0) {
        if (a.ocup + 8.0 < b.ocup) return 1;
        if (b.ocup + 8.0 < a.ocup) return -1;
      }
      *por = "lo que tarda la red";
      if (a.red > 0.0 && b.red > 0.0) {
        if (a.red < b.red * 0.9) return 1;
        if (b.red < a.red * 0.9) return -1;
      }
      *por = "empate";
      return 0;
    };
    const size_t actual = ev.orden.empty() ? 0 : ev.orden.front();
    auto preferida = [&](const R &a, const R &b) {   /* in a tie: the secondary one, the dedicated one, the current one */
      const DepthNet::Candidata &ca = ev.cand[a.i], &cb = ev.cand[b.i];
      if (visor.es(ca) != visor.es(cb)) return !visor.es(ca);
      if (ca.dedicada != cb.dedicada) return ca.dedicada;
      return a.i == actual && b.i != actual;
    };
    size_t mejor = 0;
    for (size_t k = 1; k < rs.size(); k++) {
      const char *por = "";
      const int c = compara(rs[k], rs[mejor], &por);
      if (c > 0 || (c == 0 && preferida(rs[k], rs[mejor]))) mejor = k;
    }
    /* why it won: what sets it apart from the second (with two cards, from the other) */
    const char *porMejor = "la unica que se pudo medir";
    for (size_t k = 0; k < rs.size(); k++) {
      if (k == mejor) continue;
      const char *por = "";
      const int c = compara(rs[mejor], rs[k], &por);
      porMejor = c == 0 ? "empate: la secundaria, la dedicada o la de ahora" : por;
      break;
    }
    std::string resumen;
    for (const R &x : rs) {
      char b[200];
      std::snprintf(b, sizeof b, "%s%s %.1f cuadros/s, %.1f refrescos perdidos/s, visor al %s, red %.1f ms, %.1f mapas/s",
                    resumen.empty() ? "" : " | ", ev.cand[x.i].nombre.c_str(), x.fuente, x.lentos,
                    x.ocup >= 0.0 ? (std::to_string((int)(x.ocup + 0.5)) + " %").c_str() : "?", x.red, x.mapas);
      resumen += b;
    }
    const DepthNet::Candidata &g = ev.cand[rs[mejor].i];
    std::string base = ev.modeloVisto;
    if (const size_t s = base.find_last_of('/'); s != std::string::npos) base = base.substr(s + 1);
    std::printf("[tarjeta] medida con la capa que corre (%s): %s · gana la %s (%s). Guardado: no se vuelve a medir hasta que "
                "cambie la capa\n", base.c_str(), resumen.c_str(), g.nombre.c_str(), porMejor);
    std::fflush(stdout);
    char fecha[32];
    const std::time_t ya = std::time(nullptr);
    std::strftime(fecha, sizeof fecha, "%Y-%m-%d %H:%M", std::localtime(&ya));
    guardarTarjetaRed(ev.clave, strLower(g.id) + " · " + g.nombre + " · " + fecha + " · " + resumen);
    if (g.gpu != red.tarjeta()) {
      hiloRed.esperar();
      std::string e;
      if (!red.moverA(g.gpu, &e)) std::fprintf(stderr, "[tarjeta] no se pudo dejar la red en la %s: %s\n", g.nombre.c_str(), e.c_str());
    }
    g_tarjetaPor = "medida";
  };
  auto empezarPaso = [&]() {
    while (ev.paso < ev.orden.size()) {
      EvalTarjeta::Medida &m = ev.med[ev.orden[ev.paso]];
      const DepthNet::Candidata &c = ev.cand[ev.orden[ev.paso]];
      if (!m.valida) {
        ev.paso++;
        continue;
      }
      if (c.gpu != red.tarjeta()) {
        hiloRed.esperar();
        const double t0 = glfwGetTime();
        std::string e;
        if (!red.moverA(c.gpu, &e)) {
          m.valida = false;
          std::printf("[tarjeta] la %s no abrio la red (%s): fuera de la medida\n", c.nombre.c_str(), e.c_str());
          std::fflush(stdout);
          ev.paso++;
          continue;
        }
        std::printf("[tarjeta] probando la %s (%.0f ms en pasar la red)\n", c.nombre.c_str(), (glfwGetTime() - t0) * 1000.0);
        std::fflush(stdout);
      }
      ev.fase = EvalTarjeta::Calentando;
      ev.desde = glfwGetTime();
      ev.mapas0 = g_mapasHechos;
      return;
    }
    decidirTarjeta();
  };

  if (convActivo && (modeloActivo.empty() || !fileExists(modeloActivo)) &&
      (ui.rutaRed[2].empty() || !fileExists(ui.rutaRed[2]))) {
    /* the converter was asked for and there is no network to load: the video will be seen flat, and the settings panel
       opens by itself, on the menu, with the notice and the download button (v0.94) */
    std::fprintf(stderr, "[conversor] no hay ninguna red de profundidad (%s): el video se ve plano; se abre el "
                         "panel de ajustes para descargarla\n", rutaRedNuestra().c_str());
    std::fflush(stderr);
    abrirPanelDeAjustes();
  }
  if (convActivo) {
    std::string rerr;
    const bool redLista = arrancarRed(convGpu, &rerr);
    marcaArranque("red");
    if (!redLista) {
      std::fprintf(stderr, "[conversor] %s\n", rerr.c_str());
      convActivo = false;
      sinConversor("no depth network opened");
    } else if (!wv.prepareConverter(red.size(), &rerr)) {
      std::fprintf(stderr, "[conversor] %s\n", rerr.c_str());
      convActivo = false;
      sinConversor("the converter's images could not be made");
    } else {
      if (red.device() == "CPU" && opts.convEach < 10) {
        cadaConv = 10;   /* the network on the CPU takes ~150 ms: there is no point in asking for it every 3 frames */
        std::printf("[conversor] la red va por CPU: la profundidad se recalcula cada %d cuadros "
                    "(se cambia con --every N)\n", cadaConv);
      }
      /* without displacement there is no relief: start at the new curve's middle ground, which is the Samsung program's
         budget (some 22.6 px of separation between the eyes at 3840 wide, split into 12.67 px per eye outwards and 9.98 px
         inwards). */
      ui.hud.state().popout = 50;
      if (ui.hud.state().depth == 50) ui.hud.state().depth = 55;   /* something in front, without going too far */
      apoyoAuto = true;
      profundidadVista = ui.hud.state().depth;
      std::printf("[conversor] video normal a 3D con %s, cada %d cuadros (tecla C para apagar)\n",
                  red.device().c_str(), cadaConv);
      std::printf("[conversor] on: pop-out %d (%.0f px of separation between eyes at %d px wide, %s), automatic support plane\n",
                  ui.hud.state().popout, gananciaRelieve(ui.hud.state().popout) * 3840.0, 3840,
                  topesPorOjoActivos() ? "per-eye limit +12.67 / -9.98 px" : "no per-eye limit");
      std::printf("[conversor] limpieza del mapa: filtro guiado (radio 8) + %s + corte de plano "
                  "(umbral 0,12, descanso 15 cuadros); apoyo por saliencia\n",
                  red.radioDilatar() > 0 ? "dilate 3" : "sin dilatar (el canto lo afina el sombreador)");
      if (ui.tune.planos > 0.0f) {
        char bufLam[80];
        std::printf("[conversor] dos planos: dureza %.1f%s (las laminas las decide el propio cuadro; "
                    "`g`/`v` las endurecen o las suavizan, 0 = relieve continuo)\n", ui.tune.planos,
                    ui.tune.muestras >= 1 ? (std::snprintf(bufLam, sizeof bufLam, " · %d muestra%s "
                                                           "intermedia%s (`n`/`m`)", ui.tune.muestras,
                                            ui.tune.muestras > 1 ? "s" : "", ui.tune.muestras > 1 ? "s" : ""),
                                             bufLam) : "");
      }
      ui.convInfo = true;
      ui.extraInfo.clear();   /* the reminder of the keys already goes in the pill's line */
      ui.extraHasta = glfwGetTime() + 9.0;
      std::fflush(stdout);
    }
  }
#else
  if (opts.conver) {
    std::fprintf(stderr, "[conversor] este programa se compiló sin ONNX Runtime: no puede convertir "
                         "video normal a 3D (paquete onnxruntime-cuda, u onnxruntime-rocm con AMD)\n");
    sinConversor("this build has no ONNX Runtime");
  }
  /* (v1.16) without ONNX Runtime there is no converter: the little it is asked about outside its block, with what it would
     be worth when off (the frame's loop looks at it for the pill, the support plane and the parallax) */
  constexpr bool convActivo = false;
  struct {
    bool sinRed() const { return false; }
    bool saliencia() const { return false; }
    void setSaliencia(bool) {}
    float focusPlane() const { return 0.5f; }
    float autoPlane() const { return 0.5f; }
    void setBalance(float) {}
    void setProviderLease(const std::string &) {}
    void setUsarJuego(bool) {}   /* (2.0) the game's own depth is the layer's, not the network's: nothing to say to it */
  } red;
  constexpr double exParalaje = 1.0;
#endif

  /* head tracking: a thread watches the IR camera and here the last thing it saw is read */
#ifdef HAVE_OPENCV
  TrackFeed feed;
  TrackFeedOptions fo;   /* it stays in the loop's sight: if the camera was busy, it is retried with this */
  bool rastreoVivo = false;
  int intentosCamara = 0;
  double ultimoIntentoCamara = 0.0;
  double camaraPedidaEn = -1.0;   /* glfwGetTime() of the first request: how long the camera took, for the log */
  /* (3.6.28) the tracker is in a module opened at run time (track_module.h). Without it the camera is not asked for at all: the
     weave keeps the pose it has without tracking, the screen says why once and the panel's calibration is told too */
  if (opts.track) {
    std::string why;
    if (trackmodule::state(&why) != trackmodule::State::Ready) {
      std::fprintf(stderr, "[rastreo] no arranco: %s\n", why.c_str());
      std::fflush(stderr);
      opts.track = false;
      headcal::markCamera("no-tracker");
      ui.extraInfo = idioma::tr("sin seguimiento de la cabeza: reinstala o actualiza SpatialHub"), ui.extraHasta = glfwGetTime() + 15.0;
    }
  }
  g_camaraPedida = opts.track;   /* it is noted even if opening it fails: it is the sign for `ctl camera-preview` to yield */
  if (opts.track) {
    fo.device = opts.trackDevice;
    fo.model = opts.trackModel;
    fo.calibDir = opts.trackCalibDir;
    fo.set.model = opts.trackModel;
    fo.set.score = opts.trackScore;
    fo.set.smoothing = opts.trackSmoothing;
#ifdef HAVE_CAPTURE
    fo.set.sampleGaze = gazeProbe || gazeOn;
    fo.set.sampleHeadAngles = opts.desktop && deskOptions.angularMotion;
    /* (2.7.9) «Detalle donde miras» following the head wants where it points, in a game or the viewer */
    if (neuralfovea::wantsHead("*") || neuralStage.followsHead(neuralContent()))
      fo.set.sampleHeadAngles = true;
#endif
    /* ODYSSEYVK_EURO: "0" turns the One-Euro off (`suavizado`'s exponential comes back); "MIN;BETA" with a decimal comma or
       point changes the minimum cut (Hz) and how far it opens per cm/s. */
    if (const char *e = entornoOdyssey("ODYSSEYVK_EURO")) {
      std::string s(e);
      for (char &c : s)
        if (c == ',') c = '.';
      double a = 0.0, b = fo.set.euroBeta;
      if (std::sscanf(s.c_str(), "%lf;%lf", &a, &b) >= 1) {
        fo.set.euroMinCorte = fo.set.euroMinCorteFino = a;   /* set by hand: valid for both paths */
        fo.set.euroBeta = fo.set.euroBetaFino = b;
      }
      std::printf("[rastreo] One-Euro %s (corte minimo %.2f Hz, beta %.2f)\n",
                  fo.set.euroMinCorte > 0.0 ? "puesto" : "apagado: exponencial de antes", fo.set.euroMinCorte,
                  fo.set.euroBeta);
    }
    /* ODYSSEYVK_RASTREO_FINO=0 (rastreo_fino = no in serve.conf) goes back to the tracking from before v0.74: the eyes
       YuNet gives in each view, subtracted. To compare on the panel. */
    if (const char *e = entornoOdyssey("ODYSSEYVK_RASTREO_FINO")) fo.set.fino = !(e[0] == '0' || e[0] == 'n');
    std::printf("[rastreo] %s\n", fo.set.fino
                    ? "fino: la distancia sale de comparar la imagen de los ojos entre las dos vistas"
                    : "de antes (rastreo_fino = no): los ojos de YuNet en cada vista, restados");
    fo.set.hFovDegrees = opts.trackCampo;
    fo.set.faceWidthMillimetres = opts.trackCara;
    /* (3.0.56) on a monitor with a lens only its own camera, never a webcam (camera_hang.h, camhang::choose) */
    bool lens = true;
    for (const pantallas::Pantalla &p : pantallas::lista())
      if (p.conector == g_pantallaVisor) lens = p.clase != pantallas::Normal;
    const camhang::Choice choice = camhang::choose(lens, opts.trackMono);
    fo.webcamOnly = choice.webcamOnly;
    fo.monitorOnly = choice.monitorOnly;
    std::printf("[rastreo] %s\n", lens ? "a monitor with a lens: only its own camera follows the head, never a webcam"
                                        : "a monitor without a lens: a webcam follows the head");
    if (opts.legado) {
      /* in legacy mode the face is always measured with the two views of the monitor's camera and with the wide margin of
         reprojection error (40 px instead of 10): that way the pose is still of use even if the face comes out moved or
         crooked, which is what one expects of this mode. With the two views neither the calibration nor a measured face
         size is needed, so the hub does not pass them. */
      fo.monitorOnly = true;
      fo.webcamOnly = false;
      fo.set.maxReprojectionPx = 40.0;
    }
    /* The camera opens on its own thread: right after the desktop viewer releases it, the monitor's camera can take ~26 s
       to stream again (UVC format negotiation), and the game must not wait for it to appear in 3D. Until it is ready the
       weave uses the factory pose; the loop picks the tracking up as soon as poll() says so. */
    feed.startInBackground(fo, TrackFeed::Attempt::CanRetry);
    headcal::markCamera("opening");   /* (3.0.56) for the panel's calibration */
    camaraPedidaEn = glfwGetTime();
    marcaArranque("camara pedida");
  }
#else
  if (opts.track)
    std::fprintf(stderr, "[aviso] este binario se compilo sin OpenCV: no hay rastreo de cabeza\n");
#endif

  /* (v1.18) the pill's animations (vkui.h): the viewer paints each frame, so they go by themselves. `animaciones = no` in
     serve.conf (the panel's setting) or ODYSSEYVK_SIN_ANIMACIONES=1 remove them */
  {
    const auto conf = ajuste::leerServeConf();
    ui.motionSettings.update(conf);
    ui.hud.layout = hudlayout::fromSettings(conf);
    const auto an = conf.find("animaciones");
    ui.hud.animaciones(!(an != conf.end() && an->second == "no") && !entornoOdyssey("ODYSSEYVK_SIN_ANIMACIONES"));
  }
  /* the interface's text atlas (FreeType), uploaded only once */
  std::string herr;
  if (ui.hud.buildAtlas(&herr))
    wv.setAtlas(ui.hud.atlasPixels(), ui.hud.atlasW(), ui.hud.atlasH());
  else
    std::fprintf(stderr, "[aviso] interfaz sin texto: %s\n", herr.c_str());

  if (!opts.noCorr) {
    std::vector<uint8_t> a, b;
    int aw = 0, ah = 0, bw = 0, bh = 0;
    if (loadCorrections(opts, a, aw, ah, b, bw, bh)) {
      wv.setCorrections(a.data(), aw, ah, b.data(), bw, bh);
      /* The correction maps are from the factory PER UNIT and loading another panel's goes unnoticed (same size, same
         look), so we say where they came from and what they are like: the range and the mean change a lot from one unit to
         another. */
      auto estad = [](const std::vector<uint8_t> &m, const char *que) {
        int lo = 255, hi = 0;
        double suma = 0.0;
        for (uint8_t v : m) { if (v < lo) lo = v; if (v > hi) hi = v; suma += (double)v; }
        std::printf("[correccion] mapa %s: %d..%d media %.1f\n", que, lo, hi,
                    m.empty() ? 0.0 : suma / (double)m.size());
      };
      std::printf("[correccion] mapas %dx%d y %dx%d\n", aw, ah, bw, bh);
      estad(a, "A");
      estad(b, "B");
    } else {
      /* no maps of this panel: the flat ones (weave.h) */
      wv.setCorrections(&kFlatCorrA, 1, 1, &kFlatCorrB, 1, 1);
    }
  }

#ifdef HAVE_CAPTURE
  uint64_t lastFrameCount = 0;
  double ultimoNuevo = 0.0;   /* moment of the compositor's last new frame */
  double lastArrival = 0.0;   /* (v1.70) and of the last one that arrived, taken or not: with ShaderBeam by itself it is taken when its group starts */
  int avisosCorte = 0;
  int avisosFlujo = 0;
  double ultimoPresente = 0.0;
  bool haveCap = false;
  bool sizeWarned = false, importWarned = false;
  int fallosImport = 0;                /* failed imports in a row (exhausted video memory) */
  bool avisoMemoriaHecho = false;
  Mpris media;                       /* pausing/resuming the browser's video without removing the layer */
  double nextMediaCheck = 0.0;
  double reanudaHasta = -1.0;        /* until when a stopped video is resumed by itself (on coming back from Tab) */
  int reanudados = 0;
  startupCapture.stop();   /* (v1.12) from here on the loop pumps it */
  cap.beforeStop([&wv] { wv.finishCaptureCopies(); });
  const auto &captureExtensions = dev.deviceExtensions();
  if (kind == SourceKind::Capture && captureRequested && !forceMemoryCapture &&
      std::find(captureExtensions.begin(), captureExtensions.end(), VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME) == captureExtensions.end()) {
    cap.stop();
    cap.soloMemoria(true);
    captureRequested = askCapture(&capErr);
    std::printf("[capture] using memory frames because foreign DMA-BUF ownership is unavailable\n");
  }
  if (opts.desktop) haveCap = captureRequested;
  if (kind == SourceKind::Capture && !opts.desktop) {
    if (!captureRequested) {
      err = capErr;
      std::fprintf(stderr, "[error] captura: %s\n", err.c_str());
      wv.destroy();
      vkDestroySurfaceKHR(dev.instance(), surface, nullptr);
      glfwDestroyWindow(win);
      dev.destroy();
      rig.rateOwed = !monitorHzBack(), rig.shutDown();
      glfwTerminate();
      return 1;
    }
    haveCap = true;
    std::printf("[captura] pidiendo el flujo de la ventana %s\n", opts.captureUuid.c_str());
    /* the user chose the format in the card; if it was the wrong one, the image is seen double and shifted, which is the
       typical complaint: say how to undo it without closing the session */
    /* The format's notice only makes sense when the image brings two views. With the converter it said "lado a lado" just
       the same, and it made one think the session was in the wrong format. */
    if (opts.conver && !convActivo && !convPendiente) {
      /* (3.2.42) asked for a normal video and no converter opened: flat 2D, already said (sinConversor) */
    } else if (opts.conver) {
      std::printf("[formato] video normal a 3D: la red de profundidad decide cuanto desplaza cada ojo."
                  " Tecla 3 para el 2D plano y 1 / 2 para cambiar de red\n");
      std::fflush(stdout);
    } else if (opts.topBottom || (opts.fmtGiven && !opts.no3d)) {
      std::printf("[formato] %s. Si el video no tiene dos imagenes asi, se vera doble y movido:"
                  " tecla 3 para 2D plano o Ctrl+Shift+1 para apagar el 3D\n",
                  opts.topBottom ? "arriba y abajo (una imagen sobre otra)"
                                 : "lado a lado (una imagen al lado de otra)");
      std::fflush(stdout);
      ui.fmtInfo = std::string(" · ") + (opts.topBottom ? "arriba y abajo" : "lado a lado");
    }
    std::string merr;
    /* The player is only touched if the captured window is a browser's or a player's (v0.75). Measured on 25 Nov 10:52:
       with a game in front (Stray) the viewer took the browser's player, which was paused behind, and set it playing. And
       it is given the hint of the window's application, so that with two open browsers the video's one wins. */
    bool vivaIni = true;
    const std::string estIni = estadoVentana(opts.captureUuid, &vivaIni);
    const std::string appIni = estIni.substr(0, estIni.find(" "));
    const bool sinSaber = estIni.rfind("sin acceso", 0) == 0;   /* it could not be asked: as before */
    if (!sinSaber && !pareceNavegador(estIni) && !pareceReproductor(estIni)) {
      std::printf("[video] la ventana es de %s, que no es un navegador ni un reproductor: no se toca"
                  " ningun reproductor (MPRIS)\n", appIni.empty() ? "otra aplicacion" : appIni.c_str());
    } else {
      if (!sinSaber) media.pista(appIni);
      if (media.open(&merr))
        std::printf("[video] mando el video por MPRIS (%s): P lo pausa y lo reanuda\n", media.playerName().c_str());
      else
        std::printf("[video] sin reproductor MPRIS (%s): el video habra que pausarlo a mano\n", merr.c_str());
    }
    ui.media = &media;
    std::fflush(stdout);
  }
#endif

  std::vector<uint8_t> testPx;
  bool haveTest = false;
  bool testAnim = (size_t)fbW * (size_t)fbH <= (size_t)2000000; /* in 4K the pattern is drawn once */
  double animNext = 0.0;

  std::printf("\n  teclas  ESC salir · 3 2D/3D · F invertir profundidad · ←/→ fase · RePag/SavPg paso de lente\n"
              "          ↑/↓ crosstalk · , . pendiente de filtro · 9/0 convergencia · 8 reiniciar ajuste\n");
  std::printf("          raton  botones y deslizadores de la pastilla · Ctrl+Shift 1..6 como el hub oficial\n");
  std::printf("                 outside the pill the mouse goes through the viewer: pause the video, move the\n");
  std::printf("                 bar or use the browser without leaving 3D (--no-mouse-passthrough turns it off)\n");
  std::printf("                 Ctrl+Shift+7 achica la pastilla · Ctrl+Shift+8 la agranda\n");
  std::printf("          P o espacio  pausa o reanuda el video · Tab entrega la pantalla al navegador (nos\n");
  std::printf("          minimizamos y el panel vuelve a 2D; Meta+Alt+Tab o un clic en la barra de tareas la\n          "
              "devuelve y el 3D se reanuda solo\n");
  std::printf("          teclas sueltas  3 sin tramado (2D) · F invierte los ojos · M cambia el formato · 1 y 2 cambian la red\n"
              "                            (lado a lado, arriba y abajo, 2D plano) · C conversor de video normal a 3D\n\n");
  std::fflush(stdout);

  double t0 = glfwGetTime(), clock = t0, lastPoll = 0.0, ultimoAviso = 0.0, ultimoRastreo = 0.0;
#ifdef HAVE_OPENCV
  guestwin::Parallax guestMotion;
  parallaxaxes::Motion sceneMotion;
  double guestMotionAt = -1;
  enum class MotionSource { None, Desktop, GuestGame, GuestVideo, Game, Video };
  MotionSource motionSource = MotionSource::None;
  EyePose measuredMotionPose, headBeforeRelock, lensBeforeRelock;
  long long seenRelocks = 0;
  double headRelockAt = -1.0;
#ifdef HAVE_CAPTURE
  gaze::HeadDirection headDirection;
  std::string recenterTicket;
  gaze::Point gazeNow, angularTarget, angularNow, desktopDirection;
  double gazeAt = -1.0, gazeLoggedAt = -1.0, angleLoggedAt = -1.0, headRecenterAt = -1.0;
  long long angleSample = -1;
  bool angularMotionWas = false;
#endif
#endif
#ifdef HAVE_CAPTURE
  uint64_t captureCountAtLog = cap.frameCount();
  auto captureBuffersAtLog = cap.bufferCounts();
  double capturePathLoggedAt = t0;
  double captureReadAgeTotal = 0.0, captureReadAgeMax = 0.0;
  uint64_t captureReads = 0;
  /* (3.5.14) the loop's turns, and from a source frame's arrival (the capture's PipeWire thread, or the game's present for the
     direct frames) to the present call that first shows it */
  uint64_t loopTurns = 0, loopTurnsAtLog = 0;
  loopwait::Delays pickupSubmitted;
  frame_trace::Time pickupArrival{};
  uint64_t idleSleeps = 0, idleWoken = 0, idleShort = 0;   /* the turns that slept, those a frame woke, those cut short */
  /* (3.5.14) Full 3D: from the desktop's map being painted (its own thread) to the turn that takes it, and the sleeps it woke */
  loopwait::Delays deskMapPickup;
  uint64_t idleDeskWoken = 0;
  auto logCapturePath = [&](bool output, double now) {
    if (now <= capturePathLoggedAt) return;
    const auto counts = cap.bufferCounts();
    const double seconds = now - capturePathLoggedAt;
    std::printf("[capture path] %s: %.1f PipeWire buffers/s, %.1f usable/s, %llu invalid, %llu unchanged, %llu memory drops in %.2f s"
                " | %llu DMA-BUF descriptor reuses, %.1f MiB/s copied, read delay %.2f/%.2f ms (mean/max, %llu reads)"
                " | %.0f loop turns/s (%.0f slept, %.0f woken by a frame, %.0f cut short), submitted %.2f/%.2f/%.2f ms after arrival"
                " (mean/p99/max, %llu frames)\n",
                output ? "monitor" : "window", (double)(counts.received - captureBuffersAtLog.received) / seconds,
                (double)(counts.usable - captureBuffersAtLog.usable) / seconds,
                (unsigned long long)(counts.invalid - captureBuffersAtLog.invalid),
                (unsigned long long)(counts.unchanged - captureBuffersAtLog.unchanged),
                (unsigned long long)(counts.memoryDrops - captureBuffersAtLog.memoryDrops), seconds,
                (unsigned long long)(counts.dmaBufReuses - captureBuffersAtLog.dmaBufReuses),
                (counts.memoryBytesCopied - captureBuffersAtLog.memoryBytesCopied) / (seconds * 1048576.0),
                captureReads ? captureReadAgeTotal / captureReads : 0.0, captureReadAgeMax,
                (unsigned long long)captureReads, (double)(loopTurns - loopTurnsAtLog) / seconds, (double)idleSleeps / seconds,
                (double)idleWoken / seconds, (double)idleShort / seconds, pickupSubmitted.mean(),
                pickupSubmitted.percentile(0.99), pickupSubmitted.most(), (unsigned long long)pickupSubmitted.count());
    if (opts.desktop)
      std::printf("[capture path] desktop map: taken %.2f/%.2f/%.2f ms after it was painted (mean/p99/max, %llu maps), %.0f sleeps/s woken by it\n",
                  deskMapPickup.mean(), deskMapPickup.percentile(0.99), deskMapPickup.most(),
                  (unsigned long long)deskMapPickup.count(), (double)idleDeskWoken / seconds);
    deskMapPickup.reset();
    idleDeskWoken = 0;
    captureBuffersAtLog = counts;
    capturePathLoggedAt = now;
    captureReadAgeTotal = captureReadAgeMax = 0.0;
    captureReads = 0;
    loopTurnsAtLog = loopTurns;
    idleSleeps = idleWoken = idleShort = 0;
    pickupSubmitted.reset();
  };
#endif
  /* The hub's global shortcuts (v0.75, atajos.h): so that Ctrl+Shift+1..8 and F1 arrive even if the video or the game has
     the keyboard. Only in real sessions (not in the workshop without a panel), and they are released on leaving.
     ODYSSEYVK_ATAJOS=0 (`atajos_globales = no`) does not register them. */
  AtajosGlobales atajos;
  cargaAtajos(ui);
  {
    const char *e = entornoOdyssey("ODYSSEYVK_ATAJOS");
    const bool quiere = !(e && (e[0] == '0' || e[0] == 'n'));
    const bool aLaFuerza = e && e[0] == '1';   /* in the workshop without a panel, only if asked for: to try them */
    /* (v1.18) and in ShaderHub's session, which goes without a panel on purpose: its pill comes and goes with the same
       shortcut */
    if (quiere && !opts.desktop && (!opts.noPanel || aLaFuerza || ui.hud.state().pastilla2D)) {   /* (2.0) in Full 3D mode the service keeps them: they open the panel */
      std::string eA;
      if (atajos.abrir(&eA))
        std::printf("[atajos] globales del escritorio puestos (valen con el teclado en el video o en el juego): %s\n",
                    atajos.resumen().c_str());
      else
        std::printf("[atajos] sin atajos globales (%s): Ctrl+Mayus+1..8 solo valen con el visor enfocado\n",
                    eA.c_str());
      std::fflush(stdout);
    }
  }
  double ultimoCuadroVisto = 0.0;   /* when we last dumped the camera's view */
  /* legacy mode: there the camera rules. If it stops seeing the face the lattice is dropped (the video is seen as it is,
     without relief) and half a second later the lens is turned off; on recovering the face both come back. They are the
     only two seconds this mode decides on its own. */
  double ultimoPoseFresca = -1.0;
  bool tramaCortada = false;
  bool lenteViva = true;
  int frames = 0, errStreak = 0, reintentos = 0;
  bool dumpHecho = false;
  /* Watch on the window (the block is further down in the loop): if the compositor hides us, we stop weaving; on coming
     back, we ask again for full screen on our output and redo the swapchain and the capture, which were of the previous
     size and output. */
  bool apartado = false;      /* the compositor has us out of the way */
  bool panelApagado = false;  /* we already gave the panel back to 2D while we were aside */
  videopause::Window browserWindow;
  bool elHubDiceOculto = false;
  double desdeApartado = 0.0, ultimoChequeoVentana = 0.0;
  rig.esperar();
  marcaArranque(rig.waitingForFirstFrame() ? "optics prepared" : "lente y scaler listos");
  bool hardwareListo = true;
  bool desktopReturnFailed = false;
  double returnAt = -1.0;
  double videoCoverSubmittedAt = -1.0;
  bool videoCoverReady = !coordinateVideoCover;
  const auto canKeepPanel = [&] {
    return hardwareListo && !opts.no3d && g_peliHz.originalMode.empty() && !g_beamHz.touched && !g_beamHz.job.valid() &&
           panelChannel.get() >= 0 && rig.canHoldForFull3D(opts.hz);
  };
#ifdef HAVE_CAPTURE
  double exitRequestedAt = -1.0;
  bool desktopImageReady = false, desktopMapReady = false;
#ifdef HAVE_WAYLAND_WM
  double nextFullscreenCheck = 0.0;
  bool videoWasFullscreen = false;
  const std::string captureOutput = !opts.output.empty() ? opts.output : rig.output;
  const char *monitorVideoEnv = entornoOdyssey("ODYSSEYVK_MONITOR_VIDEO_CAPTURE");
  const char *compareEnv = entornoOdyssey("ODYSSEYVK_COMPARE_CAPTURE");
  const bool compareRequested = compareEnv && compareEnv[0] == '1';
  const bool tryMonitorVideo = monitorVideoEnv ? monitorVideoEnv[0] == '1' : !compareRequested;
  const bool compareCapture = !tryMonitorVideo && compareRequested;
  std::atomic<bool> cancelComparison{true};
  std::future<bool> captureComparison;
  bool comparedCapture = false, comparedThisFocusLoss = false;
  auto updateCaptureComparison = [&](bool eligible) {
    if (!eligible) {
      cancelComparison = true;
      comparedThisFocusLoss = false;
    }
    if (captureComparison.valid() && captureComparison.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
      comparedCapture = captureComparison.get();
    if (eligible && !comparedCapture && !comparedThisFocusLoss && !captureComparison.valid()) {
      comparedThisFocusLoss = true;
      cancelComparison = false;
      captureComparison = std::async(std::launch::async, compareOutputCadence, std::cref(cap), captureOutput, std::cref(cancelComparison));
    }
  };
  double windowSampleAt = -1.0, checkVideoStackAt = 0.0, monitorFrameAt = -1.0, monitorSampleAt = -1.0;
  long weftAtSample = -1;
  uint64_t windowCountAtSample = 0, monitorCountAtSample = 0, monitorFramesUsed = 0;
  bool monitorRejected = false, askedViewerExclusion = false;
  bool gameCaptureRecovery = false;
  double nextGameMonitorRecovery = 0.0;
  auto switchVideoCapture = [&](bool useMonitor, double now) {
    // Keep the current Vulkan frame visible until the new stream supplies a replacement.
    const auto started = traceFrames ? frame_trace::Clock::now() : frame_trace::Time{};
    cap.stop();
    if (traceFrames) frameTrace.begin(frame_trace::Source, useMonitor ? "source-monitor" : "source-window", started);
    logCapturePath(monitorVideo, now);
    monitorVideo = useMonitor;
    videoCaptureChanging = true;
    lastFrameCount = 0;
    ultimoNuevo = lastArrival = 0.0;
    lastPoll = now;
    reintentos = 0;
    std::string error;
    if (!askCapture(&error)) {
      std::fprintf(stderr, "[video capture] %s capture could not start: %s\n", useMonitor ? "monitor" : "window", error.c_str());
      if (useMonitor) {
        monitorRejected = true;
        monitorVideo = false;
        if (traceFrames) frameTrace.begin(frame_trace::Source, "source-window-fallback", frame_trace::Clock::now());
        if (!askCapture(&error)) std::fprintf(stderr, "[video capture] window capture could not resume: %s\n", error.c_str());
      }
    }
    monitorFrameAt = now;
    monitorSampleAt = -1.0;
    std::printf("[video capture] using only the %s stream\n", monitorVideo ? "monitor" : "window");
    std::fflush(stdout);
  };
  auto updateMonitorVideo = [&](const WindowInfo &video, bool eligible, double now) {
    if (!eligible) {
      windowSampleAt = -1.0;
      askedViewerExclusion = monitorRejected = false;
      if (monitorVideo && !ui.exitVideo && !opts.desktop) switchVideoCapture(false, now);
      return;
    }
    if (windowSampleAt < 0.0) {
      windowSampleAt = now;
      windowCountAtSample = cap.frameCount();
      weftAtSample = fgFullSix ? fgVideo.reales() : -1;
      checkVideoStackAt = now;
    }
    if (monitorRejected || (!gameCaptureRecovery && now - windowSampleAt < 5.0) || now < checkVideoStackAt) return;
    checkVideoStackAt = now + 0.25;
    // Changing streams twice around the video menu cost ~630 ms each
    // time even with a healthy 71 fps window. Stay on the narrow capture
    // while it delivers, without skipping any monitor visibility checks.
    if (!monitorVideo && !gameCaptureRecovery && !fgOverGame && fgVideoMult >= 2) {
      const uint64_t frames = cap.frameCount();
      const double rate = frames >= windowCountAtSample ? double(frames - windowCountAtSample) / (now - windowSampleAt) : 0.0;
      const double accepted = fgFullSix && weftAtSample >= 0 && fgVideo.reales() >= weftAtSample
                              ? double(fgVideo.reales()-weftAtSample) / (now-windowSampleAt) : 0.0;
      if (capture_cadence::keepVideoWindow(fgVideo.abierto() && fgEngine == FgVideo::Engine::Weft,
                                           monitorVideoEnv && monitorVideoEnv[0] == '1', g_hzPanel, rate, accepted)) {
        windowSampleAt = now;
        windowCountAtSample = frames;
        weftAtSample = fgFullSix ? fgVideo.reales() : -1;
        return;
      }
    }
    bool viewerExcluded = false;
    for (const auto &own : ui.wm.windows()) {
      if (own.pid != static_cast<uint32_t>(::getpid()) ||
          (!own.fullscreen() && !(gameOverlay && own.mapped && !own.minimized() && hubidentity::isViewerWindow(own.appId, own.title))))
        continue;
      viewerExcluded = (own.states & WindowInfo::ExcludeFromCapture) != 0;
      if (!viewerExcluded && !askedViewerExclusion) {
        askedViewerExclusion = ui.wm.setState(own.uuid, WindowInfo::ExcludeFromCapture, true);
        return;
      }
      break;
    }
    if (!viewerExcluded || !videoIsVisibleInOutputCapture(ui.wm, video) || (monitorVideo && now - monitorFrameAt > 2.5)) {
      monitorRejected = true;
      std::printf("[video capture] staying with the window: the monitor view is unavailable or obscured\n");
      std::fflush(stdout);
      if (monitorVideo) switchVideoCapture(false, now);
      return;
    }
    if (!monitorVideo && gameCaptureRecovery) {
      std::printf("[captura] game window frames stalled; trying the monitor stream\n");
      switchVideoCapture(true, now);
    } else if (!monitorVideo) {
      const double windowRate = (cap.frameCount() - windowCountAtSample) / (now - windowSampleAt);
      std::printf("[video capture] window alone without focus: %.1f frames/s\n", windowRate);
      switchVideoCapture(true, now);
    }
  };
#endif
  const WeaveTuning desktopTuning = ui.tune;
  auto beginDesktopReturn = [&] {
#if defined(HAVE_PLASMA_SHELL) && defined(HAVE_WAYLAND_WM)
    if (compareCapture) cancelComparison = true;
    const auto decline = [](const std::string &reason) {
      std::fprintf(stderr, "[full3d] cannot reuse the viewer: %s\n", reason.c_str());
      return false;
    };
    const char *placement = entornoOdyssey("ODYSSEYVK_FULL3D_PLACE");
    if (ui.hud.state().legado || ui.entregada || ui.entregar || panelApagado)
      return decline("the video left its managed display mode");
    if (!wv.fuenteReal()) return decline("the viewer has no video frame to keep visible");
    if (!ui.region.shell || !ui.region.surf || (placement && placement[0] == '0'))
      return decline("the viewer cannot be placed over the desktop");
    if (!canKeepPanel()) return decline("the monitor mode is incompatible with Full 3D");
    opts.output = rig.output;
    if (!desk3d::Session::where(opts.output, deskScreen) || !deskScreen.is3D) return decline("the 3D output is unavailable");
#ifdef HAVE_ORT
    if (!red.canOpenAgain()) return decline("the video depth model needs a process restart");
    hiloRed.esperar();
    red.cierra();
#endif
    if (!startDesktop(false)) return decline(capErr);
    // Keep the outgoing frame above the windows while the service restores their stacking order.
    if (!placeOverDesktop(&ui.region, deskScreen.x, deskScreen.y)) {
      desk.stop();
      return decline("the viewer could not cover the desktop during the handoff");
    }
    if (auto *display = glfwGetWaylandDisplay()) wl_display_flush(display);
    if (!panelhandoff::notify(panelChannel.get(), panelhandoff::Control::EnterDesktop)) {
      desk.stop();
      return decline("could not notify the service");
    }

    /* Keep the displayed video buffer and the monitor's state until a desktop frame and map are ready. */
    returnAt = glfwGetTime();
    resetGameGuide(ui);
    opts.desktop = true;
    wv.drawDesktop(true);
    ui.managedVideo = ui.closingVideoPill = false;
    ui.videoBackSource.clear();
    ui.videoGuidePreference.reset();
    ui.pads.reset();
    monitorVideo = videoCaptureChanging = false;
    gameCaptureRecovery = false;
    /* The outgoing video may have marked the viewer hidden as its window left fullscreen. */
    apartado = elHubDiceOculto = false;
    devolverCursor(ui, "return to Full 3D", true);
    atajos.cerrar();
    opts.captureUuid.clear();
    ui.youtube = false;
    ui.youtubeStrength = 0;
    ui.exitVideo = false;
    ui.esJuego = -1;
    ui.guest = guestwin::Kind::None;
    ui.guestGameDepth = ui.guestVideo = false;
    ui.guestViewLease.clear();
    ui.guestSteam.clear();
    ui.guestKey.clear();
#ifdef HAVE_OPENCV
    guestMotion = {};
    sceneMotion = {};
    guestMotionAt = -1;
#endif
    ui.guestRenderPci.clear();
    ui.providerLease.clear();
    ui.appJuego.clear();
    ui.peli = ui.peliHz = false;
    g_cadencia = {};
    g_paso.quitar();
    ui.convWant = ui.convFuera = ui.convInfo = false;
    ui.modoPedido = 0;
    ui.redPedida = ui.modoRedPedido = 0;
    ui.verProfundidad = false;
    ui.compactDepth = false;
    g_fotoMapa = false;
    ui.depthDivider = {};
    ui.hud.state() = Hud::State{};
    ui.hud.state().overlayOn = ui.hud.state().ask = false;
    ui.hud.state().weaveOn = true;
    ui.tune = desktopTuning;
    ui.tune.weave = true;
    ui.tune.topBottom = false;
    ui.dragging = Hud::HitNone;
#ifdef HAVE_ORT
    convActivo = convPendiente = false;
#endif
    wv.setFuenteGenerada(VK_NULL_HANDLE);
    fgVideo.cerrar();
    fgVideoMult = 0;
    wv.efectosEnPantalla(false);
    wv.efectos().fijarSalida(0, 0);
    wv.efectos().ajustar({});
    wv.ponerVista(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    wv.ponerZonaHaz({});
    beamNeedsRefresh = true;
    wv.setMediaFuente(false);
    wv.setVerProfundidad(false);
    wv.setConverter(0.0f, (float)desk3d::kPlane, false);
    g_reescala.firma.clear();
    cap.stop();
    haveCap = false;
    lastFrameCount = 0;
    ultimoNuevo = lastArrival = nextMediaCheck = 0.0;
    reanudaHasta = -1.0;
    lastPoll = returnAt;
    reintentos = 0;
    std::printf("[full3d] switching YouTube to the desktop in the same viewer on %s\n", opts.output.c_str());
    std::fflush(stdout);
    return true;
#else
    return false;
#endif
  };
#endif
#if defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
  double nextProfileCheck = 0.0;
  auto refreshVideoProfile = [&](double now) {
    if (!haveCap || opts.desktop || now < nextProfileCheck || !seguroNoJuego(ui) || !monitorVentanas(ui)) return;
    nextProfileCheck = now + 1.0;
    WindowInfo video{};
    const bool youtube = ui.wm.find(opts.captureUuid, video) && pareceNavegador(strLower(video.appId)) &&
                         videoprofile::youtubeTitle(video.title);
    if (youtube != ui.youtube) {
      ui.youtube = youtube;
      g_reescala.tAjustes = -10.0;
      g_fgVideoMirarYa = true;
      std::printf("[video] %s profile\n", youtube ? "YouTube" : "general");
    }
    const auto config = ajuste::leerServeConf();
    const auto strength = config.find(videoprofile::kStrength);
    const int configured = youtube && strength != config.end() && !strength->second.empty()
                               ? relief::strengthFrom(strength->second) : 0;
    if (configured != ui.youtubeStrength) {
      ui.youtubeStrength = configured;
      ui.inputChanged = true;
    }
  };
  using videoprofile::BrowserPlayback;
  std::future<BrowserPlayback> playbackProbe;
  videoprofile::BrowserPlaybackWatch playback;
  uint64_t playbackProbeGeneration = 0;
  double playbackProbeStarted = 0.0;
  double nextPlaybackProbe = 0.0;
  auto secondaryMediaVisible = [&](double now) {
    WindowInfo source;
    if (!haveCap || !monitorVentanas(ui) || !ui.wm.find(opts.captureUuid, source) || !source.usable()) {
      playback.follow({});
      return false;
    }
    const std::string appId = strLower(source.appId);
    const bool gameOrPlayer = ui.gameRelief() || ui.guestVideo || pareceReproductor(appId);
    if (gameOrPlayer || !pareceNavegador(appId) || source.title.empty()) {
      playback.follow({});
      return gameOrPlayer;
    }
    std::string sourceOutput;
    if (source.w && source.h) {
      const int centerX = source.x + static_cast<int>(source.w / 2);
      const int centerY = source.y + static_cast<int>(source.h / 2);
      for (const auto &output : ui.wm.outputs()) {
        if (centerX >= output.x && centerX < output.x + output.w && centerY >= output.y && centerY < output.y + output.h) {
          sourceOutput = output.name;
          break;
        }
      }
    }
    if (playback.follow({source.uuid, appId, source.title, std::move(sourceOutput), g_pantallaVisor, source.pid}))
      nextPlaybackProbe = now;
    if (playbackProbe.valid() && playbackProbe.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      playback.observe(playbackProbeGeneration, playbackProbe.get(), playbackProbeStarted);
    }
    if (!playbackProbe.valid() && now >= nextPlaybackProbe) {
      nextPlaybackProbe = now + 1.0;
      playbackProbeGeneration = playback.generation();
      playbackProbeStarted = now;
      playbackProbe = std::async(std::launch::async, [appId, title = source.title] {
        Mpris player;
        player.pista(appId);
        if (!player.open(nullptr, 100000)) return BrowserPlayback::Unavailable;
        if (!pareceNavegador(strLower(player.playerName()))) return BrowserPlayback::Hidden;
        std::string status, mediaTitle;
        if (!player.status(&status)) return BrowserPlayback::Unavailable;
        std::optional<std::string_view> titleRead;
        if (status != "Stopped" && player.titulo(&mediaTitle)) titleRead = mediaTitle;
        return videoprofile::browserPlayback(title, status, titleRead);
      });
    }
    return playback.visible(now);
  };
#endif
#ifdef HAVE_CAPTURE
#ifdef HAVE_WAYLAND_WM
  std::optional<bool> tracedWindowFocus;
  std::optional<std::string> tracedDesktopFocus;
  double nextTraceFocus = 0.0;
#endif
  std::array<int, 5> tracedMode{};
#endif
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
  ScreenFeedback screenFeedback;
  desktopsync::Control desktopSync;
  const auto syncRequest = desktopsync::setting(std::getenv("SPATIALHUB_DESKTOP_SYNC"));
  VkPhysicalDeviceProperties syncDevice{};
  if (syncGames || syncRequest != desktopsync::Mode::Normal) vkGetPhysicalDeviceProperties(dev.phys(), &syncDevice);
  auto syncMode = desktopsync::Mode::Normal;
  if (ui.region.surf) screenFeedback.open(glfwGetWaylandDisplay(), ui.region.surf);
  bool trackingOutput = false, trackingWeft = false, trackingBeam = false;
  int trackingVideo = 0;  // 0 off, 1 original video, 2 frame generation
#endif
  haz::OutputScan scan;
  haz::ScanProtection scanProtection;
  haz::AutoBfi bfiControl;
  int bfiScans = 1;
  bool bfiVideoFifo = false;
  // A GLFW monitor handle becomes invalid as soon as its output disappears.
  const auto outputConnected = [&] {
    int count = 0;
    GLFWmonitor **outputs = glfwGetMonitors(&count);
    return outputs && std::find(outputs, outputs + count, mon) != outputs + count;
  };
  double nextOutputCheck = 0.0;
  const auto followGameOutput = [&] {
    const bool connected = outputConnected();
    const bool portable = kind == SourceKind::Capture && !opts.desktop && opts.noLens && opts.noScaler &&
                          !opts.windowed && !opts.borderless && !overDesktop;
    if (!portable) return connected;
    const double time = glfwGetTime();
    if (connected && time < nextOutputCheck) return true;
    nextOutputCheck = time + 0.4;
    GLFWmonitor *destination = connected ? mon : glfwGetPrimaryMonitor();
#if defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
    // KWin can move a fullscreen window without changing GLFW's originally requested monitor.
    if (monitorVentanas(ui)) {
      const auto outputs = ui.wm.outputs();
      for (const auto &window : ui.wm.windows()) {
        if (window.pid != uint32_t(::getpid()) || !window.mapped || !window.fullscreen() || window.minimized()) continue;
        for (const auto &output : outputs) {
          if (!windowFillsOutput(window, output, output.name)) continue;
          if (GLFWmonitor *match = pickMonitor(output.name, true)) destination = match;
          break;
        }
        break;
      }
    }
#endif
    if (!destination) return false;
    if (!connected || destination != mon) {
      mon = destination;
      const GLFWvidmode *mode = glfwGetVideoMode(mon);
      if (!mode) return false;
      W = opts.w > 0 ? opts.w : mode->width;
      H = opts.h > 0 ? opts.h : mode->height;
      hz = refreshOf(mon, opts.hz);
      g_pantallaVisor = glfwGetMonitorName(mon);
      if (!connected || glfwGetWindowMonitor(win) != mon) glfwSetWindowMonitor(win, mon, 0, 0, W, H, hz);
      std::printf("[display] viewer moved to %s at %dx%d, %d Hz\n", g_pantallaVisor.c_str(), W, H, hz);
      beamNeedsRefresh = true;
    }
    return true;
  };
#ifdef HAVE_CAPTURE
  /* (3.5.14) The compositor's card for the cross-card gate of captured DMA-BUF frames, asked off the render loop:
     compositorCard() may connect to Wayland and wait up to 1 s. Until it answers, frames are imported as before. A card the
     compositor reported is looked at again every 2 s (KWin moves only when its card disappears); a boot_vga guess or nothing
     is not asked for again, since only the compositor's own word makes a frame foreign (compositor_card.h, drawnElsewhere) */
  struct CompositorWatch {
    compositorcard::Card card;
    std::future<compositorcard::Card> pending;
    double askedAt = -10.0;
    bool answered = false;
    void poll(double now) {
      if (pending.valid()) {
        if (pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        card = pending.get(), answered = true;
        return;
      }
      if (answered && (card.source != compositorcard::Source::Wayland || (now >= askedAt && now - askedAt < 2.0))) return;
      askedAt = now;
      try {
        pending = std::async(std::launch::async, [] { return compositorcard::compositorCard(); });
      } catch (const std::exception &) {
        card = {}, answered = true;   /* no thread: the import is tried, and twelve failures still go to memory */
      }
    }
  } compositorWatch;
  if (kind == SourceKind::Capture) compositorWatch.poll(glfwGetTime());
#endif
  bool desktopWaitBeforeCapture = false;
  bool desktopMailbox = false;
  const char *sessionDesktop = std::getenv("XDG_CURRENT_DESKTOP");
  const bool kwinSession = std::getenv("WAYLAND_DISPLAY") && sessionDesktop && std::strstr(sessionDesktop, "KDE");
  /* (3.5.14) a turn that draws nothing sleeps here (loop_wait.h): on the capture's wakeup, and no later than what the turn
     knows is due or than `most` */
  loopwait::Turn idleTurn;
  /* (3.5.14) Full 3D: the next turn takes a map the desktop's session paints (the moving wallpaper's gate is open). The map and
     the reveal strips come from the session's threads, which wake the sleep too (desk_session.h, wakeFd) */
  [[maybe_unused]] bool deskMapTakes = false;
  /* (3.6.2) the sockets of the sources that bring their own frames, Neural Forge's finished frames and a Guesthouse VM's
     mirror: a message on them (a frame, a ring, the pointer) ends the sleep too. Each is set only by a turn that read its
     socket, so a socket nobody reads this turn never keeps the sleep from starting; -1 = none */
  int forgeWakeFd = -1, guestWakeFd = -1;
  const auto sleepIdle = [&](const loopwait::Turn &turn, double most) {
    pollfd fds[4] = {{-1, POLLIN, 0}, {-1, POLLIN, 0}, {forgeWakeFd, POLLIN, 0}, {guestWakeFd, POLLIN, 0}};
#ifdef HAVE_CAPTURE
    if (kind == SourceKind::Capture && haveCap) {
      cap.drainWake();
      if (cap.currentFrameCount() != turn.seen) return;   /* published after this turn looked: round at once */
      fds[0].fd = cap.wakeFd();
    }
    if (opts.desktop) {
      desk.drainWake();
      if (deskMapTakes && desk.fresh()) return;   /* painted after this turn took the last one: round at once */
      fds[1].fd = desk.wakeFd();
    }
#endif
    const double s = loopwait::seconds(glfwGetTime(), turn, most);
#ifdef HAVE_CAPTURE
    idleSleeps++, idleShort += s < most ? 1 : 0;
    if (loopwait::sleep(fds, 4, s)) {
      if (fds[0].revents || fds[2].revents || fds[3].revents) idleWoken++;
      if (fds[1].revents) idleDeskWoken++;
    }
#else
    loopwait::sleep(fds, 4, s);
#endif
  };
  std::string activeProvider;
  double nextProviderView = 0;
  uint32_t providerColor = 0;
  double shieldAt = -10.0;
  std::string shieldApp;
  bool profileShield = false;
  while (!glfwWindowShouldClose(win) && !ui.quit) {
    // Resolve protection before processing input, saved modes or any frame
    // source. Recheck the profile even if there is only one GPU.
    if (!opts.desktop && ui.esJuego < 0) sobreJuego(ui);
    const double checkTime = glfwGetTime();
#ifdef HAVE_CAPTURE
    if (opts.desktop && desktopPresented && !gTerm)
      smokeDesktop.tick(progressChannel.get(), checkTime, !deskMediaLocked && !glfwGetWindowAttrib(win, GLFW_ICONIFIED));
#endif
    std::string appForGuard = ui.effectProfile();
    if (appForGuard.empty() && opts.recordarApp.rfind("steam_app_", 0) == 0)
      appForGuard = opts.recordarApp.substr(10);
    if (appForGuard.empty() && ui.esJuego == 1) appForGuard = ui.gameKey;
    if (appForGuard != shieldApp || checkTime - shieldAt >= 1.0 || checkTime < shieldAt) {
      shieldAt = checkTime;
      shieldApp = appForGuard;
      profileShield = !opts.desktop && !shieldApp.empty() && integ::effectsViewerOnly(integ::cargar(), shieldApp);
    }
    const bool useProvider = ui.guestGameDepth && !profileShield && !ui.providerLease.empty();
    if (useProvider ? ui.providerLease != activeProvider : !activeProvider.empty()) {
      activeProvider = useProvider ? ui.providerLease : std::string();
      red.setProviderLease(activeProvider);
      nextProviderView = 0;
    }
    const auto &viewLease = ui.guestViewLease.empty() ? activeProvider : ui.guestViewLease;
    if (!viewLease.empty()) {
      const auto colors = ui.hud.providerColors();
      const auto rgb = colors[0];
      if (checkTime >= nextProviderView || providerColor != rgb) {
        const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto &state = ui.hud.state();
        providerdepth::Input::publishView(viewLease, {state.sin3D || state.pastilla2D, rgb, uint64_t(tick), colors[1], colors[2]});
        nextProviderView = checkTime + 0.75;
        providerColor = rgb;
      }
    }
    bool platformAllows = true;
    ui.outsideOnly = viewerguard::outside(profileShield, ui.guest != guestwin::Kind::None, platformAllows);
    auto &frameMenu = ui.hud.state().fg;
    if (frameMenu.outsideOnly != ui.outsideOnly) {
      frameMenu.outsideOnly = ui.outsideOnly;
      ui.inputChanged = true;
      g_fgVideoMirarYa = true;
      if (ui.outsideOnly) {
        frameMenu.scope = frameMenu.pendingWhy = 0;
        frameMenu.mako = frameMenu.enJuego = false;
        if (!frameMenu.video && !frameMenu.weftKey().empty()) leerFg(frameMenu);
      }
    }
    neuralStage.viewerOnly(ui.outsideOnly);
    if (ui.outsideOnly) {
      viewerguard::suppressGameDepth(ui);
#ifdef HAVE_ORT
      red.setPermitirJuego(false);
#endif
    }
    idleTurn = loopwait::Turn{};
    forgeWakeFd = guestWakeFd = -1;
#ifdef HAVE_CAPTURE
    deskMapTakes = false;
    ++loopTurns;
#endif
    wv.pollCaptureCopies();
    bool acquireDesktopEarly = desktopWaitBeforeCapture;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
    const bool syncGame = syncGames && !opts.desktop && kwinSession && !ui.peli && !ui.outsideOnly &&
        !ui.guestGameDepth && !fgVideoRoto && fgOverGame && fgVideo.abierto() && screenFeedback.available() &&
        weftgamesync::eligible(fgVideo.engine() == FgVideo::Engine::Weft, fgVideoMult, fgManualBatch, fgFill, fgAdaptive) &&
        desktopsync::compatibleBeam(wv.hazPuesto(), wv.hazAjustes().modo == haz::Crt, wv.hazRefrescos()) &&
        desktopsync::supported(syncDevice.vendorID, syncDevice.deviceID, wv.width(), wv.height(), hz);
    if (syncGame != pacedGame) {
      pacedGame = syncGame;
      std::printf("[weft] high-refresh game pacing %s (native display output)\n", pacedGame ? "on" : "off");
      std::fflush(stdout);
    }
    const bool monitorDesktop = syncRequest != desktopsync::Mode::Normal && kwinSession && opts.desktop &&
        desktopPresented && !gTerm && !deskMediaLocked && !desktopWaitBeforeCapture && !desktopMailbox &&
        !wv.mailbox() && !fgVideo.abierto() && wv.fuenteReal() && screenFeedback.available() &&
        desktopsync::compatibleBeam(wv.hazPuesto(), wv.hazAjustes().modo == haz::Crt, wv.hazRefrescos()) &&
        desktopsync::supported(syncDevice.vendorID, syncDevice.deviceID, wv.width(), wv.height(), hz) &&
        !glfwGetWindowAttrib(win, GLFW_ICONIFIED);
    if (monitorDesktop || syncMode != desktopsync::Mode::Normal) {
      const auto mode = desktopSync.step(monitorDesktop ? syncRequest : desktopsync::Mode::Normal, checkTime, hz,
                                         screenFeedback.total(), monitorDesktop ? screenFeedback.cleanSeconds(hz) : 0);
      if (mode != syncMode) {
        std::printf("[desktop-sync] %s at %.1f confirmed fps\n", mode == desktopsync::Mode::Early ? "early" :
                    mode == desktopsync::Mode::Partial ? "partial" : "normal", double(screenFeedback.total()));
        syncMode = mode;
      }
      if (mode == desktopsync::Mode::Early) acquireDesktopEarly = true;
      if (mode == desktopsync::Mode::Partial) {
        const double left = desktopsync::delay(tirPresentaUlt, glfwGetTime(), hz, ui.inputChanged);
        if (left > 0) std::this_thread::sleep_for(std::chrono::duration<double>(left));
      }
    }
#endif
    if (acquireDesktopEarly && opts.desktop && !gTerm && wv.fuenteReal()) wv.acquireDesktopImage();
    /* (2.6.17) Weft presenting just in time (fg_pacing.h, JustInTime): the last picture is waited for until it is on screen, which
       says when the refreshes are, and the turn sleeps so that its work ends a margin before the next one. Everything below (the
       real frame, the head, the frame generated for this refresh, the weave) is taken after that sleep: as late as it can be */
    if (wv.presentIds() && fgPresent == 2 && !wv.mailbox() && g_hzPanel > 30.0) {
      const double period = 1.0 / g_hzPanel;
      /* (2.6.31) stood down (the turn's work does not fit in a refresh): plain FIFO, whose turns do not wait for the picture
         before them to be on screen */
      /* (2.7.x) the picture as many presents back as the screen's own delay (a compositor's refresh: fg_pacing.h) */
      /* (3.6.30) a trial, off unless ODYSSEYVK_WEFT_JIT_DOWN_WAIT=N (1 to 4): stood down because the work does not fit, the
         turn waits all the same, for the picture N presents further back than that, which leaves N pictures queued and no
         more. In plain FIFO the queue is as long as the swapchain lets it be. MEASURED with tools/present_queue_probe.cpp
         (RTX 4090 under KWin, 60 Hz, a Wayland window with three images as here): turns shorter than a refresh keep four
         pictures not yet on screen, five refreshes from a turn's inputs to the screen; with N = 1, two refreshes at the
         same pictures a second (60.0 against 59.7 with one turn in five of 1.45 refreshes), and with turns longer than a
         refresh nothing changes. An X11 window queues one picture either way. It is not on by itself because it is not
         measured in the viewer over a game (ODYSSEYVK_WEFT_STEPS=1): a card that is itself behind presents less with it
         (weft_test pacing), and the screen's own delay is only learned from turns that were held, so a viewer that
         stands down in its first second takes it as none and N counts from the last picture */
      static const int downWait = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_WEFT_JIT_DOWN_WAIT");
        return e && *e ? std::clamp(std::atoi(e), 0, 4) : 0;
      }();
      const bool down = fgJit.standingDown();
      const bool downHeld = down && downWait > 0 && !fgJit.downForLate();
      const int shown = !down ? wv.waitPresented(fgJit.behind()) : downHeld ? wv.waitPresented(fgJit.behind() + downWait) : 0;
      if (shown < 0) fgJit.unknown();
      else if (shown > 0 && !down) fgJit.shown(glfwGetTime(), period, wv.presentedId());
      else if (shown > 0) fgJit.known();
      if (static int saidHeld = -1; downHeld && fgJit.behind() + downWait != saidHeld) {
        saidHeld = fgJit.behind() + downWait;
        std::printf("[weft] just in time: stood down, trial (ODYSSEYVK_WEFT_JIT_DOWN_WAIT=%d): each turn waits for the picture %d presents back (the screen's own "
                    "delay taken as %d refresh(es))\n",
                    downWait, saidHeld, fgJit.behind());
        std::fflush(stdout);
      }
      if (static int saidBehind = 0; fgJit.behind() != saidBehind) {
        saidBehind = fgJit.behind();
        std::printf("[weft] just in time: the screen says a picture is shown %d refresh(es) after the one it was aimed at (a compositor's own delay, "
                    "not a miss); each turn waits for the picture %d presents back\n",
                    saidBehind, saidBehind);
        std::fflush(stdout);
      }
      if (fgJit.failed()) {
        fgJitBroken = true, wv.setPresentIds(false);
        std::printf("[weft] just in time: this screen does not say when a picture is shown (VK_KHR_present_wait gave nothing 40 times in a row): plain FIFO from here on\n");
        std::fflush(stdout);
      } else {
        const double wait = fgJit.wait(glfwGetTime(), period);
        /* (2.6.31) what is said: when it stands down and comes back, once each, and the refreshes missed together, not one line
           for each (MEASURED on 6 Dec 2026: 5420 lines in three and a half minutes) */
        if (const int change = fgJit.changed(); change > 0) {
          /* (2.7.5) and what the turns that take a real frame take, apart from the others */
          std::printf("[weft] just in time: stood down: %s (a turn takes %.2f ms: %.2f with a real frame, %.2f without; a refresh lasts %.2f ms), so the "
                      "turns go as in plain FIFO (looked at again once the work has fitted for %.0f s)\n",
                      fgJit.downForLate() ? "its pictures reach the screen a refresh late even when the turn starts at once" : "a turn's work does not fit in a refresh",
                      fgJit.budget() * 1000.0, fgJit.highOf(true) * 1000.0, fgJit.highOf(false) * 1000.0, period * 1000.0, fgJit.holdNow());
          std::fflush(stdout);
        } else if (change < 0) {
          std::printf("[weft] just in time: back: a turn takes %.2f ms of the %.2f ms of a refresh\n", fgJit.budget() * 1000.0, period * 1000.0);
          std::fflush(stdout);
        }
        static long saidMisses = 0, saidAimed = 0;
        static double saidAt = -60.0;
        if (fgJit.misses < saidMisses || fgJit.aimed < saidAimed) saidMisses = saidAimed = 0;   /* it was started again */
        if (fgJit.misses > saidMisses && glfwGetTime() - saidAt >= 10.0) {
          std::printf("[weft] just in time: %ld refreshes missed of %ld since the last line: the margin is %.2f ms (a turn takes %.2f ms)\n",
                      fgJit.misses - saidMisses, fgJit.aimed - saidAimed, fgJit.marginNow() * 1000.0, fgJit.budget() * 1000.0);
          std::fflush(stdout);
          saidAt = glfwGetTime(), saidMisses = fgJit.misses, saidAimed = fgJit.aimed;
        }
        if (wait > 0.0) std::this_thread::sleep_for(std::chrono::duration<double>(wait));
        fgJit.begin(glfwGetTime());
        static const char *say = entornoOdyssey("ODYSSEYVK_WEFT_JIT_LOG");
        static double said = 0.0;
        if (say && *say && *say != '0' && glfwGetTime() - said >= 3.0) {
          said = glfwGetTime();
          std::printf("[weft] just in time: %.2f Hz · a turn takes %.2f ms (mean %.2f, 95 %% %.2f) · margin %.2f ms · it waited %.2f ms · %ld missed of %ld%s\n",
                      g_hzPanel, fgJit.budget() * 1000.0, fgJit.mean * 1000.0, fgJit.high() * 1000.0, fgJit.marginNow() * 1000.0, fgJit.lastWait * 1000.0,
                      fgJit.misses, fgJit.aimed, fgJit.standingDown() ? " · stood down" : "");
          std::fflush(stdout);
        }
      }
    }
#ifdef HAVE_CAPTURE
    if (traceFrames) frameTrace.expire(glfwGetTime());
#endif
    if (!videoCoverReady && videoCoverSubmittedAt >= 0.0) {
      videoCoverReady = panelhandoff::takeControl(panelChannel.get()) == panelhandoff::Control::VideoCoverReady;
      if (!videoCoverReady && glfwGetTime() - videoCoverSubmittedAt > 1.5) {
        std::fprintf(stderr, "[transition] The service did not confirm the video cover; the display stays in 2D\n");
        hardwareListo = false;
        break;
      }
    }
    /* (v1.16, from Noa3's PR #2) the scaler did not confirm the 3D (on starting or on coming back to the screen): weaving
       does not go on over a panel in 2D; it leaves through the usual path, which gives the panel back and orders it off */
    if (rig.fallo()) {
      if (rig.lensLost())
        std::printf("[sesion] the lens board cannot be used: leaving and giving the panel and the scaler back\n");
      else
        std::printf("[sesion] the scaler did not confirm 3D mode: leaving and giving the panel, the lens and the scaler back\n");
      std::fflush(stdout);
      hardwareListo = false;
      break;
    }
#ifdef HAVE_CAPTURE
    if (gTerm == SIGUSR1 && opts.desktopReturn && !opts.desktop) {
      gTerm = 0;
      const auto started = traceFrames ? frame_trace::Clock::now() : frame_trace::Time{};
      if (beginDesktopReturn()) {
        if (traceFrames) frameTrace.begin(frame_trace::Desktop, "video-to-desktop", started);
      } else {
        if (traceFrames) std::puts("[frame trace] video-to-desktop declined");
        if (!gTerm) gTerm = SIGUSR1;
      }
    }
    if (returnAt >= 0.0 && !gTerm && glfwGetTime() - returnAt > 3.0) {
      std::fprintf(stderr, "[full3d] the desktop did not become ready in the same viewer; returning through the monitor handoff\n");
      desktopReturnFailed = true;
      break;
    }
#endif
    if (gTerm && !ui.quit) {
      std::printf("[sesion] closing the viewer (%s)\n", gTerm == SIGUSR1 ? "Full 3D requested the panel" : "restore the display");
      std::fflush(stdout);
      break;
    }
    /* debugging of the hub's card and of the pill: ODYSSEY_GOLPE simulates clicks without touching the real mouse. It
       accepts logical coordinates "x,y" or a button's name ("red" = the depth network's button), and several hits separated
       by ";", applied one every few frames (at least one woven frame is needed to know where each control falls). */
    if (const char *g = std::getenv("ODYSSEY_GOLPE")) {
      static std::vector<std::string> goles;
      static int hechos = 0;
      if (goles.empty()) {
        std::string tok;
        for (char c : std::string(g)) {
          if (c == ';') {
            if (!tok.empty()) { goles.push_back(tok); tok.clear(); }
          } else if (c != ' ')
            tok += c;
        }
        if (!tok.empty()) goles.push_back(tok);
      }
      /* its own counter: `frames` goes back to zero with each [fps] line and the later hits did not arrive */
      static long cuadrosGolpe = 0;
      ++cuadrosGolpe;
      /* (v1.50) `espera:8`: nothing else until 8 s from the start (the loop goes faster than the frames until the first one) */
      const bool waits = hechos < (int)goles.size() && goles[hechos].rfind("espera:", 0) == 0 && glfwGetTime() < std::atof(goles[hechos].c_str() + 7);
      if (hechos < (int)goles.size() && cuadrosGolpe >= 4 + hechos * 12 && !waits) {
        const std::string tok = strLower(goles[hechos]);
        float cx = 0.0f, cy = 0.0f;
        bool tiene = false;
        if (tok.rfind("mando:", 0) == 0) {
          /* (1.98) a controller's button, pressed and let go: `mando:guide`, `mando:down`, `mando:a`, `mando:rb`... (gamepad.h) */
          const int b = pad::fromName(tok.substr(6));
          std::printf("[mando] test press: %s\n", b >= 0 ? pad::name(b) : "unknown button");
          if (b >= 0) {
            const double pressedAt = glfwGetTime();
            padEvent(ui, {(pad::Button)b, pad::Event::Press}, pressedAt);
            padEvent(ui, {(pad::Button)b, pad::Event::Release}, pressedAt);
          }
          Hud::PadTarget t;
          if (ui.hud.padCurrent(&t)) std::printf("[mando] focus: hit %d row %d sub %d\n", (int)t.hit, t.item, t.sub);
          std::fflush(stdout);
        } else if (tok == "capa") {   /* the same as Ctrl+Shift+F1: hiding or showing the pill */
          atajoHub(ui, "capa", "golpe de prueba");
        } else if (tok == "verprof") {   /* the same as Ctrl+Shift+9: the debug view */
          atajoHub(ui, "verprof", "golpe de prueba");
        } else if (tok.rfind("tecla:", 0) == 0) {
          /* (v1.12) a key as if pressed with the viewer focused: `tecla:d`, `tecla:ctrl+shift+9`. It goes through the same
             search as the real key (atajosPuestos), without a keyboard */
          const std::string combo = atajos::normaliza(tok.substr(6));
          const auto it = ui.atajosPuestos.find(combo);
          std::printf("[tecla] golpe %s: %s\n", combo.c_str(),
                      it != ui.atajosPuestos.end() ? it->second.c_str() : "no es de ningun atajo");
          if (it != ui.atajosPuestos.end()) atajoHub(ui, it->second, "golpe de tecla");
        } else if (tok == "red") {
          float rx = 0, ry = 0, rw = 0, rh = 0;
          if (ui.hud.redBounds(&rx, &ry, &rw, &rh)) {
            /* hit() works in the window's real pixels and the box comes in the virtual space */
            cx = (rx + rw * 0.5f) * ui.hud.scale(), cy = (ry + rh * 0.5f) * ui.hud.scale();
            tiene = true;
          }
        } else {
          float kx = 1.0f, ky = 1.0f;
          pointerScale(win, &ui, kx, ky);
          int gx = 0, gy = 0;
          if (std::sscanf(tok.c_str(), "%d,%d", &gx, &gy) == 2) {
            cx = (float)gx * kx, cy = (float)gy * ky;
            tiene = true;
          }
        }
        Hud::Hit hit = tiene ? ui.hud.hit(cx, cy) : Hud::HitNone;
        /* by name, without going through the geometry: the pill's two icon buttons */
        if (tok == "normal") hit = Hud::HitModoNormal, tiene = true;
        if (tok == "dividido") hit = Hud::HitModoDividido, tiene = true;
        if (tok == "suave") hit = Hud::HitModoSuave, tiene = true;
        if (tok == "rayo") hit = Hud::HitRendimientoMenu, tiene = true;   /* the bolt's button (experimental branch) */
        if (tok == "peli") hit = Hud::HitPeli, tiene = true;   /* (v1.18) «Movie Mode» */
        if (tok == "modo") hit = Hud::HitModoRed, tiene = true;   /* (v1.12) the Neural | Rendimiento switch */
        if (tok == "oem") hit = Hud::HitOemPill, tiene = true;    /* (v1.48) the OEM mode's pill, and its notice's yes and no */
        if (tok == "oemyes") hit = Hud::HitOemYes, tiene = true;
        if (tok == "oemno") hit = Hud::HitOemNo, tiene = true;
        /* (v1.50) the two sliders over a video, as if they were dragged there: `margen:40`, `paralaje:80` */
        if (tok.rfind("margen:", 0) == 0 && ui.hud.state().reachMargin >= 0) ui.hud.state().reachMargin = std::max(0, std::min(reach::kMost, std::atoi(tok.c_str() + 7)));
        /* (v1.68) the strength and the presets: `fuerza:120`, `relieve:0` */
        if (tok.rfind("fuerza:", 0) == 0 && ui.hud.state().reliefStrength >= 0) ui.hud.state().reliefStrength = relief::strengthIn(std::atoi(tok.c_str() + 7));
        if (tok.rfind("relieve:", 0) == 0) ui.reliefPresetAsked = std::max(0, std::min(2, std::atoi(tok.c_str() + 8)));
        if (tok.rfind("paralaje:", 0) == 0 && ui.hud.state().headParallax >= 0)
          ui.hud.state().headParallax = std::max(0, std::min(ui.hud.state().headParallaxMost, std::atoi(tok.c_str() + 9)));
        float ax = 0, ay = 0, aw = 0, ah = 0;
        ui.hud.pillBounds(&ax, &ay, &aw, &ah);
        std::printf("[golpe] %s -> lienzo (%.0f,%.0f) -> golpe %d · pastilla %.0f,%.0f %.0fx%.0f escala %.2f\n",
                    tok.c_str(), (double)cx, (double)cy, (int)hit, (double)ax, (double)ay, (double)aw, (double)ah,
                    (double)ui.hud.scale());
        std::fflush(stdout);
        if (tiene && !clicFuera(ui, hit, cx, cy)) applyHit(ui, hit);
        /* a hit is a whole click: if it fell on a slider, the value is that point's and it is released */
        if (tiene && ui.dragging != Hud::HitNone) {
          ui.hud.dragTo(ui.dragging, cx, cy);
          ui.dragging = Hud::HitNone;
        }
        hechos++;
      }
    }
    glfwPollEvents();
    if (!followGameOutput()) {
      std::fprintf(stderr, "[display] the viewer output was disconnected\n");
      break;
    }
#if defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
    if (traceFrames && glfwGetTime() >= nextTraceFocus) {
      nextTraceFocus = glfwGetTime() + 0.03;
      if (monitorVentanas(ui)) {
        if (opts.desktop) {
          std::string focused;
          for (const auto &window : ui.wm.windows()) {
            if (window.active() && window.mapped && !window.minimized()) {
              focused = window.uuid;
              break;
            }
          }
          if (tracedDesktopFocus && *tracedDesktopFocus != focused)
            frameTrace.begin(frame_trace::Focus, "focus-desktop", frame_trace::Clock::now());
          tracedDesktopFocus = std::move(focused);
        } else if (WindowInfo window; ui.wm.find(opts.captureUuid, window)) {
          if (tracedWindowFocus && *tracedWindowFocus != window.active())
            frameTrace.begin(frame_trace::Focus, window.active() ? "focus-window-gained" : "focus-window-lost", frame_trace::Clock::now());
          tracedWindowFocus = window.active();
        }
      }
    }
#endif
#if defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
    // A closed tab may change the capture size and title before the service notices the fullscreen exit.
    const bool watchCapture = gameCaptureRecovery || ((managedVideo || opts.desktopReturn) && (tryMonitorVideo || compareCapture));
    const bool watchExit = opts.desktopReturn || (managedVideo && !opts.no3d && panelChannel.get() >= 0);
    const bool watchVideo = (watchExit || watchCapture) && !opts.desktop && !ui.exitVideo &&
                            !ui.entregada && !ui.entregar && haveCap && wv.fuenteReal();
    if (watchVideo && glfwGetTime() >= nextFullscreenCheck) {
      nextFullscreenCheck = glfwGetTime() + 0.03;
      WindowInfo video;
      bool backgroundVideo = false;
      if (monitorVentanas(ui)) {
        const bool fullscreen = ui.wm.find(opts.captureUuid, video) && video.mapped && video.fullscreen();
        if (watchExit && videoWasFullscreen && !fullscreen) {
          std::printf("[video] Fullscreen ended; keeping the last video frame for the transition\n");
          std::fflush(stdout);
          ui.exitVideo = true;
        }
        if (fullscreen && wv.fuenteAncho() == W && wv.fuenteAlto() == H) videoWasFullscreen = true;
        if (watchCapture && fullscreen && !ui.hud.state().pad && !ui.padToPanel && !ui.robando) {
          if (gameCaptureRecovery) {
            const auto outputs = ui.wm.outputs();
            backgroundVideo = video.active() && !video.minimized() && std::any_of(outputs.begin(), outputs.end(), [&](const auto &output) {
              return windowFillsOutput(video, output, captureOutput);
            });
          } else {
            backgroundVideo = (tryMonitorVideo || !comparedCapture) && videoWasFullscreen &&
                              videoFillsOutputWithFocusElsewhere(ui.wm, video, captureOutput);
          }
          if (backgroundVideo && settingsPanelOpen()) backgroundVideo = false;
        }
      }
      if (compareCapture && !gameCaptureRecovery) updateCaptureComparison(backgroundVideo);
      if (tryMonitorVideo || gameCaptureRecovery) updateMonitorVideo(video, backgroundVideo, glfwGetTime());
      if (gameCaptureRecovery && (!backgroundVideo || monitorRejected)) gameCaptureRecovery = false;
    } else if (!watchVideo) {
      if (compareCapture && !cancelComparison) updateCaptureComparison(false);
      if (monitorVideo) updateMonitorVideo({}, false, glfwGetTime());
      gameCaptureRecovery = false;
    }
#endif
#ifdef HAVE_CAPTURE
    if (ui.exitVideo && !opts.desktop) {
      if (exitRequestedAt < 0.0) {
        if (panelhandoff::notify(panelChannel.get(), panelhandoff::Control::ExitVideo)) exitRequestedAt = glfwGetTime();
        else ui.quit = true;
      } else if (glfwGetTime() - exitRequestedAt > 1.5) {
        ui.quit = true;
      }
      if (!ui.quit) glfwWaitEventsTimeout(0.015);
      continue;
    }
#endif
    /* (1.98) the controller: its central button opens the hub, and while open the hub has it */
    const bool depthControls = !apartado && !elHubDiceOculto && !wv.panelDepthComparison() &&
                               (ui.verProfundidad || ui.compactDepth);
    const bool normalControls = !opts.desktop &&
        (!ui.serviceGuide || !ui.videoBackSource.empty() || ui.padPillAsked || ui.hud.state().pad || ui.padGive || ui.padToPanel);
    if (!opts.noHud && (depthControls || ui.depthPadGrab || ui.depthPadReady || normalControls)) {
#ifdef HAVE_CAPTURE
      padStep(ui, glfwGetTime(), monitorVideo, depthControls, normalControls);
#else
      padStep(ui, glfwGetTime(), false, depthControls, normalControls);
#endif
    }
    /* the global shortcuts the user has pressed since the previous frame */
    if (atajos.abierto()) {
      for (const std::string &cual : atajos.pulsados()) atajoHub(ui, cual, "atajo global");
      /* (v1.18) a game's keys, as soon as it is known to be one */
      static int juegoVisto = -1;
      if (ui.esJuego >= 0 && ui.esJuego != juegoVisto) {
        juegoVisto = ui.esJuego;
        atajos.ponerJuego(ui.esJuego >= 0);   /* (2.7.5) a video too: End and Page Up/Down are frame generation there as well */
        if (ui.gameRelief()) std::printf("[atajos] game shortcuts: %s\n", atajos.resumen().c_str());
      }
    }
    /* (v1.57) what a game inside gamescope does with the shape it is given (aspect.h): the bars of the image, along two lines from
       each edge, three times per second; what is seen is remembered and the service acts on it. (v1.59) On any monitor, and whether
       it takes the change at all. (v1.60) At its own pace: with the effects' half second, eight looks took 24 s, and Rodolfo was
       only on the CRT for 20 */
    if (ui.esJuego == 1 && aspect::enabled()) {
      const double tAhora = glfwGetTime();
      static aspect::Watch watch;
      static std::string key;
      static aspect::Kept kept;
      static gsmode::Size given, started;
      static double next = 1.5, asked = -1.0;
      static bool toggled = false;
      static int axis = 0, side = 64, bars[4] = {-1, -1, -1, -1};
      static int colX[24], rowY[24];
      const int fw = wv.fuenteAncho(), fh = wv.fuenteAlto();
      if (asked >= 0.0) {
        std::vector<uint8_t> px;
        if (wv.tomarRecortes(px)) {
          asked = -1.0;
          std::vector<uint8_t> line[2][2];   /* which edge, which of the two lines */
          for (auto &e : line)
            for (auto &l : e) l.assign((size_t)(6 * side), 0);
          for (int k = 0; k < 24; k++)
            for (int along = 0; along < side; along++) {
              long sum = 0;
              for (int across = 0; across < side; across++) {
                const int x = axis ? along : across, y = axis ? across : along;
                const uint8_t *p = &px[((size_t)k * (size_t)(side * side) + (size_t)(y * side + x)) * 4];
                sum += (54 * p[0] + 183 * p[1] + 19 * p[2]) >> 8;
              }
              const int e = k / 12, l = (k % 12) / 6, b = k % 6;
              line[e][l][(size_t)(b * side + (e ? side - 1 - along : along))] = (uint8_t)(sum / side);
            }
          bars[axis * 2] = aspect::barOf(line[0][0], line[0][1]), bars[axis * 2 + 1] = aspect::barOf(line[1][0], line[1][1]);
          axis ^= 1;
          if (axis == 0) {   /* both measured */
            const double image = aspect::imageShape({fw, fh}, bars[0], bars[1], bars[2], bars[3]);
            static const bool tell = entornoOdyssey("ODYSSEYVK_ASPECT_DEBUG") != nullptr;
            if (tell)
              std::printf("[proporcion] %dx%d: bars %d %d %d %d · image %.3f, given %dx%d, started %dx%d\n", fw, fh, bars[0], bars[1], bars[2], bars[3], image,
                          given.w, given.h, started.w, started.h), std::fflush(stdout);
            const aspect::Watch::Said said = watch.look(image, given, started, kept, toggled);
            if (said) {
              const bool stored = aspect::learn(key, said == aspect::Watch::kFills ? 1 : said == aspect::Watch::kDoesNot ? -1 : 0,
                                                said == aspect::Watch::kRigid ? (toggled ? aspect::kRigidIt : aspect::kTryToggle)
                                                : said == aspect::Watch::kFollows ? aspect::kFollowsIt : said == aspect::Watch::kToggles ? aspect::kTogglesIt : 0,
                                                said == aspect::Watch::kForces);
              kept = aspect::of(key);
              static const char *kSaid[] = {"", "takes the change of shape", "does not change of shape while it is open", "takes it with Alt+Enter", "fills 4:3", "does not fill 4:3: it goes in 16:10",
                                            "started in 16:10 and draws in 16:9: it is the game's own"};
              std::printf("[proporcion] %s %s (given %dx%d, started in %dx%d, image %.3f)%s\n", key.c_str(), kSaid[said], given.w, given.h, started.w, started.h,
                          image, stored ? "" : " (not stored)");
              std::fflush(stdout);
              if (said == aspect::Watch::kDoesNot) ui.extraInfo = idioma::tr("Este juego no llena el 4:3: pasa a 16:10"), ui.extraHasta = tAhora + 4.0;
            }
          }
        } else if (tAhora - asked > 4.0) {
          asked = -1.0, axis = 0;
        }
      } else if (tAhora >= next && fw >= 640 && fh >= 480) {
        next = tAhora + 0.12;
        static double hubAt = -10.0;
        static bool needed = false;
        if (tAhora - hubAt >= 0.5 && axis == 0) {
          hubAt = tAhora;
          const auto hub = ajuste::leerEstadoHub();
          auto sizeOf = [&](const char *k) {
            gsmode::Size s;
            const auto it = hub.find(k);
            if (it != hub.end()) std::sscanf(it->second.c_str(), "%dx%d", &s.w, &s.h);
            return s;
          };
          const gsmode::Size g = sizeOf("interior"), st = sizeOf("arranco");
          const std::string k = gameKeyOf(ui);
          const auto al = hub.find("alterno");
          const bool t = al != hub.end() && al->second == "si";
          if (k != key || g != given || st != started || t != toggled) {   /* it has just been given it: it takes a moment to redraw */
            key = k, given = g, started = st, toggled = t, watch = aspect::Watch{};
            next = tAhora + 2.2;
          }
          kept = aspect::of(key);
          needed = !key.empty() && aspect::Watch::needed(given, started, kept, toggled);
        }
        if (needed && next < tAhora + 1.0) {
          const int s = fh >= 1800 ? 96 : 64;
          if (s != side) side = s, axis = 0;
          for (int i = 0; i < 24; i++) {
            const int e = i / 12, l = (i % 12) / 6, b = i % 6;
            const int in = side * (e ? b + 1 : b);
            colX[i] = axis ? (e ? fw - in : in) : (int)(fw * (l ? 0.58 : 0.42)) - side / 2;
            rowY[i] = axis ? (int)(fh * (l ? 0.58 : 0.42)) - side / 2 : (e ? fh - in : in);
          }
          if (wv.pedirRecortes(colX, rowY, 24, side, nullptr)) asked = tAhora;
        }
      }
    }
    /* (v1.18) the ReShade effects of the game below (efectos.h): its own or everyone's, looked at every half second (the
       panel writes them and they are collected here without reopening anything). Over a video, the videos' ones, which go
       apart (Rodolfo: «los efectos no sirven en videos», «tampoco hay preview effect en videos», «que los efectos para
       videos sean recordados de forma independiente»): before, over what was not a game, none */
    {
      static double tEf = -1.0;
      static long long firmaEf = -1;
      static int juegoEf = -2;
      static std::string appEf;
      const double tAhora = glfwGetTime();
      if (beamNeedsRefresh || tAhora - tEf >= 0.5) {
        tEf = tAhora;
        if (ui.esJuego < 0) sobreJuego(ui);
#if defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
        // Resolve the profile before using the upscaling settings.
        refreshVideoProfile(tAhora);
#endif
        /* (v1.57) the game inside gamescope may start after its window: it is looked for again every few seconds until it is known.
           Without it, its effects and its ShaderBeam were everybody's, and the panel was writing the videos' (Rodolfo, with Raji:
           «no me sirvio shaderbeam», «ningun shader de hecho») */
#ifdef HAVE_WAYLAND_WM
        static double tApp = -10.0;
        if (ui.esJuego == 1 && ui.appJuego.empty() && tAhora - tApp >= 3.0 && monitorVentanas(ui)) {
          tApp = tAhora;
          WindowInfo wg{};
          if (ui.wm.find(ui.opts->captureUuid, wg) && strLower(wg.appId) == "gamescope") ui.appJuego = gamescopeGameProfile(wg.pid);
          if (!ui.appJuego.empty()) std::printf("[efectos] the game inside gamescope is %s\n", ui.appJuego.c_str()), std::fflush(stdout);
        }
#endif
        /* ODYSSEYVK_EFECTOS_JUEGO=APPID (or «todos»): for the tests, as if the source were that game */
        static const char *forzado = entornoOdyssey("ODYSSEYVK_EFECTOS_JUEGO");
        effectDisplay = beamDisplay.poll(g_pantallaVisor);
        bool allowCaptureEffects = effectDisplay.primary;
#if defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
        if (!opts.desktop && !forzado && !allowCaptureEffects) allowCaptureEffects = secondaryMediaVisible(tAhora);
        else playback.follow({});
#endif
        mediaEffectsAllowed = !opts.desktop && (forzado || (allowCaptureEffects && ui.esJuego >= 0));
        const bool esVideoEf = mediaEffectsAllowed && !forzado && ui.esJuego == 0 && !ui.guestGameDepth;
        /* (2.7.5) the Full 3D desktop runs its own ReShade chain (effects/desktop.conf) on the whole composed frame it captures,
           before the weave and with the desktop's depth, like a game's in the viewer. Rodolfo: «sirve bien DLSS pero no los
           efectos de ReShade» (the desktop's page listed them and the viewer never loaded them) */
        const bool desktopEf = opts.desktop && !forzado;
        const std::string app = forzado ? (std::string(forzado) == "todos" ? std::string() : std::string(forzado))
                                : desktopEf ? std::string(efectos::kDesktop)
                                        : (esVideoEf ? std::string(efectos::kVideos) : ui.effectProfile());
        const long long f = mediaEffectsAllowed || desktopEf ? efectos::firma(app) : 0;
        /* (v1.18) the videos' upscaling (reescala.h): its settings, the measurement of how many pixels each texel of the
           video takes and, if anything changes, the chain again. Only over a video */
        {
          Reescalado &R = g_reescala;
          Hud::State::Fg &fgR = ui.hud.state().fg;
          if (esVideoEf && tAhora - R.tAjustes >= 1.0) {
            R.tAjustes = tAhora;
            auto config = ajuste::leerServeConf();
            if (ui.youtube) videoprofile::applyYoutube(config);
            const reescala::Ajustes nuevo = reescala::deServeConf(config);
            if (!(nuevo == R.aj)) {
              if (nuevo.puesto != R.aj.puesto || nuevo.origen != R.aj.origen) R.historia.nueva(), R.tMedida = -10.0;
              R.aj = nuevo;
            }
          }
          const bool puesto = esVideoEf && R.aj.puesto;
          const int fw = wv.fuenteAncho(), fh = wv.fuenteAlto();
          std::string firma, dicho;
          if (puesto && fw >= 640 && fh >= 360) {
            if (fw != R.w || fh != R.h) R.w = fw, R.h = fh, R.historia.nueva(), R.tMedida = -10.0;
            /* each second while none is valid or the last measurement does not match the valid one (the video changed
               resolution); if not, every three. (v1.24) In three stages, without stopping the drawing: the crops are asked
               for (the lattice copies them with the next frame), they are collected once they are there and the arithmetic
               goes in another thread; what they vote is noted at the end */
            if (R.contando && R.cuenta.valid() && R.cuenta.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
              const std::pair<reescala::Votos, std::string> r = R.cuenta.get();
              R.contando = false;
              R.historia.apunta(r.first);
              /* the first ones and, every 5 s, those that do not match the valid one (to see in the log how a resolution
                 change is going): what it voted */
              static int dichas = 0;
              static double tDichaRara = -10.0;
              const bool rara = !R.historia.estable() && tAhora - tDichaRara >= 5.0;
              if (rara) tDichaRara = tAhora;
              if (dichas < 3 || rara) dichas++, std::printf("[reescalado] medida %d: %s\n", R.vuelta, r.second.c_str()), std::fflush(stdout);
            }
            if (R.pedido) {
              std::vector<uint8_t> rec;
              if (wv.tomarRecortes(rec)) {
                R.pedido = false;
                if (R.pw == fw && R.ph == fh && !R.contando) {   /* (if the source changed size meanwhile, they are not valid) */
                  R.contando = true;
                  std::vector<int> x0(R.px, R.px + reescala::kRecortes), y0(R.py, R.py + reescala::kRecortes);
                  R.cuenta = std::async(std::launch::async, [rec = std::move(rec), x0, y0, fw, fh] {
                    std::string cuenta;
                    reescala::Votos v = reescala::votar(rec.data(), x0.data(), y0.data(), fw, fh, &cuenta);
                    return std::make_pair(v, cuenta);
                  });
                }
              } else if (tAhora - R.tMedida > 4.0) {
                R.pedido = false;   /* they did not arrive (the lattice did not draw): they are asked for again */
              }
            } else if (R.aj.origen == 0 && !R.contando && tAhora - R.tMedida >= (R.historia.estable() ? 3.0 : 1.0)) {
              reescala::sitios(fw, fh, R.vuelta++, R.px, R.py);
              std::string eR;
              if (wv.pedirRecortes(R.px, R.py, reescala::kRecortes, reescala::kLado, &eR)) R.pedido = true, R.pw = fw, R.ph = fh, R.tMedida = tAhora;
              else if (R.vuelta == 1) std::printf("[reescalado] no se pudo pedir la fuente para medirla: %s\n", eR.c_str()), std::fflush(stdout);
            }
            const double medido = R.aj.origen > 0 ? reescala::pasoDeAlto(fw, fh, R.aj.origen) : R.historia.paso();
            double paso = medido >= reescala::kPasoMinimo ? medido : 0.0;
            /* the final resolution: the screen's or, if a smaller one was chosen, that one. A video that already reaches it
               is not raised */
            const int final = R.aj.final > 0 ? std::min(R.aj.final, fh) : fh;
            const int altoVideo = paso > 0.0 ? reescala::altoDePaso(fw, fh, paso) : 0;
            if (paso > 0.0 && altoVideo >= final) paso = 0.0;
            R.paso = paso;
            /* (v1.23) and if one larger than the screen was chosen (6K, 8K), the upscaling comes out at that size (with the
               capture's aspect ratio) and the lattice reduces it to the screen */
            /* (v1.24) and also with the video that already reaches the screen, or almost (Rodolfo: «si el video llega a la
               resolucion de pantalla o casi, de todos modos dejame ir a resoluciones superiores»): with no grid to recover,
               the step is 1 (each pixel of the capture, one point) and FSR 1 raises it from the screen to that size */
            if (paso <= 0.0 && R.aj.final > fh) paso = 1.0;
            R.paso = paso;
            R.salW = R.salH = 0;
            if (paso > 0.0 && R.aj.final > fh) {
              R.salH = R.aj.final;
              R.salW = (int)std::lround((double)R.aj.final * fw / fh / 2.0) * 2;
              if (R.salW > 8192) R.salW = 8192, R.salH = (int)std::lround(8192.0 * fh / fw / 2.0) * 2;
            }
            /* what is not upscaled goes through nothing: without a signature the effect is not set (it is on by default: a
               video that already reaches the screen has to stay as it is, and without spending) */
            if (paso > 0.0) {
              char t[96];
              std::snprintf(t, sizeof t, "%.4f|%.2f|%dx%d", paso, (double)R.aj.nitidez, R.salW, R.salH);
              firma = t;
              dicho = std::to_string(paso == 1.0 ? fh : altoVideo) + "p → " + std::to_string(R.salW > 0 ? R.salW : fw) + "×" + std::to_string(R.salH > 0 ? R.salH : fh) + " · FSR 1";
            } else if (R.aj.origen == 0 && medido < 0.0) dicho = idioma::tr("midiendo el vídeo…");
            else if (medido >= reescala::kPasoMinimo) dicho = idioma::trf("el vídeo ya llega a {}p: se deja como llega", {std::to_string(final)});
            else dicho = idioma::tr("el vídeo ya va casi a la resolución de la pantalla: se deja como llega");
          } else if (puesto) {
            dicho = idioma::tr("midiendo el vídeo…");
          }
          const int finalK = R.aj.final == 1080 ? 1 : R.aj.final == 1440 ? 2 : R.aj.final == 2160 ? 3 : R.aj.final == 3240 ? 4 : R.aj.final == 4320 ? 5 : 0;
          if (fgR.reescala != puesto || fgR.reescalaDicho != dicho || fgR.reescalaFinal != finalK)
            fgR.reescala = puesto, fgR.reescalaDicho = dicho, fgR.reescalaFinal = finalK, ui.inputChanged = true;
          if (dicho != R.dicho) {
            R.dicho = dicho;
            /* and in the state, for the panel's Reescalado tab */
            if (FILE *fe = std::fopen(rutaEstadoOdyssey("reescalado").c_str(), "we")) {
              std::fputs((dicho + "\n").c_str(), fe);
              std::fclose(fe);
            }
            if (puesto) std::printf("[reescalado] %s (fuente de %dx%d, nitidez %.2f%s)\n", dicho.c_str(), fw, fh, (double)R.aj.nitidez,
                                    R.aj.origen > 0 ? ", el alto del video puesto a mano" : "");
            else std::printf("[reescalado] apagado\n");
            std::fflush(stdout);
          }
          R.firma = firma;
        }
        static std::string firmaRsEf;
        /* (v1.18) ShaderHub's performance mode, which can be changed live (its button, or Ajustes) */
        static int rendEf = -1;
        static bool inGameEf = false;
        static std::string renderEf;
        const bool rendAhora = esShaderHub && shaderhub::rendimiento();
        /* (3.2.38) not while the game's frames come straight from the game: the effects' layer sits under ours and sees no
           present then, so the viewer applies them; back in the game as soon as the frames go through its window again */
        const bool inGameNow = !ui.outsideOnly && !ui.guestGameDepth && g_effectsInGame && !g_directOn && !g_forgeSinkOn && !forzado && !esVideoEf && !desktopEf;   /* (3.5.6) also Neural Forge's frames */
        const int effectsSource = mediaEffectsAllowed ? 1 : desktopEf ? 2 : 0;
        if (effectsSource != juegoEf || f != firmaEf || app != appEf || (rendAhora ? 1 : 0) != rendEf || g_reescala.firma != firmaRsEf ||
            inGameNow != inGameEf || (inGameNow && g_renderEffects != renderEf)) {
          juegoEf = effectsSource, firmaEf = f, appEf = app, rendEf = rendAhora ? 1 : 0, firmaRsEf = g_reescala.firma, inGameEf = inGameNow;
          renderEf = inGameNow ? g_renderEffects : std::string();
#ifdef HAVE_ORT
          if (shRend != rendAhora) {
            hiloRed.esperar();
            if (!shRend && red.ready()) modeloActivo = red.modelPath();
            red.setImageOnly(rendAhora);
            hiloRed.memoriaTexto.olvidar();
            ++gameGuideProfile;
            wv.dropDepthMap();
            convActivo = false;
            convPendiente = true;
            cadaConv = opts.convEach;
          }
#endif
          shRend = rendAhora;
          ui.hud.state().p2dRendimiento = rendAhora;
          efectos::Ajustes aj = mediaEffectsAllowed || desktopEf ? efectos::cargar(app) : efectos::Ajustes{};
          if (esShaderHub && !shaderhub::kDepthConverter) efectos::apagarLosDeProfundidad(aj);
          if (inGameNow) {
            if (renderEf.empty()) {
              aj.puestos = false, aj.lista.clear();
              std::printf("[efectos] the game runs its effects inside it (its layer): none here\n");
            } else {
              const std::string names = ":" + renderEf + ":";
              aj.lista.erase(std::remove_if(aj.lista.begin(), aj.lista.end(), [&](const efectos::Efecto &effect) {
                return names.find(":" + effect.nombre + ":") != std::string::npos;
              }), aj.lista.end());
              std::printf("[effects] the game's launch keeps these on its render card: %s\n", renderEf.c_str());
            }
          }
          ui.hud.state().efectosPuestos = (mediaEffectsAllowed || desktopEf) && aj.puestos;
          /* (v1.18) the videos' upscaling (if it has to be upscaled: with a signature), the first of the chain and apart
             from the effects' switch: with them off it runs alone */
          if (!g_reescala.firma.empty() && esVideoEf) {
            efectos::Efecto r;
            r.nombre = efectos::kReescalado, r.activo = true;
            char t[32];
            std::snprintf(t, sizeof t, "%.5f", g_reescala.paso);
            r.fijar("Paso", t);
            std::snprintf(t, sizeof t, "%.3f", (double)g_reescala.aj.nitidez);
            r.fijar("Nitidez", t);
            /* (v1.23) with the background larger than the capture, what the capture measures (the shader reads it by
               indices) */
            r.fijar("Fuente[0]", std::to_string(g_reescala.salW > 0 ? g_reescala.w : 0));
            r.fijar("Fuente[1]", std::to_string(g_reescala.salW > 0 ? g_reescala.h : 0));
            if (!aj.puestos) aj.lista.clear();
            aj.lista.insert(aj.lista.begin(), r);
            aj.puestos = true;
          }
          /* (v1.18) the preview no longer turns them on: with the general switch off, the game comes out without effects on
             both sides of the line (Rodolfo: «el boton de encendido general no hace nada»: with the view on, the chain ran
             just the same and the «with effects» side did not change) */
          wv.efectosEnPantalla(aj.puestos);
          {   /* (v1.23) the chain's background: the source's, or that of the upscaling's final resolution if it exceeds the screen's */
            const bool conSalida = !g_reescala.firma.empty() && esVideoEf && g_reescala.salW > 0;
            wv.efectos().fijarSalida(conSalida ? g_reescala.salW : 0, conSalida ? g_reescala.salH : 0);
          }
          wv.efectos().ajustar(aj);
          ui.inputChanged = true;
          if (mediaEffectsAllowed || desktopEf) {
            std::string lista;
            for (const efectos::Efecto &e : aj.lista)
              if (e.activo) lista += (lista.empty() ? "" : ", ") + e.nombre;
            std::printf("[efectos] %s (%s): %s\n", aj.puestos ? "on" : "off", desktopEf ? "the desktop's" : esVideoEf ? "the videos'" : aj.propio ? "the game's" : "everyone's",
                        lista.empty() ? "none" : lista.c_str());
            std::fflush(stdout);
          }
        }
      }
    }
    /* (v1.18) the gap of the effects' view the panel leaves, each tenth of a second (it follows the panel as it opens and
       closes; the effects are adjusted above, every half second) */
    {
      static double tVista = -1.0;
      static bool vistaViva = false;   /* (v1.25) with a view on it is looked at more often: the line is dragged */
      if (glfwGetTime() - tVista >= (vistaViva ? 0.03 : 0.1)) {
        tVista = glfwGetTime();
        float vx = 0, vy = 0, vw = 0, vh = 0, vc = 0;
        bool vSoloIzq = false;   /* (v1.23) the depth's: to the right of the line, what the lattice paints */
        int vModo = 0;           /* (v1.25) 2: ShaderBeam's debug view, from the panel */
        /* (2.7.5) and the Full 3D viewer, for the desktop's page: the same line divides its neural pass (VkWeave::neuralLine), and
           left of it the desktop is painted as it is captured. Only the plain view: the depth and ShaderBeam views are a game's */
        bool hayVista = (mediaEffectsAllowed || opts.desktop) && efectos::vistaPedida(&vx, &vy, &vw, &vh, &vc, &vSoloIzq, &vModo);
        if (hayVista && opts.desktop && !mediaEffectsAllowed && vModo != 0 && vModo != 3 && vModo != efectos::kEffectsPanelWipe) hayVista = false, vSoloIzq = false, vModo = 0;
        /* ODYSSEYVK_VISTA_PRUEBA="x y ancho alto raya solo" (workshop, v1.23): the view as if the panel asked for it,
           without its file (which belongs to the real runtime folder): to try it in the separate compositor */
        if (static const char *vp = entornoOdyssey("ODYSSEYVK_VISTA_PRUEBA"); vp) {
          int solo = 0;
          hayVista = std::sscanf(vp, "%f %f %f %f %f %d", &vx, &vy, &vw, &vh, &vc, &solo) >= 5;
          vSoloIzq = solo == 1, vModo = solo;
        }
        vistaViva = hayVista;
        /* (v1.25) ShaderBeam's debug view from the panel (mode 2): nothing is copied on top of the lattice (the beam goes
           in it); it is only told where the gap is and where the line goes. Without the panel, the whole screen */
        {
          haz::Zona z;
          if (hayVista && vModo == 2) {
            z.x = std::clamp(vx, 0.0f, 0.9f), z.y = std::clamp(vy, 0.0f, 0.9f);
            z.w = std::clamp(vw, 0.1f, 1.0f - z.x), z.h = std::clamp(vh, 0.1f, 1.0f - z.y);
            z.raya = std::clamp(vc, z.x + 0.01f, z.x + z.w - 0.01f);
            hayVista = false;
          }
          if (z != wv.zonaHaz()) wv.ponerZonaHaz(z), ui.inputChanged = true;
        }
        if (hayVista) wv.ponerVista(vx, vy, vw, vh, vc, vSoloIzq, vModo == 3, vModo == efectos::kEffectsPanelWipe || vModo == 3);
        else wv.ponerVista(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        /* (v1.18) said when it is set and removed: it is seen in the log whether the panel's view reached the viewer */
        static bool vistaDicha = false;
        if (hayVista != vistaDicha) {
          vistaDicha = hayVista;
          if (hayVista) std::printf("[efectos] vista previa puesta: el juego en %.3f,%.3f %.3fx%.3f de la pantalla, la raya en %.3f\n", vx, vy, vw, vh, vc);
          else std::printf("[efectos] vista previa quitada\n");
          std::fflush(stdout);
        }
      }
    }
#ifdef HAVE_ORT
    if (ui.outsideOnly) ui.alternarModelo = false;
    if (ui.alternarModelo) {
      ui.alternarModelo = false;
      const bool antes = red.gameDepthWanted();
      ui.fromMemory = false;
      if (ui.oemOn) ui.oemOn = false, ponerFuenteJuego(ui.oemBaseSource);   /* (v1.48) */
      depthmem::store(ui.gameKey, antes ? "neural" : fuenteJuego() == 1 ? "dlss" : "nativa");
      red.setUsarJuego(!antes);
      ui.extraInfo = antes ? idioma::trf("Profundidad: {}", {nombreCorto(g_modeloEnUso)}) : std::string(idioma::tr("Profundidad: nativa"));
      ui.extraHasta = glfwGetTime() + 3.0;
      ui.inputChanged = true;
      std::printf("[atajos] profundidad: %s\n", antes ? "el modelo elegido" : "DLSS");
      std::fflush(stdout);
    }
#endif
    /* ---- the live adjustment channel: the settings window (separate process) and `ctl tuning` ---- Once every tenth of a
       second the file ~/.local/state/odysseyvk/ajuste is looked at and, only if it CHANGED, the numbers asked for are
       applied. The "only if it changed" is important: the written numbers are an ORDER, not the truth, and if they were
       applied again frame after frame a key pressed afterwards would be undone by itself. Besides, the viewer leaves in
       `estado` what it is really using (the window paints from there, not from what it believes) and in `preferencias.log`
       each number that moved, whether it came from the key, the pill or the window, with the network that was set: that way
       it can be gone over afterwards what was tried and with what. */
    {
      static ajuste::Lector lector;
      static std::map<std::string, double> foto;   /* the numbers of the previous look */
      static bool fotoPuesta = false;
      static double ultimoVistazo = 0.0, ultimoEstado = 0.0;
      const double momento = glfwGetTime();
      const bool releaseVideoPad = ui.closingVideoPill && ui.pads && ui.pads->idle();
      if (momento - ultimoVistazo >= 0.1 || releaseVideoPad) {
        ultimoVistazo = momento;
#ifdef HAVE_ORT
        if (red.ready()) { g_modeloEnUso = red.modelPath(); g_tarjetaEnUso = descTarjeta(); }
#endif
        const std::map<std::string, double> actual = ajusteActual(ui, wv);
        if (fotoPuesta)
          for (const auto &kv : actual) {
            const auto antes = foto.find(kv.first);
            if (antes == foto.end() || antes->second == kv.second) continue;
            ajuste::registrar(kv.first, fmtNumero(antes->second), fmtNumero(kv.second),
                              nombreCorto(g_modeloEnUso), "la tecla o la pastilla");
          }
        foto = actual;
        fotoPuesta = true;
        std::map<std::string, double> pedidos;
        std::map<std::string, std::string> palabras;   /* the word orders: `capa`, `camara`, `mono` */
        std::string modeloPedido;
        /* (v1.16) the first look at the file (whether or not there is anything): what it brings is from before this
           viewer */
        static bool primerVistazo = true;
        [[maybe_unused]] const bool vistazoInicial = primerVistazo;
        primerVistazo = false;
        if (lector.cambio(pedidos, modeloPedido, &palabras)) {
          for (const auto &kv : pedidos) {
            if (ajuste::esOrden(kv.first)) continue;   /* the watcher attends to `overlay`, not us */
            aplicarAjuste(ui, wv, kv.first, kv.second);
          }
          /* `capa = ocultar|mostrar|alternar`: the same key sent through a file. It serves the case in which another window
             kept the screen's keyboard (a full-screen page that piled up on top of the viewer, a game that grabs the
             keyboard): there the key does not reach us, but we read the file just the same every tenth of a second. */
          if (!vistazoInicial && !palabras.empty()) ui.motionSettings.update(palabras);
          const auto ordenCapa = palabras.find("capa");
          if (const auto action = palabras.find("mando_pastilla"); !vistazoInicial && !opts.desktop && action != palabras.end())
            requestControllerPill(ui, action->second);
          if (!vistazoInicial && !opts.desktop && !esShaderHub && seguroNoJuego(ui) && palabras.count("mando_formato_3d")) {
            applyHit(ui, ui.hud.state().modo3d >= 2 ? Hud::HitModoNormal : Hud::HitModoDividido);
            ui.inputChanged = true;
          }
          if (!vistazoInicial && !opts.desktop && palabras.count("mando_escritorio")) {
            if (ui.hud.state().pad) padClose(ui, "show desktop");
            if (opts.desktopReturn) ui.exitVideo = true;
            else if (!ui.entregada) ui.entregar = true;
          }
          if (ordenCapa != palabras.end()) {
            const std::string v = strLower(ordenCapa->second);
            const bool puesta = ui.hud.overlayVisible();
            bool querida = puesta;
            if (v == "ocultar" || v == "quitar" || v == "0" || v == "no" || v == "off")
              querida = false;
            else if (v == "mostrar" || v == "poner" || v == "1" || v == "si" || v == "on")
              querida = true;
            else if (v == "alternar" || v == "toggle")
              querida = !puesta;
            else
              std::printf("[capa] no entiendo `capa = %s`: vale ocultar, mostrar o alternar\n", v.c_str());
            cambioCapa(ui, querida, "ctl pill");
          }
          const auto orden3D = palabras.find("3d");
          if (orden3D != palabras.end()) {
            const std::string v = strLower(orden3D->second);
            bool puesto = ui.hud.state().weaveOn;
            if (v == "apagar" || v == "quitar" || v == "0" || v == "no" || v == "off")
              puesto = false;
            else if (v == "encender" || v == "poner" || v == "1" || v == "si" || v == "on")
              puesto = true;
            else if (v == "alternar" || v == "toggle")
              puesto = !puesto;
            else
              std::printf("[3d] no entiendo `3d = %s`: vale encender, apagar o alternar\n", v.c_str());
            cambio3D(ui, puesto, "ctl 3d");
          }
          /* `legado = encender|apagar|alternar`: the legacy mode, through a file. It is the same door as the settings
             window's switch; the hub remembers it in serve.conf and passes it on starting, so it can be changed without
             closing the session. */
          const auto ordenLegado = palabras.find("legado");
          if (ordenLegado != palabras.end()) {
            const std::string v = strLower(ordenLegado->second);
            bool querido = ui.hud.state().legado;
            if (v == "apagar" || v == "quitar" || v == "0" || v == "no" || v == "off")
              querido = false;
            else if (v == "encender" || v == "poner" || v == "1" || v == "si" || v == "on")
              querido = true;
            else if (v == "alternar" || v == "toggle")
              querido = !querido;
            else
              std::printf("[legado] no entiendo `legado = %s`: vale encender, apagar o alternar\n", v.c_str());
            cambioLegado(ui, wv, querido, "ctl legacy");
          }
          /* `vista = 1|0`: the Camera sheet's Preview checkbox asking for the live camera. With `vista = 1` the copy of the
             frame we store in `camara.jpg` goes out eight times per second instead of one every two, and the window keeps
             refreshing it; the camera is not opened twice nor asked for anything new, because the tracking's thread is
             already reading it at its rate. With `vista = 0` it goes back to the quiet cadence, which is the one that does
             not spend extra disk. */
          /* `barra = guardar` or `barra = 12`: storing small copies of the frame to tune the player's bar detector (see the
             split video's block, further down) */
          const auto ordenBarra = palabras.find("barra");
          if (ordenBarra != palabras.end()) {
            /* the order carries its time (`16@1764100000`): the adjustment file stays written and the viewer also reads it
               on starting, so without the time each new session would store again */
            const std::string &v = ordenBarra->second;
            const int n = std::atoi(v.c_str());
            const size_t arroba = v.find('@');
            const long long hora = arroba == std::string::npos ? 0 : std::atoll(v.c_str() + arroba + 1);
            const long long edad = (long long)std::time(nullptr) - hora;
            if (n > 0 && edad >= 0 && edad <= 300) {
              g_barraGuardar = std::min(n, 60);
              std::printf("[barra] se guardaran %d copias chicas del cuadro en %s\n", g_barraGuardar,
                          ajuste::rutaBarra().c_str());
              std::fflush(stdout);
            }
          }
          /* `cargar_red = si` (v0.94): the settings panel has just downloaded the open network. If the converter was asked
             for and without a network, it is loaded now and the video goes to 3D without closing anything. (`red = N` is
             another order, that of changing networks with the converter already running.) */
          /* `idioma = fr` (v1.07): the settings panel changed the language. The pill and its notices already come out in
             the new one: the letters atlas is redone (with the Chinese or Japanese ones if due). */
          /* `capa_fps_tope = N` (v1.14): the layer's FPS cap, from Fluidez's slider; 0 = no cap */
          if (const auto ot = palabras.find("capa_fps_tope"); ot != palabras.end()) {
            const int n = std::max(0, std::atoi(ot->second.c_str()));
            ponerTopeCapa((unsigned)n);
            std::printf("[capa] tope de FPS de la capa: %s\n", n > 0 ? (std::to_string(n) + " por segundo").c_str() : "sin tope");
            std::fflush(stdout);
          }
          /* (v1.18) `profundidad_dlss = si|no` and `hud_plano = si|no`: the switches of the settings window's «Juegos con
             DLSS», at once (before, they were only valid from the next video). With the depth off, the network comes back
             (or, in the performance mode, the depth without a network) on the next frame */
          for (const char *clave : {"profundidad_dlss", "hud_plano", "hud_exclude_small"})
            if (const auto od = palabras.find(clave); od != palabras.end()) {
              const std::string v = strLower(od->second);
              const bool si = !(v == "no" || v == "0" || v == "apagar");
              if (std::strcmp(clave, "hud_plano") == 0) ponerHudPlano(si);
              else if (std::strcmp(clave, "hud_exclude_small") == 0) setExcludeSmallHud(si);
              else if (!vistazoInicial) red.setUsarJuego(si);   /* (v1.47) likewise */
              std::printf("[ajustes] %s: %s\n", clave, si ? "si" : "no");
              std::fflush(stdout);
            }
          /* (v1.46) `fuente_profundidad = nativa|dlss|neural`: the settings window's depth mode, the same as the capsule */
          /* not what the file brought from before this viewer: serve.conf says it, and an old order of the panel's would undo
             a click on the pill */
          if (const auto of = palabras.find("fuente_profundidad"); of != palabras.end() && !vistazoInicial) {
            const std::string v = strLower(of->second);
            ui.fromMemory = false;
            if (const int src = depthmem::sourceOf(v); src > 0 && src != depthmem::kOem) {
              ui.depthSourceAsked = src;
              if (red.sinRed() != 0 && sobreJuego(ui)) ui.modoRedPedido = 2;
            }
          }
#ifdef HAVE_CAPTURE
          /* (2.0) Full 3D mode's settings, as they are dragged in the 3D tab */
          if (const auto fv = palabras.find("full3d_vista"); opts.desktop && fv != palabras.end() && !vistazoInicial && desk3d::readOrder(fv->second, deskOptions)) {
            desk.choose(deskOptions, deskBackdrop);
#ifdef HAVE_OPENCV
            desk.gazeTilt(gazeOn || deskOptions.angularMotion);
#endif
            ui.inputChanged = true;
          }
#ifdef HAVE_OPENCV
          if (opts.desktop && !vistazoInicial && palabras.count("full3d_recenter") && deskOptions.angularMotion) {
            headRecenterAt = glfwGetTime() + 1.0;
            const auto ticket = palabras.find("full3d_recenter_id");
            recenterTicket = ticket == palabras.end() ? std::string() : ticket->second;
          }
          if (const auto gazeOrder = palabras.find("full3d_mirada"); opts.desktop && gazeOrder != palabras.end() && !vistazoInicial) {
            gaze::Calibration next;
            const bool measuring = gazeOrder->second == "calibrar";
            const bool calibrated = next.read(gazeOrder->second);
            if (measuring || calibrated || gazeOrder->second == "no") {
              gazeCalibration = next;
              gazeProbe = measuring;
              gazeOn = calibrated;
              gazeNow = {};
              fo.set.sampleGaze = gazeProbe || gazeOn;
              feed.sampleGaze(fo.set.sampleGaze);
              desk.gazeTilt(gazeOn || deskOptions.angularMotion);
              wv.setGazeTilt(0.0f, 0.0f);
              ui.inputChanged = true;
            }
          }
#endif
#endif
          /* (v1.48) `pildora_oem = si|no`: the 3D tab's switch, the OEM mode's pill (with it off, the mode too) */
          if (const auto op = palabras.find("pildora_oem"); op != palabras.end()) {
            const std::string v = strLower(op->second);
            g_oemPill = !(v == "no" || v == "0" || v == "apagar");
            if (!g_oemPill) {
              if (ui.oemOn) ui.fromMemory = false, ui.oemAsked = 2;
              ui.hud.state().oemAsk = false;
            }
            ui.inputChanged = true;
          }
          /* `fps_juego = si|no` (v1.13): the settings window's switch, the pill's FPS box */
          if (const auto of = palabras.find("fps_juego"); of != palabras.end()) {
            const std::string v = strLower(of->second);
            g_fpsCuadro = !(v == "no" || v == "0" || v == "apagar");
            ui.fpsFromPill = -1;
            ui.inputChanged = true;
          }
          if (const auto order = palabras.find("hud_layout"); order != palabras.end()) {
            ui.hud.layout = hudlayout::decode(order->second);
            ui.inputChanged = true;
          }
          /* (v1.18) `fps_estilo`: the FPS monitor's style, chosen in its tile's menu */
          if (const auto oe = palabras.find("fps_estilo"); oe != palabras.end()) {
            g_fpsEstilo = estiloFpsDe(oe->second);
            ui.inputChanged = true;
            std::printf("[cuadrito] style: %s\n", oe->second.c_str());
            std::fflush(stdout);
          }
          /* (v1.38) `fps_video = si|no`: the videos' box, from the FG tab */
          if (const auto ov = palabras.find("fps_video"); ov != palabras.end()) {
            g_fpsVideo = strLower(ov->second) == "si";
            ui.fpsFromPill = -1;
            ui.inputChanged = true;
            std::printf("[cuadrito] video box: %s\n", g_fpsVideo ? "on" : "off");
            std::fflush(stdout);
          }
          /* (v1.17) `monitor = a,b,...|no`: what the box watches, chosen in its tile's menu */
          if (const auto om = palabras.find("monitor"); om != palabras.end()) {
            g_monitor = monitor::deTexto(om->second);
            ui.inputChanged = true;
            std::printf("[cuadrito] watching: %s\n", om->second.c_str());
            std::fflush(stdout);
          }
          /* `preajuste = 0|1|2` (experimental branch): the panel chose a preset of the performance mode */
          if (const auto op = palabras.find("preajuste"); op != palabras.end()) {
            const int k = std::atoi(op->second.c_str());
            if (k >= 0 && k <= 2) ui.preajustePedido = k;
          }
          const auto ordenIdioma = palabras.find("idioma");
          if (ordenIdioma != palabras.end()) {
            const int l = idioma::deCodigo(ordenIdioma->second);
            if (l >= 0 && l != idioma::actual()) {
              idioma::poner(l);
              std::string herr2;
              if (ui.hud.buildAtlas(&herr2))
                wv.setAtlas(ui.hud.atlasPixels(), ui.hud.atlasW(), ui.hud.atlasH());
              else
                std::fprintf(stderr, "[interfaz] atlas: %s\n", herr2.c_str());
              std::printf("[interfaz] idioma: %s\n", idioma::codigo(l));
              std::fflush(stdout);
            }
          }
          /* `atajos = recargar` (v1.09): a shortcut was changed in the panel. They are read again and the global ones are
             registered anew with the new combinations. */
          if (palabras.count("atajos")) {
            cargaAtajos(ui);
            if (atajos.abierto()) {
              atajos.cerrar();
              std::string eA;
              if (atajos.abrir(&eA)) {
                atajos.ponerJuego(ui.esJuego >= 0);   /* (2.7.5) a video too: End and Page Up/Down are frame generation there as well */
                std::printf("[atajos] de nuevo: %s\n", atajos.resumen().c_str());
              }
              else std::printf("[atajos] no se pudieron registrar otra vez: %s\n", eA.c_str());
            } else {
              std::printf("[atajos] recargados (solo con el visor enfocado)\n");
            }
            std::fflush(stdout);
          }
#ifdef HAVE_ORT   /* (v1.16, as in Noa3's PR #2) loading the network only makes sense with the network */
          const auto ordenRed = palabras.find("cargar_red");
          if (ordenRed != palabras.end()) {
            if (ui.rutaRed[2].empty() && fileExists(rutaRedNuestra())) ui.rutaRed[2] = rutaRedNuestra();
            /* the light one (fp16) was downloaded with the usual one set: it is changed to it live (experimental branch) */
            if (ui.rutaRed[2] == rutaRedVieja() && rutaRedNuestra() == rutaRedLigera()) {
              ui.rutaRed[2] = rutaRedLigera();
              /* (v1.16, from Noa3's PR #2) not on the CPU: there FP32 stays (DepthNet::init would set it again) */
              if (modeloActivo == rutaRedVieja() && convActivo && red.device() != "CPU") ui.redRutaPedida = rutaRedLigera();
              else if (modeloActivo == rutaRedVieja()) modeloActivo = rutaRedLigera();
            }
            if (modeloActivo.empty() || !fileExists(modeloActivo)) modeloActivo = ui.rutaRed[2];
            if (!convActivo && !modeloActivo.empty() && fileExists(modeloActivo)) {
              std::printf("[conversor] la red de profundidad ya esta (%s): se carga ahora\n", modeloActivo.c_str());
              std::fflush(stdout);
              ui.convWant = true;
            }
          }
#endif
          /* `dividido_suavizado = si|no`: the program's settings send it. It changes what the split video button does and,
             if a split one is being watched right now, changes it at once. */
          const auto ordenSuave = palabras.find("dividido_suavizado");
          if (ordenSuave != palabras.end()) {
            const std::string v = strLower(ordenSuave->second);
            const bool autoQ = (v == "auto" || v == "automatico");
            const bool quiere = autoQ || !(v == "no" || v == "0" || v == "off" || v == "apagar" || v == "quitar");
            if (quiere != ui.suavizado || autoQ != ui.suavizadoAuto) {
              ui.suavizado = quiere;
              ui.suavizadoAuto = autoQ;
              ui.hud.state().suavizado = quiere;
              std::printf("[formato] los ajustes dejan el suavizado del video dividido en: %s\n",
                          autoQ ? "solo si hace falta" : (quiere ? "siempre" : "nunca"));
              std::fflush(stdout);
              if (!autoQ && ui.hud.state().modo3d >= 2 && ui.hud.state().weaveOn) ui.modoPedido = quiere ? 3 : 2;
            }
          }
          if (const auto action = palabras.find("depth_comparison"); !vistazoInicial && action != palabras.end()) {
            const auto output = depthdiag::requestedOutput(action->second);
            // The settings column names the state it wants; the wheel and the shortcut toggle.
            const auto wanted = depthdiag::requestedState(action->second);
            if ((output.empty() || output == g_pantallaVisor) && wanted.value_or(!ui.verProfundidad) != ui.verProfundidad) {
              const char *source = depthdiag::fromPanel(action->second) ? "settings panel" :
                                   depthdiag::fromController(action->second) ? "controller" : "desktop shortcut";
              atajoHub(ui, "verprof", source);
            }
          }
          if (const auto blend = palabras.find("depth_blend"); blend != palabras.end() && !vistazoInicial) {
            const float value = (float)std::atof(blend->second.c_str()) / 100.0f;
            ui.depthBlend = std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : depthdiag::kImageBlend;
            ui.inputChanged = true;
          }
          if (const auto action = palabras.find("profundidad_compacta"); !vistazoInicial && action != palabras.end()) {
            if (action->second == "ocultar") {
              ui.compactDepth = ui.verProfundidad = false;
              g_fotoMapa = false;
              ui.inputChanged = true;
            } else {
              atajoHub(ui, "depthcompact", action->second == "mando" ? "controller" : "desktop shortcut");
            }
          }
          /* (v1.16) `ver_profundidad = 1|0`: the depth's debug view (Ctrl+Shift+9), from the panel */
          if (const auto vp = palabras.find("ver_profundidad"); vp != palabras.end() && !vistazoInicial) {   /* not an old session's one */
            const std::string v = strLower(vp->second);
            const bool quiere = v == "1" || v == "si" || v == "on" || v == "poner" || v == "encender";
            if (quiere != ui.verProfundidad) {
              ui.verProfundidad = quiere;
              ui.inputChanged = true;
              if (!quiere) g_fotoMapa = false;
              std::printf("[depuracion] vista de profundidad %s (el panel)\n", quiere ? "puesta" : "quitada");
              std::fflush(stdout);
            }
          }
          // Older panels still send the standalone divider's percentage under this key.
          if (const auto vm = palabras.find("ver_mezcla"); vm != palabras.end() && !vistazoInicial) {
            const float mix = (float)std::atof(vm->second.c_str()) / 100.0f;
            ui.depthDivider.set(mix);
            ui.compactDepthMix = std::isfinite(mix) ? std::clamp(mix, 0.0f, 1.0f) : depthdiag::kCenter;
            ui.inputChanged = true;
          }
          const auto ordenVista = palabras.find("vista");
          if (ordenVista != palabras.end()) {
            const std::string v = strLower(ordenVista->second);
            if (v == "apagar" || v == "quitar" || v == "0" || v == "no" || v == "off")
              g_vistaRapida = false;
            else if (v == "encender" || v == "poner" || v == "1" || v == "si" || v == "on")
              g_vistaRapida = true;
            else
              std::printf("[vista] no entiendo `vista = %s`: vale 1 o 0\n", v.c_str());
          }
#ifdef HAVE_ORT
          /* (v1.16) with the video network set, the usual one ticked in the panel is valid for games and for when the video
             one is removed: here it does not change it (and an old order in the file does not remove it on starting) */
          if (!modeloPedido.empty() && red.ventana() > 0 && !esRedDeVideo(modeloPedido)) {
            std::printf("[conversor] con la red de video puesta, %s queda para los juegos\n", modeloPedido.c_str());
            std::fflush(stdout);
            modeloPedido.clear();
          }
          /* (v1.16) `modelo_video = RUTA|no`: the panel set or removed the video network. It is valid with a video and only
             if it arrives with the viewer running (not the one left in the file from another time) */
          /* (3.5.10) the same decision as at launch: only identified videos use the video model. sobreJuego goes
             first, as it is what fills ui.guest */
          const auto videoWord = palabras.find("modelo_video");
          const bool videoOrder = videoWord != palabras.end() && !vistazoInicial;
          const bool videoOrderOverGame = videoOrder && sobreJuego(ui);
          if (videoOrder && !videoOrderOverGame && !ui.guestVideo && ui.guest != guestwin::Kind::None) {
            std::printf("[conversor] the vm class keeps the image depth network: the video one is not used over a virtual "
                        "machine's screen\n");
            std::fflush(stdout);
          }
          if (videoOrder && guestwin::videoModelAllowed(videoOrderOverGame, ui.guest, ui.guestVideo)) {
            const std::string v = videoWord->second;
            const std::string normal = !opts.modelPath.empty() && !esRedDeVideo(opts.modelPath) ? opts.modelPath : ui.rutaRed[2];
            const std::string quiere = !v.empty() && strLower(v) != "no" && fileExists(v) ? v : normal;
            if (!quiere.empty() && quiere != red.modelPath()) {
              std::printf("[conversor] el panel %s la red de video: se pasa a %s\n", quiere == v ? "puso" : "quito", quiere.c_str());
              std::fflush(stdout);
              modeloPedido = quiere;
            }
          }
#endif
          if (!modeloPedido.empty()) {
            ui.redRutaPedida = modeloPedido;   /* it is attended to further down, with the network stopped */
            ui.avisoRedLejos = false;
          }
          foto = ajusteActual(ui, wv);         /* what comes from outside was already counted when applied */
        }
        if (releaseVideoPad) releaseClosedVideoPill(ui);
        if (momento - ultimoEstado >= 0.5) {
          ultimoEstado = momento;
          ajuste::escribirEstado(textoEstado(ui, wv));
        }
      }
    }
#ifdef HAVE_ORT
    /* the C key: turning the converter of normal video to 3D on or off */
    if (ui.textoToggle) {
      if (hiloRed.ocupado) {
        /* the estimation's thread is inside the network: cleaning it halfway breaks the map in progress. It is attended to
           in the loop's next turn, once it has ended. */
      } else {
        ui.textoToggle = false;
        textoAncla = !textoAncla;
        hiloRed.esperar();
        red.reset();   /* the old map already brought the support inside: do not mix it with the new one */
        ++gameGuideProfile;
        std::printf("[rotulos] %s\n", textoAncla ? "apoyados en el plano de la pantalla (R los suelta)"
                                                 : "soltados: llevan la profundidad que le da la red (R los apoya)");
        std::fflush(stdout);
      }
    }
    if (ui.modoPedido) {
      /* The pill's icon buttons. Going from «whole image» to «only the left one» (or the other way round) changes the image
         below for the network: its thread is waited for, what it brings half done is thrown away, its memory is forgotten
         (scale, support, signs) and the set map is thrown away, as it was of another image. Until the new map arrives the
         flat image is seen (a couple of frames). */
      const int modo = ui.modoPedido;
      ui.modoPedido = 0;
      const bool media = (modo == 3);
      if (media != wv.mediaFuente()) {
        if (hiloRed.ocupado) {
          hiloRed.esperar();
          std::vector<uint8_t> tiro;
          float msTiro = 0.0f;
          std::string eTiro;
          hiloRed.recoger(tiro, msTiro, eTiro);
        }
        red.reset();
        ++gameGuideProfile;
        hiloRed.memoriaTexto.olvidar();
        wv.setMediaFuente(media);
        wv.dropDepthMap();
      }
      if (modo == 2) ui.convFuera = true;
      else ui.convWant = true;
      ui.pidioNormal = modo == 1;   /* (3.2.42) the split ones bring their own two pictures */
    }
    if (ui.convFuera) {
      /* the split video button: turning the converter off if it was on (and nothing else if not) */
      ui.convFuera = false;
      if (convActivo) ui.convToggle = true;
    }
    if (ui.convToggle || ui.convWant) {
      const bool pidiendo = ui.convWant;
      ui.convToggle = false, ui.convWant = false;
      std::string cerr0;
      if (!convActivo) {
        if (!red.ready() && !arrancarRed(convGpu, &cerr0)) {
          std::fprintf(stderr, "[conversor] %s\n", cerr0.c_str());
          sinConversor("no depth network opened");   /* (3.2.42) asked for a normal video: flat, not split */
        } else if ((!wv.converterReady() || wv.converterSize() != red.size()) && !wv.prepareConverter(red.size(), &cerr0)) {
          std::fprintf(stderr, "[conversor] %s\n", cerr0.c_str());
          sinConversor("the converter's images could not be made");
        } else {
          convActivo = true;
          ui.hud.state().weaveOn = true;   /* the lattice is needed: the relief comes from there */
          ui.tune.topBottom = false;
          if (ui.hud.state().popout < 50) ui.hud.state().popout = 50;   /* flat = without relief */
          if (ui.hud.state().depth == 50) ui.hud.state().depth = 55;
          apoyoAuto = true;
          profundidadVista = ui.hud.state().depth;
          std::printf("[conversor] 2D-to-3D on with %s (C to turn off): pop-out %d, automatic support plane\n",
                      red.device().c_str(), ui.hud.state().popout);
          ui.convInfo = true;
          ui.extraInfo.clear();   /* the reminder of the keys already goes in the pill's line */
          ui.extraHasta = glfwGetTime() + 9.0;
        }
      } else if (!pidiendo) {
        convActivo = false;
        std::printf("[conversor] video normal a 3D apagado\n");
        ui.convInfo = false;
      }
      std::fflush(stdout);
    }
    /* the pill's 1 / 2 button: going from Samsung's network to the native one without closing the viewer. It is attended to
       here, in the viewer's thread and with the estimation's thread stopped: moving the ONNX session while that thread
       works would break the frame in progress. Is the new network opened before the old one is released? No:
       DepthNet::cambiar releases the old one first to give the card its memory back, and if the new one does not open it
       loads the previous one again. */
    /* (v1.48) the OEM mode (oem.h). Asked for, its notice; its yes loads it: the game's depth, whichever the layer has (its
       buffer or, without it, DLSS's), with the rules of oem.h. Its no leaves everything as it was. Off, the mode it was in.
       (v1.51) The notice comes up until it is accepted once (depthmem::oemAccepted); then it goes straight in. Asked for along
       with a source (the memory of the game), the source goes first: choosing one takes the OEM mode off */
    // Commands and game memory can arrive after the HUD was drawn.
    if (ui.outsideOnly) viewerguard::suppressGameDepth(ui);
    if ((ui.oemAsked || ui.oemAnswer) && !(ui.oemAsked == 1 && ui.depthSourceAsked)) {
      const int asked = ui.oemAsked;
      int answer = ui.hud.state().oemAsk ? ui.oemAnswer : 0;
      ui.oemAsked = ui.oemAnswer = 0;
      Hud::State &so = ui.hud.state();
      ui.inputChanged = true;
      auto baseName = [&] { return red.sinRed() ? "rendimiento" : !red.gameDepthWanted() ? "neural" : fuenteJuego() == 1 ? "dlss" : "nativa"; };
      if (asked == 1 && !ui.oemOn && !so.oemAsk && g_oemPill && depthmem::oemAccepted()) {
        answer = 1;
      } else if (asked == 1 && !ui.oemOn && !so.oemAsk && g_oemPill) {
        so.oemAsk = true;
        std::printf("[oem] asked for%s: its notice is up (the mode now: %s)\n", ui.oemFromMemory ? " by the memory of this game" : "", baseName());
      } else if (asked == 2 && ui.oemOn) {
        ui.oemOn = false;
        ponerFuenteJuego(ui.oemBaseSource), red.setUsarJuego(ui.oemBaseWanted);
        if (!ui.fromMemory) depthmem::store(ui.gameKey, baseName());
        std::printf("[oem] off: back to %s\n", baseName());
      }
      if (answer) {
        const bool shown = so.oemAsk;
        so.oemAsk = false;
        if (answer == 1) {
          if (shown) depthmem::acceptOem();
          ui.oemBaseSource = fuenteJuego(), ui.oemBaseWanted = red.gameDepthWanted();
          ui.oemOn = true, ui.oemScene = oem::SceneState{};
          ponerFuenteJuego(0), red.setUsarJuego(true);
          depthmem::store(ui.gameKey, "oem");
          ui.extraInfo = idioma::tr("Profundidad: OEM"), ui.extraHasta = glfwGetTime() + 3.0;
        } else if (ui.oemFromMemory) {
          depthmem::store(ui.gameKey, baseName());   /* what it is left in */
        }
        if (shown) std::printf("[oem] the notice was answered: %s\n", answer == 1 ? "yes, on" : (std::string("no, it stays in ") + baseName()).c_str());
        else std::printf("[oem] on%s (its notice was accepted before)\n", ui.oemFromMemory ? ", by the memory of this game" : "");
        ui.oemFromMemory = false;
        /* the mouse taken only to answer goes back to the game */
        if (ui.mouseForHub && !ui.hud.overlayVisible() && !so.menuFg) ui.mouseForHub = false, devolverCursor(ui, "el aviso del modo OEM");
      }
      std::fflush(stdout);
    }
    red.setOem(ui.oemOn, oem::behind(ui.hud.state().popout));
    if (ui.depthSourceAsked) {
      ++gameGuideProfile;
      const int src = ui.depthSourceAsked;
      ui.depthSourceAsked = 0;
      ui.oemOn = false;   /* (v1.48) choosing a mode takes the OEM one off, and its notice */
      if (!ui.fromMemory) ui.hud.state().oemAsk = false;
      /* (v1.48) the choice is the game's: nothing in serve.conf */
      if (!ui.fromMemory) depthmem::store(ui.gameKey, depthmem::nameOf(src));
      gameProbe = {};  // A manual choice cancels a pending automatic probe.
      ponerFuenteJuego(src == 3 ? 2 : 1);
      red.setUsarJuego(src != 2);
      if (!ui.fromMemory) {
        ui.extraInfo = src == 2 ? idioma::trf("Profundidad: {}", {nombreCorto(g_modeloEnUso)})
                                : std::string(src == 3 ? idioma::tr("Profundidad: nativa") : idioma::tr("Profundidad: DLSS"));
        ui.extraHasta = glfwGetTime() + 3.0;
      }
      ui.inputChanged = true;
      /* (4.0) the choice, and what there is: a game's depth only comes with SpatialHub's layer sharing it (ui.layerPresent, looked at
         once a second). MEASURED on 23 Dec 2026: «native (the game's buffer)» was logged for a game with no layer in it */
      std::printf("[depth] source: %s%s%s\n", src == 1 ? "DLSS" : src == 2 ? "the network" : "native (the game's buffer)",
                  ui.fromMemory ? " (what this game was left in)" : "",
                  src != 2 && !ui.layerPresent ? " · the game shares no depth now (SpatialHub's layer is not in it, or is in for its frames alone): "
                                                 "the network makes the map until it does"
                                               : "");
      std::fflush(stdout);
    }
    /* (v1.12) Neural | Rendimiento from the pill, live: the converter is reopened with the same path and
       `ODYSSEYVK_SIN_RED` set or removed (DepthNet::init reads it). It is noted in serve.conf (`exp_sin_red`), so that the
       panel and the next session say the same. If the network does not open, it goes back to how it was. */
    if (!shRend && ui.modoRedPedido && !hiloRed.ocupado) {
      const bool aSinRed = ui.modoRedPedido == 1;
      ui.modoRedPedido = 0;
      if (ui.oemOn) ui.oemOn = false, ponerFuenteJuego(ui.oemBaseSource), red.setUsarJuego(ui.oemBaseWanted);   /* (v1.48) */
      std::string e2;
      if (!red.ready()) {
        ajuste::fijarEnServeConf("exp_sin_red", aSinRed ? "si" : "no", &e2);
        ui.extraInfo = idioma::tr("se aplica desde el siguiente vídeo");
        ui.extraHasta = glfwGetTime() + 6.0;
      } else if ((red.sinRed() != 0) != aSinRed) {
        hiloRed.esperar();
        const char *antesE = std::getenv("ODYSSEYVK_SIN_RED");
        const std::string antes = antesE ? antesE : "";
        if (aSinRed) ::setenv("ODYSSEYVK_SIN_RED", "imagen", 1);
        else ::unsetenv("ODYSSEYVK_SIN_RED");
        std::string ruta = red.modelPath();
        if (!aSinRed && (ruta.empty() || !fileExists(ruta))) ruta = ui.rutaRed[2];
        std::string cerr1;
        const auto t0 = std::chrono::steady_clock::now();
        if (red.cambiar(ruta, &cerr1, true)) {
          if (wv.converterSize() != red.size() && !wv.prepareConverter(red.size(), &cerr1))
            std::fprintf(stderr, "[conversor] %s\n", cerr1.c_str());
          /* (v1.48) over a game it comes after Neural: the game's depth, when it gives it, is the performance mode's too */
          /* (2.6.12) DLSS's when it already brought a scene and the most used buffer did not (g_nativeDepthEmpty) */
          if (aSinRed && ui.layerPresent) ponerFuenteJuego(g_nativeDepthEmpty && g_dlssDepthScene ? 1 : 2), red.setUsarJuego(true);
          if (!ui.fromMemory) {
            ajuste::fijarEnServeConf("exp_sin_red", aSinRed ? "si" : "no", &e2);
            /* (v1.48) and over a game it is its mode; on leaving it, the source it had */
            if (aSinRed) depthmem::store(ui.gameKey, "rendimiento");
            else if (!ui.depthSourceAsked)
              depthmem::store(ui.gameKey, !red.gameDepthWanted() ? "neural" : fuenteJuego() == 2 ? "nativa" : "dlss");
          }
          std::printf("[conversor] desde la pastilla: %s en %.0f ms (%s)\n",
                      aSinRed ? "modo rendimiento, sin red" : "Neural, con la red",
                      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(),
                      red.device().c_str());
          std::fflush(stdout);
        } else {
          if (antes.empty()) ::unsetenv("ODYSSEYVK_SIN_RED");
          else ::setenv("ODYSSEYVK_SIN_RED", antes.c_str(), 1);
          std::string cerr2;
          red.cambiar(red.modelPath().empty() ? ruta : red.modelPath(), &cerr2, true);
          std::fprintf(stderr, "[conversor] no se pudo cambiar de modo: %s\n", cerr1.c_str());
          std::fflush(stderr);
          ui.extraInfo = idioma::tr("no se pudo cambiar de modo: seguimos como estábamos");
          ui.extraHasta = glfwGetTime() + 9.0;
        }
      }
    }
    /* (v1.18) The test of each layer change (Rodolfo: «que cada cambio de modelo de dlss ejecute una prueba», «yes, the
       preset», «check if it performs better if not the first option works»). The layer is what gives the depth: a network
       (its file), DLSS's with its size (the game's DLSS preset: Quality, Balanced...) or the performance mode. When it
       changes and holds for 1.5 s (3 s the session's first one), what runs is measured for 3 s and noted in the log
       («[prueba]») and in the state. With `red = auto` and the network with more than one card to go to, the test is
       EvalTarjeta's (A B A) and the winner stays. Moving DLSS's map to the 5080 was measured before doing it and does not
       pay off: at 6 maps per second it costs 80 ms of CPU per second (13.4 ms each at 2564x1444 and 11.9 at 2228x1256, with
       4 threads), without touching any card; on the 5080 at most the 8 ms of reducing it in each map would be saved and no
       FPS would rise (Raji was limited by the 4090). If some day DLSS's map is made on every frame of the game, that
       changes */
    {
      const double ahoraE = glfwGetTime();
      std::string capa;
      if (convActivo && red.ready() && wv.converterOn() && ui.hud.state().weaveOn) {
        if (red.usandoJuego()) {
          const std::string d = red.descJuego();
          capa = "DLSS " + d.substr(0, d.find(','));
        } else if (red.sinRed()) {
          capa = "rendimiento";
        } else {
          capa = "red " + red.modelPath();
        }
      }
      if (capa != ev.capaCandidata) ev.capaCandidata = capa, ev.capaDesde = ahoraE;
      bool midiendo = ev.fase == EvalTarjeta::Calentando || ev.fase == EvalTarjeta::Midiendo;
      if (midiendo && capa != ev.capaDeLaPrueba) {
        std::printf("[prueba] dejada a medias: la capa cambio (%s -> %s)\n", ev.capaDeLaPrueba.c_str(),
                    capa.empty() ? "sin 3D" : capa.c_str());
        std::fflush(stdout);
        if (!ev.soloMedir) ev.pendiente = ++ev.abandonos[ev.clave] < 3;
        ev.fase = EvalTarjeta::Nada, midiendo = false;
        ev.capaVista.clear();   /* the next layer that holds is tested */
      }
      const bool estable = !capa.empty() && ahoraE - ev.capaDesde >= (ev.primera ? 3.0 : 1.5);
      if (!midiendo && estable && capa != ev.capaVista && ahoraE - tirFuenteUlt < 0.5 && !hiloRed.ocupado) {
        ev.capaVista = ev.capaDeLaPrueba = capa, ev.primera = false;
        bool aba = false;
        if (capa.rfind("red ", 0) == 0 && red.enTarjeta() && redAuto) {
          /* another network: the rule again (paraLaRed), and to its card if it is another */
          if (red.modelPath() != ev.modeloVisto) {
            const int gpu = tarjetaDeSalida(red.modelPath(), red.tarjeta());
            if (gpu != red.tarjeta()) {
              hiloRed.esperar();
              std::string e;
              if (!red.moverA(gpu, &e))
                std::fprintf(stderr, "[tarjeta] la red no paso a la %s: %s\n", nombreDeTarjeta(gpu).c_str(), e.c_str());
            }
          }
          aba = ev.pendiente && ev.cand.size() > 1;
        }
        ev.soloMedir = !aba;
        ev.tiradas = 0;
        ev.usos.clear();
        if (aba) {
          size_t a = 0;
          for (size_t i = 0; i < ev.cand.size(); i++)
            if (ev.cand[i].gpu == red.tarjeta()) a = i;
          ev.orden.assign(1, a);
          for (size_t i = 0; i < ev.cand.size(); i++)
            if (i != a) ev.orden.push_back(i);
          ev.orden.push_back(a);
          ev.med.assign(ev.cand.size(), EvalTarjeta::Medida{});
          ev.paso = 0, ev.pendiente = false;
          std::string lista;
          for (const DepthNet::Candidata &c : ev.cand) lista += (lista.empty() ? "" : ", ") + c.nombre;
          std::printf("[tarjeta] se mide donde va lo pesado de la red, con la capa que corre: %s (A B A, 3 s cada vez)\n",
                      lista.c_str());
          std::fflush(stdout);
          empezarPaso();
        } else {
          ev.fase = EvalTarjeta::Calentando;
          ev.desde = ahoraE, ev.mapas0 = g_mapasHechos;
        }
      } else if (ev.fase == EvalTarjeta::Calentando) {
        if (g_mapasHechos - ev.mapas0 >= (ev.soloMedir ? 3 : 8) && ahoraE - ev.desde >= 1.0) {
          ev.fase = EvalTarjeta::Midiendo;
          ev.desde = ahoraE, ev.mapas0 = g_mapasHechos, ev.ultimaMuestra = 0.0;
          ev.fuente = ev.cuadros = ev.lentos = 0, ev.redMs.clear(), ev.mapaMs.clear(), ev.ocupSum = 0.0, ev.ocupN = 0;
          ev.usos.clear();
        } else if (ahoraE - ev.desde > 15.0) {
          if (ev.soloMedir) {
            ev.fase = EvalTarjeta::Hecha;
            std::printf("[prueba] %s: sin mapas en 15 s, no se mide\n", ev.capaDeLaPrueba.c_str());
          } else {
            ev.med[ev.orden[ev.paso]].valida = false;
            std::printf("[tarjeta] la %s no saco mapas en 15 s: fuera de la medida\n", ev.cand[ev.orden[ev.paso]].nombre.c_str());
            ev.paso++;
            empezarPaso();
          }
          std::fflush(stdout);
        }
      } else if (ev.fase == EvalTarjeta::Midiendo) {
        if (ahoraE - ev.ultimaMuestra >= 0.25) {   /* how busy each card is, four times per second */
          ev.ultimaMuestra = ahoraE;
          for (const monitor::Tarjeta &t : monitor::leer().tarjetas) {
            if (t.uso < 0) continue;
            if (visor.esMonitor(t.clave)) ev.ocupSum += t.uso, ev.ocupN++;
            EvalTarjeta::Uso &u = ev.usos[t.clave];
            u.nombre = t.nombre + (visor.esMonitor(t.clave) ? " (la del visor)" : "");
            u.suma += t.uso, u.n++;
          }
        }
        if (ahoraE - ev.desde >= 3.0) {
          const double dur = ahoraE - ev.desde;
          if (ev.fuente == 0) {   /* nothing new from the game or the video (paused, a loading screen): again */
            if (++ev.tiradas > 6) {
              ev.fase = EvalTarjeta::Hecha;
              std::printf("[prueba] %s: sin cuadros nuevos del juego o del video, se deja\n", ev.capaDeLaPrueba.c_str());
              std::fflush(stdout);
            } else {
              ev.desde = ahoraE, ev.mapas0 = g_mapasHechos;
              ev.fuente = ev.cuadros = ev.lentos = 0, ev.redMs.clear(), ev.mapaMs.clear(), ev.ocupSum = 0.0, ev.ocupN = 0;
              ev.usos.clear();
            }
          } else if (ev.soloMedir) {
            /* the test of what runs: to the log and to the state */
            auto mediana = [](std::vector<float> v) {
              if (v.empty()) return 0.0f;
              std::nth_element(v.begin(), v.begin() + (long)(v.size() / 2), v.end());
              return v[v.size() / 2];
            };
            const bool dlss = ev.capaDeLaPrueba.rfind("DLSS ", 0) == 0;
            std::string capaTxt = ev.capaDeLaPrueba;
            if (capaTxt.rfind("red ", 0) == 0) {
              std::string base = capaTxt.substr(4);
              if (const size_t s = base.find_last_of('/'); s != std::string::npos) base = base.substr(s + 1);
              capaTxt = "red " + base + (red.enTarjeta() ? " en la " + nombreDeTarjeta(red.tarjeta()) : std::string(" en la CPU"));
            }
            char b[512];
            std::snprintf(b, sizeof b, "%s: juego %.0f fps%s · %.1f mapas/s de %.1f ms%s · %.1f refrescos perdidos/s",
                          capaTxt.c_str(), dlss ? (double)red.fpsJuego() : ev.fuente / dur,
                          dlss ? (" · profundidad " + std::to_string((int)std::lround(red.fpsCapa())) + " mapas copiados/s").c_str() : "",
                          (double)(g_mapasHechos - ev.mapas0) / dur, mediana(ev.mapaMs),
                          dlss ? " (en la CPU)" : (" (red " + std::to_string((int)std::lround(mediana(ev.redMs))) + " ms)").c_str(),
                          ev.lentos / dur);
            std::string linea = b;
            for (const auto &kv : ev.usos)
              if (kv.second.n) linea += " · " + kv.second.nombre + " al " + std::to_string((int)std::lround(kv.second.suma / kv.second.n)) + " %";
            std::printf("[prueba] %s\n", linea.c_str());
            std::fflush(stdout);
            g_prueba = linea;
            ev.fase = EvalTarjeta::Hecha;
          } else {
            const size_t i = ev.orden[ev.paso];
            EvalTarjeta::Medida &m = ev.med[i];
            m.ventanas++;
            m.fuenteS += ev.fuente / dur, m.lentosS += ev.lentos / dur, m.mapasS += (double)(g_mapasHechos - ev.mapas0) / dur;
            if (ev.ocupN) m.ocupada += ev.ocupSum / ev.ocupN, m.ocupVentanas++;
            m.redMs.insert(m.redMs.end(), ev.redMs.begin(), ev.redMs.end());
            float redMedia = 0.0f;
            for (float x : ev.redMs) redMedia += x;
            if (!ev.redMs.empty()) redMedia /= (float)ev.redMs.size();
            std::printf("[tarjeta] %s: %.1f cuadros nuevos/s · %.1f refrescos perdidos/s · la del visor al %s · red %.1f ms · %.1f "
                        "mapas/s\n", ev.cand[i].nombre.c_str(), ev.fuente / dur, ev.lentos / dur,
                        ev.ocupN ? (std::to_string((int)(ev.ocupSum / ev.ocupN + 0.5)) + " %").c_str() : "?", redMedia,
                        (double)(g_mapasHechos - ev.mapas0) / dur);
            std::fflush(stdout);
            ev.paso++;
            empezarPaso();
          }
        }
      }
    }
    if (!shRend && ui.redPedida) {
      const int quiero = ui.redPedida;
      const int ahora = slotRed(red.modelPath());
      if (quiero != 1 && quiero != 2) {
        ui.redPedida = 0;
      } else if (red.ready() && quiero == ahora) {
        ui.redPedida = 0;                      /* we are already on that network: nothing to do */
      } else if (ui.rutaRed[quiero].empty()) {
        ui.redPedida = 0;
        std::fprintf(stderr, "[conversor] network %d (%s) was not found: pass --alt-model PATH\n",
                     quiero, nombreRed(quiero));
        std::fflush(stderr);
      } else if (!red.ready()) {
        ui.redPedida = 0;                      /* without a converter there is nothing to change: it is noted */
        ui.hud.state().red = quiero;
        grabarRedPreferida(quiero);
        std::printf("[conversor] apuntada la red %d (%s): se abrira al encender el conversor (tecla C)\n",
                    quiero, nombreRed(quiero));
        std::fflush(stdout);
      } else if (hiloRed.ocupado) {
        /* it waits a few milliseconds for the map in the air to end */
      } else {
        ui.redPedida = 0;
        hiloRed.esperar();
        std::string cerr1;
        if (red.cambiar(ui.rutaRed[quiero], &cerr1)) {
          if (wv.converterSize() != red.size() && !wv.prepareConverter(red.size(), &cerr1))
            std::fprintf(stderr, "[conversor] %s\n", cerr1.c_str());
          ui.hud.state().red = quiero;
          grabarRedPreferida(quiero);
          std::printf("[conversor] cambiada a la red %d (%s) en %s · mapa %d x %d\n", quiero,
                      nombreRed(quiero), red.device().c_str(), red.size(), red.size());
          std::fflush(stdout);
          ui.extraInfo = std::string("red ") + (quiero == 1 ? "1 (Samsung) · " : "2 (nativa) · ") + red.device();
          ui.extraHasta = glfwGetTime() + 6.0;
        } else {
          std::fprintf(stderr, "[conversor] %s\n", cerr1.c_str());
          ui.hud.state().red = slotRed(red.modelPath());
          std::fflush(stderr);
          ui.extraInfo = idioma::tr("la otra red no abrió: seguimos con la anterior");
          ui.extraHasta = glfwGetTime() + 9.0;
        }
      }
    }
    /* The settings window (or `ctl tuning model=RUTA`) asks for a specific network by its path, not only the pill's button
       1 or 2: that way the .onnx files the viewer does not offer can be tried, which is what that window is for. It is
       attended to here, with the estimation's thread stopped, just like keys 1 and 2. If the converter is off the errand
       STAYS pending: on turning it on with C the requested network is opened, in the same turn of the loop. */
    if (!shRend && !ui.redRutaPedida.empty()) {
      if (!red.canOpenAgain()) {
        /* An .onnx that did not open leaves ONNX Runtime unusable in this process (v0.33). We do not insist: the errand is
           still written in ~/.local/state/odysseyvk/ajuste and the next session starts with that network, which is what can
           be done without risking the viewer crashing without giving the panel back. */
        std::printf("[conversor] en esta sesion ya no se puede abrir otra red (%s): la pedida %s queda "
                    "apuntada en el fichero de ajuste y se abrira al reabrir el visor\n",
                    ui.redRutaPedida.c_str(), nombreCorto(ui.redRutaPedida).c_str());
        std::fflush(stdout);
        ui.extraInfo = idioma::tr("cambiar de red toca cerrar y abrir el visor");
        ui.extraHasta = glfwGetTime() + 9.0;
        ui.redRutaPedida.clear();
      } else if (!red.ready()) {
        if (!ui.avisoRedLejos) {
          ui.avisoRedLejos = true;
          std::printf("[conversor] pediste la red %s pero el conversor esta apagado: queda apuntada, "
                      "enciendelo con C\n", ui.redRutaPedida.c_str());
          std::fflush(stdout);
        }
      } else if (hiloRed.ocupado) {
        /* it waits a few milliseconds for the map in the air to end */
      } else if (ui.redRutaPedida == red.modelPath()) {
        ui.redRutaPedida.clear();                 /* it was already set: nothing to do */
      } else {
        const std::string pedida = ui.redRutaPedida;
        const std::string anterior = red.modelPath();
        ui.redRutaPedida.clear();
        if (!fileExists(pedida)) {
          std::fprintf(stderr, "[conversor] la red pedida no existe: %s\n", pedida.c_str());
          std::fflush(stderr);
          ui.extraInfo = idioma::trf("esa red no existe: {}", {nombreCorto(pedida)});
          ui.extraHasta = glfwGetTime() + 9.0;
        } else {
          hiloRed.esperar();
          std::string cerr2;
          if (red.cambiar(pedida, &cerr2)) {
            if (wv.converterSize() != red.size() && !wv.prepareConverter(red.size(), &cerr2))
              std::fprintf(stderr, "[conversor] %s\n", cerr2.c_str());
            ui.hud.state().red = slotRed(pedida);
            grabarRedPreferida(slotRed(pedida));
            g_modeloEnUso = red.modelPath();
            g_tarjetaEnUso = descTarjeta();
            ajuste::registrar("modelo", nombreCorto(anterior), nombreCorto(pedida), nombreCorto(pedida),
                              "la ventana de ajustes");
            std::printf("[conversor] red cambiada a %s en %s · mapa %d x %d\n", pedida.c_str(),
                        red.device().c_str(), red.size(), red.size());
            std::fflush(stdout);
            ui.extraInfo = "red " + nombreCorto(pedida) + " · " + red.device();
            ui.extraHasta = glfwGetTime() + 6.0;
          } else {
            std::fprintf(stderr, "[conversor] la red %s no abrio: %s\n", pedida.c_str(), cerr2.c_str());
            std::fflush(stderr);
            ui.hud.state().red = slotRed(red.modelPath());
            ajuste::registrar("modelo", nombreCorto(anterior), nombreCorto(pedida) + " (no abrio)",
                              nombreCorto(red.modelPath()), "la ventana de ajustes");
            ui.extraInfo = idioma::tr("la red pedida no abrió: seguimos con la anterior");
            ui.extraHasta = glfwGetTime() + 9.0;
          }
        }
      }
    }
    ui.hud.state().redViva = red.ready();
#endif
    /* Handing over and recovering the screen (Tab). We are a full-screen window on top of the browser, so the only way for
       the mouse to reach the video is for us to leave: we turn the panel's 3D off and minimise ourselves. While we are
       aside there is no point in going on weaving frames, and on receiving the focus again everything is turned on once
       more. */
    /* (3.5.6) not while Neural Forge hands the game's frames to this viewer (two GPUs): its window gets only the first frame of
       each swapchain, so the user would be left with a still or blank picture while the game runs. Our bridge gives the game
       back to its window at once; Neural Forge's sink cannot, so the viewer stays and says why */
    if (ui.entregar && g_forgeHoldsGame) {
      ui.entregar = false;
      ui.extraInfo = idioma::tr("Neural Forge entrega el juego a este visor: su ventana no se actualiza, así que el visor no se aparta.");
      ui.extraHasta = glfwGetTime() + 8.0;
      std::printf("[pantalla] not handed over: Neural Forge hands the game's frames to this viewer and the game's window would stay still\n");
      std::fflush(stdout);
    }
    if (ui.entregar) {
#ifdef HAVE_CAPTURE
      if (opts.desktop) hideDesktopMedia();
#endif
      ui.entregar = false;
      ui.entregada = true;
      g_direct.beat(false, g_hzPanel), g_directOn = false;   /* (3.2.38) the game goes back to its window now, not two seconds later */
      if (forgeSource) forgeSource->pause(true), g_forgeSinkOn = false;   /* (3.5.6) Neural Forge drops at its own pool meanwhile */
      escribirEntregada();
      rig.rateOwed = !monitorHzBack(), rig.shutDown();
      glfwIconifyWindow(win);
      std::printf("[pantalla] entregada: el panel vuelve a su modo normal y esta ventana se minimiza."
                  "  Vuelve a ella con Meta+Alt+Tab (el cambio de ventanas que tambien muestra las minimizadas)"
                  " o con un clic en la barra de tareas, y el 3D se pone solo\n");
      std::fflush(stdout);
      continue;
    }
    if (ui.recuperar) {
      ui.recuperar = false;
      if (!ui.entregada) continue;
      ui.entregada = false;
      borrarEntregada();
      rig.bringUp(opts, deferOptics);
      if (rig.blocked()) break;
      glfwGetFramebufferSize(win, &fbW, &fbH);
      ui.fbW = fbW;
      ui.fbH = fbH;
      if (!wv.resize(fbW, fbH))
        std::fprintf(stderr, "[vulkan] al recuperar la pantalla el intercambio no se rehizo\n");
      std::printf("[pantalla] recuperada: lente, scaler y modo 3D otra vez puestos\n");
      std::fflush(stdout);
      continue;
    }
    if (ui.entregada) {
      glfwWaitEventsTimeout(0.12); /* waiting for someone to give us the focus back */
      continue;
    }
    double now = glfwGetTime();
    stretch.start(now);
    {
      static double latidoCursor = -1.0;   /* (v1.18) the mark of the cursor taken from the game, fresh: see marcaCursor */
      if (ui.robando && now - latidoCursor >= 0.5) {
        latidoCursor = now;
        marcaCursor(true);
      }
      /* (v1.45) the mouse taken to go to the corner: once the pill is out, its hiding gives the mouse back; if nothing is done
         with it for 8 s, the game has it again */
      if (ui.mouseForHub) {
        if (ui.mx != ui.mouseForHubX || ui.my != ui.mouseForHubY || ui.hud.state().menuFg)
          ui.mouseForHubX = ui.mx, ui.mouseForHubY = ui.my, ui.mouseForHubAt = now;
        if (!ui.robando || ui.hud.overlayVisible()) ui.mouseForHub = false;
        else if (now - ui.mouseForHubAt >= 8.0) {
          ui.mouseForHub = false;
          devolverCursor(ui, "8 s sin acercarse al rincon");
        }
      }
      /* (v1.45) the menu that took the mouse has closed (the mouse left it, an option elsewhere, a click outside, Esc...) */
      if (ui.menuTookMouse && !ui.hud.state().menuFg) {
        ui.menuTookMouse = false;
        if (ui.robando && !ui.hud.overlayVisible()) devolverCursor(ui, "frame generation menu", ui.conVelo);
      }
    }
#ifdef HAVE_WAYLAND_WM
    /* (v1.18) the mouse over the pill's veil: the same as if it reached the viewer's window (the veil covers its same
       output, in the same logical points). A click outside the pill removes it (clicFuera): it stops being read */
    if (ui.velo && ui.conVelo) {
      ui.velo->waitAndDispatch(0);
      /* for the tests: ODYSSEYVK_VELO_CLIC="x,y;x,y" clicks on those logical points, one per second from when the pill
         comes out, through the same queue as the real mouse */
      if (const char *guion = entornoOdyssey("ODYSSEYVK_VELO_CLIC")) {
        static double robadoEn = -1.0;
        static int hechos = 0;
        static bool antes = false;
        if (!antes) robadoEn = now, hechos = 0;
        antes = true;
        std::vector<std::pair<double, double>> puntos;
        for (const char *p = guion; *p;) {
          double x = 0, y = 0;
          int n = 0;
          if (*p == 'e' || *p == 'f' || *p == 'g' || *p == 'c' || *p == 'r') {   /* a button of the pill, wherever it is: «e» the gear · «f» the effects, «r» the performance, «g» the generation and «c» the cross of ShaderHub's */
            puntos.push_back({-1.0, (double)*p});
            ++p;
          } else {
            if (std::sscanf(p, "%lf,%lf%n", &x, &y, &n) < 2) break;
            puntos.push_back({x, y});
            p += n;
          }
          if (*p == ';') ++p;
        }
        if (hechos < (int)puntos.size() && now - robadoEn >= 1.0 * (hechos + 1)) {
          auto [x, y] = puntos[(size_t)hechos++];
          if (x < 0.0) {
            float px = 0, py = 0, pw = 0, ph = 0, kx = 1.0f, ky = 1.0f;
            pointerScale(win, &ui, kx, ky);
            if (ui.hud.pillBounds(&px, &py, &pw, &ph))
              for (float fx = px; fx < px + pw && x < 0.0; fx += 4.0f)
                if (ui.hud.hit(fx, py + ph * 0.5f) == (y == 'f' ? Hud::HitP2dEfectos : y == 'r' ? Hud::HitP2dRend : y == 'g' ? Hud::HitP2dFg : y == 'c' ? Hud::HitP2dCerrar : Hud::HitEngranaje))
                  x = (fx + 6.0f) / kx, y = (py + ph * 0.5f) / ky;
          }
          std::printf("[raton] prueba: clic en %.0f,%.0f por el velo\n", x, y);
          std::fflush(stdout);
          ui.velo->ratonPruebaVelo({0, 0, x, y});
          ui.velo->ratonPruebaVelo({1, 0, x, y});
          ui.velo->ratonPruebaVelo({-1, 0, x, y});
        }
        if (!ui.robando) antes = false;
      }
      Overlay::Raton r;
      while (ui.robando && ui.velo->takeRaton(r)) {
        if (r.que == 2) onEnterVK(win, 1);
        if (r.que == -2) onEnterVK(win, 0);
        else onCursorVK(win, r.x, r.y);
        if ((r.que == 1 || r.que == -1) && r.boton <= 1)
          onButtonVK(win, r.boton == 0 ? GLFW_MOUSE_BUTTON_LEFT : GLFW_MOUSE_BUTTON_RIGHT, r.que == 1 ? GLFW_PRESS : GLFW_RELEASE, 0);
      }
    }
#endif
    if (opts.segundos > 0 && now - t0 >= (double)opts.segundos) {
      std::printf("[sesion] %d segundos cumplidos, saliendo con la secuencia normal\n", opts.segundos);
      break;
    }

    /* Watch on the window. On Wayland the compositor does NOT tell the client it was minimised: it simply stops sending us
       sync, and the loop is left presenting frames against a swapchain that no longer has a surface -> the panel shows
       loose pieces and there is no longer any way to answer the keys. The hub, which does see the window's state through
       KWin's window protocol, writes ~/.local/state/odysseyvk/ventana with "oculta" or "visible" and its clock: while we
       are hidden we weave nothing (and if it lasts, we give the panel back to 2D), and on coming back we ask again for full
       screen on OUR output, because KWin brings the window back wherever it pleases and without pixel by pixel the lattice
       comes out broken. */
    {
      bool marcaFresca = false;
      if (now - ultimoChequeoVentana >= 0.2) {
        ultimoChequeoVentana = now;
        std::string marca;
        // Hub timestamps use CLOCK_MONOTONIC. GLFW time is relative to this process.
        const double stamp = monotonicSeconds();
        if (readSmallFile(rutaEstadoOdyssey("ventana"), marca)) browserWindow.update(marca, stamp);
        marcaFresca = stamp < browserWindow.validUntil;
        elHubDiceOculto = marcaFresca && browserWindow.hidden;
      }
      /* without the hub's mark (loose viewer, without a service) we trust GLFW */
      const bool escondida = returnAt < 0.0 && (elHubDiceOculto || (!marcaFresca && glfwGetWindowAttrib(win, GLFW_ICONIFIED) != 0));
      if (escondida) {
        if (!apartado) {
#ifdef HAVE_CAPTURE
          if (opts.desktop) hideDesktopMedia();
#endif
          apartado = true;
          desdeApartado = now;
          std::printf("[ventana] el compositor nos quito de en medio: dejamos de trazar hasta volver\n");
          std::fflush(stdout);
        }
        /* While the mark is fresh the hub is alive and is going to bring us back within a couple of seconds: if we turn the
           panel off here, the monitor goes 3D->2D->3D on each minimisation. The panel is only released when the mark is
           already old (dead hub) and we are still minimised, which is the case in which nobody is going to bring us
           back. */
        if (!panelApagado && !elHubDiceOculto && now - desdeApartado > 2.0) {
          panelApagado = true;
          rig.rateOwed = !monitorHzBack(), rig.shutDown(); /* without a hub and without a window of our own: the panel, to 2D */
        }
        glfwWaitEventsTimeout(0.15);
        continue;
      }
      if (apartado) {
        apartado = false;
        glfwRestoreWindow(win);
        if (!opts.windowed && !opts.borderless && !overDesktop && mon) glfwSetWindowMonitor(win, mon, 0, 0, W, H, hz);
        /* (v1.18) Over a game the viewer comes back without asking for the focus (unless the pill has its cursor taken
           away). MEASURED on 28 Nov with Cyberpunk (09:11:06 to 09:11:13): on being given the cursor back the game is
           unminimised going through a window for one second, the service marks the viewer hidden, and on coming back the
           viewer asked for the focus here: the game lost it again (08.117), was minimised, was taken out, went through a
           window again... three turns of 2.7 s, each one with MAKO redoing its swapchain */
        if (!ui.gameRelief() || ui.robando) glfwFocusWindow(win);
        glfwPollEvents();
        if (!outputConnected()) continue;
        int nW = 0, nH = 0;
        glfwGetFramebufferSize(win, &nW, &nH);
        if (nW > 0 && nH > 0 && (nW != fbW || nH != fbH)) {
          fbW = nW;
          fbH = nH;
          ui.fbW = fbW;
          ui.fbH = fbH;
        }
        if (!wv.resize(fbW, fbH))
          std::fprintf(stderr, "[vulkan] al volver de minimizada el intercambio no se rehizo\n");
#ifdef HAVE_CAPTURE
        if (haveCap) {
          const auto started = traceFrames ? frame_trace::Clock::now() : frame_trace::Time{};
          cap.stop();
          if (traceFrames) frameTrace.begin(frame_trace::Source, "source-restored", started);
          lastFrameCount = 0;
          ultimoNuevo = 0.0;
          reintentos = 0;
          std::string e2;
          if (!askCapture(&e2)) std::fprintf(stderr, "[captura] al volver: %s\n", e2.c_str());
          reanudaHasta = glfwGetTime() + 8.0;   /* the comeback's mode change may stop it too */
        }
#endif
        if (panelApagado) {
          panelApagado = false;
          rig.bringUp(opts, deferOptics);
          if (rig.blocked()) break;
        }
        std::printf("[ventana] de vuelta: lienzo %dx%d en %s, intercambio y captura rehechos\n", fbW, fbH,
                    mon ? glfwGetMonitorName(mon) : "la ventana");
        std::fflush(stdout);
        continue; /* one more turn, waiting for the compositor to send us a frame again */
      }
      /* And if the compositor leaves us shrunk or on another output, we ask for it again: the canvas has to measure exactly
         what the mode does, otherwise the grid does not fall on the panel's subpixels. (v1.49) The canvas does not follow the
         window: it stays at the mode's points (the window's viewport takes them to its size and, in full screen on the panel,
         that is pixel by pixel whatever scale the compositor announces) and, if another path left it at another size, it
         comes back with the window. MEASURED on 30 Nov, on closing Spectacle's region at 09:42 and at 10:42: KWin announced
         the other monitor's scale for an instant, the canvas was remade at 2560x1440 and, with the window back at 3840x2160,
         nothing remade it: the grid went stretched 1.5 times and no eye saw its view until the 3D was closed (Rodolfo: «se
         estanco el trackeo de ojos, cuando pase puedes reiniciarlo solito?») */
      if (returnAt < 0.0 && !opts.windowed && !opts.borderless && !overDesktop && mon) {
        static double awaySince = -1.0;
        static int awayTries = 0;
        static bool wasRight = false;
        int nW = 0, nH = 0;
        glfwGetFramebufferSize(win, &nW, &nH);
        const bool known = nW > 0 && nH > 0;
        /* the screen's own mode changed (its resolution): that is the size now */
        if (known && (nW != W || nH != H) && !(opts.w > 0)) {
          const GLFWvidmode *nm = glfwGetVideoMode(mon);
          if (nm && (nm->width != W || nm->height != H) && nW == nm->width && nH == nm->height) {
            std::printf("[ventana] the screen goes at %dx%d now (it was at %dx%d)\n", nW, nH, W, H);
            std::fflush(stdout);
            W = nW, H = nH;
          }
        }
        if (known && nW == W && nH == H) {
          if (awaySince >= 0.0) {
            std::printf("[ventana] the window is back at %dx%d after %.1f s\n", W, H, now - awaySince);
            std::fflush(stdout);
          }
          awaySince = -1.0, awayTries = 0, wasRight = true;
          if (fbW != W || fbH != H) {
            std::printf("[ventana] the canvas was at %dx%d: it is remade at %dx%d\n", fbW, fbH, W, H);
            std::fflush(stdout);
            fbW = W, fbH = H;
            ui.fbW = fbW, ui.fbH = fbH;
            if (!wv.resize(fbW, fbH)) std::fprintf(stderr, "[vulkan] the swapchain did not follow the canvas\n");
          }
        } else if (known) {
          if (awaySince < 0.0) {
            awaySince = now;
            std::printf("[ventana] the compositor left the window at %dx%d (the mode is %dx%d): the canvas stays at %dx%d\n", nW, nH, W, H, fbW, fbH);
            std::fflush(stdout);
          }
          /* it does not come back by itself: full screen on our output, asked for again (three times: after 1, 4 and 12 s).
             GLFW ignores the request for the monitor it already has, so it is left first */
          static const double kWhen[3] = {1.0, 4.0, 12.0};
          if (wasRight && awayTries < 3 && now - awaySince >= kWhen[awayTries]) {
            awayTries++;
            int lw = 0, lh = 0;
            glfwGetWindowSize(win, &lw, &lh);
            std::printf("[ventana] still at %dx%d after %.1f s: full screen on %s is asked for again\n", nW, nH, now - awaySince, glfwGetMonitorName(mon));
            std::fflush(stdout);
            glfwSetWindowMonitor(win, nullptr, 0, 0, std::max(1, lw), std::max(1, lh), GLFW_DONT_CARE);
            glfwSetWindowMonitor(win, mon, 0, 0, W, H, hz);
          }
        }
      }
    }

    if (g_hzOwn > 30.0) hz = (int)std::lround(g_hzOwn), g_hzOwn = 0.0;   /* (v1.71) back from having let go of the panel */
    /* (v1.18) ShaderBeam (haz.h): its settings go with those of the effects of what is below, looked at every half second
       like the effects: the game's (its own or everyone's) or, over a video, the videos'. Before, over what was not a game,
       off: with the effects already in the videos, their ShaderBeam could be turned on in the panel and here it did nothing
       (Rodolfo, with `shaderbeam = si` in their video.conf: «no noto diferencia encendiendo shaderbeam aunque no haya
       framegen, asegurate de que sirva») */
    {
      static double tHaz = -1.0;
      if (beamNeedsRefresh || glfwGetTime() - tHaz >= 0.5) {
        beamNeedsRefresh = false;
        tHaz = glfwGetTime();
        static const char *forzado = entornoOdyssey("ODYSSEYVK_EFECTOS_JUEGO");
        const bool esVideoHaz = !forzado && ui.esJuego == 0 && !ui.guestGameDepth;
        ui.hud.state().effectsButton = mediaEffectsAllowed && !opts.noHud && kind == SourceKind::Capture;
        const bool useBeamProfile = mediaEffectsAllowed || opts.desktop;
        const std::string app = opts.desktop ? std::string(efectos::kDesktop)
                                : forzado ? (std::string(forzado) == "todos" ? std::string() : std::string(forzado))
                                        : (esVideoHaz ? std::string(efectos::kVideos) : ui.effectProfile());
        static long long firmaHaz = -2;
        static std::string lastBeamApp;
        static haz::Ajustes beamProfile;
        const long long f = useBeamProfile ? efectos::firma(app) : -1;
        if (f != firmaHaz || app != lastBeamApp) {
          firmaHaz = f;
          lastBeamApp = app;
          beamProfile = useBeamProfile ? efectos::cargar(app).haz : haz::Ajustes{};
        }
        const BeamDisplay &display = effectDisplay;
        const bool variableRefresh = display.variable() || desktopRefresh == BeamRefreshPolicy::Variable;
        const haz::Ajustes hazLeido = beamProfile.forOutput(variableRefresh);
        // Only manual CRT/BFI may require disabling an external generator.
        g_hazPedido = mediaEffectsAllowed ? (hazLeido.puesto && !hazLeido.automaticTiming() ? 1 : 0) : (ui.esJuego < 0 ? -1 : 0);
        /* ODYSSEYVK_SHADERBEAM_HZ_PANEL=165 (workshop): the panel's Hz for the beam, to measure it in the separate
           compositor (which goes at its own) with the G90XF's arithmetic */
        static const double kHzPanelHaz = [] {
          const char *e = entornoOdyssey("ODYSSEYVK_SHADERBEAM_HZ_PANEL");
          const double v = e ? std::atof(e) : 0.0;
          return (v >= 30.0 && v <= 1000.0) ? v : 0.0;
        }();
        g_hzPanel = hz > 0 ? (double)hz : 60.0;
        if (kHzPanelHaz > 0.0) {
          g_hzPanel = kHzPanelHaz;
        } else if (hazLeido.puesto || (ui.esJuego == 0 && !opts.desktop && !ui.peli)) {
          if (const GLFWvidmode *activeMode = glfwGetVideoMode(mon); activeMode && activeMode->refreshRate > 0)
            g_hzPanel = activeMode->refreshRate;
          if (display.hz > 0.0 && std::abs(display.hz - g_hzPanel) < 1.0) g_hzPanel = display.hz;
#ifdef HAVE_WAYLAND_WM
          // The Wayland mode event carries millihertz. GLFW rounds it to whole hertz.
          if (monitorVentanas(ui)) {
            const double exact = ui.wm.refreshHz(g_pantallaVisor);
            if (exact >= 30.0 && exact <= 1000.0) g_hzPanel = exact;
          }
#endif
        }
        const bool automatic = hazLeido.puesto && hazLeido.followsOutput();
        const bool generated = fgVideo.abierto() && fgVideoMult >= 2;
        const bool weftVideo = generated && !fgOverGame && ui.esJuego == 0 && fgVideo.engine() == FgVideo::Engine::Weft;
        const bool eligible = automatic && !opts.desktop && mediaEffectsAllowed && !ui.peli &&
                              (weftVideo || (!wv.mailbox() && !(generated && (fgFill || fgAdaptive || fgPresent == 1))));
        double arrivals = g_haz.pace.rateNow(now, 1.0);
        if (ui.esJuego == 1 && g_gamePresentFps > 0) arrivals = std::max(arrivals, double(g_gamePresentFps));
        double visible = generated ? g_shownPerSec : arrivals, presented = -1.0;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
        if (trackingOutput && trackingBeam && screenFeedback.total() >= 0.0f) {
          presented = screenFeedback.total();
          visible = screenFeedback.real() + screenFeedback.generated();
        }
#endif
        // The generator's actual input is filtered for browser redraws. A
        // source-rate change must be able to release a slower scan, too.
        const double demand = generated ? g_realPerSec * (weftVideo ? 1 : fgVideo.multiplicador()) : arrivals;
        const int context = ui.esJuego < 0 ? 0 : (ui.esJuego ? 100 : 10) + (generated ? fgVideo.multiplicador() : 1);
        // CRT auto needs space for the generated pictures too. BFI keeps
        // its separate fixed-cadence protection based on the original source.
        const double scanDemand = weftVideo ? haz::weftDemand(g_hzPanel, demand, fgVideoMult, ui.hud.state().fg.videoObjetivo) : demand;
        const int scans = scan.update(now, g_hzPanel, context, visible, scanDemand, presented, eligible, weftVideo, hazLeido.depura);
        bool canBfi = false;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
        canBfi = hazLeido.puesto && hazLeido.automaticBfi() && !opts.desktop && mediaEffectsAllowed &&
                 !ui.peli && screenFeedback.available() && g_hzPanel >= haz::AutoBfi::minPanel;
#endif
        // Reserve FIFO for video while this mode is selected. Switching
        // swapchains on each probe would itself cause missed refreshes.
        const bool fifo = canBfi && ui.esJuego == 0;
        if (fifo != bfiVideoFifo) bfiVideoFifo = fifo, fgVideoMirado = -10.0;
        bfiControl.configure(now, g_hzPanel, context, demand,
                             canBfi && !wv.mailbox() && (!generated || weftVideo || (!fgFill && !fgAdaptive && fgPresent != 1)));
        if (!hazLeido.automaticBfi() || !canBfi) bfiScans = 1;
        if (wv.ponerHaz(hazLeido, g_hzPanel, hazLeido.automaticBfi() ? bfiScans : scans)) {
          ui.inputChanged = true;
          fgVideoMirado = -10.0;
        }
        const bool scanning = wv.hazPuesto() && hazLeido.modo == haz::Crt && wv.hazRefrescos() > 1.05f && !opts.desktop;
        const float level = scanProtection.sample(now, g_hzPanel, scanning, presented);
        if (!hazLeido.automaticBfi()) {
          if (level != wv.hazModulation()) ui.inputChanged = true;
          wv.hazSetModulation(level);
          bfiControl = {};
        }
        ui.hud.state().crtAutoHz = automatic ? haz::hzReales(g_hzPanel, wv.hazRefrescos()) : 0.0;
      }
    }

    if (wv.hazPuesto() && wv.hazAjustes().automaticBfi()) {
      double clean = 0, rate = -1;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
      if (trackingBeam) {
        clean = screenFeedback.cleanSeconds(g_hzPanel);
        rate = screenFeedback.total();
      }
#endif
      const bool playing = !opts.desktop && !ui.peli && !wv.mailbox() && mediaEffectsAllowed &&
                           g_hazStopped < 0.0 && lastArrival > 0.0 && now - lastArrival < 0.20;
      const int next = bfiControl.update(now, clean, rate, playing);
      if (next != bfiScans) {
        bfiScans = next;
        wv.ponerHaz(wv.hazAjustes(), g_hzPanel, bfiScans);
        fgVideoMirado = -10.0;
        ui.inputChanged = true;
      }
      wv.setBfiDepth(bfiControl.depth());
      wv.hazSetModulation(bfiScans > 1 ? bfiControl.depth() : 0.0f);
    } else bfiControl = {};

    if (!(wv.hazEncendido() && wv.hazAjustes().porSiSolo()) && g_beamHz.asked && !g_peliHz.puesto) {   /* (v1.71) off: the monitor goes back to its own */
      std::string told;
      beamHzStep(now, false, 0.0, &hz, &told);
      if (!told.empty()) ui.extraInfo = told, ui.extraHasta = now + 4.0, ui.inputChanged = true;
    }
    /* (v1.70) ShaderBeam by itself: what beats the CRT (haz_clock.h), before painting each refresh */
    if (wv.hazEncendido() && wv.hazAjustes().porSiSolo()) {
      /* ODYSSEYVK_SHADERBEAM_FRAMES=60 (workshop): as if a video of that pace arrived, to measure it without a capture */
      if (hazFramesTaller() > 1.0) {
        static double due = -1.0;
        if (due < 0.0) due = now;
        while (due <= now) g_haz.arrived(due, now, g_hzPanel), due += 1.0 / hazFramesTaller();
      }
      const int mult = fgVideo.abierto() && fgVideoMult >= 2 ? fgVideo.multiplicador() : 1;
      static const bool mayMake = !entornoOdyssey("ODYSSEYVK_SHADERBEAM_MADE") || entornoOdyssey("ODYSSEYVK_SHADERBEAM_MADE")[0] != '0';   /* workshop: =0, as before */
      g_haz.make = mayMake && mult > 1 && fgVideo.room() >= haz::kMostMade;   /* (v1.78) */
      static haz::Grid grid;
      static uint64_t counted = 0;
      int lost = 0;   /* only the turns that have presented count */
      if (!wv.hazPuesto()) grid.at = -1.0;
      else if (wv.hazCuenta() != counted) lost = grid.lost(now, g_hzPanel);
      counted = wv.hazCuenta();
      /* over a game without a pace, the Hz of its settings: what there was before it went by itself */
      const haz::Drive d = g_haz.step(now, g_hzPanel, mult, ui.gameRelief() ? (double)wv.hazAjustes().hz : 0.0, wv.hazBeam().at());
      static std::string said;
      char line[200];
      if (d.ready && g_haz.beat.made)
        std::snprintf(line, sizeof line, "%.1f frames, and one generated for each CRT refresh (%.2f each): CRT at %.1f Hz, %.2f refreshes", g_haz.pace.known() ? g_haz.pace.fps() : 0.0,
                      g_haz.pace.known() ? d.hz / g_haz.pace.fps() : 0.0, d.hz, d.n);
      else if (g_haz.byHand)
        std::snprintf(line, sizeof line, "the frames have no pace (%.0f a second): CRT at the %.0f Hz of its settings", g_haz.pace.mean, g_haz.beat.hz);
      else if (d.ready)
        std::snprintf(line, sizeof line, "%.1f frames x%d: CRT at %.1f Hz, %.2f refreshes, each frame lit %d%s time(s)", g_haz.pace.known() ? g_haz.pace.fps() : 0.0, g_haz.mult, d.hz, d.n,
                      g_haz.beat.flashes, g_haz.beat.uneven ? " or one more" : "");
      else if (g_haz.beat.needless)
        std::snprintf(line, sizeof line, "each frame already lasts one refresh of the panel at %.0f Hz: the beam steps aside", g_hzPanel);
      else if (g_haz.beat.tooSlow)
        std::snprintf(line, sizeof line, "%.0f frames on a panel at %.0f Hz: only flickering could it be done, the beam waits", g_haz.pace.fps(), g_hzPanel);
      else
        std::snprintf(line, sizeof line, "looking for the pace");
      /* each state once, and not each tenth of a Hz */
      const std::string key = g_haz.byHand ? "hand" : d.ready ? std::to_string((int)std::lround(d.hz)) + "x" + std::to_string(g_haz.mult) + (g_haz.beat.made ? "m" : "") : line;
      if (key != said) said = key, std::printf("[shaderbeam] by itself: %s\n", line), std::fflush(stdout);
      wv.hazPulso(d, lost);
      {   /* (v1.71) the monitor's Hz, over a video; not in ShaderHub nor with `--no-panel`. ODYSSEYVK_SHADERBEAM_MONITOR=0 (or 1, workshop) */
        static const int kMonitor = [] {
          const char *e = entornoOdyssey("ODYSSEYVK_SHADERBEAM_MONITOR");
          return !e ? -1 : (e[0] == '0' || e[0] == 'n') ? 0 : 1;
        }();
        const bool may = kMonitor != 0 && !entornoOdyssey("ODYSSEYVK_SHADERBEAM_HZ_PANEL") && (kMonitor == 1 || !opts.noPanel) && !esShaderHub && wv.hazAjustes().monitor && seguroNoJuego(ui) && !ui.peliHz && !g_peliHz.puesto;
        if (!g_peliHz.puesto) {
          std::string told;
          const int before = hz;
          beamHzStep(now, may, g_haz.steady(now, mult), &hz, &told);
          if (hz != before) g_hzPanel = exactHz(hz);   /* at once, and not when the settings are looked at */
          if (!told.empty()) ui.extraInfo = told, ui.extraHasta = now + 4.0, ui.inputChanged = true;
        }
      }
      static bool wasGoing = false;   /* from going to waiting (or back) the picture is another one: it is painted now */
      if (wv.hazPuesto() != wasGoing) wasGoing = !wasGoing, ui.inputChanged = true;
    }

    stretch.mark("the orders, the window and the beam's pace");
    /* this frame's source */
    bool newSource = false;
    if (kind == SourceKind::Test) {
      /* ODYSSEYVK_FUENTE_PNG (workshop, v0.62): a PNG of the screen's size instead of the pattern. It serves to pass a real
         frame (e.g. a dump's -trama-cruda.png) through the real shader with --fixed-map and --dump, without a video,
         without a network and without a panel. */
      static const std::string kFuentePng = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_FUENTE_PNG");
        return e ? std::string(e) : std::string();
      }();
      static bool fuentePngLista = false;
      if (!kFuentePng.empty() && !fuentePngLista) {
        fuentePngLista = true;
#ifdef HAVE_PNG
        int pw = 0, ph = 0;
        std::vector<uint8_t> px;
        if (pngLoadRGBA(kFuentePng, pw, ph, px) && pw == fbW && ph == fbH) {
          testPx.swap(px);
          newSource = wv.sourceFromRgba(testPx.data(), fbW, fbH, true, &err);
          if (newSource) neuralReal(VK_FORMAT_R8G8B8A8_UNORM);
          haveTest = true;
          testAnim = false;
          std::printf("[taller] fuente fija %s (%dx%d)\n", kFuentePng.c_str(), pw, ph);
        } else {
          std::fprintf(stderr, "[taller] ODYSSEYVK_FUENTE_PNG: %s no se pudo leer o no mide %dx%d\n",
                       kFuentePng.c_str(), fbW, fbH);
        }
#endif
      }
      /* ODYSSEYVK_FUENTE_VIVA=1 (workshop, v0.69): takes the source as new on each frame, without uploading it again. The
         converter then works at a video's cadence (one estimation every three frames) and the loop's cost can be measured
         without a capture, without a browser and without a panel. */
      /* (v1.18, workshop) ODYSSEYVK_FUENTE_CUADROS=carpeta (001.png, 002.png...) at ODYSSEYVK_FUENTE_FPS (24): a real video
         without a capture, for the videos' frame generation in the separate compositor */
      {
        static std::vector<std::vector<uint8_t>> cuadros;
        static int cw = 0, ch = 0;
        static double proximo = 0.0;
        static size_t cual = 0;
        static const std::string kCarpeta = [] {
          const char *e = entornoOdyssey("ODYSSEYVK_FUENTE_CUADROS");
          return e ? std::string(e) : std::string();
        }();
        static const double kFps = [] {
          const char *e = entornoOdyssey("ODYSSEYVK_FUENTE_FPS");
          return e && std::atof(e) > 1.0 ? std::atof(e) : 24.0;
        }();
#ifdef HAVE_PNG
        if (!kCarpeta.empty() && cuadros.empty()) {
          for (int i = 1; i <= 72; i++) {   /* 3 s at 24 fps: loading them takes its while */
            char nom[32];
            std::snprintf(nom, sizeof nom, "/%03d.png", i);
            int pw = 0, ph = 0;
            std::vector<uint8_t> px;
            if (!pngLoadRGBA(kCarpeta + nom, pw, ph, px)) break;
            if (cuadros.empty()) cw = pw, ch = ph;
            if (pw != cw || ph != ch) break;
            cuadros.push_back(std::move(px));
          }
          std::printf("[taller] fuente de cuadros: %zu de %dx%d a %.0f fps (%s)\n", cuadros.size(), cw, ch, kFps, kCarpeta.c_str());
          std::fflush(stdout);
          haveTest = !cuadros.empty(), testAnim = false;
        }
#endif
        /* (v1.18, workshop) ODYSSEYVK_FUENTE_TEMBLOR=ms: each frame arrives up to that much before or after its time, like
           those of a real capture; to try Movie Mode at a fixed pace (paso.h) */
        static const double kTemblor = [] {
          const char *e = entornoOdyssey("ODYSSEYVK_FUENTE_TEMBLOR");
          return e ? std::max(0.0, std::atof(e)) / 1000.0 : 0.0;
        }();
        static double base = 0.0;
        static long pendiente = -1;
        static uint32_t azar = 12345u;
        if (!cuadros.empty() && now >= proximo) {   /* a frame arrives */
          base = base <= 0.0 ? now + 1.0 / kFps : base + 1.0 / kFps;
          if (base < now) base = now + 1.0 / kFps;
          azar = azar * 1664525u + 1013904223u;
          proximo = std::max(now + 0.001, base + kTemblor * ((double)(azar >> 8) / 8388608.0 - 1.0));
          pendiente = (long)cual;
          cual = (cual + 1) % cuadros.size();
          if (g_paso.activo) g_cadencia.cuadro(now), g_paso.llegada(now);
          if (hazFramesTaller() <= 1.0) g_haz.arrived(now, now, g_hzPanel);   /* (v1.70) */
        }
        /* at a fixed pace, the frame that arrived is taken when due (paso.h); without it, as soon as it arrives */
        const bool tocaPaso = g_paso.activo ? g_paso.toca(now) : true;
        if (pendiente >= 0 && tocaPaso && wv.hazTomaCuadro()) {
          newSource = wv.sourceFromRgba(cuadros[(size_t)pendiente].data(), cw, ch, true, &err);
          pendiente = -1;
          if (newSource) fgVideoReal(VK_FORMAT_R8G8B8A8_UNORM);
        }
      }
      static const bool kFuenteViva = entornoOdyssey("ODYSSEYVK_FUENTE_VIVA") != nullptr;
      if (kFuenteViva && haveTest) newSource = true;
      if (!haveTest || (testAnim && now >= animNext)) {
        makeTestSbs(testPx, fbW, fbH, now - t0, 34.0);
        newSource = wv.sourceFromRgba(testPx.data(), fbW, fbH, true, &err);
        if (newSource) neuralReal(VK_FORMAT_R8G8B8A8_UNORM);
        if (!newSource && !importWarned) {
          importWarned = true;
          std::fprintf(stderr, "[prueba] %s\n", err.c_str());
        }
        animNext = now + 0.12;
        haveTest = true;
      }
#ifdef HAVE_CAPTURE
    } else if (kind == SourceKind::Capture && opts.desktop && !haveCap) {
      /* (2.0) the screen, as soon as our window is out of the captures (before, it would see itself) */
      if (desk.leftOut()) {
        std::string e2;
        haveCap = askCapture(&e2);
        if (haveCap) std::printf("[full3d] the whole screen of %s is asked for\n", opts.output.c_str());
        else {
          std::fprintf(stderr, "[full3d] %s\n", e2.c_str());
          desktopReturnFailed = returnAt >= 0.0;
          ui.quit = true;
        }
        std::fflush(stdout);
      }
    } else if (kind == SourceKind::Capture && haveCap) {
      cap.pump();
      /* (v1.18) with ShaderBeam, the game's new frame is only taken when a CRT refresh begins: if it comes in halfway
         through a pass, the beam paints one above and another below (a cut seen when moving). ShaderBeam's business */
      /* (v1.18) and in Movie Mode, at a fixed pace: the arriving frame is noted and taken when its clock is due (paso.h) */
      static uint64_t llegadaVista = 0;
      const uint64_t captureFrames = cap.currentFrameCount();
      idleTurn.seen = captureFrames;
      if (g_paso.activo && captureFrames > 0 && captureFrames != lastFrameCount && captureFrames != llegadaVista) {
        llegadaVista = captureFrames;
        g_cadencia.cuadro(now), g_paso.llegada(now);
      }
      {   /* (v1.70) ShaderBeam by itself: every arrival, whether it is taken or not */
        static std::vector<double> ago;
        cap.takeArrivals(ago);
        if (!ago.empty()) lastArrival = now;
        if (g_hazStopped < 0.0)
          for (double a : ago) g_haz.arrived(now - a, now, g_hzPanel);
      }
      const bool tocaPaso = g_paso.activo ? g_paso.toca(now) : true;
      /* (3.2.34) A game drawn on another card than the monitor's: its frames come straight from the game (direct_frames.h,
         capa/direct_present.h), whole, instead of through its window. MEASURED on 12 Dec 2026 (NINJA GAIDEN 2 on the RTX 4090,
         the monitor on the RTX 5080): through the window each frame crosses cards pixel by pixel, 9 frames a second at
         3840x2160 and cut in bands when the camera turns. The viewer asks while it shows that game and the layer answers by
         giving the game images of its own; while that is on, the window's own frames (its first one, standing still) are not
         taken. Only games the launcher armed have the region: for the rest this looks for a file twice a second */
      bool directOn = false;
      static bool directWasOn = false;
      /* (3.5.6) Neural Forge's finished frames are the chosen source this turn. Its sink leaves the game's window still after
         that window's first frame, and its frames come at the model's pace, so the window's stream is left alone meanwhile, as
         with our bridge: no watchdog asking for it again, no nudges, no compose request, no switch to the monitor's stream */
      bool forgeActs = false;
      static bool forgeWasActing = false;
      bool forgeShown = false;   /* (3.5.6) an armed game was shown this turn */
      static double forgeShownAt = -10.0;
      if (!opts.desktop && !ui.outsideOnly && sobreJuego(ui)) {
        directframes::Reader &direct = g_direct;
        static long directPid = 0;
        static double directPidAt = -10.0, directSaidAt = 0.0;
        static int directSaid = -1;
        static uint32_t directWidth = 0, directHeight = 0;
        static uint64_t taken0 = 0, presents0 = 0, busyTurns = 0, hostUploads = 0, cpuUploads = 0;
        static directframes::AgeWindow ages;
        if (now - directPidAt >= 1.0 || now < directPidAt || directPidWindow != opts.captureUuid) {
          directPidAt = now;
          directPidWindow = opts.captureUuid;
          pid_t pid = 0;
#ifdef HAVE_WAYLAND_WM
          WindowInfo w{};
          if (!opts.captureUuid.empty() && monitorVentanas(ui) && ui.wm.find(opts.captureUuid, w)) pid = (pid_t)w.pid;
#endif
          directPid = pid > 0 ? (long)ajenas::juegoDeLaVentana(pid) : 0;
          /* The resolver can retain a live child while a new Gamescope starts. Verify its owner in this lookup,
             once per second or on a window switch, before matching either shared region. */
          capturedDepthPid = directPid > 0 && (directPid == pid || gsmode::gamescopeAbove(directPid) == pid) ? (int32_t)directPid : 0;
        }
        /* (3.5.6) NEURAL FORGE'S FINISHED FRAMES (forge_sink_source.h). Only for a game the launcher armed for them (its environment
           names our socket in NEURAL_FORGE_SECOND_GPU_SINK); in a game with both renderers, only while the switch file says
           Neural Forge's frames are shown. While they are the source our bridge stays idle (no beat), so our layer passes every
           present down to Neural Forge. The bridge stays armed as the way back: when the game presents for 5 s and Neural
           Forge's frames do not come (a swapchain its sink refuses, or Neural Forge turned off), the viewer gives up on them for
           that game and asks for the bridge (forge_sink_choice.h); without the bridge's region the window is shown. The
           listener stays up whatever the choice, so a switch to Neural Forge finds the connection already made */
        static long forgeArmedPid = 0, forgeStallPid = 0;
        static double forgeArmedAt = -10.0, forgeFramesAt = -10.0, forgeWantedSince = -1.0;
        static bool forgeArmed = false, forgeBoth = false, forgeFramesForge = false, forgeGaveUpSaid = false;
        static forgesink::Stall forgeStall;
        static uint64_t forgeSerial = 0;
        if (directPid != forgeArmedPid || now - forgeArmedAt >= 2.0 || now < forgeArmedAt) {
          forgeArmedAt = now, forgeArmedPid = directPid;
          const neuralingame::Loaded loaded = directPid > 0 ? neuralswitch::loadedIn(directPid) : neuralingame::Loaded{};
          forgeArmed = loaded.sink, forgeBoth = loaded.both;
        }
        if (directPid != forgeStallPid) forgeStall = forgesink::Stall(), forgeStallPid = directPid, forgeGaveUpSaid = false;
        if (forgeArmed) {
          forgeShown = true, forgeShownAt = now;
          if (!forgeSource) forgeImporter = forgesink::makeVkImporter(dev, wv), forgeSource = std::make_unique<forgesink::Source>(*forgeImporter);
          forgeSource->want(true, directPid, now);
          forgeSource->pump(now);
          if (forgeBoth && (now - forgeFramesAt >= 0.2 || now < forgeFramesAt))
            forgeFramesAt = now, forgeFramesForge = neuralswitch::framesFor(directPid) == neuralswitch::Frames::Forge;
          forgesink::ChoiceIn choice;
          choice.armed = true, choice.both = forgeBoth, choice.framesForge = forgeFramesForge;
          choice.sinkFlowing = forgeSource->flowing(now);
          choice.directRegionOpen = directPid > 0 && direct.open(directPid);
          const bool forgeWanted = forgesink::forgeWanted(choice);
          if (!forgeWanted) forgeWantedSince = -1.0;
          else if (forgeWantedSince < 0.0) forgeWantedSince = now;
          choice.secondsSinceWanted = forgeWantedSince < 0.0 ? 0.0 : now - forgeWantedSince;
          forgeStall.step(now, forgeWanted, choice.sinkFlowing, choice.directRegionOpen && direct.gameAlive(directframes::nowNs()) && !direct.on());
          choice.gaveUp = forgeStall.gaveUp();
          if (!forgeStall.gaveUp()) forgeGaveUpSaid = false;
          else if (!forgeGaveUpSaid) {
            forgeGaveUpSaid = true;
            std::printf("[forge-sink] the game presented for %.0f s without Neural Forge's finished frames (%s): its frames come through our "
                        "bridge until the next switch to Neural Forge\n",
                        forgesink::kForgeGiveUp, forgeSource->stateLine().c_str());
            std::fflush(stdout);
          }
          const bool forgeTakes = forgesink::chooseGameFrames(choice) == forgesink::GameFrames::ForgeSink;
          forgeActs = forgeTakes;   /* the bridge stays idle only while Neural Forge's frames are the source */
          forgeSource->pause(!forgeTakes);
          if (forgeActs) {
            direct.beat(false, g_hzPanel);   /* our layer stays passive: no readerWants, every present reaches Neural Forge */
            directSaid = -1;
            g_directFrames.clear();
          }
          if (forgeTakes) lastFrameCount = captureFrames;   /* the window's own picture is not taken meanwhile */
          forgesink::Taken taken;
          std::string ferr;
          const bool allowed = forgeTakes && wv.hazTomaCuadro() && tocaPaso && wv.neuralAcceptCapture();
          const forgesink::Source::Take got = forgeSource->take(allowed, taken, ferr, now);
          if (got == forgesink::Source::Take::Queued) {
            CapturedFrame id{};
            id.sequence = ++forgeSerial;
            id.processingStartedAt = frame_trace::Clock::now() - std::chrono::duration_cast<frame_trace::Clock::duration>(
                                                                     std::chrono::duration<double>(std::max(0.0, now - taken.receivedAt)));
            fgVideoReal((VkFormat)taken.format, acceptedCapture(id, neuralviewer::Feed::Forge, directPid));
            pickupArrival = id.processingStartedAt;   /* (3.6.2) the [capture path] line: from its FRAME to the present call */
            fallosImport = 0;
            newSource = true;
            if (ultimoNuevo == 0.0) marcaArranque("primer cuadro capturado");
            ultimoNuevo = lastArrival = now;
            reintentos = 0;
            if (g_hazStopped < 0.0) g_haz.arrived(taken.receivedAt, now, g_hzPanel);   /* ShaderBeam's pace: when the frame came */
            g_forgeSourcePresent = taken.sourcePresent, g_forgeSourceW = (uint32_t)taken.w, g_forgeSourceH = (uint32_t)taken.h;
            const uint64_t waitedNs = (uint64_t)(std::max(0.0, std::min(10.0, now - taken.receivedAt)) * 1e9);
            const uint64_t takenNs = PresentMapReader::monotonicNs();
            g_forgeSourceArrivedNs = takenNs > waitedNs ? takenNs - waitedNs : 0;
            /* how long after the game's own present: the layer's present map has its time */
            static PresentMapReader forgePresents;
            if (const volatile ShPresentMapHead *map = forgePresents.open(directPid)) {
              ShPresentEntry at{};
              const uint64_t t = takenNs;
              if (shPresentFind(map, taken.sourcePresent, g_forgeSourceW, g_forgeSourceH, t, 1000000000ull, &at) && t >= at.presentNs)
                forgeSource->noteDelivery((double)(t - at.presentNs) / 1e6);
            }
            forgeSource->noteDepth(g_forgeDepthPaired.load(std::memory_order_relaxed), g_forgeDepthTotal.load(std::memory_order_relaxed));
          } else if (got == forgesink::Source::Take::Failed && !importWarned) {
            importWarned = true;
            std::fprintf(stderr, "[forge-sink] a frame could not be copied: %s\n", ferr.c_str());
          }
          g_forgeSinkOn = forgeTakes && forgeSource->flowing(now);
          g_forgeHoldsGame = forgesink::forgeHoldsGame(forgesink::chooseGameFrames(choice), forgeSource->connected());
          g_forgeSinkFrames = forgeSource->stateLine();
          /* (3.6.2) for a turn that sleeps (loop_wait.h): Neural Forge's socket wakes it (a FRAME, a RETIRE, a new connection),
             and what nothing signals is looked at again soon: a frame offered whose ready value the card has not reached yet
             or that found no free copy slot, the pools aside whose copies are polled, packets still to send */
          forgeWakeFd = forgeSource->wakeFd();
          if (forgeTakes && tocaPaso && forgeSource->offered()) idleTurn.offered = true;
          if (forgeSource->owesTurn()) idleTurn.unsignalled = true;
        } else {
          g_forgeHoldsGame = false;
        }
        if (forgeActs) {
          /* Neural Forge's frames, or its window while they do not come: never our bridge */
        } else if (directPid > 0 && direct.open(directPid)) {
          direct.beat(true, g_hzPanel);   /* the paths that hand the screen over stop asking themselves (g_direct) */
          g_directOn = directOn = direct.on();   /* the first accepted direct frame already uses the viewer's latency budget */
          /* (3.2.38) the window's flow is not read meanwhile, but its count is kept up: when the frames go back through the
             window, only a frame the window gets from then on is taken (not the first frame it has held since) */
          if (directOn) lastFrameCount = captureFrames;
          const uint32_t sourceWidth = direct.width(), sourceHeight = direct.height();
          if ((int)directOn != directSaid || (directOn && (sourceWidth != directWidth || sourceHeight != directHeight))) {
            directWidth = sourceWidth, directHeight = sourceHeight;
            directSaid = directOn ? 1 : 0;
            directSaidAt = now, taken0 = direct.taken(), presents0 = direct.presents();
            hostUploads = cpuUploads = 0;
            ages = {};
            g_directFrames = directOn ? "on " + std::to_string(direct.width()) + "x" + std::to_string(direct.height()) + " " + directframes::surfaceText(direct.surface())
                                      : std::string("window: ") + (direct.reason() == SH_DIRECT_WHY_NO_READER ? "waiting for the game's swapchain" : directframes::reasonText(direct.reason()));
            if (directOn)
              std::printf("[direct] the game's frames come straight from the game (%ux%u, its window is %s): its window is no longer read\n", direct.width(),
                          direct.height(), directframes::surfaceText(direct.surface()));
            else
              std::printf("[direct] the game's frames come through its window: %s\n",
                          direct.reason() == SH_DIRECT_WHY_NO_READER ? "the game has not made its swapchain again yet" : directframes::reasonText(direct.reason()));
            std::fflush(stdout);
          }
          ShDirectFrame df{};
          directupload::Regions imported;
          for (unsigned i = 0; i < direct.hostSlots(); ++i) {
            auto region = directOn ? direct.hostRegion(i) : nullptr;
            if (wv.prepareDirectHost(i, region)) imported[i] = std::move(region);
          }
          directupload::Region *host = nullptr;
          const auto newest = [&] {
            df = {};
            const bool legacy = direct.latest(&df);
            host = directupload::newest(imported, direct.lastAccepted(), df);
            return host || legacy;
          };
          // The producer timestamps presents with CLOCK_MONOTONIC, the Linux steady clock.
          const auto received = [&] { return frame_trace::Time(std::chrono::nanoseconds(df.presentNs)); };
          if (directOn && wv.hazTomaCuadro() && tocaPaso && newest() && wv.neuralAcceptCapture()) {
            const auto uploadFrame = [&] {
              if (host) {
                if (!directupload::transition(host->head, directupload::Ready, directupload::Held))
                  return VkWeave::MemoryUpload::Torn;
                auto result = wv.sourceFromMemoria(df.pixels, df.width, df.height, df.stride, df.format == SH_DIRECT_RGBA8, &err, {}, host);
                if (result == VkWeave::MemoryUpload::Busy)
                  directupload::transition(host->head, directupload::Held, directupload::Ready);
                else if (result != VkWeave::MemoryUpload::Queued) directupload::retire(host->head);
                return result;
              }
              return wv.sourceFromMemoria(df.pixels, (int)df.width, (int)df.height, (int)df.stride, df.format == SH_DIRECT_RGBA8, &err,
                                          [&] { return direct.validCopy(df); });
            };
            auto upload = uploadFrame();
            if ((upload == VkWeave::MemoryUpload::Torn || (host && upload == VkWeave::MemoryUpload::Failed)) && newest())
              upload = uploadFrame();
            if (upload == VkWeave::MemoryUpload::Queued) {
              direct.accept(df);
              if (host) ++hostUploads; else ++cpuUploads;
              const uint64_t t = directframes::nowNs();
              const uint64_t ageNs = t >= df.presentNs ? t - df.presentNs : 0;
              const double age = double(ageNs) / 1e9;
              CapturedFrame id{};
              id.sequence = df.seq, id.processingStartedAt = received();
              fgVideoReal(df.format == SH_DIRECT_RGBA8 ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_B8G8R8A8_UNORM,
                          acceptedCapture(id, neuralviewer::Feed::Direct, directPid), df.presentNs);
              pickupArrival = id.processingStartedAt;
              fallosImport = 0;
              newSource = true;
              if (ultimoNuevo == 0.0) marcaArranque("primer cuadro capturado");
              ultimoNuevo = lastArrival = now;   /* the window's flow stands still on purpose: it is not a stopped capture */
              reintentos = 0;
              ages.add(ageNs);
              if (g_hazStopped < 0.0) g_haz.arrived(now - age, now, g_hzPanel);   /* (3.2.38) ShaderBeam's pace: the game's own arrival */
            } else if (upload == VkWeave::MemoryUpload::Busy) {
              busyTurns++;   /* (3.2.36) every upload slot still on the card: the turn takes no frame and the next one tries again */
            } else if (upload == VkWeave::MemoryUpload::Failed && !importWarned) {
              importWarned = true;
              std::fprintf(stderr, "[direct] a frame could not be uploaded: %s\n", err.c_str());
            }
          }
          if (directOn && now - directSaidAt >= 10.0) {
            const double dt = now - directSaidAt;
            std::printf("[direct] %.1f frames a second taken of %.1f the game presented · %.1f ms old when taken · %llu turns with no free upload slot · "
                        "%llu torn copies · %llu waits in the game · %llu host uploads · %llu CPU uploads · p99 age %s\n",
                        (double)(direct.taken() - taken0) / dt, (double)(direct.presents() - presents0) / dt, ages.meanMs(),
                        (unsigned long long)busyTurns, (unsigned long long)direct.torn(), (unsigned long long)direct.waits(),
                        (unsigned long long)hostUploads, (unsigned long long)cpuUploads, ages.p99().c_str());
            hostUploads = cpuUploads = 0;
            ages = {};
            std::fflush(stdout);
            directSaidAt = now, taken0 = direct.taken(), presents0 = direct.presents(), busyTurns = 0;
          }
        } else {
          directSaid = -1;
          /* (4.0) no region: «-» for a game nobody armed; for one the launcher armed, why its frames still come through its
             window (direct_frames.h, NoRegion: the layer is not in the game, or has no region on that device) */
          static directframes::NoRegion noRegion;
          if (noRegion.step(directPid, now)) {
            std::printf("[direct] this game was armed for the direct frames and has no region for them: its frames come through its window, which "
                        "between cards is copied on the CPU (slow, and cut in bands) · %s\n", noRegion.state.c_str());
            std::fflush(stdout);
          }
          g_directFrames = noRegion.state;
        }
      }
      static bool forgeKeptSaid = false;
      if (!forgeShown) {
        g_forgeSinkOn = false, g_forgeHoldsGame = false;
        /* (3.5.6) not showing the armed game: the connection is kept, paused (RETIREs still answered, Neural Forge drops frames
           at its own pool), while Neural Forge is connected. Letting it go would not give the game back to its window, which
           Neural Forge's sink never updates, and showing the game again finds its frames at once. Without a connection the
           listener goes after 5 s */
        if (forgeSource && forgesink::keepWhenHidden(forgeSource->connected(), now - forgeShownAt)) {
          forgeSource->pause(true), forgeSource->pump(now);
          forgeWakeFd = forgeSource->wakeFd();   /* (3.6.2) a RETIRE meanwhile is answered without waiting for the nap */
          if (forgeSource->owesTurn()) idleTurn.unsignalled = true;
          if (forgeSource->connected() && !forgeKeptSaid && !forgesink::keepWhenHidden(false, now - forgeShownAt)) {
            forgeKeptSaid = true;
            std::printf("[forge-sink] the viewer no longer shows the game, but Neural Forge still hands its frames here: kept, paused "
                        "(the game's window does not show them)\n");
            std::fflush(stdout);
          }
        } else if (forgeSource) {
          forgeSource->want(false, 0, now), g_forgeSinkFrames.clear();
        }
      } else {
        forgeKeptSaid = false;
      }
      /* (3.2.38) back to the window: its watchdog starts counting from here. (3.5.6) The same when Neural Forge's frames stop
         being the source */
      if ((directWasOn && !directOn) || (forgeWasActing && !forgeActs)) ultimoNuevo = now;
      directWasOn = directOn, g_directOn = directOn, forgeWasActing = forgeActs;
      /* A Guesthouse VM (src/guesthouse_link.h): while the captured window is the screen of a Guesthouse machine whose daemon
         serves a mirror (Guesthouse started with GUESTHOUSE_MIRROR=1), the VM's frames come from that daemon, whole, instead
         of through the window. Each ring's slots are imported on this card once (udmabufs of their memfds, else by their
         address), and each frame is copied on the card with no CPU copy (src/guesthouse_mirror_vk.h; one CPU copy a frame
         where the card cannot import them). The window is looked
         at once a second: its process (`guesthouse-screen MACHINE`) names the machine, and Guesthouse's notes name its slot.
         SPATIALHUB_GUESTHOUSE_MIRROR names a mirror.sock by hand, whatever the window, and "0" turns the link off */
      bool guestOn = false;
      {
        static double guestLookedAt = -10.0;
        static std::string guestWindow, guestSocket, guestMachine;
        /* (3.6) one source per window: a game armed for Neural Forge's finished frames (forgeShown) is never a VM, even with
           SPATIALHUB_GUESTHOUSE_MIRROR naming a socket by hand. The other way round holds by itself: a VM's window has the vm
           class, so sobreJuego is false and neither our bridge nor Neural Forge's sink is looked for over it */
        if (directOn || forgeShown || opts.desktop) {
          guestSocket.clear(), guestMachine.clear(), guestWindow.clear();
        } else if (now - guestLookedAt >= 1.0 || now < guestLookedAt || guestWindow != opts.captureUuid) {
          guestLookedAt = now, guestWindow = opts.captureUuid;
          std::string appId;
          long pid = 0;
#ifdef HAVE_WAYLAND_WM
          WindowInfo w{};
          if (!opts.captureUuid.empty() && monitorVentanas(ui) && ui.wm.find(opts.captureUuid, w)) appId = w.appId, pid = (long)w.pid;
#endif
          guestSocket = ghmirror::chooseSocket(std::getenv("SPATIALHUB_GUESTHOUSE_MIRROR"), appId, pid, &guestMachine);
        }
        ghmirror::ViewerLink *&guestLink = ghmirror::viewerLink();
        if (!guestLink && (!guestSocket.empty() || !guestMachine.empty())) {
          const auto &ext = dev.deviceExtensions();
          const auto enabled = [&](const char *name) { return std::find(ext.begin(), ext.end(), name) != ext.end(); };
          ghmirror::Target target;
          target.instance = dev.instance(), target.phys = dev.phys(), target.device = dev.device(), target.family = dev.queueFamily();
          target.hostAlignment = enabled(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME) ? dev.hostPointerAlign() : 0;
          target.dmaBufMemory = enabled(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME) && enabled(VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME);
          target.foreign = enabled(VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME);
          target.dev = &dev;
          guestLink = new ghmirror::ViewerLink(
              target,
              [&wv](const BufferFrame &b, std::string *e) {
                const VkWeave::MemoryUpload r = wv.sourceFromBuffer(b, e);
                return r == VkWeave::MemoryUpload::Queued ? ghmirror::Copier::Result::Queued
                       : r == VkWeave::MemoryUpload::Busy ? ghmirror::Copier::Result::Busy
                                                          : ghmirror::Copier::Result::Failed;
              },
              [](const std::string &line) { std::printf("[guesthouse] %s\n", line.c_str()), std::fflush(stdout); });
          /* on the VM's own card (Guesthouse's machine.json amd_gpu, else setup.json card.pci) its buffers are asked for, in
             the layouts this card imports; on another card, memory. GUESTHOUSE_MEMORY_FRAMES=1 or 0 chooses by hand */
          const std::string card = ghmirror::pciOf(dev.phys());
          guestLink->link.setSlotRule([card](const std::string &machine, long daemonPid) { return ghmirror::slotRule(machine, daemonPid, card); },
                                      dev.modificadoresDe(VK_FORMAT_B8G8R8A8_UNORM));
        }
        if (guestLink) {
          ghmirror::Options options;
          options.refreshMillihertz = g_hzPanel > 0.0 ? uint32_t(g_hzPanel * 1000.0 + 0.5) : 0u;
          const bool mayTake = wv.hazTomaCuadro() && tocaPaso && wv.neuralAcceptCapture();
          /* a VM picture of another shape than the output is shown whole, with black bars, instead of stretched */
          guestLink->link.setOutput(fbW > 0 ? uint32_t(fbW) : 0u, fbH > 0 ? uint32_t(fbH) : 0u);
          /* a resize of the output (VkWeave::resize: the swapchain, HDR, a restored window) drops the source, and a still guest
             sends no frame, while this path keeps the window's watchdog quiet: the last frame goes in again */
          if (wv.fuenteAncho() == 0) guestLink->link.sourceLost();
          const ghmirror::Turn turn = guestLink->link.turn(guestSocket, guestMachine, mayTake, now, options);
          if (turn.took) {
            CapturedFrame id{};
            id.sequence = turn.sequence, id.processingStartedAt = frame_trace::Time(std::chrono::nanoseconds(turn.arrivedNs));
            fgVideoReal(VK_FORMAT_B8G8R8A8_UNORM, acceptedCapture(id, neuralviewer::Feed::Guest));
            if (turn.arrivedNs) pickupArrival = id.processingStartedAt;   /* (3.6.2) the [capture path] line, from the daemon's frame */
            newSource = true;
            if (ultimoNuevo == 0.0) marcaArranque("primer cuadro capturado");
            lastArrival = now, reintentos = 0;
          }
          guestOn = turn.on;
          /* the window's flow is not read meanwhile, and stands still on purpose: a guest that draws nothing sends nothing */
          if (guestOn) lastFrameCount = captureFrames, ultimoNuevo = now;
          /* (3.6.2) for a turn that sleeps (loop_wait.h): the mirror's socket wakes it (a frame, a ring, the pointer). A frame in
             hand not taken yet is looked at again soon, and so is a copy that still reads its slot: the daemon sends the next
             frame only once that slot goes back, which the first turn after the copy's end does */
          guestWakeFd = guestLink->link.wakeFd();
          if (tocaPaso && guestLink->link.offered()) idleTurn.offered = true;
          if (guestLink->link.holding()) idleTurn.unsignalled = true;
        }
      }
      if (!directOn && !guestOn && captureFrames > 0 && captureFrames != lastFrameCount && wv.hazTomaCuadro() && tocaPaso) {
        CapturedFrame cf;
        if (cap.lastFrame(cf) && wv.neuralAcceptCapture()) {
          const uint64_t previousCapture = lastFrameCount;
          if (cf.sequence != previousCapture) {
            const double age = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - cf.processingStartedAt).count();
            captureReadAgeTotal += age;
            captureReadAgeMax = std::max(captureReadAgeMax, age);
            ++captureReads;
          }
          if (lastFrameCount == 0) marcaArranque("primer cuadro capturado");
          lastFrameCount = cf.sequence;
          ultimoNuevo = now;
          reintentos = 0;  /* the flow revives: a new budget of retries */
          if (monitorVideo && (cf.w != W || cf.h != H)) {
            cap.releaseDma(cf.sequence);
            continue;
          }
#ifdef HAVE_WAYLAND_WM
          /* While the browser drops fullscreen, retain the last correctly sized video frame for the desktop switch. */
          if (opts.desktopReturn && !opts.desktop && (cf.w != W || cf.h != H) &&
              wv.fuenteAncho() == W && wv.fuenteAlto() == H && monitorVentanas(ui)) {
            WindowInfo video;
            if (!ui.wm.find(opts.captureUuid, video) || !video.fullscreen()) {
              cap.releaseDma(cf.sequence);
              continue;
            }
          }
#endif
          GpuFrame gf;
          gf.fd = cf.fd;
          gf.w = cf.w;
          gf.h = cf.h;
          gf.stride = cf.stride;
          gf.offset = cf.offset;
          gf.modifier = cf.modifier;
          gf.fourcc = cf.fourcc;
          gf.dmabuf = cf.dmabuf;
          /* (3.5.14) drawn on another card than this viewer's, as the compositor itself reports it (sourceFromDma) */
          if (gf.dmabuf) compositorWatch.poll(now);
          gf.foreign = gf.dmabuf && compositorcard::drawnElsewhere(compositorWatch.card, dev.pci());
          if (!sizeWarned && (cf.w != fbW || cf.h != fbH)) {
            sizeWarned = true;
            std::fprintf(stderr,
                         "[captura] el fotograma del compositor es %dx%d y el panel esta en %dx%d: la trama "
                         "necesita pixel a pixel (deja la ventana a pantalla completa en esta salida)\n",
                         cf.w, cf.h, fbW, fbH);
          }
          /* (v1.18) In ShaderHub's session (without 3D) the frames are asked for in memory when the card does not know how
             to import what the compositor delivers (Rodolfo: «se ve hortruible en la seguna pantalla»). MEASURED on 28 Nov:
             NVIDIA announces no modifier in Vulkan and even so lets the image be created; what is read only matches at
             3840x2160 (the Odyssey's screen, where the 3D has been fine for months) and at 2048x1536 it comes out scrambled
             in blocks. At that measured size it is left as it is; at any other, ordinary memory: the viewer uploads it,
             with its cost (a 2048x1536 frame is 12 MB) but whole. In 3D nothing is touched */
          static bool memoriaPedida = false;
          /* ODYSSEYVK_CAPTURA_MEMORIA=1 (tests): always through memory, at 3840x2160 too, to measure that path */
          static const bool memoriaForzada = entornoOdyssey("ODYSSEYVK_CAPTURA_MEMORIA") != nullptr;
          if (ui.hud.state().pastilla2D && gf.dmabuf && !memoriaPedida && (memoriaForzada || !(gf.w == 3840 && gf.h == 2160))) {
            VkFormat fmtImp = VK_FORMAT_UNDEFINED;
            std::string porQue;
            if (!dev.canImport(gf, &fmtImp, &porQue) || memoriaForzada) {
              memoriaPedida = true;
              std::printf("[captura] sin 3D: la tarjeta no sabe importar estos cuadros (%s): se piden en memoria normal\n", porQue.c_str());
              std::fflush(stdout);
              if (!memoriaForzada) {
                const std::string compositor = compositorcard::compositorCardPci();
                g_captureMemory = {"format", compositor, pciMonitor};
                std::fprintf(stderr, "[captura] warning: capture falls back to memory (slower): this card cannot import the "
                                     "compositor's %dx%d frames (%s); compositor card %s, viewer card %s\n",
                             gf.w, gf.h, porQue.c_str(), compositor.empty() ? "?" : compositor.c_str(),
                             pciMonitor.empty() ? "?" : pciMonitor.c_str());
                std::fflush(stderr);
              }
              const auto started = traceFrames ? frame_trace::Clock::now() : frame_trace::Time{};
              cap.stop();
              if (traceFrames) frameTrace.begin(frame_trace::Source, "source-memory", started);
              cap.soloMemoria(true);
              lastFrameCount = 0;
              ultimoNuevo = 0.0;
              std::string e2;
              if (!askCapture(&e2)) std::fprintf(stderr, "[captura] en memoria: %s\n", e2.c_str());
              continue;
            }
          }
          if (!gf.dmabuf) {
            /* the frame in memory, to the card as it arrives (BGRx or RGBx, with its stride): a single copy, to the staging
               buffer. Before, there were four (the viewer's, the point by point conversion to RGBA, the new buffer of each
               frame and its copy): MEASURED on 28 Nov with Cyberpunk at 3840x2160, 39 frames per second */
            auto upload = VkWeave::MemoryUpload::Failed;
            int mw = 0, mh = 0, paso = 0;
            bool yaRgb = false;
            const bool havePixels = cf.withPixels([&](const uint8_t *px, int w0, int h0, int st0, uint32_t cc) {
              mw = w0, mh = h0, paso = st0;
              yaRgb = cc == 0x34324258u || cc == 0x34324241u;   /* XB24 / AB24: R first */
              upload = wv.sourceFromMemoria(px, w0, h0, st0, yaRgb, &err);
            });
            if (upload == VkWeave::MemoryUpload::Queued) {
              fgVideoReal(yaRgb ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_B8G8R8A8_UNORM, acceptedCapture(cf));
              pickupArrival = cf.processingStartedAt;
              fallosImport = 0;
              newSource = true;
              static bool dicho = false;
              if (!dicho) {
                dicho = true;
                std::printf("[captura] cuadros en memoria: %dx%d (paso %d), subidos por el visor\n", mw, mh, paso);
                std::fflush(stdout);
              }
            } else if (upload == VkWeave::MemoryUpload::Busy) {
              lastFrameCount = previousCapture;   // Try the newest compositor frame again once a staging slot is free.
            } else if (havePixels && !importWarned) {
              importWarned = true;
              std::fprintf(stderr, "[captura] el cuadro en memoria no se pudo subir: %s\n", err.c_str());
            }
          } else if (const auto upload = wv.sourceFromDma(gf, cf.dmaLease(), &err); upload == VkWeave::MemoryUpload::Busy) {
            lastFrameCount = previousCapture;
          } else if (upload != VkWeave::MemoryUpload::Queued) {
            cap.releaseDma(cf.sequence);
            if (!importWarned) {
              importWarned = true;
              std::fprintf(stderr,
                           "[captura] no se pudo importar el fotograma: %dx%d paso %d offset %d fourcc %c%c%c%c "
                           "modificador 0x%llx descriptor %d\n",
                           gf.w, gf.h, gf.stride, gf.offset,
                           char(gf.fourcc & 0xff), char((gf.fourcc >> 8) & 0xff), char((gf.fourcc >> 16) & 0xff),
                           char((gf.fourcc >> 24) & 0xff), (unsigned long long)gf.modifier, gf.fd);
              std::fprintf(stderr, "[captura] %s\n", err.c_str());
            }
            /* And we do NOT mark the source as new: there is no imported frame to weave. Presenting the last one that was,
               the screen filled with loose pieces. */
            /* (2.6.13) After 12 failures in a row the frames are asked for in ordinary memory, in 3D too: without a single
               imported frame the lens and the scaler are never switched on (Rig::enableOpticsAfterFrame) and the monitor stays
               in 2D. MEASURED on 5 Dec on Rodolfo's computer: switched on with only the CRT (DP-7, RTX 5080, boot_vga) and the
               Odyssey plugged in later (DP-4, RTX 4090), KWin composited on the 5080 and every frame failed with
               «vkAllocateMemory del DMA-BUF: sin memoria de dispositivo» on the 4090: Full 3D on, the screen flat. The same
               modifier imported fine the day before, with KWin on the 4090. Through memory each frame is copied by the CPU
               (slower), but it is 3D */
            /* Only when the compositor is on another card: a burst of failures on the same card (video memory full for a
               moment) keeps DMA-BUF, which comes back by itself. (2.6.20) The card is the one the compositor reports
               (linux-dmabuf main device; boot_vga only when it does not say), cached by compositorCard() */
            const bool twelfth = ++fallosImport == 12;
            const std::string compositorCard = twelfth && !memoriaPedida ? compositorcard::compositorCardPci() : std::string();
            /* (3.5.14) the viewer's own card when the screen's is not known (a virtual output, as in the private KWin bench,
               where every frame failed for the whole session) */
            const std::string viewerCard = pciMonitor.empty() ? dev.pci() : pciMonitor;
            if (twelfth && !memoriaPedida && !compositorCard.empty() && !viewerCard.empty() && compositorCard != viewerCard) {
              memoriaPedida = true;
              g_captureMemory = {"other-card", compositorCard, viewerCard};
              std::fprintf(stderr, "[captura] warning: capture falls back to memory (slower, about 37 instead of 164 fps "
                                   "measured): the compositor composites on the card at %s and this viewer is on %s, so its "
                                   "DMA-BUF frames cannot be imported here (%s). Turning the 3D monitor on before logging in, "
                                   "or KWIN_DRM_DEVICES with its card first, puts the compositor on its card\n",
                           compositorCard.c_str(), viewerCard.c_str(), err.c_str());
              std::fflush(stderr);
              cap.stop();
              cap.soloMemoria(true);
              lastFrameCount = 0;
              ultimoNuevo = 0.0;
              lastPoll = now;   /* the stream watchdog gives the new stream its time, as switchVideoCapture does */
              reintentos = 0;
              fallosImport = 0;
              importWarned = false;   /* so a failure of the memory path is said too */
              std::string e2;
              if (!askCapture(&e2)) std::fprintf(stderr, "[captura] in memory: %s\n", e2.c_str());
              continue;
            }
            if (fallosImport == 12 && !avisoMemoriaHecho) {
              avisoMemoriaHecho = true;
              std::fprintf(stderr, "[captura] %d fotogramas seguidos sin poder importarse: a la grafica le falta"
                                   " memoria de video. Cierra ventanas o pestanas con aceleracion y el 3D se "
                                   "reanuda solo\n", fallosImport);
              std::fflush(stderr);
            }
          } else {
            cap.releaseDma(cf.sequence);
            fallosImport = 0;
            newSource = true;
            pickupArrival = cf.processingStartedAt;
            const VkFormat format = VkDev::vkFormatFor(gf.fourcc);
            fgVideoReal(format == VK_FORMAT_UNDEFINED ? VK_FORMAT_B8G8R8A8_UNORM : format, acceptedCapture(cf));
          }
        }
      }
      /* (3.5.14) for a turn that sleeps (loop_wait.h): a window frame there and not taken (its upload slots busy, the beam's
         or the network's turn not come), the direct frames that nothing signals, and Movie Mode's next tick, attended even
         without a frame. (3.6.2) Neural Forge's or a Guesthouse VM's frame offered above stays offered */
      idleTurn.offered = idleTurn.offered || (!directOn && captureFrames > lastFrameCount && tocaPaso);
      idleTurn.unsignalled = idleTurn.unsignalled || directOn;
      if (g_paso.activo) idleTurn.by(g_paso.proximo);
#ifdef HAVE_WAYLAND_WM
      if (newSource) videoCaptureChanging = false;
      if (monitorVideo && newSource) {
        monitorFrameAt = now;
        ++monitorFramesUsed;
        if (monitorSampleAt < 0.0) {
          monitorSampleAt = now;
          monitorCountAtSample = cap.frameCount();
          monitorFramesUsed = 0;
          std::printf("[video capture] first monitor frame on %s (%dx%d)\n", captureOutput.c_str(), W, H);
          std::fflush(stdout);
        } else if (now - monitorSampleAt >= 3.0) {
          const uint64_t captured = cap.frameCount();
          const double seconds = now - monitorSampleAt;
          std::printf("[video capture] monitor alone without focus: %.1f arrived and %.1f used frames/s\n",
                      (captured - monitorCountAtSample) / seconds, monitorFramesUsed / seconds);
          std::fflush(stdout);
          monitorCountAtSample = captured;
          monitorSampleAt = now;
          monitorFramesUsed = 0;
        }
      }
#endif
      /* The browser usually leaves the video paused when we change the monitor's mode or when the window ends up covered by
         ours. As the flow keeps arriving, the viewer does not notice: we look at the MPRIS state and resume it, unless the
         user paused it with P. */
      /* v0.75: only in the session's first seconds (and on coming back from Tab), which is when the mode change leaves it
         stopped. Before, it was valid for the whole session: measured on 25 Nov, each pause Rodolfo made in the browser was
         undone after 1-3 s («se reanuda solo», up to six times). */
      if (!opts.desktop && media.playerFound() && now >= nextMediaCheck && ((now - t0 < 8.0 && !rig.panelSinGeometria) || now < reanudaHasta)) {
        /* (v0.86) On starting it is only resumed if the 3D changed the monitor's mode or scale, which is what made the
           browser stop the video. Since v0.76 nothing is changed, and this resuming pressed play on Rodolfo's pauses in the
           first 8 s of each session (MEASURED 25/11 18:08: Paused after 4 and after 6 s, resumed both times). */
        nextMediaCheck = now + 3.0;
        std::string mst, merr;
        if (media.status(&mst, &merr) && mst != "Playing" && !ui.mediaPausaManual && reanudados < 6) {
          ++reanudados;
          if (media.resumeIfNeeded(&merr)) {
            std::printf("[video] el navegador habia parado el video (%s): se reanuda solo\n", mst.c_str());
            ui.estadoVideo = " · video reanudado";
            ui.extraHasta = now + 8.0;
          } else {
            std::printf("[video] el video estaba parado (%s) y no se pudo reanudar: %s\n", mst.c_str(),
                        merr.c_str());
          }
          std::fflush(stdout);
        }
      }
      // KWin can stop delivering window frames while the game's depth layer still sees the game drawing.
      {
        static const bool kNudge = [] {
          const char *e = std::getenv("ODYSSEYVK_CAPTURE_NUDGE");
          return !(e && e[0] == '0');
        }();
        static uint64_t seqSeen = 0, framesAtNudge = 0;
        static double seqAt = -10.0, seqLook = 0.0, &stoppedAt = g_hazStopped, nudgeAt = 0.0, aloneFrom = -1.0;
        static int nudges = 0, nudgeAttempts = 0;
        /* (2.6.31) Rodolfo: «el generador de cuadros nativo al tomar foco perdía el rendimiento», «se alenta más al mover el
           cursor», «en cuanto dejo de mover el mouse, si sigo moviendo un poquito el control, vuelve la imagen». MEASURED on
           6 Dec 2026 with Raji under gamescope 3.17 (its launch options keep DISABLE_GAMESCOPE_WSI=1, so it presents through
           gamescope's Xwayland, with Neural Forge in it): while the mouse moves over the game, gamescope's window is not
           damaged ONCE in KWin (a KWin script counting `damaged`: 30 to 44 a second with the mouse still, 0 in 4 s with it
           moving), with the viewer over it and with no viewer at all, while Neural Forge goes on counting 31 to 36 presents
           of the game. A fresh window stream of another program gets 1 frame in 6 s then, against 28 a second. So these
           stops are not KWin's stream nor the viewer: there is no new picture to capture, and each nudge only brings the
           same one again (a frame «pulled» for every frame the game draws was tried: 33 copies a second of a still picture).
           gamescope's composite_force, cursor_composite and paint_cursor_plane change nothing of it, and a plain vkcube in
           gamescope does not do it, through Xwayland or through its layer. launch_decision.h already has Neural Forge
           through Xwayland as «2-3 new frames per second», which is this very stop seen through the nudges, 0.35 s apart */
        if (kNudge && now - seqLook >= 0.02) {
          seqLook = now;
          if (const uint64_t sequence = !ui.outsideOnly && sobreJuego(ui) ? gameDepthSeq() : 0; sequence != seqSeen) {
            seqSeen = sequence;
            seqAt = sequence != 0 ? now : -10.0;
          }
        }
        const bool gameDraws = kNudge && now - seqAt < 0.10;
        const bool live = !videoCaptureChanging && !monitorVideo && cap.streamCreated() && ultimoNuevo > 0.0;
        /* (3.5.6) while Neural Forge's frames are the source the window stands still on purpose, and a gap between its frames
           (the model's pace: 17 to 21 a second were reported for a game at 60) is not a stopped window stream */
        if (!live || forgeActs) stoppedAt = -1.0;
#ifdef HAVE_WAYLAND_WM
        if (forgeActs) gameCaptureRecovery = false;
#endif
        if (stoppedAt < 0.0) {
          if (gameDraws && live && !forgeActs && now - std::max(ultimoNuevo, lastArrival) > 0.12) {
            logCapturePath(false, now);
            stoppedAt = std::max(ultimoNuevo, lastArrival);
            nudgeAt = stoppedAt;
            nudges = nudgeAttempts = 0;
            aloneFrom = -1.0;
            std::printf("[captura] the image stopped with the game drawing (%s%s%s): the stream is nudged\n", cap.stateText().substr(0, 12).c_str(),
                        ui.robando ? ", the mouse is the pill's" : "", ui.hud.state().fg.puesta ? ", frame generation on" : ", frame generation off");
            /* (2.6.31) where that was measured to come from, said where it can be mended: at most every two minutes */
            static double toldXwayland = -1e9;
            if (g_gameThroughXwayland && now - toldXwayland > 120.0) {
              toldXwayland = now;
              /* (2.6.32) with Weft or Neural Forge the launch already leaves the game's own DISABLE_GAMESCOPE_WSI out
                 (launch_decision.h): what is left to say is opening it again; with MAKO's layer in it, Xwayland is the rule */
              std::printf("[captura] this game presents through gamescope's Xwayland (%s): its picture was measured to stop while the mouse moves "
                          "over it, and not through gamescope's WSI layer\n",
                          g_gameMakoIn ? "MAKO's layer is in it, and never goes with gamescope's WSI layer"
                                       : "with Weft or Neural Forge the next launch goes through the WSI layer");
              ui.extraInfo = g_gameMakoIn
                                 ? idioma::tr("El juego deja de mandar imagen al mover el ratón: presenta por el Xwayland de gamescope porque lleva la capa de MAKO. Con Weft, que genera en el visor, va por la capa de gamescope.")
                                 : idioma::tr("El juego deja de mandar imagen al mover el ratón: presenta por el Xwayland de gamescope. Con Weft o Neural Forge va por la capa de gamescope al abrirlo de nuevo.");
              ui.extraHasta = now + 12.0;
            }
            std::fflush(stdout);
          }
        }
        /* (v1.54) MEASURED in Raji's log of 30 Nov: up to 48 s without a frame that was not a nudge's (22 per second) with the game
           at 78, again and again; in Stray, whose gamescope composes each frame (FSR), less than a second in all. Raji's hands
           the game over as it is (same resolution, no filter). What is asked of it: to compose. Once per game; whether it
           helped, the log says */
        static pid_t composedFor = 0;
        static const bool kCompose = [] {
          const char *e = std::getenv("ODYSSEYVK_CAPTURE_COMPOSE");
          return !(e && e[0] == '0');
        }();
#ifdef HAVE_WAYLAND_WM
        if (live && stoppedAt >= 0.0 && gameDraws && now - stoppedAt >= 0.35 &&
            now >= nextGameMonitorRecovery && !opts.desktop && !opts.no3d) {
          // The monitor stream still has to pass the fullscreen, stacking and capture-exclusion checks.
          gameCaptureRecovery = true;
          nextGameMonitorRecovery = now + 5.0;
        }
        if (kCompose && !gameCaptureRecovery && stoppedAt >= 0.0 && gameDraws && now - stoppedAt > 0.6) {
          WindowInfo wg{};
          if (ui.opts && monitorVentanas(ui) && ui.wm.find(ui.opts->captureUuid, wg) && wg.pid != 0) {
            const pid_t game = ajenas::juegoDeLaVentana((pid_t)wg.pid);
            if (game > 0 && game != composedFor && game != (pid_t)wg.pid) {
              composedFor = game;
              std::printf("[captura] %s\n", composeInGamescope(game) ? "requesting Gamescope composition (composite_force)" : "could not request Gamescope composition");
              std::fflush(stdout);
            }
          }
        }
#endif
        if (stoppedAt >= 0.0) {
          // Give PipeWire time to resume instead of toggling it dozens of times per second.
          const double retryDelay = nudgeAttempts < 2 ? 0.10 : 0.35;
          if (gameDraws && now - std::max(ultimoNuevo, lastArrival) > 0.034 && now - nudgeAt >= retryDelay) {
            ++nudgeAttempts;
            nudgeAt = now;
            aloneFrom = -1.0;
            if (cap.nudge()) nudges++;
            framesAtNudge = cap.frameCount();
          } else if (newSource && cap.frameCount() > framesAtNudge + 1) {   /* more than the nudge's own: it is coming by itself */
            if (aloneFrom < 0.0) aloneFrom = now;
          }
          if ((aloneFrom >= 0.0 && now - aloneFrom > 0.5) || !gameDraws) {
            std::printf("[captura] the image %s after %.1f s (%d nudges)%s\n", gameDraws ? "is back by itself" : "stopped along with the game", now - stoppedAt, nudges,
                        composedFor > 0 ? " · gamescope composing" : "");
            std::fflush(stdout);
            stoppedAt = -1.0;
          }
        }
      }
      if (now - lastPoll > 1.0) {
        lastPoll = now;
        if (!cap.streamCreated()) {
          std::fprintf(stderr, "[captura] %s\n", cap.describe().c_str());
          /* without a flow and without the video's window there is nothing to wait for: we leave ourselves, which is how
             the panel is given back to 2D and the lens is turned off. Without this the session stayed alive showing the
             last frame, with the pill behind the active window. */
          bool viva = true;
          if (!opts.desktop) estadoVentana(opts.captureUuid, &viva);
          if (!viva) {
            std::printf("[captura] la ventana del video cerro sin dejar flujo: se cierra la sesion"
                        " y se devuelve el panel a 2D\n");
            std::fflush(stdout);
            if (opts.desktopReturn && !opts.desktop) ui.exitVideo = true;
            else ui.quit = true;
          }
        } else if (directOn || forgeActs) {
          /* (3.2.38) the frames come straight from the game: the window's stream stands still on purpose and is not asked for
             again (before, one stall of the game left it being torn down and asked for every second). (3.5.6) The same while
             Neural Forge's finished frames are the source: its sink leaves the window still, and a hitch of the game, a new
             generation of its pool or its reconnection (up to 5 s) leaves more than 2 s without a frame */
        } else if (!opts.desktop && !guestOn && ultimoNuevo > 0 && now - ultimoNuevo > 2 &&
                   !browserWindow.pausedWindow.empty() &&
                   browserWindow.keepStream(opts.captureUuid, monotonicSeconds(), lastFrameCount > 0,
                                            seguroNoJuego(ui), cap.stateText())) {
          // No damage while paused is normal. Keep processing input and
          // overlays, and preserve the usual retry for a lost stream or resume.
        } else if ((lastFrameCount == 0 && now - t0 > 5.0 && reintentos < 12) ||
                   (ultimoNuevo > 0.0 && now - ultimoNuevo > 2.0 && !ui.robando &&
                    /* (2.0) a desktop in which nothing moves sends nothing: only if the stream itself was cut */
                    !(opts.desktop && cap.stateText().rfind("streaming", 0) == 0))) {
          /* (v1.18) not with the cursor taken away from the game: one that is minimised on losing the focus stops painting,
             and asking for the flow every 3 s does not bring it (MEASURED on 28 Nov: «ventana capturada: steam_app_1091500
             · minimizada», attempt after attempt). The last frame stays until the cursor goes back to the game */
          /* two cases: the node was created but nothing arrives (the portal takes its time or the panel's mode change
             invalidates the session), or the flow stopped in the middle of the session. In both the flow has to be asked
             for again, and it has to be said where the cut came from. */
          const bool cortado = ultimoNuevo > 0.0;
          if (cortado && avisosCorte < 4) {
            ++avisosCorte;
            ++avisosFlujo;
            const std::string flujo = cap.stateText();
            std::printf("[captura] %d s sin fotogramas nuevos del compositor (flujo: %s)\n",
                        (int)(now - ultimoNuevo), flujo.c_str());
            bool viva = true;
            WindowMonitor *there = nullptr;
#ifdef HAVE_WAYLAND_WM
            /* only if it already knows that window, whole: not finding it closes the session, and that is asked for with care */
            if (WindowInfo known; monitorVentanas(ui) && ui.wm.find(opts.captureUuid, known) && !known.appId.empty()) there = &ui.wm;
#endif
            const std::string est = opts.desktop ? std::string() : estadoVentana(opts.captureUuid, &viva, there);
            if (!est.empty()) std::printf("[captura] ventana capturada: %s\n", est.c_str());
            /* the browser's advice only applies if our flow is still alive: if the state is not "streaming" the broken one
              is ours (the new flow never connected), and sending people to about:config was noise. Measured on 23 Nov: with
              the counter stuck, `ctl capture-rate --uuid <video> --seconds 8` still gave 65.6 fps. */
            if (pareceNavegador(est) && avisosFlujo == 1 && flujo.rfind("streaming", 0) == 0) {
              std::printf("[captura] The browser stopped drawing after the viewer covered it completely.\n"
                          "            Check the compositor stream with spatialhub ctl capture-rate --uuid ID --seconds 5.\n"
                          "            If that reports frames, the viewer's capture is the one that failed to start.\n"
                          "            Firefox or Zen: set gfx.vsync.compositor.unobserve-count to 0 in about:config and restart.\n"
                          "            Chrome or Chromium: launch with --disable-gpu-vsync.\n"
                          "            mpv, VLC and similar players need no changes.\n");
            }
            if (!viva) {
              std::printf("[captura] la ventana del video cerro: se cierra la sesion y se devuelve el panel a 2D\n");
              std::fflush(stdout);
              if (opts.desktopReturn && !opts.desktop) ui.exitVideo = true;
              else ui.quit = true;
            }
            std::fflush(stdout);
          }
          if (!ui.quit && !ui.exitVideo) {
            ++reintentos;
            /* the browser may take a while to paint again: we do not give up after four attempts, but we do not print each
               one either */
            if (reintentos <= 3 || reintentos % 5 == 0)
              std::printf("[captura] %s, pidiendo el flujo otra vez (intento %d)\n",
                          cortado ? "el flujo se corto" : "el flujo no arranca", reintentos);
            std::fflush(stdout);
            const auto started = traceFrames ? frame_trace::Clock::now() : frame_trace::Time{};
            cap.stop();
            if (traceFrames) frameTrace.begin(frame_trace::Source, "source-retry", started);
            lastFrameCount = 0;
            ultimoNuevo = 0.0;
            std::string e2;
            if (!askCapture(&e2)) std::fprintf(stderr, "[captura] reintentar: %s\n", e2.c_str());
          }
        }
      }
      if (now - ultimoAviso > 5.0 && lastFrameCount > 0) {
        ultimoAviso = now;
        CapturedFrame cf;
        cap.lastFrame(cf);
        std::printf("[captura] %llu fotogramas del compositor, ultimo %dx%d %s\n",
                    (unsigned long long)lastFrameCount, cf.w, cf.h, cf.dmabuf ? "en DMA-BUF" : "en memoria");
      }
#endif
    }
    /* If the compositor sent no new frame and nothing changed here, presenting the same again only consumes GPU: with a
       4K60 video in the browser that extra GPU was precisely what was missing for the flow not to choke. Without --always
       we present at 30 per second as a ceiling when the frame does not change (the panel already shows the same). */
    bool algoNuevo = newSource || ui.inputChanged;
    bool depthObservationBlocked = false;
#ifdef HAVE_CAPTURE
    [[maybe_unused]] bool desktopPreviewOn3D = false;
    if (opts.desktop) {   /* (2.0) Full 3D mode: where its windows are now */
      if (returnAt >= 0.0 && newSource) desktopImageReady = wv.fuenteAncho() == W && wv.fuenteAlto() == H;
      const bool desktopLocked = deskLock->blocksPlayback();
      depthObservationBlocked = desktopLocked;
      const bool desktopCovered = desktopLocked || desk.backgroundPaused();
      const bool unlocked = deskMediaLocked && !desktopLocked;
      if (desktopLocked != deskMediaLocked) {
        deskMediaLocked = desktopLocked;
        if (desktopLocked) {
          hideDesktopMedia();
          desk.saver({}, deskSaver.many, deskSaver.speed, true);
          wv.setScene(0, 0.0f, false);
        }
        desk.choose(deskOptions, desktopLocked ? desk3d::kPlain : deskBackdrop);
        algoNuevo = true;
      }
      /* our own window, where the screen starts: what is woven is only where it is clicked if it is there */
      static double placedAt = -10.0;
      static int placeTries = 0;
      static std::array<int, 8> lastGeometry{};
      int toX = 0, toY = 0, toW = 0, toH = 0, seen[4] = {0, 0, 0, 0};
      const bool misplaced = desk.misplaced(toX, toY, toW, toH, seen);
      desktopPreviewOn3D = deskScreen.is3D && !misplaced && !desk.screenGone();
      if (!misplaced) {
        placeTries = 0;
      } else if (overDesktop) {
        const std::array<int, 8> geometry{toX, toY, toW, toH, seen[0], seen[1], seen[2], seen[3]};
        if (geometry != lastGeometry) {
          lastGeometry = geometry;
          placeTries = 0;
        }
      }
      if (misplaced && overDesktop && toW > 0 && toH > 0 && now - placedAt > 2.0) {
        placedAt = now;
        /* (2.4.1) and its size, when KWin cut it (see lookAfterOwn) */
        if (seen[2] > 0 && seen[3] > 0 && (seen[2] != toW || seen[3] != toH)) {
          glfwSetWindowSizeLimits(win, toW, toH, toW, toH);   /* GLFW may have left the cut size as its limits */
          glfwSetWindowSize(win, toW, toH);
        }
        if (placeTries == 0) {
          if (placeAgain(&ui.region, toX, toY)) {
            ++placeTries;
            std::printf("[full3d] our window was at %d,%d %dx%d: back to %d,%d %dx%d\n", seen[0], seen[1], seen[2], seen[3], toX, toY, toW, toH);
          }
        } else if (returnAt < 0.0 && placeTries < 4 && seen[2] > 0 && seen[3] > 0) {
          ++placeTries;
          /* (2.4.1) Plasma's place, said again, did not move it: MEASURED in a separate KWin, it is heard when the window is shown and not
             after it (at another screen it stayed there, «back to 0,0» every 2 s). So it is hidden and shown again, and it comes back where
             the place says, with its size; a blink, once. Up to three times, and then it is left as it is */
          glfwHideWindow(win);
          glfwShowWindow(win);
          std::printf("[full3d] our window stayed at %d,%d %dx%d: shown again at %d,%d %dx%d\n", seen[0], seen[1], seen[2], seen[3], toX, toY, toW, toH);
        }
        std::fflush(stdout);
      }
      static std::vector<uint8_t> deskMap;
      std::array<float, 4> gazeBounds{};
      int dw = 0, dh = 0;
      std::string e2;
      static double desktopSourceAt = now;
      if (newSource) desktopSourceAt = now;
      // Let a moving wallpaper advance with the new window map. A covered or finished video may stop sending frames.
      const bool mapWaitsOver = (returnAt < 0.0 || desktopImageReady) && now - desktopSourceAt >= 0.05;
      const bool updateDesktopMap = deskBackdrop != desk3d::kMoving || newSource || mapWaitsOver;
      /* (3.5.14) for a turn that sleeps: whether a map painted meanwhile is taken at once (sleepIdle), or else when the moving
         wallpaper stops holding it for the next source frame */
      deskMapTakes = deskBackdrop != desk3d::kMoving || mapWaitsOver;
      double mapLate = 0.0;
      if (updateDesktopMap && desk.take(deskMap, dw, dh, gazeBounds, &mapLate)) {
        deskMapPickup.add(mapLate);
        // Desktop geometry and SBS compositing use the exact-map shader even without a neural model.
        wv.setCantosFinos(true);
        wv.setExactDepth(5.0f);
        if (wv.setDepthMapRG(deskMap.data(), dw, dh, &e2)) {
          depthObservers.submit(SHP_DEPTH_DESKTOP, deskMap, dw, dh, desktopLocked);
          desktopMapReady = algoNuevo = true;
          wv.setGazeFront(gazeBounds);
        } else {
          wv.setGazeFront({});
          std::fprintf(stderr, "[full3d] the map could not be uploaded: %s\n", e2.c_str());
        }
      }
      if (!deskMapTakes && (returnAt < 0.0 || desktopImageReady) && desk.fresh()) idleTurn.by(desktopSourceAt + 0.05);
      // Discard stale reveal strips at once. Stage new strips on the same cadence as the window map.
      auto reveal = misplaced ? nullptr : desk.reveal();
      const bool rearReady = bool(reveal);
      if ((updateDesktopMap || !reveal) && wv.setDesktopReveal(std::move(reveal))) algoNuevo = true;
      std::array<float, 8> dragRects{};
      auto coverage = misplaced ? nullptr : desk.seeThrough(dragRects);
      const bool maskReady = bool(coverage);
      if (wv.setDesktopSeeThrough(std::move(coverage), dragRects) || wv.seeThroughBusy()) algoNuevo = true;
      /* its videos: the small copy of the screen to find them and, in between, the part of the one whose depth is due */
      static std::vector<uint8_t> deskSmall;
      static desk3d::Session::Part part;
      static bool partAsked = false;
      static double lookedAt = 0.0;
      // Drain an already submitted region (desk.due reserves its worker), then
      // skip all desktop readbacks and face scans while a game owns the outputs.
      if (!desktopCovered && lastFrameCount > 0 && !wv.converterReady() && !wv.prepareConverter(518, &e2)) std::fprintf(stderr, "[full3d] the small copy: %s\n", e2.c_str());
      if (!desktopLocked && wv.converterReady()) {
        if (wv.tomarChico(deskSmall)) {
          if (partAsked) {
            desk.give(part, deskSmall, wv.converterSize());
          } else if (!desktopCovered) {
            desk.look(deskSmall, wv.converterSize());
            if (facewatch::due(now, neuralStage.wantsFaces(neuralviewer::Desktop), false, {})) {
              const double aspect = wv.fuenteAncho() / double(std::max(1, wv.fuenteAlto()));
              facewatch::offer(deskSmall.data(), wv.converterSize(), wv.converterSize(), aspect, neuralviewer::Desktop, {}, now);
            }
          }
          partAsked = false;
        }
        if (!desktopCovered && !wv.chicoPendiente() && newSource) {
          if (now - lookedAt >= 1.0 / 15.0) lookedAt = now, wv.pedirChico(&e2);
          else if (desk.due(part)) partAsked = wv.pedirChico(&e2, part.at);
        }
      }
      /* its wallpaper's video of two images, and its screen saver: they come and go little by little, at sixty per second while some of it is seen */
      if (!desktopLocked) {
        static int shown = 0;         /* 0 nothing, 9 that video, 13 the screen saver */
        static std::string shownId;   /* and which one: its drawing, its file and what is behind */
        static float amount = 0.0f;
        static double steppedAt = now, drawnAt = 0.0, lookedAt = 0.0, sceneTime = 0.0;
        static std::filesystem::file_time_type saverStamp;
        static std::string picture;   /* the system's wallpaper, when it goes behind */
        static screensavers::Media backdrop;   /* (2.6.27) or the wallpaper's video, as it was when the scene came out */
        static double shownAt = 0.0;           /* and when it did */
        static std::string requestedWallFile;
        static bool requestedWallLoop = true;
        static bool shownUsesWallpaper = false, wallFrameReady = false;
        static bool wasCovered = false;
        static meshes::File deskSolids;
        std::string e3;
        deskIdle.step(0);
        if (!desktopCovered && (unlocked || wasCovered || now - lookedAt > 0.4)) {   /* they are chosen in the panel's tab: the files say it */
          lookedAt = now;
          auto at = [](const std::string &f) {
            struct stat s;
            return ::stat(f.c_str(), &s) == 0 ? s.st_mtime : 0;
          };
          const auto conf = ajuste::leerServeConf();
          const bool fondos = !conf.count("fondos") || conf.at("fondos") != "no";
          desk.performance(conf.count("exp_sin_red") && desk3d::performanceDepth(conf.at("exp_sin_red")));   /* (2.6.17) as it changes */
          const bool displayChanged = deskWallpaperDisplays->update(deskWallpaperKeys);
          if (displayChanged && shownUsesWallpaper) {
            // Stop presenting frames selected using the old inventory.
            shown = 0;
            amount = 0.0f;
            shownId.clear();
            picture.clear();
            backdrop = screensavers::Media{};
            requestedWallFile.clear();
            shownUsesWallpaper = wallFrameReady = false;
            wallVideo.close();
            algoNuevo = true;
          }
          std::error_code stampError;
          const auto stamp = std::filesystem::last_write_time(screensavers::keptFile(), stampError);
          if (stamp != saverStamp || displayChanged || fondos != deskFondos || now - t0 < 5.0) {
            saverStamp = stamp;
            deskSaver = screensavers::of(deskWallpaperKeys.exact);
            if (!fondos) deskSaver.on = false;
          }
          deskFondos = fondos;
          if (const int backdrop = wallpaperNow(); backdrop != deskBackdrop) {
            deskBackdrop = backdrop;
            desk.choose(deskOptions, deskBackdrop);
          }
          const char *secs = std::getenv("ODYSSEYVK_SAVER_SECONDS");   /* tests */
          const int wait = secs ? std::max(1, std::atoi(secs)) * 1000 : deskSaver.after * 60000;
          deskIdle.watch(deskSaver.on ? std::vector<int>{wait} : std::vector<int>{});
          /* asked for in the panel (saver.cpp), or nobody uses the computer */
          const std::string ask = rutaEstadoOdyssey("screensaver-show");
          std::ifstream f(ask);
          std::string who;
          std::getline(f, who);
          const bool asked = who == opts.output && ::time(nullptr) - at(ask) < 2;
          saverRequested = asked || (deskSaver.on && deskIdle.idle(wait));
        }
        /* (2.6.27) what it plays of the wallpaper, or has of it behind a scene: its video, when the wallpaper is one (saver_media.h) */
        const screensavers::Media media = screensavers::mediaOf(deskSaver, deskWallpaper);
        const std::string own = saverRequested ? media.own : std::string();
        /* (1.98) with the solids, «Tus ventanas» are their pictures, which get out of the way and come back (dodge.h); (2.2) or they go
           around your windows, which stay. (2.8.0) Decided as the 2D driver does (saver_scene.h) */
        const saverscene::Plan plan = saverscene::plan(deskSaver);
        const bool isScene = plan.isScene, around = plan.around, dodging = plan.dodging;
        const int behind = plan.behind;
        static std::vector<dodge::Card> cards;
        static std::vector<ScenePass::Card> drawn;
        static double backAt = 0.0;   /* the screen saver goes: when they began to go back */
        const bool showSaver = saverRequested && (!desktopCovered || shown == 13) && (isScene || !own.empty());
        const int wanted = showSaver ? 13 : !deskVideo.empty() ? 9 : 0;
        const std::string wantedId = wanted == 13 ? deskSaver.mode + "\t" + own + "\t" + std::to_string(behind) + (around ? "\taround" : "") + "\t" + media.backdrop +
                                                    (media.backdrop.empty() ? "" : media.stereo ? "\ttwo" : media.loop ? "\tloop" : "\tonce") : std::string();
        const double dt = std::min(0.1, now - steppedAt);
        float step = (float)dt / (shown == 13 && wanted != 13 ? 0.25f : 0.6f);
        if (!desktopCovered && shown == 13 && (wanted != 13 || shownId != wantedId) && !cards.empty()) {   /* first the windows, back where they were */
          if (backAt == 0.0) backAt = now;
          if (!dodge::home(cards, 2.0) && now - backAt < 0.9) step = 0.0f;
        } else {
          backAt = 0.0;
        }
        if (!desktopCovered && shown == 13) sceneTime = std::fmod(sceneTime + dt * deskSaver.speed / 100.0, 3600.0);
        steppedAt = now;
        if (shown != wanted || shownId != wantedId) {
          amount -= step;
          if (amount <= 0.0f) {
            amount = 0.0f, shown = wanted, shownId = wantedId, picture.clear();
            shownAt = now;
            shownUsesWallpaper = shown == 9 || (shown == 13 && (deskSaver.mode == screensavers::kWallpaper || (isScene && behind == screensavers::kSystem)));
            const std::string id = isScene ? deskSaver.mode : screensavers::kX;
            std::vector<uint32_t> words;
            deskSolids = meshes::File{};
            const bool solid = shown == 13 && screensavers::isSolid(screensavers::folkOf(id));
            if (solid && !meshes::read(screensavers::solids(id), deskSolids)) shown = 0, std::fprintf(stderr, "[full3d] the screen saver: %s is not downloaded\n", id.c_str());
            if (shown == 13 && (!screensavers::drawing(id, words, &e3) || !wv.setSaver(words, &e3, solid ? &deskSolids : nullptr))) std::fprintf(stderr, "[full3d] the screen saver: %s\n", e3.c_str());
            /* (2.6.27) behind a scene, the wallpaper: its video if it is one (it was the picture Plasma had before that video), or the system's picture */
            backdrop = shown == 13 && isScene && behind == screensavers::kSystem ? media : screensavers::Media{};
            if (shown == 13 && isScene && behind == screensavers::kSystem)
              picture = !backdrop.backdrop.empty() ? backdrop.backdrop : wallpaper::systemPicture(opts.output, deskWallpaperKeys);
            if (!backdrop.backdrop.empty()) std::printf("[full3d] the screen saver has the wallpaper's video behind it\n"), std::fflush(stdout);
            cards.clear(), drawn.clear();
            std::vector<ScenePass::Picture> pics;
            std::vector<WindowShot> shots;
            if (shown == 13 && dodging) {   /* a picture of each window of this screen, where it is now */
              SaverWindows look;
              std::vector<SaverWindows::Box> boxes;
              if (look.start(opts.output, &e3))
                for (int i = 0; i < 40 && boxes.empty(); i++) ::usleep(25000), boxes = look.boxes();
              const std::vector<std::string> ids = saverscene::windowIds(boxes);
              shots = takeShots(ids, 1.5);
              saverscene::cardsOf(boxes, shots, W, H, cards, drawn, pics);
              std::printf("[full3d] %zu of %zu windows, out of the way\n", pics.size(), ids.size());
            }
            if (!pics.empty() && !wv.setSaverCards(pics, &e3)) std::fprintf(stderr, "[full3d] the windows' pictures: %s\n", e3.c_str()), cards.clear(), drawn.clear();
          }
        } else if (shown) {
          /* (2.6.27) with the wallpaper's video behind it, the scene comes in with the video's first image: before it, its figures would be
             drawn over its own ground and at other depths. Without one after two seconds (a file that is gone), it comes in as it is */
          const bool waiting = shown == 13 && own.empty() && !backdrop.backdrop.empty() && !wallFrameReady && now - shownAt < 2.0;
          if (!waiting) amount = std::min(1.0f, amount + step);
        }
        desk.saver(shown == 13 && isScene ? deskSaver.mode : std::string(),
                   deskSaver.many, deskSaver.speed, behind != screensavers::kWindows);
        const int visibleScene = desktopCovered ? 0 : shown;
        /* (2.6.27) the wallpaper's video behind the scene, and whether it has its relief there: one image has, two go as the left one, flat */
        const bool behindVideo = shown == 13 && own.empty() && !backdrop.backdrop.empty();
        const bool behindRelief = behindVideo && backdrop.relief();
        if (saverVisible != (visibleScene == 13)) {
          // Silence the outgoing source before transferring this output's audio.
          wallVideo.audio(false, 0);
          setSaverVisible(visibleScene == 13);
        }
        {   /* the video, or the picture, that is drawn here */
          static std::vector<uint8_t> px;
          int vw = 0, vh = 0;
          const std::string file = shown == 13 ? (!own.empty() ? own : picture) : shown == 9 ? deskVideo : std::string();
          const bool loop = shown == 9 ? deskLoop : behindVideo ? backdrop.loop : deskSaver.loop || !screensavers::isVideo(deskSaver);
          const bool paused = desktopCovered || (shown == 9 && desk.wallpaperSeen() < 0.002);
          const bool sound = !paused && (visibleScene == 13 ? !own.empty() && deskSaver.sound :
                                         visibleScene == 9 && deskWallpaper.sound);
          // A replacement file always starts silent; it receives its gain below.
          if ((file.empty() || !desktopCovered) && (file != requestedWallFile || (!file.empty() && loop != requestedWallLoop))) {
            wallVideo.audio(false, 0);
            requestedWallFile = file;
            requestedWallLoop = loop;
            wallFrameReady = false;
            if (file.empty()) wallVideo.close();
            else if (!wallVideo.open(file, loop, &e3))
              std::fprintf(stderr, "[full3d] its video: %s\n", e3.c_str());
          }
          if (!desktopCovered && shown == 13 && screensavers::folkOf(deskSaver.mode) == 5) {   /* what there is in each cell of the pipes */
            static pipes::Field tubes;
            if (around) {
              std::vector<pipes::Hole> holes;
              for (const desk3d::Session::Seen &x : desk.windows()) holes.push_back({x.x, x.y, x.w, x.h, x.near});
              tubes.around(holes, (float)H / (float)std::max(1, W), true);
            }
            saverscene::stepPipes(tubes, dt, deskSaver.many, deskSaver.speed);
            tubes.picture(px);
            if (wv.setWall(px.data(), pipes::kW, pipes::kH * pipes::kPlanes, &e3)) algoNuevo = true;
          }
          wallVideo.pause(paused);
          const bool wallFrame = !desktopCovered && wallVideo.take(px, vw, vh);
          if (wallFrame && behindVideo && backdrop.stereo) screensavers::leftImage(px, vw, vh);   /* one image fills the screen behind the scene */
          if (wallFrame && wv.setWall(px.data(), vw, vh, &e3)) wallFrameReady = algoNuevo = true;
          /* (2.6.17) a mono video screen saver, with its depth from the desktop's network (performance mode: from the image). (2.6.27) And the
             wallpaper's mono video behind a scene: the same map, drawn in the wallpaper's band of depth (screensavers/head.glsl) */
          static std::vector<uint8_t> saverDepth;
          int saverDepthSide = 0;
          const bool monoSaver = !desktopCovered && shown == 13 && ((!own.empty() && media.relief()) || behindRelief);
          if (desk.saverVideo(monoSaver, wallFrame ? px.data() : nullptr, vw, vh, saverDepth, saverDepthSide))
            wv.setSaverDepth(saverDepth.empty() ? nullptr : saverDepth.data(), saverDepthSide, &e3), algoNuevo = true;
          wallVideo.audio(sound && wallFrameReady, visibleScene == 13 ? deskSaver.volume : deskWallpaper.volume);
        }
        if (!desktopCovered && shown == 13 && screensavers::isSolid(screensavers::folkOf(deskSaver.mode)) && !deskSolids.parts.empty()) {
          static solids::AnyFlight flight;   /* (2.2) the toasters, or other solids (solids.h) */
          flight.use(deskSaver.mode);
          flight.step((float)dt * (float)deskSaver.speed / 100.0f, (float)deskSaver.many / 100.0f);
          if (around) {
            std::vector<solids::Hole> holes;
            for (const desk3d::Session::Seen &x : desk.windows()) holes.push_back({x.x * (float)W, x.y * (float)W, x.w * (float)W, x.h * (float)W, x.near});
            flight.around(holes, (float)W, (float)H, (float)dt * (float)deskSaver.speed / 100.0f);
          }
          wv.setSolids(flight.draws(deskSolids));
          if (!cards.empty()) {   /* the windows: out of the way of what comes; back when it ends */
            const bool going = !(wanted == 13 && shownId == wantedId);
            saverscene::moveCards(cards, drawn, going ? std::vector<dodge::Threat>() : flight.threats(45.0f, 1.2f, (float)W, (float)H), W, H, dt, now, going);
            wv.setCards(drawn);
          }
        }
        if (!desktopCovered && shown == 13) {
          SceneBlock &b = wv.saverBlock();
          const bool two = screensavers::isVideo(deskSaver) && media.stereo;
          b.res[3] = (float)sceneTime;
          b.how[0] = isScene ? (float)deskSaver.many / 100.0f : two ? 2.0f : 1.0f;
          b.how[2] = 1.0f;
          b.mode[1] = behind == screensavers::kWindows ? 0.0f : behind == screensavers::kSystem && !picture.empty() && wallFrameReady ? (behindRelief ? 2.25f : 2.0f) :
                      behind == screensavers::kBlack ? 3.0f : 1.0f;
          saverscene::putFolk(b, desk.folk());
          /* (3.0.52) with «Tus ventanas» behind, where they are, so that the solids stay behind them (mesh.frag): the ones on top, then an
             empty one */
          std::fill(std::begin(b.box), std::end(b.box), 0.0f), std::fill(std::begin(b.near), std::end(b.near), 0.0f);
          if (behind == screensavers::kWindows) {
            const std::vector<desk3d::Session::Seen> ws = desk.windows();
            const size_t from = ws.size() > 31 ? ws.size() - 31 : 0;
            for (size_t k = from; k < ws.size(); k++) {
              float *q = &b.box[(k - from) * 4];
              q[0] = ws[k].x, q[1] = ws[k].y, q[2] = ws[k].w, q[3] = ws[k].h;
              b.near[k - from] = ws[k].near;
            }
          }
        }
        const bool needsWallpaperFrame = shown == 9 || (shown == 13 && deskSaver.mode == screensavers::kWallpaper);
        const bool ordinaryVideoWallpaper = visibleScene == 0 && deskBackdrop == desk3d::kMoving && !deskWallpaper.file.empty();
        wv.setScene(visibleScene, !desktopCovered && (!needsWallpaperFrame || wallFrameReady) ? amount : 0.0f, ordinaryVideoWallpaper);
        if (desktopCovered != wasCovered) wasCovered = desktopCovered, algoNuevo = true;
        if (visibleScene && now - drawnAt >= 1.0 / 60.0) drawnAt = now, algoNuevo = true;
        /* (3.5.14) for a turn that sleeps: the scene's next picture, and the wallpaper's video, whose frames nothing signals */
        if (visibleScene) idleTurn.by(drawnAt + 1.0 / 60.0);
        if (wallVideo.playing()) idleTurn.unsignalled = true;
      }
      if (desk.screenGone() && !ui.quit) {
        std::printf("[full3d] the screen is no longer there: out\n");
        std::fflush(stdout);
        ui.quit = true;
      }
      static double deskTold = 0.0;
      if (now - deskTold > 20.0) {
        if (deskTold > 0.0)
          std::printf("[full3d] %s, desktop mask %s, rear strips %s, output %s\n", desk.told().c_str(),
                      maskReady ? "ready" : "off", rearReady ? "ready" : "off", misplaced ? "misplaced" : "aligned"),
          std::fflush(stdout);
        deskTold = now;
      }
    }
#endif
    /* (v1.18) the videos' frame generation: the setting (every 2 s) and the frame due now (the test source is valid for the
       workshop) */
    if (kind == SourceKind::Capture || kind == SourceKind::Test) {
#if defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
      // Window metadata can arrive after the upscaling check.
      refreshVideoProfile(now);
#endif
      if (g_fgVideoMirarYa) g_fgVideoMirarYa = false, fgVideoMirado = -10.0;
      if (now - fgVideoMirado >= 2.0) {
        fgVideoMirado = now;
        auto sc = ajuste::leerServeConf();
        if (ui.youtube) videoprofile::applyYoutube(sc);
        /* `fg_video_activo = si` (the «Activar en vídeos» switch of the FG tab) and `fg_video` = the multiplier, 2 to 4 (2
           if it is not there); without the switch, an `fg_video` of 2 to 4 also turns it on (the earlier way) */
        const auto it = sc.find("fg_video");
        const auto ia = sc.find("fg_video_activo");
        if (!std::getenv("ODYSSEYVK_FPS_VIDEO")) {   /* (v1.18) the videos' basic monitor, with its own switch */
          const auto iv = sc.find("fps_video");
          g_fpsVideo = iv != sc.end() && iv->second == "si";
        }
        const auto eg = sc.find("borde_fg_juegos");
        g_edgeInGames = eg == sc.end() || eg->second != "no";
        /* (1.98) `mando = no`: the controller does not open the hub; `mando_confirmar = derecha`: B confirms and A goes back
           (the Nintendo way). ODYSSEYVK_MANDO=0 (tests) leaves it off */
        static const char *padEnv = entornoOdyssey("ODYSSEYVK_MANDO");
        const auto pm = sc.find("mando"), pe = sc.find("mando_confirmar");
        ui.padOn = !(padEnv && padEnv[0] == '0') && (pm == sc.end() || pm->second != "no");
        ui.padEast = pe != sc.end() && pe->second == "derecha";
        const auto guide = sc.find("guia_a_steam");
        ui.steamGuide = guide != sc.end() && guide->second == "si";
        if (ui.pads) ui.pads->confirmEast(ui.padEast);
        const int m0 = it == sc.end() ? 0 : std::atoi(it->second.c_str());
        /* (2.7.5) up to x6 for Weft; FgVideo::preparar keeps MAKO FG's host at x4 */
        const int m = m0 >= 2 && m0 <= fgpacing::kWeftMost ? m0 : 2;
        const bool activa = ia != sc.end() ? ia->second == "si" : (m0 >= 2 && m0 <= fgpacing::kWeftMost);
        {   /* (v1.18) what the menu shows over a video */
          Hud::State::Fg &fgV = ui.hud.state().fg;
          const bool shownOn = activa && !fgmenu::missingVideoHost(sc);
          if (fgV.videoPuesta != shownOn || fgV.videoMult != m) fgV.videoPuesta = shownOn, fgV.videoMult = m, ui.inputChanged = true;
        }
        /* (v1.18) with «Movie Mode» no frame is generated: the video, at its 24, like the film */
        /* (v1.18) with ShaderBeam on in the videos the generation goes on (Rodolfo: «si funciona la generacion en el video
           con shaderbeam que siga ahi, pero solo si funciona»): what is needed is that the generated frame, like the real
           one, only changes when a CRT refresh begins (below, where the view is chosen) */
        /* (2.6.17) the engine: over a video, `fg_video_modelo` (mako | weft) and `fg_video_presentacion` (fifo | mailbox) of
           serve.conf; over a game, Weft if it is that game's model and is on there (weft_profile.h). What comes of it is
           fgpacing::route's (fg_pacing.h), which asks nothing about where the depth comes from: Weft generates the same with the
           network, with the game's depth and in performance mode */
        {   /* (3.1.4) */
          const auto wg = sc.find("weft_motion_guard");
          const bool guard = wg == sc.end() || (wg->second != "no" && wg->second != "0");
          if (guard != weftMotionGuard) std::printf("[weft] adaptive mode, fewer generated frames in fast motion: %s\n", guard ? "on" : "off"), std::fflush(stdout);
          weftMotionGuard = guard;
        }
        const auto vm = sc.find("fg_video_modelo"), vp = sc.find("fg_video_presentacion");
        const auto vo = sc.find("fg_video_objetivo");
        fgpacing::RouteInput asked;
        /* (3.0.12) «Automático» (or nothing said) is Weft; MAKO FG's host only when chosen. How it presents and what its output
           keeps to are the videos' default of this monitor (fg_defaults.h), or serve.conf's of before 3.0.12 */
        asked.video.on = activa, asked.video.multiplier = m, asked.video.weft = vm == sc.end() || vm->second != "mako";
        asked.video.mailbox = vp != sc.end() && vp->second == "mailbox", asked.video.justInTime = vp == sc.end() || vp->second == "justo";
        asked.video.presentByDefault = vp == sc.end();   /* (3.0.12) nothing said: just in time, the first time's (fg_defaults.h) */
        asked.video.target = vo == sc.end() ? 0 : vo->second == "refresco" ? 1 : vo->second == "mitad" ? 2 : vo->second == "adaptativo" ? 3 : 0;
        const auto vd = fgdefaults::of(true, g_screenKey);
        asked.video.adaptiveFps = vd.adaptiveFps;
        if (vd.screenOwn)
          asked.video.mailbox = vd.present == 1, asked.video.justInTime = vd.present == 2, asked.video.target = vd.target, asked.video.presentByDefault = false;
        asked.notGame = seguroNoJuego(ui), asked.movie = ui.peli;
        {
          Hud::State::Fg &fgV = ui.hud.state().fg;
          const int model = !asked.video.weft ? 0 : vm == sc.end() || vm->second == "auto" ? 2 : 1;
          if (fgV.videoAdaptiveFps != vd.adaptiveFps || fgV.videoModelo != model || fgV.videoMailbox != asked.video.mailbox || fgV.videoJit != asked.video.justInTime || fgV.videoObjetivo != asked.video.target)
            fgV.videoAdaptiveFps = vd.adaptiveFps, fgV.videoModelo = model, fgV.videoMailbox = asked.video.mailbox, fgV.videoJit = asked.video.justInTime, fgV.videoObjetivo = asked.video.target, ui.inputChanged = true;
        }
        asked.overGame = viewerGame(ui);
        weftNeuralTarget = 0;
        if (asked.overGame) {
          /* (3.2.18) with another generator waiting for the game's next launch, Weft goes on as it was until the game closes */
          const weftprofile::Game w = ui.guestGameDepth ? syncGuestWeft(ui)
                                                        : fgnext::runningWeft(ui.hud.state().fg.exe, g_screenKey);
          if (w.selected && w.on && w.neural.automatic) weftNeuralTarget = w.neural.target;
          asked.game.weft = w.selected, asked.game.on = w.on, asked.game.multiplier = w.multiplier, asked.game.mailbox = w.mailbox, asked.game.justInTime = w.justInTime,
          asked.game.target = w.target, asked.game.presentByDefault = w.presentDefault, asked.game.adaptiveFps = w.adaptiveFps;
        }
        /* (2.6.17) a CRT gets its frames filled to the refresh, whatever the multiplier chosen; ShaderBeam, which draws a CRT on
           another kind of screen, keeps its own places. And on the other screens, if it was chosen as what the output keeps to:
           the refresh, or half of it */
        const bool crt = asked.crt = fgpacing::fillsToRefresh(W, H, g_hzPanel);
        // Automatic scanning adapts to Weft. Do not let its previous
        // divisor override a newly requested adaptive, fill or Mailbox route.
        if (bfiVideoFifo && !asked.overGame && asked.video.weft) asked.video.mailbox = false;
        asked.beam = !wv.hazAjustes().automaticTiming() && fgpacing::beamReservesRefreshes(wv.hazEncendido(), wv.hazRefrescos());
        // Only explicit output targets follow the panel. Never change a
        // manual multiplier when its production exceeds the refresh rate.
        asked.hz = g_hzPanel;
        fgpacing::Route routed = fgpacing::route(asked);
        // Use the same Weft instance. Once the beam owns a whole number
        // of refreshes, produce one picture per scan, not one per strip.
        if (!routed.overGame && routed.weft && routed.multiplier >= 2 && wv.hazPuesto() &&
            (wv.hazAjustes().modo == haz::Crt || wv.hazAjustes().automaticBfi()) && haz::wholeScan(wv.hazRefrescos())) {
          const double scanHz = haz::hzReales(g_hzPanel, wv.hazRefrescos());
          if (routed.fill || (routed.adaptive && g_realPerSec * routed.multiplier >= scanHz * 0.99)) {
            routed.fill = true;
            routed.adaptive = false;
            routed.every = 1;
          }
          routed.present = 0;
        }
        const int quiere = routed.multiplier, every = routed.every;
        const FgVideo::Engine engine = routed.weft ? FgVideo::Engine::Weft : FgVideo::Engine::Mako;
        const bool overGame = routed.overGame, fill = routed.fill, jit = routed.present == 2, mailbox = routed.present == 1;
        if (routed.limitHz != fgLimitHz || routed.adaptive != fgAdaptive) {
          fgLimitHz = routed.adaptive ? routed.limitHz : 0;
          fgVideo.videoPriority().clear();
          if (routed.adaptive) std::printf("[weft] adaptive: %.3f Hz, source rate priority\n", fgLimitHz > 0 ? fgLimitHz : double(g_hzPanel));
          else std::printf("[weft] adaptive: off\n");
          std::fflush(stdout);
        }
        fgAdaptive = routed.adaptive, fgAdaptivePresent = routed.present;
        fgAdaptiveFill = fill && routed.adaptive;
        fgFullSix = (fgpacing::manualVideoSix(asked) || fgpacing::manualGameSix(asked)) && !fill;
        fgManualBatch = routed.weft && quiere >= 2 && !routed.adaptive && !fill && !asked.beam;
        fgPhysicalCrt = !overGame && crt && fill;
        if (!fgAdaptiveFill && !fgPhysicalCrt) fgVideo.videoPriority().clear();
        if (Hud::State::Fg &fgV = ui.hud.state().fg; fgV.fillRefresh != fgpacing::fillsToRefresh(W, H, g_hzPanel))
          fgV.fillRefresh = !fgV.fillRefresh, ui.inputChanged = true;
        /* (2.6.20) Offload, «Weft» (offload.h): its analysis on the card opposite to the one that draws what is under the
           viewer. Over a game that is the game's card, by what its own process says (its Steam line sent it to one) or, with
           nothing said, the one games are sent to; over a video, the viewer's own. With the viewer already on the opposite
           card (ShaderBeam's choice, or a game drawn on another card) Weft is there whole and nothing is sent */
        {
          static std::string told = "-";
          static double figuresTold = 0.0;
          // Reuse the viewer's monitor sample. Match the guest by PCI/UUID:
          // two identical board names can have completely different loads.
          static std::vector<offload::Card> cards;
          static double cardsRead = -10.0;
          const bool fresh = now - cardsRead >= (ui.guestGameDepth ? 2.0 : 5.0);
          if (fresh) {
            cardsRead = now, cards = integ::offloadCards();
            const auto sample = monitor::leer();
            guestMemory.clear();
            for (auto &card : cards) {
              if (ui.guestGameDepth) {
                TarjetaVisor identity;
                identity.pci = card.pci;
                auto &uuid = guestUuids[card.pci];
                if (uuid.empty()) uuid = uuidOfPci(dev.instance(), card.pci);
                identity.uuid = uuid;
                for (const auto &reading : sample.tarjetas) {
                  if (!identity.esMonitor(reading.clave)) continue;
                  card.busy = reading.uso;
                  if (reading.usadaMiB >= 0 && reading.totalMiB >= reading.usadaMiB)
                    guestMemory[card.pci] = {reading.totalMiB - reading.usadaMiB, reading.totalMiB};
                  break;
                }
              } else {
                for (const auto &reading : sample.tarjetas)
                  if (!reading.nombre.empty() && !card.name.empty() &&
                      (card.name.find(reading.nombre) != std::string::npos || reading.nombre.find(card.name) != std::string::npos))
                    card.busy = reading.uso;
              }
            }
          }
          const std::string viewerCard = dev.pci().empty() ? pciMonitor : dev.pci();
          std::string drawing = viewerCard, app;
          bool shield = false;
          if (ui.guestGameDepth) {
            // The plugin supplies the configured renderer. Keep app empty
            // so the panel cannot edit a local executable or its launcher.
            if (offload::byPci(cards, ui.guestRenderPci)) drawing = ui.guestRenderPci;
            shield = integ::effectsViewerOnly(integ::cargar(), "");
          } else if (asked.overGame) {
            // The captured window may belong to the compositor instead of the game.
            const auto settings = integ::cargar();
            app = ui.appJuego;
            if (app.empty() && opts.recordarApp.rfind("steam_app_", 0) == 0) app = opts.recordarApp.substr(10);
            if (app.empty()) app = ui.gameKey;
            shield = integ::effectsViewerOnly(settings, app);
            const auto effective = app.empty() ? settings.todos : integ::efectivo(settings, app);
            const auto it = effective.find("tarjeta_render");
            drawing = offload::gameDevice(cards, neuralStage.gamePci(), it == effective.end() ? "" : it->second,
                                          tarjetaDelJuego(ui), integ::pciJuego());
            if (drawing.empty()) drawing = viewerCard;
          }
          offload::Load load;
          load.w = W, load.h = H, load.hz = g_hzPanel, load.fps = g_realPerSec > 1.0f ? g_realPerSec : 60.0, load.mult = std::max(1, quiere);
          if (fgAdaptiveFill) {
            const int needed = std::max(1, (int)std::ceil((fgLimitHz > 0 ? fgLimitHz : double(g_hzPanel)) / std::max(1.0, double(load.fps))));
            load.mult = needed;
          }
          load.mailbox = mailbox, load.weft = routed.weft && quiere > 0, load.beam = wv.hazEncendido();
          neuralStage.viewerOnly(ui.outsideOnly || shield);
          auto choice = shield ? offload::viewerOnly() : offload::of(offloadKey, "");
          // The running Vulkan device is fixed. A pending beam move is for the
          // next viewer. Do not silently undo a live Weft selection in this one.
          // Full x6 batches are due at once. A helper whose result
          // arrives later costs a second analysis and can reset the ring.
          // Preserve explicit GPU choices. Adaptive and games keep balancing.
          if (fgFullSix && offload::weftPlacement(choice) == offload::kAuto)
            choice = offload::withWeft(choice, offload::kOutput);
          const auto output = displayCard.empty() ? viewerCard : displayCard;
          auto &gpu = ui.hud.state().gpu;
          const auto layout = offload::layoutOf(cards, drawing, output);
          const bool available = asked.overGame && !opts.desktop && layout.second && !offloadKey.empty();
          const bool appChanged = gpu.app != app || gpu.shield != shield;
          if (gpu.available != available || appChanged) ui.inputChanged = true;
          gpu.shield = shield;
          gpu.app = app;
          gpu.available = available;
          if (available) {
            gpu.screen = offloadKey;
            const auto *viewer = offload::byPci(cards, viewerCard);
            const auto gameName = offload::cardLabel(cards, layout.render);
            const auto viewerName = offload::cardLabel(cards, viewer ? *viewer : layout.output);
            const bool confirmed = !neuralStage.gamePci().empty() && neuralStage.gamePci() == layout.render.pci;
            const bool namesChanged = gpu.gameName != gameName || gpu.viewerName != viewerName || gpu.gameConfirmed != confirmed;
            gpu.gameName = gameName;
            gpu.viewerName = viewerName;
            gpu.gameConfirmed = confirmed;
            gpu.split = layout.split;
            gpu.output = offload::cardLabel(cards, layout.output);
            gpu.other = offload::cardLabel(cards, layout.other);
            gpu.viewerMoved = viewerCard != output;
            gpu.wholeAllowed = !asked.beam && !fill && !gpu.viewerMoved;
            gpu.weft = offload::weftPlacement(choice);
            gpu.shader = choice[offload::kBeam];
            gpu.beamPinned = choice[offload::kViewer] == offload::kOther;
            const auto active = !load.weft ? std::string(idioma::tr("Apagado")) :
                fgVideo.composeWorking() ? fgVideo.offloadCard() :
                fgVideo.offloadWorking() ? viewerName + " + " + fgVideo.offloadCard() :
                gpu.viewerMoved ? gpu.other : gpu.output;
            if (gpu.left && ui.hud.state().menuFg) {
              if (appChanged || namesChanged) readGpuMenu(gpu);
              // "Auto" remains a choice, not a device. Resolve the live card
              // separately, including games with only the viewer module.
              std::string activeNeural;
              if (gpu.neural && neuralStage.wants(neuralviewer::Game)) {
                const auto claims = neuralviewer::claimsNow();
                const auto *mine = neuralviewer::claimOf(claims, (long)::getpid());
                if (mine && mine->viewerPci == viewerCard &&
                    neuralviewer::activeGamePass(neuralviewer::statusNow(3.0, mine->pid), *mine, app, neuralStage.output()))
                  activeNeural = idioma::trf("Ahora: {}", {viewerName});
              }
              if (active != gpu.activeWeft || activeNeural != gpu.activeNeural || appChanged || namesChanged) ui.inputChanged = true;
              gpu.activeNeural = activeNeural;
            }
            gpu.activeWeft = active;
            if (shield) gpu.weft = gpu.shader = gpu.viewerMoved ? offload::kOther : offload::kOutput;
            gpu.weftFallback = !shield && load.weft && gpu.weft == offload::kOther && !gpu.viewerMoved && !fgVideo.composeWorking();
          }
          choice.set(offload::kBeam, offload::kAuto).set(offload::kViewer, offload::kOutput);
          if (viewerCard != output) choice = offload::withWeft(choice, offload::kOutput);
          const bool guestAuto = ui.guestGameDepth && offload::weftPlacement(choice) == offload::kAuto;
          if (guestAuto && available && !outputPci.empty() && viewerCard == outputPci && load.weft && !ui.guestRenderPci.empty() &&
              ui.guestRenderPci == layout.output.pci) {
            using guestgpu::Work;
            const Work before = guestBalance.work();
            guestgpu::Feedback sample;
            if (before == Work::Whole) {
              const auto f = fgVideo.composeFigures();
              sample = {fgVideo.composeWorking(), f.shown, f.late + f.skipped, f.first};
            } else if (before == Work::Analysis) {
              const auto f = fgVideo.offloadFigures();
              sample = {fgVideo.offloadWorking(), fgVideo.offloadUsed(), fgVideo.offloadLate(), f.total};
            }
            const bool canCompose = !fill && !asked.beam;
            const auto memory = guestMemory[layout.other.pci];
            const auto work = guestBalance.sample(cardsRead, layout, load, memory, canCompose, sample);
            if (work != before) {
              std::printf("[offload] Guesthouse auto: %s -> %s, render %s %d%%, helper %s %d%%, %ld MiB free, "
                          "previous route %.2f ms, %ld on time, %ld late\n",
                          guestgpu::name(before), guestgpu::name(work), drawing.c_str(), layout.output.busy,
                          layout.other.pci.c_str(), layout.other.busy, memory.freeMiB, sample.firstMs, sample.completed, sample.late);
            }
            choice.set(offload::kAnalysis, work == Work::Local ? offload::kOutput : offload::kOther);
            choice.set(offload::kCompose, work == Work::Whole && canCompose ? offload::kOther : offload::kOutput);
          } else {
            guestBalance = {};
            // With separate output and rendering, keep the one-way path.
            // An old companion without a PCI address cannot identify a spare GPU.
            if (guestAuto) choice = offload::withWeft(choice, offload::kOutput);
          }
          const offload::Plan plan = offload::plan(cards, drawing, viewerCard, choice, load);
          /* Weft whole there only in batches without ShaderBeam's moments (option_conflicts.h, compose-beam), not filling to the refresh */
          const bool whole = plan.weftCompose && !fill && !asked.beam;
          const std::string target = (plan.weftRemote || plan.weftCompose) && routed.weft && quiere ? plan.card.pci : std::string();
          fgVideo.offloadTo(target, -1, whole);   /* the next real frame opens it again if this changed */
          fgVideo.refreshRate(g_hzPanel);
          const auto why = plan.decision.why[offload::kAnalysis];
          const bool pauseHelper = target.empty() && (why == offload::kOtherBusy || why == offload::kRenderIdle);
          fgVideo.autoVideoFlow(!overGame && !whole && routed.weft && quiere && choice[offload::kAnalysis] == offload::kAuto, pauseHelper);
          if (target + (whole ? "+" : "") != told) {
            told = target + (whole ? "+" : "");
            static const char *const kWhy[] = {"",         "chosen",        "one card",          "one way: render and output differ", "a picture per refresh would cross",
                                               "a narrow link", "the link would be too full", "the card that draws is not saturated", "the other card is busy",
                                               "it fits",  "with the viewer", "it needs the viewer there", "with its composing", "off"};
            const offload::Decision &d = plan.decision;
            std::printf("[offload] decided: analysis on the %s (%s), composing on the %s (%s); %.0f real frames, x%d, %s, %.0f Hz\n",
                        d[offload::kAnalysis] == offload::kOther ? "other card" : "viewer's card", kWhy[d.why[offload::kAnalysis]],
                        d[offload::kCompose] == offload::kOther ? "other card" : "viewer's card", kWhy[d.why[offload::kCompose]], load.fps, load.mult,
                        mailbox ? "Mailbox" : jit ? "just in time" : "FIFO", g_hzPanel);
            if (target.empty()) {
              std::printf("[offload] Weft: whole on the viewer's own card\n");
            } else if (whole) {
              const offload::Traffic t = offload::trafficOf(offload::layoutOf(cards, drawing, viewerCard), d, load);
              std::printf("[offload] Weft whole goes to the %s at %s (%s); the viewer stays on %s. By the links' arithmetic: %.0f frames a second there and "
                          "%.0f back, %.0f %% of the %s's link and %.0f %% of the %s's\n",
                          plan.card.name.c_str(), plan.card.pci.c_str(), offload::linkText(plan.card).c_str(), viewerCard.c_str(), t.framesToOther, t.framesToOutput,
                          t.otherShare * 100.0, plan.card.name.c_str(), t.outputShare * 100.0, viewerCard.c_str());
            } else {
              std::printf("[offload] Weft: its analysis goes to the %s at %s (%s), the card opposite to the one that draws (%s); the viewer stays on %s\n",
                          plan.card.name.c_str(), plan.card.pci.c_str(), offload::linkText(plan.card).c_str(), drawing.c_str(), viewerCard.c_str());
              if (plan.warn)
                std::printf("[offload] warning: the %s is on a narrow link (%s; read now: %s). Not recommended: about %.1f ms of crossings for each real frame, by "
                            "the links' arithmetic, before the other card's own work\n",
                            plan.slow.name.c_str(), offload::linkText(plan.slow).c_str(), offload::measuredText(plan.slow).c_str(),
                            offload::byPci(cards, viewerCard) ? offload::weftCrossingMs(W, H, *offload::byPci(cards, viewerCard), plan.card) : 0.0);
            }
            std::fflush(stdout);
          }
          /* how it goes, for the panel (the viewer's state) and, every 30 s, for the log */
          if (fgVideo.composeWorking()) {
            /* (3.0.28) Weft whole there: «name · ms of the first picture · shown · late» */
            const WeftCompose::Figures f = fgVideo.composeFigures();
            char figures[200];
            std::snprintf(figures, sizeof figures, "%s · %.1f · %ld · %ld", fgVideo.offloadCard().c_str(), f.first, f.shown, f.late);
            g_offloadWeft = figures, g_offloadCompose = figures;
            if (now - figuresTold > 30.0 && f.batches > 0) {
              figuresTold = now;
              std::printf("[offload] Weft whole on the %s: frame up %.1f ms, there %.1f ms (its upload, analysis, composing and read-backs), a picture back "
                          "%.1f ms, the first one in its ring %.1f ms after its frame; %ld batches, %ld pictures back, %ld shown, %ld late, %ld not made "
                          "(no room); Weft's own cost on this card %.2f ms a frame\n",
                          fgVideo.offloadCard().c_str(), f.up, f.there, f.pictureMs, f.first, f.batches, f.pictures, f.shown, f.late, f.skipped,
                          fgVideo.costMs());
              std::fflush(stdout);
            }
          } else if (fgVideo.offloadWorking()) {
            g_offloadCompose.clear();
            const WeftRemote::Figures f = fgVideo.offloadFigures();
            char figures[160];
            std::snprintf(figures, sizeof figures, "%s · %.1f · %ld · %ld", fgVideo.offloadCard().c_str(), f.total, fgVideo.offloadUsed(), fgVideo.offloadLate());
            g_offloadWeft = figures;
            if (now - figuresTold > 30.0 && f.done > 0) {
              figuresTold = now;
              /* (2.6.31) and the batches the turns went on for while their flow came, where a turn used to stand waiting */
              std::printf("[offload] Weft: a flow is back from the %s %.1f ms after its frame is taken (%.1f on the viewer's card, %.1f there); %ld came in time and "
                          "%ld were measured here instead; the turns went on while it came for %ld batches\n",
                          fgVideo.offloadCard().c_str(), f.total, f.here, f.there, fgVideo.offloadUsed(), fgVideo.offloadLate(), fgVideo.offloadHeldBatches());
              std::fflush(stdout);
            }
          } else {
            g_offloadWeft.clear(), g_offloadCompose.clear();
          }
        }
        if (quiere != fgVideoMult || (quiere && (engine != fgEngine || overGame != fgOverGame || fill != fgFill || every != fgEvery))) {
          if (fgAdaptiveFill)
            std::printf("[weft] adaptive output on the %.3f Hz presentation clock, %s, source priority\n", fgLimitHz > 0 ? fgLimitHz : double(g_hzPanel), mailbox ? "Mailbox" : jit ? "JIT" : "FIFO");
          else if (fgFullSix)
            std::printf("[weft] full x6, paced submissions, five interpolations per pair, %s on %.3f Hz\n", mailbox ? "Mailbox" : jit ? "JIT" : "FIFO", g_hzPanel);
          else if (engine == FgVideo::Engine::Weft && quiere && fill)
            std::printf("[weft] filling to %s (%.2f Hz, %dx%d%s) over %s, presenting in FIFO\n", every == 2 ? "half the refresh" : "the refresh", g_hzPanel,
                        W, H, crt ? ", a CRT: always" : "", overGame ? ("the game " + ui.hud.state().fg.weftKey()).c_str() : "a video");
          else if (engine == FgVideo::Engine::Weft && quiere)
            std::printf("[weft] x%d over %s, presenting in %s\n", quiere, overGame ? ("the game " + ui.hud.state().fg.weftKey()).c_str() : "a video",
                        jit ? "FIFO, just in time" : mailbox ? "Mailbox" : "FIFO");
          else
            std::printf("[fg-video] %s\n", quiere ? ("x" + std::to_string(quiere)).c_str() : "apagada");
          std::fflush(stdout);
          /* (2.7.5) Weft goes from batches to filling and back in place (FgVideo::switchFill), at its next real frame: it was
             closed and opened again, 161 times in 25 minutes of a video, each one a turn of 35 to 65 ms */
          if (!quiere || engine != fgEngine || (fill != fgFill && engine != FgVideo::Engine::Weft)) fgVideo.cerrar(), wv.setFuenteGenerada(VK_NULL_HANDLE);
          fgVideoMult = quiere, fgEngine = engine, fgOverGame = overGame, fgFill = fill, fgEvery = every;
          fgVideoRoto = false;
        }
        const int present = routed.present;
        // A display-mode change invalidates the old deadlines and the
        // learned queue depth. Per-refresh VRR hints never reset JIT.
        if (present == 2 && (fgPresent != 2 || (!overGame && std::abs(fgJitHz-g_hzPanel) > 0.25))) {
          fgJitHz = g_hzPanel;
          fgJit.reset(), fgJitBroken = false;
          static const char *byHand = entornoOdyssey("ODYSSEYVK_WEFT_JIT_MARGIN_MS");
          if (byHand && *byHand) fgJit.force(std::max(0.0, std::atof(byHand)) / 1000.0);
          std::printf("[weft] just in time: on (the margin %s; ODYSSEYVK_WEFT_JIT_LOG=1 says how it goes every 3 s)\n",
                      byHand && *byHand ? "is the one given in ODYSSEYVK_WEFT_JIT_MARGIN_MS" : "adapts by itself");
          std::fflush(stdout);
        }
        fgPresent = present;
        /* (2.6.17) the menu's «Ahora» while Weft generates, over a game or over a video: the real frames it is given and the ones
           it makes per second, what each costs the card and, presenting just in time, its margin and the refreshes repeated */
        {
          Hud::State::Fg &fgV = ui.hud.state().fg;
          const bool live = quiere > 0 && engine == FgVideo::Engine::Weft && fgVideo.abierto() && fgVideo.engine() == FgVideo::Engine::Weft;
          const bool inTime = present == 2 && wv.presentIds() && !fgJit.standingDown();
          const float real = live ? g_realPerSec : 0.0f, cost = live ? (float)fgVideo.costMs() : 0.0f;
          float made = live ? g_genVideoPorSeg : 0.0f;
          float visible = live ? g_shownPerSec : 0.0f;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
          if (live && (trackingWeft || trackingVideo == 2) && screenFeedback.total() >= 0.0f) {
            made = screenFeedback.generated();
            visible = made + screenFeedback.real();
          }
#endif
          const float margin = inTime ? (float)(fgJit.marginNow() * 1000.0) : 0.0f;
          const int misses = inTime ? (int)fgJit.misses : 0;
          const bool moved = live != fgV.weftLive || inTime != fgV.weftJit || std::fabs(real - fgV.weftReal) > 0.4f || std::fabs(made - fgV.weftMade) > 0.4f ||
                             std::fabs(cost - fgV.weftCost) > 0.04f || std::fabs(margin - fgV.weftMargin) > 0.04f || misses != fgV.weftMisses;
          /* (3.0.12) the generated frames' share, and the adaptive target's multiplier now */
          // Use the same presentation window for both terms. A requested
          // x6 ceiling is neither a measured 83% share nor a measured x6.
          const float share = !live ? -1.0f : !overGame ? (visible > 0 ? std::clamp(made / visible,0.f,1.f) : -1.0f)
                                                       : float(fgVideo.generatedShare());
          const int adaptiveMult = live && fgAdaptive ? -1 : 0;
          const bool movedShare = std::fabs(share - fgV.weftShare) > 0.02f || adaptiveMult != fgV.weftAdaptiveMult;
          fgV.weftShare = share, fgV.weftAdaptiveMult = adaptiveMult;
          if (moved || movedShare) {
            fgV.weftLive = live, fgV.weftJit = inTime, fgV.weftReal = real, fgV.weftMade = made, fgV.weftCost = cost, fgV.weftMargin = margin, fgV.weftMisses = misses;
            if (fgV.modelo == 2 || fgV.video) ui.inputChanged = ui.inputChanged || ui.hud.state().menuFg;
          }
          if (fgV.modelo == 2 && !fgV.automatico.empty()) fgV.automatico.clear(), ui.inputChanged = true;   /* the figures say it now */
        }
      }
      /* (2.6.17) Mailbox only while Weft is generating. (2.7.x) ShaderBeam keeps FIFO only where it paints one CRT frame over
         several refreshes: a picture replaced in Mailbox would lose a stretch of its pass. With the CRT at the screen's own rate
         (ShaderBeam's automatic CRT, one refresh per CRT frame) each refresh is a whole pass and nothing is lost, so the beam
         does not decide how Weft presents. Before, any ShaderBeam kept FIFO and said nothing: Rodolfo chose Mailbox in Raji,
         the log said «presenting in Mailbox» and the swapchain stayed FIFO (6 Dec 2026) */
      const bool weftOpen = fgVideo.abierto() && fgVideo.engine() == FgVideo::Engine::Weft;
      const bool beamHoldsFifo = fgpacing::beamReservesRefreshes(wv.hazEncendido(), wv.hazRefrescos());
      const bool desktopPresent = desktopMailbox && opts.desktop && !fgVideo.abierto();
      wv.setMailbox(!beamHoldsFifo && (desktopPresent || (fgPresent == 1 && weftOpen)));
      {
        static bool saidBeamFifo = false;
        const bool held = fgPresent == 1 && weftOpen && beamHoldsFifo;
        if (held != saidBeamFifo) {
          saidBeamFifo = held;
          if (held)
            std::printf("[weft] Mailbox asked, FIFO kept: ShaderBeam paints each CRT frame over %.2f refreshes, and a replaced picture would lose part of its pass\n",
                        (double)wv.hazRefrescos()),
                std::fflush(stdout);
        }
        Hud::State::Fg &fgV = ui.hud.state().fg;
        const bool jitDown = fgPresent == 2 && wv.presentIds() && fgJit.standingDown();
        const bool beamOn = beamHoldsFifo;
        float weftShown = g_shownPerSec;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
        if ((trackingWeft || trackingVideo == 2) && screenFeedback.total() >= 0.0f)
          weftShown = screenFeedback.real() + screenFeedback.generated();
#endif
        if (fgV.beamHoldsFifo != beamHoldsFifo || fgV.beamOn != beamOn || fgV.weftJitDown != jitDown || std::fabs(fgV.weftShown - weftShown) > 0.4f) {
          fgV.beamHoldsFifo = beamHoldsFifo, fgV.beamOn = beamOn, fgV.weftJitDown = jitDown, fgV.weftShown = weftShown;
          if (fgV.modelo == 2 || fgV.video) ui.inputChanged = ui.inputChanged || ui.hud.state().menuFg;
        }
      }
      /* (3.0.22) Mailbox locked to the refresh (fg_pacing.h, locked): on with Weft's batches in Mailbox, unless
         ODYSSEYVK_WEFT_MAILBOX_LOCK=0 (the batches as before, to compare). Its present numbers say which grid class the
         compositor latches (LockWatch), looked at without waiting each turn (below). ODYSSEYVK_WEFT_STEPS=1 numbers the
         presents in every way of presenting, to measure the steps on screen */
      static const bool lockOff = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_WEFT_MAILBOX_LOCK");
        return e && (e[0] == '0' || e[0] == 'n');
      }();
      static const bool stepsLog = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_WEFT_STEPS");
        return e && e[0] == '1';
      }();
      const bool locking = wv.mailbox() && weftOpen && !lockOff && !fgFill && !fgManualBatch;
      fgVideo.lockMailbox(locking, g_hzPanel, g_mailboxDrawMs);
      static const bool latencyTrial = [] {
        const char *value = std::getenv("SPATIALHUB_WEFT_LATENCY");
        return value && std::strcmp(value, "1") == 0;
      }();
      fgVideo.latencyFifo(latencyTrial && weftOpen && fgOverGame && !fgFill && !wv.mailbox() && !wv.hazEncendido() ? g_hzPanel : 0.0);
      wv.setPresentIds(((fgPresent == 2 && !fgJitBroken) || locking || stepsLog) && weftOpen);
      static double tGen = 0.0;
      if (!fgVideo.abierto()) {
        gameMotion.pause();
        g_genVideoPorSeg = g_shownPerSec = g_realPerSec = 0.0f;
        g_turnNew = g_turnHeld = g_turnFg = false;
        g_turnView = nullptr;
        tGen = 0.0;
      }
      if (fgVideo.abierto()) {
        bool cambio = false;
        /* (v1.18) with its image: the effects also pass over the generated ones (see setFuenteGenerada) */
        /* with ShaderBeam, the generated one due is only chosen when a CRT refresh begins: if it changed halfway through a
           pass, the beam would paint one frame above and another below (the same that is done with the capture's frame). In
           between, the one there was stays */
        static VkImageView vistaFg = VK_NULL_HANDLE;
        /* (v1.70) by itself: each CRT refresh of the group has its frame, by its place. Without a new real one in this group (it was lost),
           the one there was: the batch's generated ones are from before it. While the group is not this multiplier's, or the frames come at
           another pace, by the clock as always */
        static bool batch = false;
        const bool byPlace = wv.hazPuesto() && wv.hazAjustes().porSiSolo() && !wv.hazDrive().loose && g_haz.mult == fgVideo.multiplicador() &&
                             wv.hazBeam().group == g_haz.mult * g_haz.beat.flashes;
        /* (v1.78) made to measure: each CRT refresh since the frame was taken, its own; after the last, the real one */
        static double madeFrom = 0.0;
        if (wv.hazPuesto() && wv.hazTomaCuadro()) batch = newSource, madeFrom = wv.hazDrive().into;
        /* (2.7.5) over a video, the frame that came last turn: taken as real now, or let go as the same picture again */
        /* (3.1.4) the layer's fields, as they become whole: when each was first seen is what pairs it with its real frame */
        if (fgOverGame && fgEngine == FgVideo::Engine::Weft && !ui.outsideOnly && !ui.guestGameDepth && !gameMotionOff && !g_forgeSinkOn)
          gameMotion.poll(glfwGetTime(), true);
        else gameMotion.pause();
        if (static double motionTold = 0.0; fgOverGame && fgVideo.abierto() && glfwGetTime() - motionTold > 30.0) {
          motionTold = glfwGetTime();
          const FgVideo::MotionFigures mf = fgVideo.motionFigures();
          if (mf.judged > 0 || mf.priors > 0 || mf.capped > 0 || fgVideo.depthMaps() > 0) {
            const gamemotion::Reading r = gamemotion::readingOf(mf.units < 0 ? 0 : mf.units);
            std::printf("[weft] game motion: %ld real frames analysed with the game's vectors (%s), %ld pairs compared with the flow, %ld real frames with "
                        "fewer generated for the speed (last %.1f %% of the width per real frame)\n",
                        mf.priors, mf.units < 0 ? (gameMotion.opened() ? "their units not learnt yet" : "none from the layer") : gamemotion::unitName(r.unit), mf.judged,
                        mf.capped, mf.speed * 100.0f);
            if (fgVideo.depthMaps() > 0)
              std::printf("[weft] game depth: %ld real frames analysed with the game's own depth (%ld maps a game frame behind their picture)\n", fgVideo.depthMaps(),
                          fgVideo.lateDepthMaps());
            std::fflush(stdout);
          }
        }
        if (std::string e; !fgVideo.settleTrial(glfwGetTime(), &e)) {
          fgVideoRoto = true;
          fgVideo.cerrar();
          wv.setFuenteGenerada(VK_NULL_HANDLE);
          std::printf("[weft] off for this session: %s\n", e.c_str());
          std::fflush(stdout);
        }
        bool fgTimed = false;   /* (3.5.14) the next generated frame's moment is known (below) */
        if (!fgVideo.abierto()) {
          vistaFg = VK_NULL_HANDLE;
        } else if (fgVideo.fills()) {
          /* (2.6.17) Weft on a CRT: this refresh's frame, made now for its moment */
          const bool scanPaced = !fgOverGame && wv.hazPuesto() &&
                                 (wv.hazAjustes().modo == haz::Crt || wv.hazAjustes().automaticBfi()) &&
                                 haz::wholeScan(wv.hazRefrescos());
          if (!scanPaced || wv.hazNuevoCiclo()) {
            const double clock = scanPaced ? haz::hzReales(g_hzPanel, wv.hazRefrescos()) : g_hzPanel;
            // Sample after capture and neural work. The selection time
            // matters when FIFO wakes two turns in the same refresh.
            const double at = (!fgOverGame || pacedGame) && !scanPaced ? glfwGetTime() : now;
            vistaFg = fgVideo.vistaRefresh(at, clock, &cambio, scanPaced ? 1 : fgEvery,
                                         0, fgAdaptiveFill && wv.mailbox(), fgLimitHz);
            // Display-paced Mailbox uses the display clock, but submissions
            // are nonblocking. A newly due picture may replace a pending
            // commit immediately. Polling without a new slot cannot.
            if (fgAdaptiveFill && wv.mailbox()) {
              if (cambio) g_fgSlotDue = true;
              if (!scanPaced && vistaFg && (!wv.hazPuesto() ||
                  (wv.hazAjustes().automaticTiming() && wv.hazRefrescos() <= 1.0f && !wv.hazDepura()))) {
                g_fgNextDue = fgVideo.nextFillDue();
                if (g_fgNextDue > at) {
                  idleTurn.by(g_fgNextDue);
                  fgTimed = true;
                }
              }
            }
          }
        } else if (wv.hazPuesto() && wv.hazAjustes().porSiSolo() && wv.hazDrive().made) {
          if (wv.hazNuevoCiclo()) vistaFg = batch ? fgVideo.vistaEn(haz::madePlace(wv.hazDrive().into, madeFrom, wv.hazDrive().each), &cambio) : VK_NULL_HANDLE;
        } else if (byPlace) {
          if (wv.hazNuevoCiclo()) vistaFg = batch ? fgVideo.vistaEn((size_t)(wv.hazBeam().place / std::max(1, g_haz.beat.flashes)), &cambio) : VK_NULL_HANDLE;
        } else if (!wv.hazPuesto() || wv.hazNuevoCiclo()) {
          /* (v1.71) as many frames as refreshes (60 by 2 at 119.88): the batch is dated a moment after this turn's `now`, and by that moment each
             one missed its refresh (simulated: 62 pictures a second of 120). Half a refresh ahead, each one has its own */
          const bool onePer = wv.hazEncendido() && wv.hazAjustes().porSiSolo() && g_haz.beat.needless && g_hzPanel > 30.0;
          /* (2.6.17) Weft's frames, always to the refresh nearest to each (fg_pacing.h): the screen may be the 75 Hz one, where
             the frames are not a divisor of the refreshes. MAKO FG's keep the pace they had */
          /* (3.0.22) locked to the refresh, by the clock as it is now, not as it was when the turn began: a turn that took a real
             frame (the capture, Weft's batch) has spent milliseconds already, and the point due by now is the one whose moment is
             nearest to when this picture lands (MEASURED in NINJA GAIDEN 2: the locked points went out 1.6 ms late on average) */
          const double lookNow = fgFullSix || fgVideo.lockClasses() > 0 ? glfwGetTime() : now;
          const bool clockSix = fgFullSix && fgVideo.pacedSix();
          const double look = clockSix ? lookNow : fgpacing::lookAt(wv.mailbox() ? fgpacing::Present::Mailbox : fgpacing::Present::Fifo, lookNow, g_hzPanel,
                                               onePer || fgVideo.engine() == FgVideo::Engine::Weft);
          const bool variable = effectDisplay.variable() || desktopRefresh == BeamRefreshPolicy::Variable;
          double slotHz = clockSix ? g_hzPanel : 0.0;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
          if (clockSix && variable && trackingVideo == 2) slotHz = screenFeedback.variableHz(slotHz);
#endif
          vistaFg = fgVideo.vista(look, &cambio, slotHz, wv.mailbox(), variable);
          if (wv.mailbox() && fgVideo.engine() == FgVideo::Engine::Weft) g_fgSlotDue = g_fgSlotDue || cambio, g_fgNextDue = fgVideo.nextDue(lookNow);
          /* (3.5.14) a slot is taken once it is due by `look`: a turn that sleeps wakes when that is so for the next one. The last
             real frame's batch over, the next comes with the capture's wakeup */
          const double next = fgVideo.nextDue(look);
          if (next > 0.0) idleTurn.by(next - (look - lookNow));
          fgTimed = true;
        }
        /* (3.5.14) the generated frames due at every refresh or at the beam's cycle have no moment a turn could sleep until, and
           a batch's flow from the other card no signal */
        if (fgVideo.abierto() && (!fgTimed || fgVideo.flowOwed())) idleTurn.unsignalled = true;
        // On a mid-scan allocation change the previously selected view
        // might belong to the destroyed ring. Never bind that descriptor.
        frame_trace::Generated identity;
        const VkImage image = fgVideo.imagenDe(vistaFg, &identity);
        if (vistaFg && !image) vistaFg = VK_NULL_HANDLE;
        const VkImageView vg = vistaFg;
#ifdef HAVE_CAPTURE
        wv.setFuenteGenerada(vg, image, fgVideo.ancho(), fgVideo.alto(), identity);
#else
        wv.setFuenteGenerada(vg, image, fgVideo.ancho(), fgVideo.alto());
#endif
        if (cambio) algoNuevo = true;
        /* (2.7.x) what this turn would show, counted when it is presented (below, after wv.frame): in Mailbox the loop goes round
           without drawing until its refresh is up, and counting here gave 72 real and 189 generated "on screen" a second on a
           165 Hz screen (Raji, x4, 6 Dec 2026) */
        g_turnView = (const void *)vg, g_turnNew = g_turnNew || newSource, g_turnHeld = fgVideo.holding(), g_turnFg = true;
        {   /* (v1.18) for the videos' monitor: the generated ones shown, each second */
          static long gen0 = 0, shown0 = 0, real0 = 0;
          const long shown = g_pictures.shown, generated = g_pictures.generated;
          if (tGen <= 0.0 || now - tGen > 5.0 || fgVideo.reales() < real0) {
            tGen = now, gen0 = generated, shown0 = shown, real0 = fgVideo.reales();
            g_genVideoPorSeg = g_shownPerSec = g_realPerSec = 0.0f;
          }
          else if (now - tGen >= 1.0) {
            g_genVideoPorSeg = (float)((double)(generated - gen0) / (now - tGen)), g_shownPerSec = (float)((double)(shown - shown0) / (now - tGen));
            g_realPerSec = (float)((double)(fgVideo.reales() - real0) / (now - tGen));
            if (fgAdaptiveFill || fgPhysicalCrt) {
              auto &priority = fgVideo.videoPriority();
              double delivered = -1.0;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
              if (trackingOutput) delivered = screenFeedback.total();
#endif
              const bool was = priority.limited;
              if (priority.sample(now, g_realPerSec, fgLimitHz > 0 ? fgLimitHz : double(g_hzPanel), delivered, fgPhysicalCrt) != was)
                std::printf("[weft] base %.1f fps, %.1f presents/s: %s\n", g_realPerSec, delivered,
                            priority.limited ? "easing interpolation" : "full cadence");
            }
            tGen = now, gen0 = generated, shown0 = shown, real0 = fgVideo.reales();
          }
        }
        static double tCuenta = 0.0;
        static long r0 = 0, g0 = 0, e0 = 0, s0 = 0, a0 = 0, d0 = 0;
        if (now - tCuenta >= 5.0) {
          /* (2.7.5) over a video, the frames that came and were the same picture as the one before: not real frames */
          char repeats[96] = "";
          if (tCuenta > 0.0 && fgVideo.repeats() > d0)
            std::snprintf(repeats, sizeof repeats, " (of %.1f that arrived; %.1f were the same picture again)", (double)(fgVideo.arrivals() - a0) / (now - tCuenta),
                          (double)(fgVideo.repeats() - d0) / (now - tCuenta));
          /* (2.7.21) the source's rate the batches are paced by (fgpacing::Cadence) */
          char paced[64] = "";
          if (fgVideo.engine() == FgVideo::Engine::Weft && !fgVideo.fills()) std::snprintf(paced, sizeof paced, ", paced at %.2f", fgVideo.pace());
          if (!fgOverGame && fgVideo.fills()) {
            const bool gated = wv.hazPuesto() && haz::wholeScan(wv.hazRefrescos());
            const double goal = gated ? haz::hzReales(g_hzPanel, wv.hazRefrescos()) : g_hzPanel / std::max(1, fgEvery);
            if (fgAdaptiveFill && !gated)
              std::snprintf(paced, sizeof paced, ", adaptive clock %.2f Hz%s", fgLimitHz > 0 ? fgLimitHz : goal, fgVideo.videoPriority().limited ? " (source priority)" : "");
            else std::snprintf(paced, sizeof paced, ", target %.2f Hz%s", goal, gated ? " (beam)" : "");
          }
          /* (2.7.x) the real frames that came, the generated ones and all the distinct pictures that were presented, against the
             screen's refresh and the way it presents: x3 and x4 over a game at 72 both end at the refresh */
          const std::string mode = fgAdaptive ? "adaptive" : "x" + std::to_string(fgVideo.multiplicador());
          if (tCuenta > 0.0 && fgVideo.reales() >= r0 && fgVideo.arrivals() >= a0)
            std::printf("[fg-video] %s · per second: %.1f real frames came%s%s, %.1f generated and %.1f distinct pictures submitted (%.0f Hz, %s%s) · "
                        "the effects went over %.1f generated\n",
                        mode.c_str(), (double)(fgVideo.reales() - r0) / (now - tCuenta), repeats, paced, (double)(g_pictures.generated - g0) / (now - tCuenta),
                        (double)(g_pictures.shown - s0) / (now - tCuenta), g_hzPanel, wv.mailbox() ? "Mailbox" : fgPresent == 2 && wv.presentIds() ? "FIFO just in time" : "FIFO",
                        fgPresent == 2 && wv.presentIds() && fgJit.standingDown() ? ", stood down" : "", (double)(wv.efectosEnGenerados() - e0) / (now - tCuenta));
          std::fflush(stdout);
          tCuenta = now, r0 = fgVideo.reales(), g0 = g_pictures.generated, s0 = g_pictures.shown, e0 = wv.efectosEnGenerados(), a0 = fgVideo.arrivals(),
          d0 = fgVideo.repeats();
        }
      }
    }
#ifdef HAVE_OPENCV
    if (rastreoVivo) algoNuevo = true;
#endif
    if (wv.hazPuesto() && (wv.hazRefrescos() > 1.0f || !wv.hazAjustes().automaticTiming() ||
                          bfiControl.repaint() || wv.hazDepura())) algoNuevo = true;
    if (!opts.alwaysRender && kind == SourceKind::Capture && !algoNuevo && now - ultimoPresente < 1.0 / 30.0) {
      /* (3.5.14) this went straight round, without the nap below (loop_wait.h): it sleeps until the source has something new
         or something is due, the floor of 30 pictures a second among them */
      idleTurn.by(ultimoPresente + 1.0 / 30.0);
      sleepIdle(idleTurn, loopwait::kMost);
      continue;
    }
    tirTrabajo0 = glfwGetTime();
    stretch.mark("taking the frame and the generated ones");
    if (newSource) {   /* the gaps between the game's (or the video's) frames: if they are large, it is the one that stutters */
      if (tirFuenteUlt > 0.0) {
        const double g = tirTrabajo0 - tirFuenteUlt;
        tirFuenteMax = std::max(tirFuenteMax, g);
        if (g > 0.050) tirFuenteHuecos++;
      }
      tirFuenteUlt = tirTrabajo0;
      tirFuenteN++;
      cuentaFuente++;
      if (!g_paso.activo) g_cadencia.cuadro(now);   /* (v1.18) the video's pace: «Movie Mode» (at a fixed pace it is noted on arriving, not on being taken) */
#ifdef HAVE_ORT
      if (ev.fase == EvalTarjeta::Midiendo) ev.fuente++;   /* (v1.18) measuring the network's card */
#endif
    }

    stretch.mark("the new frame");
    /* the interface is redone on the CPU each frame (they are few triangles) and its geometry is uploaded */
    WeaveTuning &t = wv.tuning();
    /* Watch on the lattice's numbers. In v0.45 the CPU storage of the lattice's block stayed at 288 bytes while the block
       went to 320: each frame 32 bytes were written outside, inside the stack, and those 32 bytes fell on top of the
       viewer's lattice numbers. The contrast went to 0 and the shader with contrast 0 paints mid grey in every pixel: an
       even GREY screen without an image, with the network working and the capture fine. The warning was mute. Here we look
       from frame to frame at the only numbers no key touches (contrast, scale of the A correction and dynamic crosstalk):
       if they change by themselves, something is overwriting them. The others (pitch, filter, phase, fixed crosstalk,
       converter, ramps, the layers and the two planes' hardness) are moved by the keys on purpose, so they are not compared
       here; instead, it is watched that none becomes a crazy number. */
    static WeaveTuning vezAnterior{};
    static bool avisoPisoton = false;
    static bool primeraVez = true;
    if (!primeraVez && !avisoPisoton) {
      const struct { const char *nombre; float a, b; } fijos[] = {
          {"el contraste", vezAnterior.contrast, ui.tune.contrast},
          {"la escala de la correccion A", vezAnterior.corrAScale, ui.tune.corrAScale},
          {"el crosstalk que sigue a la pantalla", vezAnterior.xtalkDyn, ui.tune.xtalkDyn}};
      for (const auto &c : fijos) {
        if (c.a == c.b) continue;
        avisoPisoton = true;
        std::fprintf(stderr, "[aviso] algo pise los numeros de la trama entre cuadros: %s valia %.6f y ahora vale %.6f "
                             "(con el contraste o el filtro a 0 el cuadro sale gris o sin trama)\n",
                     c.nombre, c.a, c.b);
        break;
      }
      const float todos[] = {ui.tune.filterSlope, ui.tune.xtalkFac, ui.tune.contrast, ui.tune.corrAScale,
                             ui.tune.pitch, ui.tune.align, ui.tune.conv, ui.tune.rampaDX, ui.tune.rampaDY,
                             ui.tune.ganFondo, ui.tune.ganFrente, ui.tune.empFondo, ui.tune.empFrente,
                             ui.tune.planos};
      for (float v : todos) {
        if (std::isfinite(v)) continue;
        avisoPisoton = true;
        std::fprintf(stderr, "[aviso] un numero de la trama se volvio loco (%g): el sombreador con eso no dibuja nada "
                             "util y el cuadro sale gris\n", v);
        break;
      }
    }
    primeraVez = false;
    /* --fixed-map: measuring the relief with a map we already know (the one --dump writes, or the one from `spatialhub depthmap
       foto.png`), without a network and without sitting in front of the panel. It is uploaded only once and left still:
       that way the difference between two passes of the same order is only what was changed. */
    if (!opts.mapaFijo.empty()) {
      static std::vector<uint8_t> mfMapa;
      static int mfW = 0, mfH = 0;
      static bool mfIntentado = false;
      if (!mfIntentado) {
        mfIntentado = true;
        std::string errmf;
        if (leerPgm(opts.mapaFijo, mfW, mfH, mfMapa, &errmf)) {
          unsigned hist[256] = {0};
          unsigned niveles = 0;
          double suma = 0.0;
          for (uint8_t v : mfMapa) { hist[v]++; suma += (double)v; }
          for (unsigned q : hist) if (q) niveles++;
          std::printf("[mapa fijo] %s · %d x %d · %u niveles · media %.1f (sin red)\n",
                      opts.mapaFijo.c_str(), mfW, mfH, niveles, suma / (double)mfMapa.size());
        } else {
          std::fprintf(stderr, "[mapa fijo] %s\n", errmf.c_str());
        }
      }
      if (!mfMapa.empty()) {
        std::string errmf;
        /* ODYSSEYVK_GUIA_PNG (workshop, v0.89): with the fine edges, the image this map is supposed to have come from. Its
           colours travel with the map, as in a real session (see afinar() in weave.frag); giving an image other than the
           drawn one, what happens after a shot change is tested, when the map is still of the previous shot. */
        std::vector<uint8_t> conGuia;
#ifdef HAVE_PNG
        if (const char *gp = entornoOdyssey("ODYSSEYVK_GUIA_PNG")) {
          int gw = 0, gh = 0;
          std::vector<uint8_t> gpx;
          if (g_cantosFinos && pngLoadRGBA(gp, gw, gh, gpx) && gw > 0 && gh > 0) {
            conGuia.resize((size_t)mfW * (size_t)mfH * 4);
            for (int y = 0; y < mfH; y++)
              for (int x = 0; x < mfW; x++) {
                const int sx = std::min(gw - 1, (int)(((double)x + 0.5) * gw / mfW));
                const int sy = std::min(gh - 1, (int)(((double)y + 0.5) * gh / mfH));
                const uint8_t *s = &gpx[((size_t)sy * (size_t)gw + (size_t)sx) * 4];
                uint8_t *d = &conGuia[((size_t)y * (size_t)mfW + (size_t)x) * 4];
                d[0] = mfMapa[(size_t)y * (size_t)mfW + (size_t)x];
                d[1] = s[0], d[2] = s[1], d[3] = s[2];
              }
            std::printf("[mapa fijo] con los colores de %s (%d x %d)\n", gp, gw, gh);
          } else {
            std::fprintf(stderr, "[mapa fijo] ODYSSEYVK_GUIA_PNG: %s no se pudo leer (o los cantos no son los finos)\n", gp);
          }
        }
#endif
        {   /* workshop (v1.45): ODYSSEYVK_EXACT_DEPTH=2, the fixed map counts as the game's own depth */
          const char *e = std::getenv("ODYSSEYVK_EXACT_DEPTH");
          const float x = e ? (float)std::atof(e) : 1.0f;
          wv.setExactDepth(x >= 2.0f && x < 5.0f ? x : 1.0f);
        }
        const bool subido = conGuia.empty() ? wv.setDepthMap(mfMapa.data(), mfW, mfH, &errmf)
                                            : wv.setDepthMapGuia(conGuia.data(), mfW, mfH, &errmf);
        if (subido) {
          depthObservers.submit(SHP_DEPTH_FIXED, mfMapa, mfW, mfH, depthObservationBlocked);
          mfMapa.clear();
        } else std::fprintf(stderr, "[mapa fijo] upload failed: %s\n", errmf.c_str());
      }
    }
    /* in legacy mode, if the camera lost the face the lattice is dropped and the video is seen as it is: without anyone
       watching, the relief is of no use and what bothers is the lattice on top. */
    const bool caraPerdida = opts.legado && ui.hud.state().legado && tramaCortada;
    const bool waitingForOptics = rig.waitingForFirstFrame();
    t.weave = ui.tune.weave && ui.hud.state().weaveOn && !caraPerdida && !waitingForOptics;
    t.swapLR = ui.tune.swapLR;
    t.topBottom = ui.tune.topBottom;
#ifdef HAVE_CAPTURE
    if (traceFrames) {
      const std::array<int, 5> mode{t.weave, t.topBottom, fbW, fbH, hz};
      if (tracedMode[2] && tracedMode != mode)
        frameTrace.begin(frame_trace::Mode, "mode-applied", frame_trace::Clock::now());
      tracedMode = mode;
    }
#endif
    t.filterSlope = ui.oemOn ? 10.0f : ui.tune.filterSlope;   /* (v1.48) the OEM mode's, Samsung's: the other eye does not come through */
    t.align = ui.tune.align;
    t.pitch = ui.tune.pitch;
    t.xtalkDyn = ui.tune.xtalkDyn;
    t.contrast = ui.tune.contrast;
    t.corrAScale = ui.tune.corrAScale;
    /* ramps of the `[` `]` `;` `'` keys and one eye's pattern (`b`). Until v0.59 these three were not copied: the keys
       changed `estado`'s number but the Vulkan lattice went on with serve.conf's ramp alone, and `b` did nothing. (The dump
       with ODYSSEYVK_PRUEBA did not see it because the probe comes in through the environment, not through this copy.) */
    t.rampaDX = ui.tune.rampaDX;
    t.rampaDY = ui.tune.rampaDY;
    t.unOjo = ui.tune.unOjo;
    /* layers: how much the relief is stretched on each side of the support plane (j/k and u/i keys) and how far that whole
       band is displaced from its plane (h/l and y/o) */
    t.ganFondo = ui.tune.ganFondo;
    t.ganFrente = ui.tune.ganFrente;
    t.empFondo = ui.tune.empFondo;
    t.empFrente = ui.tune.empFrente;
    t.capaTocada = ui.tune.capaTocada;
    const Hud::State &st = ui.hud.state();
    t.conv = ui.convBase + (float)st.popout / 50.0f * 0.004f;
    vezAnterior = t;
    wv.setDepthShift(((float)st.depth - 50.0f) / 50.0f * 0.004f);
    /* ---- split video: the player's bar, in one piece (v0.81; see barra.h) ---- Every six new frames (or every 0.2 s if
       the video is still) the frame's small copy is brought down (the converter's same one) and the rows where the two
       halves do not match are looked for: there the player painted its bar across and those rows are woven in 2D with the
       whole frame. `barra_2d = no` in serve.conf turns it off; `barra_2d = entera` leaves those rows as they come (the
       strip from v0.81 to v0.89, with the video's two halves behind the bar). */
#ifdef HAVE_ORT
    static DetectorTipo videoFormat;
    static bool readingFormat = false;
    static std::vector<uint8_t> formatFrame;
    static int normalDepth = 55, normalPopout = 50;
    static uint64_t sampledFormatFrame = 0;
    Hud::State &videoHud = ui.hud.state();
    const bool watchFormat = opts.detectar && !opts.desktop && !ui.modoTocado && !videoHud.pastilla2D &&
                             videoHud.weaveOn && !videoHud.ask && !ui.modoPedido &&
                             (videoFormat.format != 0 || videoHud.modo3d == 1);
    videoFormat.activo = watchFormat;
    auto checkVideoFormat = [&](const std::vector<uint8_t> &pixels, int size, const DetectorBarra::Medida *bar = nullptr) {
      if (!videoFormat.due(now) || sampledFormatFrame == lastFrameCount) return;
      sampledFormatFrame = lastFrameCount;
      const bool matches = bar ? bar->dividido : sideBySideCentreMatches(pixels.data(), size, size);
      int detected = 0;
      if (!videoFormat.muestra(pixels.data(), size, now, detected, matches)) return;
      const int mode = detected == 0 ? 1 : detected == 2 && ui.suavizado && !ui.suavizadoAuto ? 3 : 2;
      if (detected != 0) {
        normalDepth = videoHud.depth;
        normalPopout = videoHud.popout;
        if (mode == 2) videoHud.depth = 50, videoHud.popout = 0;
      } else {
        videoHud.depth = normalDepth;
        videoHud.popout = normalPopout;
      }
      ui.tune.topBottom = detected == 4;
      ui.modoPedido = mode;
      ui.inputChanged = true;
    };
#endif
    {
      static const bool kBarra = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_BARRA_2D");
        return !(e && (e[0] == '0' || e[0] == 'n' || e[0] == 'N'));
      }();
      static const bool kFranjaEntera = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_BARRA_2D");
        return e && (e[0] == 'e' || e[0] == 'E');
      }();
      wv.setFranjaEntera(kFranjaEntera);
      static DetectorBarra detector;
      /* (v1.18) and whether the split one is «full» (each image at its size, with bands): proporcion.h.
         ODYSSEYVK_PROPORCION=0 leaves it as before; a number from 1 to 2 sets it by hand, without looking (2 = a 32:9) */
      static DetectorProporcion proporcion;
      static DetectorApretado apretadoDet;   /* (v1.18) and whether they come unsqueezed even if they fill the frame: apretado.h */
      static float proporcionPuesta = 0.0f;
      static std::string tituloVisto;
      static bool hayTitulo = false;
      static double ultimoTitulo = -10.0, ultimaForma = -10.0;
      static const float kProporcionFija = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_PROPORCION");
        const double v = e ? std::atof(e) : 0.0;
        return (float)((v >= 1.0 && v <= 2.0) ? v : 0.0);
      }();
      static const bool kProporcion = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_PROPORCION");
        return kProporcionFija == 0.0f && !(e && (e[0] == '0' || e[0] == 'n' || e[0] == 'N'));
      }();
      static std::vector<uint8_t> chica;
      /* (v1.18) and the box the player paints above the bar (the thumbnail on hovering the times): recuadro.h.
         ODYSSEYVK_RECUADRO=0 leaves it as before */
      static DetectorRecuadro recuadro;
      static bool habiaRecuadro = false;
      static const bool kRecuadro = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_RECUADRO");
        return !(e && (e[0] == '0' || e[0] == 'n' || e[0] == 'N'));
      }();
      static int cuentaBarra = 0, guardados = 0;
      static double ultimoAnalisis = -1.0, ultimoGuardado = -1.0, parteDesde = -1.0;
      static bool barraFallo = false, avisoNoDividido = false, habiaBarra = false;
      static int fallosBarra = 0;
      /* the report every 20 s: without it there is no knowing, reading the log, whether the detector saw nothing or there
         was nothing to see */
      static int pAnalisis = 0, pConBanda = 0, pNoDividido = 0;
      static float pCentroMin = 1e9f, pCentroMax = 0.0f, pMaxAbajo = 0.0f, pMaxArriba = 0.0f;
      /* and how far the video itself separates its two images (one measurement per second, v0.83) */
      static std::vector<float> sepNormal, sepCerca, sepLejos;
      static double ultimaSeparacion = -1.0;
      /* the window brings two images side by side: either they are woven as they are (without a converter) or the converter
         works with the left one alone (the smoothed one). In the smoothed one it is also valid with the 3D off: there the
         2D is the left image stretched and the bar would come out halved. */
      const bool fuenteDividida = !opts.desktop && (wv.mediaFuente() || (!ui.convInfo && !wv.converterOn()));
      const bool dividido = kBarra && (st.weaveOn || wv.mediaFuente()) && !st.ask && fuenteDividida &&
                            !ui.tune.topBottom && opts.mapaFijo.empty();
      if (dividido && kProporcionFija > 0.0f) wv.setProporcion(kProporcionFija);
      if (!dividido) {
        if (habiaBarra) {
          habiaBarra = false;
          std::printf("[barra] ya no es video dividido: se quitan las filas en 2D\n");
          std::fflush(stdout);
        }
        detector.olvidar();
        if (proporcion.completo) {
          std::printf("[proporcion] ya no es video dividido: cada vista vuelve a su tamano de siempre\n");
          std::fflush(stdout);
        }
        proporcion.olvidar();
        apretadoDet.olvidar(), tituloVisto.clear(), hayTitulo = false, ultimoTitulo = -10.0;
        ui.proporcionMano = 0;
        proporcionPuesta = 0.0f;
        wv.setProporcion(0.0f);
        recuadro.olvidar(), habiaRecuadro = false;
        wv.setRecuadro(0.0f, 0.0f, 0.0f, 0.0f);
        cuentaBarra = 0;
        parteDesde = -1.0;
        wv.setFilas2D(0.0f, 0.0f);
      } else if (!barraFallo && wv.hasSource() &&
                 ((newSource && ++cuentaBarra >= (habiaRecuadro ? 2 : 6)) || now - ultimoAnalisis >= 0.2)) {
        /* (with `hasSource`: the 0.2 s clock does not wait for a new frame, and before the first frame there is nothing to
           bring down) */
        cuentaBarra = 0;
        ultimoAnalisis = now;
        std::string eb;
        if ((wv.converterReady() || wv.prepareConverter(518, &eb)) && wv.readSmall(chica, &eb, true)) {
          const int lado = wv.converterSize();
          fallosBarra = 0;
          DetectorBarra::Medida med;
          /* (v1.18) first the player's box: the lattice is told about it and it is erased from the copy, so that its rows
             are not taken for a bar. With it up it is looked at more often (above): it moves with the mouse */
          if (kRecuadro) {
            const Recuadro rc = recuadro.analizar(chica.data(), lado);
            if (rc.hay) {
              /* one more point on each side; below, room for the time it has underneath, and above for the line YouTube now
                puts on top («Arrastra hacia arriba para una busqueda mas precisa»; MEASURED on 29 Nov: text and time fit in
                2.7 % of the height on each side and do not go beyond the thumbnail's width). Without that room, the text's
                rows were taken for a bar and the 2D strip went up that far */
              const float m = 1.0f / (float)lado;
              wv.setRecuadro(rc.x0 - m, rc.y0 - 0.034f, rc.x1 + m, rc.y1 + 0.034f);
              Recuadro borrar = rc;
              borrar.y0 -= 0.034f, borrar.y1 += 0.034f;
              DetectorRecuadro::limpiar(chica, lado, borrar);
            } else {
              wv.setRecuadro(0.0f, 0.0f, 0.0f, 0.0f);
            }
            if (rc.hay != habiaRecuadro) {
              habiaRecuadro = rc.hay;
              if (rc.hay)
                std::printf("[recuadro] el reproductor pinto una miniatura sobre el video dividido (de %.1f a %.1f %% del ancho y de "
                            "%.1f a %.1f %% del alto): se quita de las dos vistas y se pone tal cual\n",
                            100.0 * rc.x0, 100.0 * rc.x1, 100.0 * rc.y0, 100.0 * rc.y1);
              else
                std::printf("[recuadro] se fue\n");
              std::fflush(stdout);
            }
          }
          const Filas2D f = detector.analizar(chica.data(), lado, lado, now, &med);
#ifdef HAVE_ORT
          if (watchFormat && videoFormat.format != 0) checkVideoFormat(chica, lado, &med);
#endif
          wv.setFilas2D(f.arriba, f.abajo);
          if (kProporcion && proporcion.analizar(chica.data(), lado, fbH > 0 ? (float)fbW / (float)fbH : 16.0f / 9.0f, now)) {
            if (proporcion.completo)
              std::printf("[proporcion] video dividido completo (la imagen ocupa el %.0f %% del alto, entre franjas): cada vista se "
                          "agranda %.2f veces para verse a su proporcion\n",
                          100.0 * proporcion.altoPropuesto, proporcion.cuanto);
            else
              std::printf("[proporcion] las franjas se llenaron de imagen: cada vista vuelve a su tamano de siempre\n");
            std::fflush(stdout);
          }
          /* (v1.18) and those that fill the frame but bring their two images unsqueezed (apretado.h): the video's title
             every 3 s, the image's shape every 1.2 s (in an undistorted copy) and what was clicked by hand */
          if (kProporcion) {
            const float aspectoV = fbH > 0 ? (float)fbW / (float)fbH : 16.0f / 9.0f;
            if (now - ultimoTitulo >= 3.0) {
              ultimoTitulo = now;
              std::string t;
              /* (workshop) ODYSSEYVK_PROPORCION_TITULO=texto: that title, without asking the browser («-» = without a
                 title) */
              static const char *kTituloTaller = entornoOdyssey("ODYSSEYVK_PROPORCION_TITULO");
              if (kTituloTaller && std::string(kTituloTaller) != "-") t = kTituloTaller;
              const bool hay = kTituloTaller ? !t.empty() : (media.playerFound() && media.titulo(&t));
              if (hay != hayTitulo || t != tituloVisto) {
                hayTitulo = hay, tituloVisto = t;
                apretadoDet.titulo(t);
                /* (the title is not written: the log may end up in a report) */
                std::printf("[proporcion] video nuevo: su titulo %s\n", !hay ? "no se pudo leer" : apretadoDet.pista > 0 ? "dice que las imagenes vienen sin apretar"
                                                                       : apretadoDet.pista < 0 ? "dice que vienen apretadas (medio SBS)" : "no dice como vienen las imagenes");
                std::fflush(stdout);
              }
            }
            if (ui.proporcionMano == 0 && !proporcion.completo && now - ultimaForma >= 1.2) {
              ultimaForma = now;
              static std::vector<uint8_t> igual;
              std::string ei;
              if (wv.readSmall(igual, &ei, true, (float)lado * aspectoV)) {
                int ya = 0, yb = lado;
                proporcion.altoImagen(lado, &ya, &yb);
                const int mitad = std::min(lado, (int)std::lround((double)lado * aspectoV * 0.5));
                const int antes = apretadoDet.estado;
                if (apretadoDet.muestra(apretado::medir(igual.data(), lado, 3, mitad - 3, ya + 3, yb - 3), now)) {
                  std::printf("[proporcion] por la imagen (%zu escenas, media %+.2f, oblicuos %.2f): las dos imagenes vienen %s\n", apretadoDet.lr.size(),
                              apretadoDet.media, apretadoDet.oblicuos, apretadoDet.estado == 2 ? "sin apretar" : antes == 2 ? "apretadas, no como se creia" : "apretadas");
                  std::fflush(stdout);
                }
              }
            }
            float quiere = 0.0f;
            if (ui.proporcionMano != 2) {
              if (proporcion.completo) quiere = proporcion.cuanto;
              else if (ui.proporcionMano == 1 || apretadoDet.estado == 2) quiere = std::clamp(1.0f / proporcion.altoImagen(lado), 1.0f, 2.0f);
            }
            if (std::fabs(quiere - proporcionPuesta) > 0.012f) {
              proporcionPuesta = quiere;
              wv.setProporcion(quiere);
              if (!proporcion.completo || ui.proporcionMano == 2) {
                if (quiere > 0.0f)
                  std::printf("[proporcion] las dos imagenes vienen sin apretar (%s): cada vista a su proporcion, %.0f %% del ancho\n",
                              ui.proporcionMano == 1 ? "puesto a mano" : apretadoDet.pista > 0 ? "lo dice el titulo" : "lo dice la imagen", 100.0 * quiere / 2.0);
                else
                  std::printf("[proporcion] cada vista, estirada al ancho como siempre\n");
                std::fflush(stdout);
              }
            }
          }
          const bool hay = f.arriba > 0.0f || f.abajo > 0.0f;
          const bool cambio = hay != habiaBarra;
          if (cambio) {
            habiaBarra = hay;
            if (hay)
              std::printf("[barra] el reproductor pinto encima del video dividido: en 2D el %.1f %% de abajo y el "
                          "%.1f %% de arriba (filas %d+%d / %d+%d, residuo %.0f / %.0f, umbral %.0f, centro %.1f)\n",
                          100.0 * f.abajo, 100.0 * f.arriba, med.filasAbajo, med.fuertesAbajo, med.filasArriba,
                          med.fuertesArriba, med.maxAbajo, med.maxArriba, med.umbral, med.centro);
            else
              std::printf("[barra] se fue: todo el cuadro vuelve a 3D\n");
            std::fflush(stdout);
          }
          if (!med.dividido && !avisoNoDividido) {
            avisoNoDividido = true;
            std::printf("[barra] las dos mitades no casan ni en el centro del cuadro (residuo %.0f): este video no "
                        "parece dividido, no se toca ninguna fila\n", med.centro);
            std::fflush(stdout);
          }
          /* the report */
          if (parteDesde < 0.0) parteDesde = now;
          pAnalisis++;
          if (hay) pConBanda++;
          if (!med.dividido) pNoDividido++;
          pCentroMin = std::min(pCentroMin, med.centro), pCentroMax = std::max(pCentroMax, med.centro);
          pMaxAbajo = std::max(pMaxAbajo, med.maxAbajo), pMaxArriba = std::max(pMaxArriba, med.maxArriba);
          if (med.dividido && now - ultimaSeparacion >= (ui.suavizadoAuto ? 0.25 : 1.0)) {
            ultimaSeparacion = now;
            const Separacion sp = medirSeparacion(chica.data(), lado, lado);
            if (sp.valida) {
              sepNormal.push_back(sp.normal);
              sepCerca.push_back(sp.cerca);
              sepLejos.push_back(sp.lejos);
            }
            /* Automatic smoothing (v0.88). The split video is woven with its own relief while it fits; as soon as the
               nearest or the farthest exceeds 8 mm of separation (twice what this panel's converter gives) it goes to the
               smoothed one, and it goes back when it has spent 4 s in a row below 5 mm. The two thresholds and the wait are
               so that it does not dance. */
            if (ui.suavizadoAuto && sp.valida && ui.hud.state().modo3d >= 2 && ui.hud.state().weaveOn && !ui.modoPedido) {
              static double cabeDesde = -1.0, cambioEn = -100.0;
              const float peor = std::max(sp.cerca, -sp.lejos);
              Hud::State &hs = ui.hud.state();
              if (peor > 8.0f / 598.0f) {
                cabeDesde = -1.0;
                if (hs.modo3d == 2 && now - cambioEn >= 1.0) {
                  ui.modoPedido = 3;
                  cambioEn = now;
                  std::printf("[relieve] el video separa %.0f mm: se pasa solo al suavizado\n", 598.0 * peor);
                  std::fflush(stdout);
                }
              } else if (peor < 5.0f / 598.0f) {
                if (cabeDesde < 0.0) cabeDesde = now;
                if (hs.modo3d == 3 && now - cabeDesde >= 4.0 && now - cambioEn >= 4.0) {
                  ui.modoPedido = 2;
                  hs.depth = 50, hs.popout = 0;   /* without the converter's push */
                  cambioEn = now;
                  std::printf("[relieve] el video vuelve a caber (%.0f mm): otra vez con su propio relieve\n", 598.0 * peor);
                  std::fflush(stdout);
                }
              } else {
                cabeDesde = -1.0;
              }
            }
          }
          if (now - parteDesde >= 20.0) {
            std::printf("[barra] 20 s: %d analisis · centro %.1f..%.1f · residuo maximo abajo %.0f, arriba %.0f · con "
                        "banda %d %% del tiempo · no dividido %d %%\n", pAnalisis, pCentroMin, pCentroMax, pMaxAbajo,
                        pMaxArriba, 100 * pConBanda / std::max(1, pAnalisis), 100 * pNoDividido / std::max(1, pAnalisis));
            if (sepNormal.size() >= 3) {
              /* in millimetres of THIS panel (27 inches, 598 mm wide): the normal one is the median of the measurements,
                 and for the nearest and the farthest the second measurement from each end is taken, so that a single odd
                 second does not rule */
              const double mm = 598.0;
              std::sort(sepNormal.begin(), sepNormal.end());
              std::sort(sepCerca.begin(), sepCerca.end());
              std::sort(sepLejos.begin(), sepLejos.end());
              std::printf("[relieve] el video dividido separa sus dos imagenes: lo normal %+.1f mm · lo mas cercano "
                          "%+.1f mm · lo mas lejano %+.1f mm (%d medidas; el conversor de este panel no pasa de 4 mm)%s\n",
                          mm * sepNormal[sepNormal.size() / 2], mm * sepCerca[sepCerca.size() - 2], mm * sepLejos[1],
                          (int)sepNormal.size(), wv.mediaFuente() ? " · ahora en suavizado" : "");
            }
            sepNormal.clear(), sepCerca.clear(), sepLejos.clear();
            std::fflush(stdout);
            parteDesde = now;
            pAnalisis = pConBanda = pNoDividido = 0;
            pCentroMin = 1e9f, pCentroMax = pMaxAbajo = pMaxArriba = 0.0f;
          }
          /* `spatialhub ctl player-bar save [N]`: leaves the next N small copies in ~/.local/state/odysseyvk/barra (each time
             the band is set or removed, and if not one per second), to tune the detector with the player's real frames. */
          if (g_barraGuardar > 0 && (cambio || now - ultimoGuardado >= 1.0)) {
            ultimoGuardado = now;
            const std::string dir = ajuste::rutaBarra();
            ::mkdir(dir.c_str(), 0700);
            char nombre[96];
            std::snprintf(nombre, sizeof nombre, "/%03d-%s.ppm", guardados++,
                          cambio ? (hay ? "se-pone" : "se-quita") : (hay ? "con-banda" : "sin-banda"));
            if (FILE *fp = std::fopen((dir + nombre).c_str(), "wbe")) {
              std::fprintf(fp, "P6\n%d %d\n255\n", lado, lado);
              for (size_t p = 0; p < (size_t)lado * (size_t)lado; p++) std::fwrite(chica.data() + p * 4u, 1, 3, fp);
              std::fclose(fp);
              std::printf("[barra] guardada %s%s (quedan %d)\n", dir.c_str(), nombre, g_barraGuardar - 1);
              std::fflush(stdout);
            }
            g_barraGuardar--;
          }
        } else {
          /* a lone failure does not turn the detector off; five in a row do, and it is said once */
          if (++fallosBarra >= 5) {
            barraFallo = true;
            std::fprintf(stderr, "[barra] no se pudo leer la copia chica del cuadro (5 veces seguidas): %s · el "
                                 "detector de la barra se apaga en esta sesion\n", eb.c_str());
          }
        }
      }
    }
#ifdef HAVE_ORT
    /* converter of normal video to 3D: reducing the image on the card, bringing it down (1 MB), running the network and
       uploading the map again. It is done every opts.convEach frames and only when the compositor sent a new frame: the
       network takes ~7 ms and the budget per frame in 3D mode is around 8 ms. */
    /* (v1.18) In ShaderHub the depth only serves the effects: without any set one that reads it, the network does not run
       (there are no two views to take out) and the card stays for the game. It is said on stopping and on coming back */
    bool redHaceFalta = true;
    if (esShaderHub) {
      redHaceFalta = wv.efectosConProfundidad() || ui.verProfundidad || ui.compactDepth;
#ifdef HAVE_CAPTURE
      if (!redHaceFalta) redHaceFalta = neuralStage.wantsDepth(neuralContent());
#endif
      if (redHaceFalta && convPendiente) {   /* the first time it is needed: it is loaded now */
        convPendiente = false;
        std::string e;
        const double t0 = glfwGetTime();
        if ((!red.ready() && !arrancarRed(convGpu, &e)) || !wv.prepareConverter(red.size(), &e)) {
          std::fprintf(stderr, "[conversor] ShaderHub: depth unavailable (%s)\n", e.c_str());
          std::fflush(stderr);
        } else {
          convActivo = true;
          if (red.device() == "CPU" && opts.convEach < 10) cadaConv = 10;   /* as on starting: on the CPU it takes ~150 ms */
          std::printf("[conversor] ShaderHub: depth ready for effects and preview (%.0f ms, %s, every %d frames)\n",
                      (glfwGetTime() - t0) * 1000.0, red.device().c_str(), cadaConv);
          std::fflush(stdout);
        }
      }
      static int dicha = -1;
      if (convActivo && dicha != (redHaceFalta ? 1 : 0)) {
        dicha = redHaceFalta ? 1 : 0;
        std::printf("[conversor] ShaderHub: depth %s\n", redHaceFalta ? "requested" : "idle");
        std::fflush(stdout);
      }
    }
    if (readingFormat) {
      if (wv.tomarChico(formatFrame)) {
        readingFormat = false;
        if (watchFormat) checkVideoFormat(formatFrame, wv.converterSize());
      } else if (!wv.chicoPendiente()) {
        readingFormat = false;
      }
    }
    // The normal converter's sample contains the whole frame. Split modes may need their own asynchronous copy.
    if (watchFormat && !ui.modoPedido && videoFormat.format != 0 && newSource && videoFormat.due(now) &&
        !wv.chicoPendiente() && wv.converterReady()) {
      std::string error;
      readingFormat = wv.pedirChico(&error, nullptr, true);
    }
    /* (2.7.9) «Caras con detalle»: faces in what is shown, on the same small copy as the depth's (face_watch.h). While the
       depth reads it, the depth's own copies are looked at too (below); else one is asked for here, ten times a second */
    const bool depthCopies = !readingFormat && convActivo && redHaceFalta && red.ready() && wv.converterReady();
    const int faceContent = opts.desktop ? 0 : ui.gameRelief() ? 2 : 1;
    const double faceAspect = wv.fuenteAlto() > 0 ? (double)wv.fuenteAncho() / wv.fuenteAlto() : 16.0 / 9.0;
    {
      static bool facesAsked = false;
      static std::vector<uint8_t> faceCopy;
      if (depthCopies || readingFormat) {
        facesAsked = false;   /* the depth's request is the one in the air: never taken from it */
      } else if (facesAsked) {
        if (wv.tomarChico(faceCopy)) {
          facesAsked = false;
          facewatch::offer(faceCopy.data(), wv.converterSize(), wv.converterSize(), faceAspect, faceContent, faceContent == 2 ? ui.effectProfile() : std::string(), now);
        } else if (!wv.chicoPendiente()) {
          facesAsked = false;
        }
      } else if (!opts.desktop && wv.hasSource() && facewatch::due(now, neuralStage.wantsFaces(faceContent), faceContent == neuralviewer::Game, ui.effectProfile())) {
        std::string ferr;
        if ((wv.converterReady() || wv.prepareConverter(518, &ferr)) && wv.pedirChico(&ferr)) facesAsked = true;
      }
    }
    if (depthCopies) {
      if (std::getenv("ODYSSEY_CONV")) {
        static long long dep = 0;
        if (++dep % 200 == 0)
          std::printf("[conv-debug] t=%.2f ultima=%.2f salto=%d cada=%d fuente=%d nuevo=%d hechas=%lld fallos=%lld\n",
                      now, ultimaEstim, convSalto, opts.convEach, wv.hasSource() ? 1 : 0, newSource ? 1 : 0,
                      convHechas, convFallos);
      }
      /* with the video still there is no need to repeat the network, but we do not want a frozen map if the frame does not
         change either: at most once every half second */
      /* with the network in its thread we only launch a new estimation once the previous one was uploaded */
      /* The frames are counted from the previous LAUNCH (v0.69). Before, they were only counted with the thread free, so
         that three frames of waiting were added to what the network took and ~13 maps per second came out instead of the
         30-40 that fit. */
      if (newSource && convSalto < 1000) ++convSalto;
      /* Cap on maps per second (v0.70). Until v0.68 ~6 per second came out without anyone having chosen it: the drawing
         thread stopped for 86 ms in each estimation. On removing those stops (v0.69) they became 20 with 60-frame video,
         and Rodolfo saw «una sacudida leve de lado a lado»: each map brings some noise from the network, and with three
         times the maps that noise stops being a slow drift and becomes a shake. MEASURED with real video
         (tools/mide_temblor.py): the map's swings go from 0.34 to 0.86 px per second (ship) and from 0.32 to 0.76 (balloon)
         on going from 6 to 25 maps per second. It goes back to 6 by default, now chosen and changeable: ODYSSEYVK_MAPAS_SEG
         / `mapas_por_segundo` in serve.conf (2..60). The drawing stays at 120. */
      static const double kIntervaloMapas = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_MAPAS_SEG");
        std::string s = e ? e : "";
        for (char &c : s)
          if (c == ',') c = '.';
        const double v = s.empty() ? 6.0 : std::atof(s.c_str());
        return 1.0 / ((v >= 2.0 && v <= 60.0) ? v : 6.0);
      }();
      /* (v1.30) WITH THE GAME'S DEPTH, MORE MAPS. Rodolfo, with Stray in 3D and a capture full of squares next to the posts
         and a stepped outline around the cat: «pero salen estos cuadros». The cap of 6 per second is for the network's
         noise (the above); the game's is exact and does not shake, but at 6 per second it arrives up to 170 ms old, and the
         edges' refining (weave.frag, «fine edges») only bears the map being one point of its own behind the image (7
         pixels): with the camera or the character moving at 165 frames per second it goes tens of pixels behind, the edge
         is not found and what is seen is the map's grid (518 points: one square every 7 x 4 pixels) and the old silhouette
         next to the new one. Making the game's map costs 10 ms of CPU in its thread (their log: «6.0 mapas/s de 10.1 ms (en
         la CPU)»): by default 24 per second go, four times more. ODYSSEYVK_MAPAS_SEG_JUEGO / `mapas_por_segundo_juego` in
         serve.conf (2..60) */
      static const double kIntervaloJuego = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_MAPAS_SEG_JUEGO");
        std::string s = e ? e : "";
        for (char &c : s)
          if (c == ',') c = '.';
        const double v = s.empty() ? 24.0 : std::atof(s.c_str());
        return 1.0 / ((v >= 2.0 && v <= 60.0) ? v : 24.0);
      }();
      const double intervaloMapas = red.usandoJuego() ? std::min(kIntervaloMapas, kIntervaloJuego) : kIntervaloMapas;
      const bool tocaMapa = now - ultimaEstim >= intervaloMapas * 0.97;   /* 3 % of slack for the clock */
      /* (v1.47) WITH THE GAME'S DEPTH, ONE MAP PER DEPTH, WHEN IT SUITS THE IMAGE. Rodolfo, with Raji: «DLSS in movement looks
         terrible». The depth comes out before the image of its frame (the frame generation holds each real frame until the next
         one, and the capture adds its own): some 45 ms with it and 35 without. The edges are refined with the colours of now
         (weave.frag, w = 4), and that only holds while the map and the image are within some 15 ms of each other (SIMULATED,
         with a post at 300 px/s: 3 to 5 % of wrong points next to the edge; at 33 ms, 32). So the map is not made by a clock
         (24 per second, with a wait for the small copy in between: it was 20 to 60 ms old): it starts when the depth comes out
         (`kDelay` later with the frame generation, so that the middle of its life falls on the image), with the last small copy
         that arrived. ODYSSEYVK_DEPTH_DELAY=<ms> fixes the wait; `mapas_por_segundo_juego` is the cap (60 by default here) */
      static uint64_t gameSeq = 0, gameSeqDone = 0;
      static double gameSeqAt = 0.0, smallCopyAt = -10.0;
      static bool smallCopyReady = false;
      static const double kDelayFixed = [] {
        const char *e = entornoOdyssey("ODYSSEYVK_DEPTH_DELAY");
        const double v = e ? std::atof(e) : -1.0;
        return v >= 0.0 && v <= 100.0 ? v / 1000.0 : -1.0;
      }();
      const bool fromGame = !ui.outsideOnly && red.usandoJuego() && gameDepthMode() == GameDepth::kNow;
      bool gameMapDue = false;
      if (fromGame) {
        const uint64_t s = gameDepthSeq();
        if (s != gameSeq) gameSeq = s, gameSeqAt = now;
        const Hud::State::Fg &fgNow = ui.hud.state().fg;
        const double wait = kDelayFixed >= 0.0 ? kDelayFixed : fgNow.enJuego && fgNow.puesta && fgNow.multiplicador > 1 ? 0.010 : 0.0;
        const double cap = std::getenv("ODYSSEYVK_MAPAS_SEG_JUEGO") ? kIntervaloJuego : 1.0 / 60.0;
        /* with nothing new for a while, a map all the same: it is how DepthNet finds out that the depth is gone */
        gameMapDue = (gameSeq != gameSeqDone && now - gameSeqAt >= wait && now - ultimaEstim >= cap * 0.97) || now - ultimaEstim > 0.25;
      }
      /* (v1.26) the small copy is no longer read here waiting for the card (VkWeave::readSmall, the log's «leer»): it is
         asked for, the next frame's order paints it and it is collected some frames later, without waiting */
      static bool chicoPedido = false;
      bool chicoListo = false;
      if (chicoPedido) {
        const double tLee0 = glfwGetTime();
        if (wv.tomarChico(chico, &readyGuide)) {
          chicoPedido = false, chicoListo = true;
          smallCopyReady = true, smallCopyAt = now;
          medLeeMs += (glfwGetTime() - tLee0) * 1000.0;
          medLeeMax = std::max(medLeeMax, (glfwGetTime() - tLee0) * 1000.0);
          medLeeN++;
        } else if (!wv.chicoPendiente()) {
          chicoPedido = false;   /* it was cancelled (another read used its image): it will be asked for again */
        }
      } else if (fromGame) {
        /* the small copy goes on being asked for all the time: it is only for the signs and the stillness of the image */
        if (newSource && wv.hasSource() && now - smallCopyAt >= 1.0 / 70.0) {
          std::string cerr;
          if (wv.pedirChico(&cerr, nullptr, false, currentGameView())) chicoPedido = true;
        }
      } else if (!hiloRed.ocupado && tocaMapa && ((newSource && convSalto >= cadaConv) || now - ultimaEstim > 0.5) &&
                 wv.hasSource()) {
        convSalto = 0;
        ultimaEstim = now;
        std::string cerr;
        if (wv.pedirChico(&cerr, nullptr, false, currentGameView())) {
          chicoPedido = true;
        } else if (++convFallos == 1 || convFallos % 100 == 0) {
          std::fprintf(stderr, "[conversor] no se pudo pedir el cuadro pequeno (%d): %s\n", (int)convFallos, cerr.c_str());
        }
      }
      if (fromGame) chicoListo = smallCopyReady && gameMapDue;
      if (chicoListo && !hiloRed.ocupado) {
        if (fromGame) convSalto = 0, ultimaEstim = now, gameSeqDone = gameSeq;
        std::string cerr;
        const bool leido = chico.size() == (size_t)wv.converterSize() * (size_t)wv.converterSize() * 4u;
        if (leido) {
          if (facewatch::due(now, neuralStage.wantsFaces(faceContent), faceContent == neuralviewer::Game, ui.effectProfile()))   /* (2.7.9) the depth's copy, for the faces too */
            facewatch::offer(chico.data(), wv.converterSize(), wv.converterSize(), faceAspect, faceContent, faceContent == 2 ? ui.effectProfile() : std::string(), now);
          if (watchFormat && videoFormat.format == 0 && !wv.mediaFuente())
            checkVideoFormat(chico, wv.converterSize());
          /* The two planes' hardness can be raised or lowered with `g`/`v` in the middle of the film: it is passed to the
             network right before launching the pass, which is the only moment its thread is free and there are not two
             places touching the same number. */
          red.setPlanos(ui.tune.planos);
          red.setMuestras(ui.tune.muestras);
          red.setPredictCameraTurn(ui.appJuego == "1091500");
          red.setVideoPlayback(!opts.desktop && !ui.outsideOnly && seguroNoJuego(ui));
          red.setPermitirJuego(!ui.outsideOnly && sobreJuego(ui));   /* DLSS's depth, if the layer writes it (v1.13) */
          submittedGuide = readyGuide.sameView(currentGameView()) ? readyGuide : game_depth::GuideCapture{};
          hiloRed.arrancar(&red, chico.data(), wv.converterSize(), textoAncla, wv.converterGain(),
                           apoyoAuto ? -1.0f : wv.converterRef(), sobreJuego(ui), submittedGuide);
        } else if (++convFallos == 1 || convFallos % 100 == 0) {
          std::fprintf(stderr, "[conversor] no se pudo leer el cuadro pequeno (%d): %s\n", (int)convFallos,
                       cerr.c_str());
        }
      }
      float msHecho = 0.0f;
      std::string cerr, errHecho;
      std::vector<uint8_t> mascara;
      int masW = 0, masH = 0;
      float fracTexto = 0.0f;
      std::vector<uint8_t> salRejilla;
      int salLado = 0, rgW = 0, rgH = 0;
      const int estado = hiloRed.recoger(mapa, msHecho, errHecho, &mascara, &masW, &masH, &fracTexto,
                                         &salRejilla, &salLado, &rgW, &rgH);
      const bool obsolete = estado == 1 && red.associatedGameFrame() && !submittedGuide.currentFor(currentGameView());
      if (obsolete || estado < 0) {
        red.invalidateGameAlignment();
      }
      if (estado == 1 && !obsolete) {
        convMs = msHecho;
        g_mapaMs = msHecho;
        g_mapasHechos++;                 /* (v1.16) for the debug view's maps per second */
        g_redMs = red.lastMsRed();
        if (ev.fase == EvalTarjeta::Midiendo) ev.redMs.push_back((float)g_redMs), ev.mapaMs.push_back(msHecho);
        const double tSube0 = glfwGetTime();
        static const bool kExactDepth = [] {   /* ODYSSEYVK_EXACT_DEPTH=0: the cut as before the 1.45, to compare */
          const char *e = std::getenv("ODYSSEYVK_EXACT_DEPTH");
          return !(e && e[0] == '0');
        }();
        // The upload takes its own copy synchronously. Do not retain this
        // reference beyond the current turn or across another job.
        const auto &mapaRG = hiloRed.mapaRG;
        const bool subido = rgW > 0 && mapaRG.size() == (size_t)rgW * (size_t)rgH * 4u
                                ? wv.setDepthMapGuia(mapaRG.data(), rgW, rgH, &cerr)
                                : mapaRG.size() == mapa.size() * 2
                                      ? wv.setDepthMapRG(mapaRG.data(), red.size(), red.size(), &cerr)
                                      : wv.setDepthMap(mapa.data(), red.size(), red.size(), &cerr);
        if (subido) {
          // Observe the processed CPU plane before eye distribution or color guidance.
          depthObservers.submit(red.usandoJuego() ? SHP_DEPTH_GAME : SHP_DEPTH_CONVERTER,
                                mapa, red.size(), red.size(), depthObservationBlocked);
          const float shaderSoft = red.motionSoft();
          // Title screens can use inferred depth even when gameplay uses the game's map.
          const float inferred = ui.gameRelief() && !opts.desktop ? 1.5f : 1.0f;
          wv.setExactDepth(!red.usandoJuego() ? inferred : gameDepthMode() == GameDepth::kNow ? 4.0f + 0.99f * shaderSoft :
                           gameDepthMode() == GameDepth::kBefore ? 3.0f : kExactDepth ? 2.0f : inferred);
        } else {
          red.invalidateGameAlignment();
        }
        /* the debug view (v1.12): this very map's saliency; without it set it is not uploaded */
        if (subido && (wv.verProfundidad() || ui.compactDepth) && salLado > 0) {
          std::string se;
          if (!wv.setSaliencia(salRejilla.data(), salLado, &se)) std::fprintf(stderr, "[depuracion] %s\n", se.c_str());
        }
        medSubeMs += (glfwGetTime() - tSube0) * 1000.0;
        medSubeMax = std::max(medSubeMax, (glfwGetTime() - tSube0) * 1000.0);
        medSubeN++;
        tirRedMs += msHecho;
        tirRedN++;
        if (subido) {
          /* with --dump we also store the first frame's map: it serves to see whether the network is understanding the
             scene well (light = near, dark = far) */
          if (!opts.dumpPath.empty() && (convHechas == 0 || convHechas == 8)) {
            /* we also store what really reaches the network: if the captured window's image is not here, the problem is in
               the small read and not in the model */
            const std::string cp = opts.dumpPath + "-chico.ppm";
            const int cs = wv.converterSize();
            FILE *cf = std::fopen(cp.c_str(), "wb");
            if (cf) {
              std::fprintf(cf, "P6\n%d %d\n255\n", cs, cs);
              for (int yy = 0; yy < cs; yy++)
                for (int xx = 0; xx < cs; xx++)
                  std::fwrite(chico.data() + (((size_t)yy * (size_t)cs + (size_t)xx) * 4), 1, 3, cf);
              std::fclose(cf);
              std::printf("[volcado] %s (%dx%d lo que ve la red, estimacion %lld)\n", cp.c_str(), cs, cs,
                          convHechas + 1);
            }
            const std::string mp = opts.dumpPath + "-profundidad.pgm";
            FILE *pf = std::fopen(mp.c_str(), "wb");
            if (pf) {
              std::fprintf(pf, "P5\n%d %d\n255\n", red.size(), red.size());
              std::fwrite(mapa.data(), 1, mapa.size(), pf);
              std::fclose(pf);
              std::printf("[volcado] %s (%dx%d, estimacion %lld)\n", mp.c_str(), red.size(), red.size(),
                          convHechas + 1);
            }
            /* and the lattice ALREADY with the map set: the dump at the beginning comes out before the first estimation, so
               there the per-eye displacement does not exist yet. This is the only image that lets the applied relief be
               seen and how the edges hold up. */
            if (convHechas == 8) {
              std::vector<uint8_t> trama;
              if (wv.grab(trama, &cerr)) {
                const std::string tp = opts.dumpPath + "-trama-con-mapa.png";
                if (glPngSave(tp, fbW, fbH, trama.data()))
                  std::printf("[volcado] %s (%dx%d con el mapa de profundidad puesto)\n",
                              tp.c_str(), fbW, fbH);
                else
                  std::fprintf(stderr, "[volcado] no se pudo escribir %s\n", tp.c_str());
                /* and the SAME lattice, of the same frame, with the relief completely off. Without that second image there
                  is no way to tell a band the lattice puts from one the map puts: on the panel both look the same. It is
                  turned off and left again as it was, without touching the panel (it is an off-screen frame). */
                const float gan = wv.converterGain(), ref = wv.converterRef();
                wv.setConverter(gan, ref, false);
                std::vector<uint8_t> plano;
                if (wv.grab(plano, &cerr)) {
                  const std::string pp = opts.dumpPath + "-trama-sin-releve.png";
                  if (glPngSave(pp, fbW, fbH, plano.data()))
                    std::printf("[volcado] %s (%dx%d el mismo cuadro sin releve, para comparar)\n",
                                pp.c_str(), fbW, fbH);
                  else
                    std::fprintf(stderr, "[volcado] no se pudo escribir %s\n", pp.c_str());
                } else
                  std::fprintf(stderr, "[volcado] trama sin releve: %s\n", cerr.c_str());
                wv.setConverter(gan, ref, true);
              } else
                std::fprintf(stderr, "[volcado] trama con mapa: %s\n", cerr.c_str());
            }
          }
          /* how much of the map rested: if the number rises too much it is eating texture, and with --volcado we store the
             grid to see exactly what it considered text */
          static float fracAnterior = -1.0f;
          if (textoAncla && (convHechas == 0 || std::fabs(fracTexto - fracAnterior) > 0.03f)) {
            fracAnterior = fracTexto;
            std::printf("[rotulos] apoyados en la pantalla: %.1f%% del mapa %d x %d\n", fracTexto * 100.0f,
                        masW, masH);
            if (!opts.dumpPath.empty() && masW > 0 && masH > 0) {
              const std::string mp2 = opts.dumpPath + "-rotulos.pgm";
              FILE *mf = std::fopen(mp2.c_str(), "wb");
              if (mf) {
                const int es = 8;
                std::fprintf(mf, "P5\n%d %d\n255\n", masW * es, masH * es);
                std::vector<uint8_t> fila((size_t)masW * es);
                for (int yy = 0; yy < masH; yy++) {
                  for (int xx = 0; xx < masW; xx++)
                    for (int k = 0; k < es; k++)
                      fila[(size_t)xx * es + k] = mascara[(size_t)yy * masW + xx];
                  std::fwrite(fila.data(), 1, fila.size(), mf);
                }
                std::fclose(mf);
                std::printf("[volcado] %s (lo que el visor considera texto)\n", mp2.c_str());
              }
            }
          }
          if (red.lastCut() || red.videoReturn()) {
            videoGainUntil = !opts.desktop && !ui.outsideOnly && seguroNoJuego(ui) ? now + 0.24 : -1.0;
            if (red.videoReturn())
              std::printf("[conversor] short video return, restoring the previous depth reference\n");
            else
              std::printf("[conversor] scene change (%ld), updating depth scale and support\n", red.cutCount());
          }
          if (convHechas == 0) marcaArranque("primer mapa");
          if (++convHechas == 1 || convHechas % 150 == 0)
            std::printf("[conversor] profundidad en %.1f ms con %s (cuadro %lld)\n", convMs,
                        red.device().c_str(), (long long)convHechas);
          if (convHechas == 2 || convHechas % 60 == 0)
            std::printf("[conversor] apoyo %d%% del rango de profundidad (cortes %ld, mapa %d x %d)\n",
                        (int)(red.autoPlane() * 100.0f), red.cutCount(), wv.converterSize(), wv.converterSize());
          std::fflush(stdout);
        } else {
          /* if it fails, say so instead of staying mute: it is almost always the frame that did not get imported, and it is
             worth seeing it in the log */
          if (++convFallos == 1 || convFallos % 100 == 0)
            std::fprintf(stderr, "[conversor] fallo (%d): %s\n", (int)convFallos, cerr.c_str());
          if (!convHechas) {
            std::fprintf(stderr, "[conversor] %s\n", cerr.c_str());
            convActivo = false;   /* do not insist frame after frame with the same failure */
            sinConversor("no depth map could be given to the weave");
          }
        }
      } else if (estado == -1) {
        if (++convFallos == 1 || convFallos % 100 == 0)
          std::fprintf(stderr, "[conversor] fallo (%d): %s\n", (int)convFallos, errHecho.c_str());
        if (!convHechas) {
          std::fprintf(stderr, "[conversor] %s\n", errHecho.c_str());
          convActivo = false;   /* the network gave not a single one: do not keep trying it each frame */
          sinConversor("the depth network gave no map");
        }
        /* (3.2.40) The network's own process ended under a session that was converting (killed, the card reset, it stopped
           answering): it is started again, at most three times in a session and not twice within ten seconds, so that a
           network that keeps dying is left alone. Until then the picture keeps its last map */
        if (convHechas && red.workerGone() && netRestarts < 3 && glfwGetTime() - netRestartAt > 10.0) {
          hiloRed.esperar();
          netRestarts++, netRestartAt = glfwGetTime();
          std::string again;
          const std::string model = red.modelPath();
          if (red.cambiar(model, &again, true)) {
            std::printf("[conversor] the network's process was gone: started again (%d of 3 in this session)\n", netRestarts);
          } else {
            /* (3.2.42) no network now, and none will ask again: a map that no longer follows the picture is worse than none */
            std::fprintf(stderr, "[conversor] the network's process was gone and could not be started again: %s\n", again.c_str());
            convActivo = false, g_netProcess.clear();
            sinConversor("the depth network's process ended and did not start again");
          }
          if (red.ready()) g_modeloEnUso = red.modelPath(), g_tarjetaEnUso = descTarjeta();
          std::fflush(stdout);
        } else if (convHechas && red.workerGone() && netRestarts >= 3 && convActivo) {
          /* it keeps dying: a picture that moves over a map that no longer follows it is worse than no relief */
          std::fprintf(stderr, "[conversor] the network's process ended %d times in this session: the converter is off until the next one\n", netRestarts + 1);
          convActivo = false, g_netProcess.clear();
          sinConversor("the depth network's process keeps ending");
        }
      }
      /* the two usual sliders rule here: "3D Depth" sets the plane that stays still and "3D Popout" how far the left and
         right views are separated */
      /* "3D Salida" (relief) rules here: 0 leaves the image flat and with 50 the two views are separated as far as the
         Samsung program does (see gananciaRelieve). Before changing the curve: with 50 px of separation it was not noticed
         and with 98 it bothered the eyes. */
      /* performance mode without a network (experimental branch): the relief between the eyes, exaggerated by
         ODYSSEYVK_SIN_RED_RELIEVE (x1..x3), and the per-eye caps enlarged by the same */
      // Only 3D tuning controls write the relief presets. Flat image depth reads the configured mix.
      if (!shRend) {
        Hud::State &hs = ui.hud.state();
        /* stores the four set values in serve.conf: the panel and the next session start with them */
        auto guardaRend = [&](const char *que) {
          auto conComaV = [](double v) {
            char b[32];
            std::snprintf(b, sizeof b, "%.2f", v);
            for (char *q = b; *q; q++)
              if (*q == '.') *q = ',';
            return std::string(b);
          };
          std::string e;
          ajuste::fijarEnServeConf("exp_sin_red_mezcla", conComaV(red.mezcla()), &e);
          ajuste::fijarEnServeConf("exp_sin_red_relieve", conComaV(exGanancia), &e);
          ajuste::fijarEnServeConf("exp_sin_red_topes", conComaV(exTopes), &e);
          ajuste::fijarEnServeConf("exp_sin_red_paralaje", conComaV(exParalaje), &e);
          std::printf("[rendimiento] %s: mezcla %.0f %% · relieve x%.2f · topes x%.2f (+%.1f / -%.1f px) · paralaje x%.1f%s%s\n",
                      que, 100.0 * red.mezcla(), (double)exGanancia, (double)exTopes, 12.67 * exTopes, 9.98 * exTopes,
                      exParalaje, e.empty() ? "" : " · no se guardo: ", e.c_str());
          std::fflush(stdout);
        };
        /* the bolt's menu: what was moved in its four sliders is put to work at once and, with the mouse released and half
           a second still, it is stored */
        static bool sembrado = false;
        static double rendCambio = -1.0;
        const float vivo[4] = {red.mezcla(), exGanancia, exTopes, (float)exParalaje};
        if (!sembrado) {
          for (int k = 0; k < 4; k++) hs.rendValor[k] = vivo[k];
          sembrado = true;
        }
        bool movido = false;
        for (int k = 0; k < 4; k++)
          if (std::fabs(hs.rendValor[k] - vivo[k]) > 1e-4f) movido = true;
        if (movido && ui.preajustePedido < 0) {
          red.setMezcla(hs.rendValor[0]);
          exGanancia = hs.rendValor[1], exTopes = hs.rendValor[2], exParalaje = hs.rendValor[3];
          rendCambio = now;
        }
        if (rendCambio >= 0.0 && ui.dragging == Hud::HitNone && now - rendCambio >= 0.5) {
          guardaRend("a mano");
          rendCambio = -1.0;
        }
        /* a preset asked for (the bolt's menu or the `preajuste` order): it is put to work and stored */
        if (ui.preajustePedido >= 0 && ui.preajustePedido < 3) {
          const rendimiento::Preajuste &p = rendimiento::kPreajustes[ui.preajustePedido];
          exGanancia = p.ganancia, exTopes = p.topes, exParalaje = p.paralaje;
          red.setMezcla(p.mezcla);
          hs.rendValor[0] = p.mezcla, hs.rendValor[1] = p.ganancia, hs.rendValor[2] = p.topes, hs.rendValor[3] = p.paralaje;
          static const char *kNombre[3] = {"preajuste suave", "preajuste medio", "preajuste intenso"};
          guardaRend(kNombre[ui.preajustePedido]);
          rendCambio = -1.0;
          ui.preajustePedido = -1;
        }
      }
      const bool performanceMap = red.sinRed() && !red.menuActive();
      const float exRel = performanceMap ? exGanancia : 1.0f;
      /* The reach of the relief with the network, in Auto and in Manual (v1.12), with the eyes' distance (the tracking's;
         without a camera, the nominal pose of 65.1 cm) and this panel's pitch (598 mm / 3840 px): the outer cap is left at
         0.3 degrees of parallax between the eyes, reach = d * tan(0.3 degrees) / (2 * 12.67 px * 0.156 mm), and never below
         the factory caps (x1). Up to 75 cm it comes out x1; at 80 cm, x1.06; at 100 cm, x1.33. Before, it was 0.4 degrees
         (x1.15 at 65 cm) and half a degree (x1.44): with that Rodolfo still saw lines next to the edges and a guitar's
         frets double («le bajas mas al rango de alcance?», 26 Nov). And first the whole degree (the «one degree rule»,
         sight's comfortable zone: x2.88 at 65 cm) and it was too much («alcance de relieve is the issue, you might be too
         aggressive with it», Rodolfo, 26 Nov): any error in the map came out 2.88 times larger and the lens's ghost 2.88
         times further away, and crooked edges, doubled subtitles and dancing straight lines were seen. The degree is what
         sight bears, not what this lens and a network with a single image give cleanly. Manual had its own in the
         Experimental tab (`exp_topes_red`), which went in 1.12; ODYSSEYVK_TOPES_RED sets it by hand for the workshop. */
      static float tAlcance = -1.0f;
      static double tAlcanceT = -1.0;
      if (!performanceMap) {
        if (kTopesRedFijos) {
          tAlcance = exTopesRed;
        } else {
          /* (v1.50) over a video, a margin on top of the rule (reach.h); the slider moved, it is followed at once */
          const int margin = ui.oemOn ? ui.oemMargin : seguroNoJuego(ui) ? ui.reachMargin : ui.gameRelief() ? ui.gameMargin : 0;
          static int marginSeen = -1;
          const float tComodo = reach::reachAt(wv.eye().z, margin);
          if (tAlcance < 0.0f || (marginSeen >= 0 && margin != marginSeen)) tAlcance = tComodo;
          else tAlcance += (tComodo - tAlcance) * (float)std::min(1.0, (tAlcanceT < 0.0 ? 1.0 : now - tAlcanceT) / 1.0);
          marginSeen = margin;
          tAlcanceT = now;
        }
      }
      wv.setTopeEscala(performanceMap ? exTopes : tAlcance);
      {
        static bool dicho = false;
        if (!performanceMap && kTopesRedFijos && !dicho) {
          dicho = true;
          std::printf("[conversor] alcance del relieve fijado por ODYSSEYVK_TOPES_RED: x%.2f (topes por ojo +%.1f / -%.1f px)\n",
                      (double)exTopesRed, 12.67 * exTopesRed, 9.98 * exTopesRed);
          std::fflush(stdout);
        }
      }
      {
        static bool dicho = false;
        if (performanceMap && !dicho) {
          dicho = true;
          std::printf("[conversor] sin red: relieve x%.2f · topes x%.2f (+%.1f / -%.1f px por ojo) · paralaje de la cabeza "
                      "x%.1f · mezcla %.0f %%\n",
                      (double)exGanancia, (double)exTopes, 12.67 * exTopes, 9.98 * exTopes, exParalaje, 100.0 * red.mezcla());
          std::fflush(stdout);
        }
      }
      /* without a network (performance mode) the base is the measured presets': neither Pop-out nor the global `relieve`
         count, and the screen's plane is the automatic one (rendimiento.h) */
      float ganancia = (performanceMap ? rendimiento::kGananciaBase : gananciaRelieve(st.popout)) * exRel;
      /* (v1.68) the strength (relief_presets.h): above 100 the screen's plane moves (in Manual the signs go on resting
         there, so that switching does not move them), below it the gain goes down, only in Auto; not in the OEM mode nor without a network */
      const int strength = ui.oemOn || performanceMap ? relief::kStrengthDefault
                           : seguroNoJuego(ui)                    ? (ui.youtubeStrength > 0 ? ui.youtubeStrength : ui.videoStrength)
                           : ui.gameRelief()                      ? ui.gameStrength
                                                                  : relief::kStrengthDefault;
      red.setBalance(relief::balance(strength));
      /* the automatic Pop-out (experimental branch): in Auto, with the saliency's plane on the subject, the largest gain
         that leaves at most 2 % of the map stuck to each per-eye cap (the map's 2 and 98 % quantiles). MEASURED 26 Nov (5
         frames, with noise and with a sweep): with the factory caps 0.9 % is left stuck and ~28 px of relief between the
         eyes (Pop-out 50 with `relieve = 2,00`: 61 % stuck); with the reach at x2.75, ~77 px and 0.9 % (the fixed one: 66
         px and 31 %). It varies 1.2 % with the noise and jumps at most 2.6 % in a sweep; it is smoothed (below) and jumps
         at the cuts. Cap: what Pop-out 50 would give with `relieve = 2,00` and the same reach, so that an almost flat scene
         does not inflate the network's noise. */
      if (!performanceMap && (st.focoVisible || ui.oemOn) && apoyoAuto) {
        static float gAuto = -1.0f;
        static double tAuto = -1.0;
        /* the reach (above): half a degree of parallax at the eyes' distance */
        ui.hud.state().focoAlcance = (int)std::lround(tAlcance * 100.0f);
        const float T = tAlcance;
        const float lo = red.cuantilBajo(), hi = red.cuantilAlto();
        const double dt = tAuto < 0.0 ? 1.0 : now - tAuto;
        tAuto = now;
        const float p = red.autoPlane();
        const float g = relief::autoGain(p, red.focusPlane(), lo, hi, T, gananciaRelieve(0) * 0.5f, (0.00104f + 0.5f * 0.00972f) * 2.0f * T,
                                        relief::mostShared(seguroNoJuego(ui) ? ui.reachMargin : ui.gameMargin));
        /* it goes down in ~0.2 s (the scene became deeper: it must not be squashed) and up in ~2 s (it must not pump).
           MEASURED with three YouTube videos: against an even smoothing of 0.6 s, what is stuck to the cap goes down from
           2.2-3.8 % to 1.4-1.5 % (and in the worst frames, from 4-15 % to 2.4-6.2 %), with 3-8 % less relief and the same
           change per frame */
        if (gAuto < 0.0f) gAuto = g;
        else if (now < videoGainUntil && !red.usandoJuego() && !ui.oemOn)
          gAuto += (g - gAuto) * float(1.0 - std::exp(-dt / 0.06));
        else if (red.lastCut()) gAuto = g;
        else gAuto += (g - gAuto) * (float)std::min(1.0, dt / (g < gAuto ? 0.2 : 2.0));
        ganancia = gAuto * relief::gainFactor(strength);   /* (v1.68) after the smoothing: a preset pressed is seen at once */
        /* what the menu shows: the plane and the slider's equivalent Pop-out */
        const float esc = gananciaRelieve(0) / 0.00104f;
        ui.hud.state().focoPlano = (int)std::lround(p * 100.0f);
        ui.hud.state().focoSalida = (int)std::lround(((ganancia / esc) - 0.00104f) / 0.00972f * 100.0f);
        /* the menu shows the relief between the eyes, not Pop-out: the automatic one may ask for more than the slider gives
           (in a film, the equivalent of Pop-out 225) */
        ui.hud.state().focoRelieve =
            (int)std::lround(2.0 * std::min((double)(ganancia * 3840.0f * (hi - lo)), (12.67 + 9.98) * (double)T));
        /* (v1.68) the least and the most the plane went to since the last line: the plane's own movement, which five seconds do not show */
        static double dicho = -10.0;
        static float planeLeast = 1.0f, planeMost = 0.0f;
        planeLeast = std::min(planeLeast, p), planeMost = std::max(planeMost, p);
        if (now - dicho >= 5.0) {
          dicho = now;
          std::printf("[foco] auto: plane %.2f · gain %.1f px per unit (Pop-out %d) · quantiles %.2f..%.2f · reach x%.2f "
                      "(eyes at %.0f cm: +%.1f / -%.1f px per eye) · strength %d %% · rest %.2f · plane went from %.2f to %.2f\n",
                      (double)p, (double)ganancia * 3840.0, ui.hud.state().focoSalida, (double)lo, (double)hi, (double)T,
                      wv.eye().z, 12.67 * T, 9.98 * T, strength, (double)red.focusPlane(), (double)planeLeast, (double)planeMost);
          std::fflush(stdout);
          planeLeast = 1.0f, planeMost = 0.0f;
        }
      }
      /* The network follows the support plane (what stays still on the screen): it takes the peak of the already clean
         map's histogram, that is, the subject. With the subject resting on the screen the relief opens backwards and tires
         the eyes less with the same relief. If the user moves Ctrl+Shift+3/4 theirs is left; turning the converter off and
         on again (C key) gives it back to the automatic one. */
      if (st.depth != profundidadVista) {
        profundidadVista = st.depth;
        if (apoyoAuto && !ui.oemOn) {   /* (v1.48) there Depth is its bar, not the plane */
          apoyoAuto = false;
          std::printf("[conversor] plano de referencia manual %d (tecla C dos veces lo devuelve a automatico)\n",
                      st.depth);
          std::fflush(stdout);
        }
      }
      float planoTrama = (apoyoAuto || performanceMap) ? red.autoPlane() : (float)st.depth / 100.0f;
      // Probe only on a visual transition with no useful scene. Once
      // DLSS works, avoid touching a known-empty native buffer again.
      {
        using Probe = depth_continuity::GameProbe;
        const bool watch = ui.layerPresent && red.gameDepthWanted() && !ui.oemOn && !ui.outsideOnly;
        const unsigned cuts = red.missingCuts();
        const bool changed = cuts != seenMissingCuts;
        seenMissingCuts = cuts;
        int source = fuenteJuego();
        if (watch && source == 2 && g_nativeDepthEmpty && g_dlssDepthScene && !red.usandoJuego()) {
          ponerFuenteJuego(1);
          source = 1;
        }
        if (watch && source == 1 && red.usandoJuego()) g_dlssDepthScene = true;
        switch (gameProbe.step(now, watch, source, red.usandoJuego(), red.gameMissing(), changed)) {
        case Probe::TryDlss:
          ponerFuenteJuego(1);
          std::printf("[depth] scene change without native depth, probing DLSS\n");
          break;
        case Probe::KeepDlss:
          g_nativeDepthEmpty = g_dlssDepthScene = true;
          std::printf("[depth] keeping valid DLSS depth for this session\n");
          break;
        case Probe::RestoreNative:
          ponerFuenteJuego(2);
          std::printf("[depth] no DLSS scene, resuming native probes\n");
          break;
        case Probe::None: break;
        }
      }
      if (ui.oemOn) {
        static double tScene = -1.0;
        const bool mapNow = red.oemMap();
        if (mapNow) {
          const float separation = oem::separation(st.depth);
          ganancia = oem::kGain * separation * oem::widened(ui.oemMargin);   /* (v1.56) with its margin */
          planoTrama = oem::kPlane;
          wv.setTopeEscala(oem::limitsFor(separation, ui.oemMargin));
        }
        const oem::SceneState::What before = ui.oemScene.what;
        // The OEM attenuation belongs to engine geometry. Inferred menu
        // depth uses the normal model gain, even after leaving gameplay.
        if (mapNow)
          ganancia *= ui.oemScene.step(false, red.hudFrac(), tScene < 0.0 ? 0.0 : now - tScene);
        else
          ui.oemScene = oem::SceneState{};
        tScene = now;
        if (ui.oemScene.what != before) {
          static const char *kWhat[] = {"playing (separation x1)", "the game's interface open (x0.2)", "a menu or no scene (x0)"};
          std::printf("[oem] %s · HUD %.0f %%\n", kWhat[ui.oemScene.what], 100.0 * std::max(0.0f, red.hudFrac()));
          std::fflush(stdout);
        }
      }
      red.setPlanoPantalla(planoTrama);   /* films' black bands are left there */
      wv.setConverter(ganancia, planoTrama, wv.hasDepthMap());
      wv.setSujeto(red.sujeto());   /* the detail enhancement goes to the subject, wherever the plane is (v0.68) */
    }
    /* With the converter off, the lattice has to find out (v0.80). `setConverter` was only called with the converter on, so
       on turning it off (C key, or the pill's split video button) the lattice was left with the last depth map set: the log
       said "apagado" and on screen the normal video with relief was still there, not the two halves. MEASURED off the
       panel: after the button, the lattice looked like the converter's (17.98 % of pixels different from the side by side
       one; the converter, 18.52 %). */
    if (!convActivo && wv.converterOn() && opts.mapaFijo.empty() && !opts.desktop)
      wv.setConverter(wv.converterGain(), wv.converterRef(), false);
#endif  // HAVE_ORT
#ifdef HAVE_CAPTURE
    if (opts.desktop) {   /* workshop: the head that much to one side, in half eye distances, to see the parallax without a camera */
      static const char *head = entornoOdyssey("ODYSSEYVK_FULL3D_HEAD");
      if (head) wv.setParalaje((float)std::atof(head), 1.5f);
    }
    if (opts.desktop && wv.hasDepthMap())   /* (2.0) what has the focus, on the plane of the screen */
      wv.setConverter(desk3d::gain(deskOptions.depth / 100.0), (float)desk3d::kPlane, true);
#endif
#ifdef HAVE_ORT
    /* With the map come from a file (--fixed-map) there is no network to command the relief, and without relief the map
       moves nothing: it is sent through the usual path, with the support --support-plane says (that is why that flag asks for the
       written support: there is no network to get it from the scene). */
    if (!opts.mapaFijo.empty() && wv.hasDepthMap())
      wv.setConverter(gananciaRelieve(st.popout), (float)(opts.apoyo >= 0.0 ? opts.apoyo : 0.5), true);
    /* (v1.15) the other layers, four times per second over a game (Rodolfo: «que no choquen los overlay, que solo uno esté
       al frente a la vez»): with vkDaedalus's menu open the pill steps aside (what the user wants of it, Ctrl+Shift+F1
       included, is kept for when it closes); and the FPS box does not come out if MangoHud or vkDaedalus's HUD already show
       them */
    stretch.mark("the network, the tracking and the weave's settings");
    {
      static double tAjenas = 0.0;
      static bool apartada = false, queria = false;
      const double ahoraA = glfwGetTime();
      if (ahoraA - tAjenas >= 0.25) {
        tAjenas = ahoraA;
        g_reflexSignal = 0;
        g_reflexGamePid = 0;
        reflexstate::GameRates gameRates;
        ajenas::Estado e;
        pid_t pidVentana = 0;   /* (v1.27) that of the game's window, for what is further below too */
        long gamePid = 0;
        g_effectsInGame = false, g_gameThroughXwayland = false, g_gameMakoIn = false;
        g_renderEffects.clear();
        if (sobreJuego(ui)) {
          pid_t pid = 0;
#ifdef HAVE_WAYLAND_WM
          WindowInfo w{};
          if (ui.opts && !ui.opts->captureUuid.empty() && monitorVentanas(ui) && ui.wm.find(ui.opts->captureUuid, w))
            pid = (pid_t)w.pid;
#endif
          e = ajenas::mirar(pid);
          pidVentana = pid;
          g_effectsInGame = !ui.outsideOnly && e.launched.effectsInGame;
          g_renderEffects = e.launched.renderEffects;
          g_gameThroughXwayland = e.launched.known && e.launched.insideGamescope && e.launched.path == launchdecision::Path::Xwayland;
          g_gameMakoIn = !ui.outsideOnly && e.launched.known && !e.launched.makoOut;
          gamePid = (long)ajenas::juegoDeLaVentana(pid);
        }
        if (ui.gameRelief()) {
          // Both game paths count the frames Weft actually presents. Only
          // a local game can supply an additional process counter.
          Hud::State::Fg &fgC = ui.hud.state().fg;
          const long antes = std::lround(fgC.reales) * 100000 + std::lround(fgC.generados);
          /* (v1.27) by the game's pid (inside gamescope the window is gamescope's and the counter is the game's: that is
             why Raji and Stray split nothing). And without the output (the counter does not go with Neural Forge), the
             generated ones are those that reach the viewer minus the real ones; without generation in the game there is
             nothing to split and «Juego» comes out */
          {
            float r = 0.0f, g = 0.0f;
            bool conSalida = false;
            int modoP = -1;
            const bool hay = gamePid > 0 && leerCuentaFg(gamePid, ahoraA, &r, &g, &conSalida, &modoP, gameRates);
            // Cyberpunk's DLSS-G evaluations matched the excess presents and out-of-band renders in live ON/OFF tests.
            if (gamePid != e.game || strLower(e.exe) != "cyberpunk2077.exe" || e.mako) gameRates.generated = -1.0f;
            /* (v1.27) how the game presents (Rodolfo: «no te lo exijo, pero detectalo»): it is said once per change */
            if (!hay) modoP = -1;
            if (modoP != fgC.modoPresenta) {
              fgC.modoPresenta = modoP, ui.inputChanged = true;
              if (modoP >= 0)
                std::printf("[presenta] el juego presenta %s (modo %d de Vulkan)%s\n",
                            modoP == 2 || modoP == 3 ? "en FIFO, sincronizado con la pantalla" : "sin FIFO, a su aire", modoP,
                            modoP == 2 || modoP == 3 ? "" : ": en una pantalla de refresco bajo se ve a saltos (Integraciones, «Límite de FPS» → «Pantalla»)"),
                std::fflush(stdout);
            }
            if (hay && !conSalida) {
              if (fgC.enJuego && fgC.puesta && fgC.enPantalla > 0.5f && r > 0.5f) g = std::max(0.0f, fgC.enPantalla - r);
              else r = g = 0.0f;
            }
            /* (v1.38) with the output counted, or with the game generating and its own frames counted before, zero is a
               figure too (paused) */
            static long seenPid = -1;
            static bool seen = false;
            if (gamePid != seenPid) seenPid = gamePid, seen = false;
            const bool generating = fgC.enJuego && fgC.puesta;
            if (hay && r > 0.5f) seen = true;
            /* (2.6.17) Weft generating over this game: the box reads its frames as it reads MAKO's from the counter, however the
               viewer presents them (FIFO, Mailbox, just in time, filling a CRT's refresh). The real ones are those the viewer
               is given (the capture's, which is what Weft works from) and the generated ones those that were shown, not the
               ones asked for; what is on screen is said apart (fg.enPantalla), as filling shows only some of the real ones */
            const bool weft = fgOverGame && fgVideoMult >= 2 && fgVideo.abierto() && fgVideo.engine() == FgVideo::Engine::Weft;
            if (weft) {
              r = g_realPerSec, g = g_genVideoPorSeg;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
              if (trackingWeft) r = screenFeedback.real(), g = screenFeedback.generated();
#endif
            }
            const bool measured = weft || (hay && seen && (conSalida || generating));
            if (measured != fgC.medida) fgC.medida = measured, ui.inputChanged = true;
            fgC.reales = hay || weft ? r : 0.0f, fgC.generados = hay || weft ? g : 0.0f;
          }
          if (antes != std::lround(fgC.reales) * 100000 + std::lround(fgC.generados)) ui.inputChanged = true;
        } else if (ui.hud.state().fg.reales > 0.0f || ui.hud.state().fg.modoPresenta >= 0) {
          ui.hud.state().fg.reales = ui.hud.state().fg.generados = 0.0f, ui.hud.state().fg.medida = false, ui.hud.state().fg.modoPresenta = -1, ui.inputChanged = true;
        }
        Hud::State &hsA = ui.hud.state();
        const bool flatCapture = !wv.converterOn() || !hsA.weaveOn;
        const long long currentStart = flatCapture && gamePid > 0 && gamePid == e.game ? fgnext::startOf(gamePid) : 0;
        g_gamePresentFps = flatGamePresents.sample(pidVentana, e.game, currentStart == e.gameStart ? currentStart : 0, ahoraA);
        if (std::lround(hsA.fg.gameOutputFps) != std::lround(gameRates.output) ||
            std::lround(hsA.fg.gameGeneratedFps) != std::lround(gameRates.generated)) ui.inputChanged = true;
        hsA.fg.gameSimulationFps = gameRates.simulations;
        hsA.fg.gameOutputFps = gameRates.output;
        hsA.fg.gameGeneratedFps = gameRates.generated;
        if (e.menuVkd && !apartada) {
          apartada = true, queria = hsA.overlayOn, hsA.overlayOn = false, ui.inputChanged = true;
          std::printf("[ajenas] el menu de vkDaedalus esta abierto: la pastilla se aparta y el 3D va plano\n");
        } else if (e.menuVkd && hsA.overlayOn) {
          queria = true, hsA.overlayOn = false, ui.inputChanged = true;   /* it was asked for with the menu open: later */
        } else if (!e.menuVkd && apartada) {
          apartada = false, hsA.overlayOn = queria, ui.inputChanged = true;
          std::printf("[ajenas] el menu de vkDaedalus se cerro: la pastilla vuelve%s\n", queria ? "" : " (estaba oculta: sigue oculta)");
        }
        if (!(e == g_ajenas))
          std::printf("[ajenas] MangoHud %s · HUD de vkDaedalus %s%s · menu de vkDaedalus %s\n", e.mangohud ? "si" : "no",
                      e.hudVkd ? "si" : "no", e.fpsVkd ? " (con FPS)" : "", e.menuVkd ? "abierto" : "cerrado");
        std::fflush(stdout);
        g_ajenas = e;
        /* (v1.18) the frame generation: whether MAKO is on the machine, the game's executable and whether its layer is
           loaded in it; and its profile, every 2 s or on changing games (the menu shows it and the box says what reaches
           the screen) */
        if (ui.guestGameDepth) {
          // Do not bind a viewer preset to a process, a Steam launch or a pending installation.
          hsA.fg.hzPantalla = (float)g_hzPanel;
        } else {
          Hud::State::Fg &fg = hsA.fg;
          static double tPerfil = -10.0;
          const bool otro = fg.exe != e.exe || fg.enJuego != e.mako;
          const auto before = fgChoices(fg);
          fg.mako = !ui.outsideOnly && mako::instalado();
          // Poll external installs and removals even with the menu open.
          static double tGenerador = -10.0;
          static std::string hostVisto = "-";
          const mako::Instalacion in = mako::leerInstalacion();
          bool acabo = false;
          if (in.enMarcha) {
            fg.instalando = true;
            fg.avance = in.total > 0 ? (float)((double)in.hecho / (double)in.total) : 0.0f;
          } else if (fg.instalando) {
            acabo = true, fg.instalando = false;   /* the one from elsewhere ended */
          }
          if (acabo || before.layer != fg.mako || hostVisto != e.fgHost || ahoraA - tGenerador >= 2.0) {
            tGenerador = ahoraA, hostVisto = e.fgHost;
            fg.generador = mako::generadorInstalado();
            fg.lsfg = fg.mako && !mako::dllLossless().empty();
            if (before.layer != fg.mako || before.host != fg.generador || before.lossless != fg.lsfg) {
              tPerfil = -10.0;
              if (hsA.menuFg) ui.inputChanged = true;
            }
            fg.generadorJuego = !e.mako || mako::generadorEnJuego(e.fgHost);
            fg.megas = (mako::bytesGenerador() + 999999) / 1000000;
          }
          if (fg.instalando && hsA.menuFg) ui.inputChanged = true;   /* the button's bar */
          fg.exe = e.exe;
          fg.enJuego = !ui.outsideOnly && e.mako;
          /* (3.2.18) and what a generator chosen now needs to know of the game (fg_next_launch.h) */
          if (fg.bits != e.bits || fg.gamescopeHdr != e.gamescopeHdr || fg.appid != ui.appJuego) ui.inputChanged = true;
          fg.appid = ui.appJuego, fg.gamePid = (long)e.game, fg.gameStart = e.gameStart, fg.bits = e.bits, fg.gamescopeHdr = e.gamescopeHdr;
          if (otro && !e.exe.empty() && e.bits) fgnext::noteBits(e.exe, e.bits);
          /* (2.6.17) what the game was launched with decides what can be turned on in it as it runs (launch_decision.h) */
          if (const int blocked = (int)launchdecision::blocked(e.launched, launchdecision::Generator::MakoFg, e.mako);
              blocked != fg.blocked || fg.launchNeuralForge != e.launched.neuralForge)
            fg.blocked = blocked, fg.launchNeuralForge = e.launched.neuralForge, ui.inputChanged = true;
          fg.hzPantalla = (float)g_hzPanel, fg.enGamescope = pidVentana > 0 && ajenas::juegoDeLaVentana(pidVentana) != pidVentana;   /* (v1.27) */
          /* (v1.18) over a video, the menu is the videos' generation one */
          {
            const bool video = fg.exe.empty() && ui.esJuego == 0;
            if (video != fg.video) fg.video = video, fg.aviso.clear(), ui.inputChanged = true;
          }
          /* (v1.49) the generation goes as this game was left, off until it is turned on in it (fg_memory.h): each time it
             appears */
          {
            static std::string seen;
            if (!ui.outsideOnly && fg.exe != seen) {
              seen = fg.exe;
              const fgmem::Applied a = fgmem::apply(fg.exe);
              if (a.changed) {
                std::printf("[fg] %s · frame generation %s: %s\n", fg.exe.c_str(), a.on ? "on" : "off",
                            a.choice < 0 ? "nothing was chosen in this game and off is the default" : "as this game was left");
                if (a.choice < 0) {
                  ui.extraInfo = idioma::tr("Generación de cuadros apagada: se enciende tocando el borde derecho de la pantalla y este juego lo recuerda");
                  ui.extraHasta = glfwGetTime() + 8.0;
                }
              } else if (!a.err.empty()) {
                std::printf("[fg] %s · MAKO did not take what this game was left in: %s\n", fg.exe.c_str(), a.err.c_str());
              }
              std::fflush(stdout);
            }
          }
          if (otro || ahoraA - tPerfil >= 2.0) {
            tPerfil = ahoraA, leerFg(fg);
            /* (v1.49) changed from elsewhere with the game open (MAKO's own window, its file by hand): it is a choice too. What
               ShaderBeam does is not */
            {
              static std::string watched;
              static bool was = false;
              if (fg.mako && fg.modelo != 2 && !fg.exe.empty() && fg.exe == watched && fg.puesta != was && g_hazPedido != 1 && fgmem::heldByBeam().empty() &&
                  mako::leer(fg.exe).existe)
                fgmem::store(fg.exe, fg.puesta);
              watched = fg.exe, was = fg.puesta;
            }
            /* with LSFG in the game's profile, its DLL noted (once per session) */
            static bool dllMirada = false;
            if (!dllMirada && fg.mako && fg.lsfg && fg.modelo == 0 && !fg.exe.empty() && mako::leer(fg.exe).existe) {
              dllMirada = true;
              bool escrita = false;
              const std::string dll = mako::asegurarDll(&escrita);
              if (escrita) std::printf("[fg] la DLL de Lossless Scaling queda apuntada en [global] de MAKO: %s\n", dll.c_str()), std::fflush(stdout);
            }
          }
          /* (v1.18) and if the multiplier changed outside the menu (the panel, Integraciones) or the generation has just
             been turned on, the same as on choosing it here: what was already tested, or the test */
          {
            static std::string exeVisto;
            static int multVisto = 0;
            static bool puestaVista = false;
            if (fg.exe != exeVisto) exeVisto = fg.exe;   /* another game: nothing to compare yet */
            else if (g_fgAutoOn && !fg.exe.empty() && !g_fgAuto.prueba.activa && fg.enJuego && fg.puesta && (fg.multiplicador != multVisto || !puestaVista))
              fgAutoTrasElegir(ui, false), ui.inputChanged = true;
            multVisto = fg.multiplicador, puestaVista = fg.puesta;
          }
          /* (v1.27) the first time a game generates in adaptive with nothing tested for it, the flow's test starts by
             itself after 30 s of generating (Rodolfo, with Stray just moved to adaptive and the flow at 100 % that was
             tested in fixed: «inicio con stutter, luego apague y prendi el framegen y ya corrio bien»: turning it on
             started this test). Once per game and session; what comes out is noted and not repeated */
          {
            static double tGenerando = -1.0;
            static std::set<std::string> intentadas;
            Hud::State::Fg &fgT = ui.hud.state().fg;
            if (fgT.puesta && fgT.enJuego && fgT.adaptativa && fgT.reales > 0.5f && fgT.generados > 0.5f && !fgT.exe.empty()) {
              if (tGenerando < 0.0) tGenerando = ahoraA;
              const std::string k = claveFgAuto(fgT.exe, fgT.modelo, fgT.multiplicador, true);
              fgauto::Candidato c;
              if (g_fgAutoOn && ahoraA - tGenerando > 30.0 && !g_fgAuto.prueba.activa && intentadas.insert(k).second && !fgauto::leer(rutaFgAuto(), k, &c)) {
                std::printf("[fg-auto] %s x%d en adaptativo: no hay nada probado, la prueba arranca sola\n", fgT.exe.c_str(), fgT.multiplicador);
                std::fflush(stdout);
                fgAutoTrasElegir(ui, true);
              }
            } else if (!(fgT.puesta && fgT.enJuego)) {
              tGenerando = -1.0;
            }
          }
          fgAutoPaso(ui, ahoraA, (double)hz);
          /* (v1.18) Multi-refresh CRT and BFI cannot present all of the game's generated frames. Rodolfo: «si shaderbeam no sirve con
             generacion de cuadros, que se desactive la generacion al encenderlo y se reactive al apagarlo, y que salga una
             notificacion que mencione que no se pueden usar a la vez». The beam takes one frame of the game for each
             refresh of its CRT (60 per second, say): the extra generated ones never come out, and those that do are out of
             time. With ShaderBeam on and the generation on in the game's MAKO profile, it is turned off and noted (in
             ~/.local/state/odysseyvk/fg-por-haz, in case the session ends first); on removing ShaderBeam, it comes back */
          {
            static std::string apagadaPorHaz = [] {
              std::string t;
              readSmallFile(rutaEstadoOdyssey("fg-por-haz"), t);
              return strTrim(t);
            }();
            auto apunta = [&](const std::string &exe) {
              apagadaPorHaz = exe;
              if (exe.empty()) {
                ::unlink(rutaEstadoOdyssey("fg-por-haz").c_str());
              } else if (FILE *f = std::fopen(rutaEstadoOdyssey("fg-por-haz").c_str(), "we")) {
                std::fputs((exe + "\n").c_str(), f);
                std::fclose(f);
              }
            };
            std::string errH;
            if (g_hazPedido == 1 && fg.mako && fg.modelo != 2 && !fg.exe.empty() && fg.puesta) {
              if (mako::fijar(fg.exe, {{"frame_generation_enabled", "false"}}, &errH)) {
                fg.puesta = false;
                apunta(fg.exe);
                ui.extraInfo = idioma::tr("ShaderBeam y la generación de cuadros no se pueden usar a la vez: la generación queda apagada mientras ShaderBeam esté puesto");
                ui.extraHasta = glfwGetTime() + 9.0;
                ui.inputChanged = true;
                std::printf("[haz] ShaderBeam puesto con la generacion de cuadros encendida (%s): no van a la vez, se apaga la generacion hasta quitarlo\n", fg.exe.c_str());
              } else {
                std::printf("[haz] ShaderBeam puesto con la generacion de cuadros encendida, y MAKO no dejo apagarla: %s\n", errH.c_str());
              }
              std::fflush(stdout);
            } else if (g_hazPedido == 0 && !apagadaPorHaz.empty() && fg.mako && fg.exe == apagadaPorHaz) {
              /* (v1.49) unless this game was left with it off meanwhile */
              const bool wanted = fgmem::choiceOf(fg.exe) == 1;
              const bool vuelve = wanted && mako::fijar(fg.exe, {{"frame_generation_enabled", "true"}}, &errH);
              if (vuelve) fg.puesta = true;
              apunta(std::string());
              if (wanted) {
                ui.extraInfo = vuelve ? idioma::tr("ShaderBeam quitado: la generación de cuadros vuelve a estar encendida")
                                      : idioma::trf("no se pudo: {}", {errH});
                ui.extraHasta = glfwGetTime() + 7.0;
              }
              ui.inputChanged = true;
              std::printf("[haz] ShaderBeam no longer blocks frame generation for %s: it %s\n", fg.exe.c_str(),
                          !wanted ? "stays off, as this game was left" : vuelve ? "is on again" : ("could not be turned on again: " + errH).c_str());
              std::fflush(stdout);
            }
          }
          if (otro) {
            ui.inputChanged = true;
            /* (v1.18) its executable, for its MAKO profile in the game's Integraciones */
            if (!e.exe.empty() && !ui.appJuego.empty()) mako::apuntarExe(ui.appJuego, e.exe);
            if (!e.exe.empty())
              std::printf("[fg] %s · MAKO %s · su perfil: generacion %s, x%d, flujo %d %%\n", e.exe.c_str(),
                          !fg.mako ? "no instalado" : (e.mako ? "cargado en el juego" : "no cargado en el juego"),
                          fg.puesta ? "encendida" : "apagada", fg.multiplicador, fg.flujo);
          }
        }
        std::lock_guard<std::mutex> g(g_ajenasMx);
        g_zonasAjenas = e.planas;
      }
    }
    /* (v1.13) DLSS's depth: the FPS box next to the pill and the `estado`. The pill is only painted again when a whole
       number changes (once per second at most) */
    {
      Hud::State &hs = ui.hud.state();
      const float fj = red.fpsJuego(), fc = red.fpsCapa();
      /* without DLSS (Rodolfo: «when not dlss the title of the fps box should say Stock model» and «en los fps que no son
         de dlss solo deja los del juego»), over a game and with the network: the game's new frames that reach the viewer
         (its FPS, up to the refresh) */
      static double tTasas = 0.0;
      static long long fuente0 = 0;
      static float fuenteFps = 0.0f;
      const double ahoraT = glfwGetTime();
      if (tTasas <= 0.0 || ahoraT - tTasas > 5.0) {
        tTasas = ahoraT, fuente0 = cuentaFuente;
      } else if (ahoraT - tTasas >= 1.0) {
        fuenteFps = (float)((double)(cuentaFuente - fuente0) / (ahoraT - tTasas));
        tTasas = ahoraT, fuente0 = cuentaFuente;
      }
      /* (v1.17) «DLSS» only while the depth really comes from there (Rodolfo: «que solo diga dlss cuando este corriendose
         el depth de ahi»): the network's mark is set on each map, so with the converter stopped or the 3D off it was left
         with the last thing */
      const bool dlss = !ui.outsideOnly && red.usandoJuego() && wv.converterOn() && ui.hud.state().weaveOn;
      /* (v1.27) and in ShaderHub (the pill without 3D), even if there is no converter: there the box came out without the
         FPS, only with what is watched (Rodolfo: «el fps no muestra los generados en el modo reducido, y el modo reducido
         debe elegirse, los cuadros mas grandes deben mostrarse si se eligen») */
      const int modoJ = g_ajenas.hayFpsAjeno() || g_ajenas.menuVkd
                            ? 0
                            : (dlss ? 1 : (viewerGame(ui) && (wv.converterOn() || ui.hud.state().pastilla2D) ? 2 : 0));
      /* (v1.18) over a video, the videos' basic one (mode 3), with its own switch: the video's frames and, with the
         generation on, the generated ones shown */
      /* (v1.46) the settings' FPS monitor, off, takes the videos' box too (Rodolfo: «el fps monitor en el settings no apaga el
         monitor de cuadros en el modo de video»); on, the videos' has its own switch, `fps_video` */
      const bool counterOn = ui.fpsFromPill >= 0 ? ui.fpsFromPill == 1 : g_fpsCuadro && (ui.gameRelief() || g_fpsVideo);
      const bool deVideo = modoJ == 0 && counterOn && seguroNoJuego(ui) && !g_ajenas.hayFpsAjeno();
      const int modo = deVideo ? 3 : modoJ;
      const float presentedFps = g_gamePresentFps >= 0.0f ? g_gamePresentFps : (dlss ? fj : fuenteFps);
      const float gameFps = hs.fg.gameSimulationFps >= 0.0f ? hs.fg.gameSimulationFps : presentedFps;
      const bool videoFg = deVideo && g_turnFg && !fgOverGame && fgVideo.abierto();
      float visibleReal = -1.0f, visibleMade = -1.0f;
      // The fallback counters share tGen. When confirmed output is
      // available, replace the whole sample, including the input rate.
      float videoInput = videoFg ? g_realPerSec : -1.0f;
      const bool videoWeft = videoFg && fgVideo.engine() == FgVideo::Engine::Weft;
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
      const float total = trackingOutput ? screenFeedback.total() : -1.0f;
      if (deVideo && trackingVideo == (videoFg ? 2 : 1) && total >= 0.0f) {
        visibleReal = screenFeedback.real();
        visibleMade = screenFeedback.generated();
        if (videoFg) videoInput = screenFeedback.input();
      }
#endif
      // Sample completed originals and intermediates over the same
      // interval. Never use either as a compositor confirmation.
      float produced = -1.0f, interpolated = -1.0f;
      if ((videoWeft || (fgOverGame && fgVideo.abierto())) && fgManualBatch && !fgVideo.composeWorking()) {
        const auto &work = fgVideo.production(now);
        if (work.base >= 0) {
          if (videoWeft) videoInput = work.base;
          produced = work.total();
          interpolated = work.made;
        }
      }
      if (std::lround(produced) != std::lround(hs.fg.weftProduced)) ui.inputChanged = true;
      hs.fg.weftProduced = produced;
      hs.fg.weftInterpolated = interpolated;
      if (std::lround(videoInput) != std::lround(hs.fg.videoInput) || videoWeft != hs.fg.videoWeft) ui.inputChanged = true;
      hs.fg.videoInput = videoInput;
      hs.fg.videoWeft = videoWeft;
      const auto pictures = videofps::count(videoFg, fuenteFps, g_shownPerSec, g_genVideoPorSeg, visibleReal, visibleMade);
      const float vj = deVideo ? pictures.original : gameFps, vs = deVideo ? pictures.generated : (dlss ? fc : 0.0f);
      const bool cuadroPuesto = counterOn;
      if ((int)std::lround(vj) != (int)std::lround(hs.fpsJuego) || (int)std::lround(vs) != (int)std::lround(hs.fpsCapa) ||
          hs.fpsCuadro != cuadroPuesto || hs.fpsModo != modo)
        ui.inputChanged = true;
      hs.fpsJuego = vj, hs.fpsCapa = vs, hs.fpsModo = modo, hs.fpsCuadro = cuadroPuesto, hs.fpsToggleOn = counterOn;
      /* (v1.45) where the depth comes from, for the capsule and its green */
      {
        static double tLayer = -10.0;
        static bool layer = false;
        if (ahoraT - tLayer > 1.0) {
          tLayer = ahoraT, layer = !ui.outsideOnly && sobreJuego(ui) && gameLayerPresent();
          ui.layerPresent = layer;
          /* (v1.48) WHICH GAME THIS IS, and the mode it was left in. Rodolfo: «que cada juego recuerde su ultima profundidad». Without
             a line of its own it goes with the one of `*` and, without that one, with the native depth; none of the two takes
             the performance mode off. The OEM mode goes in once its notice was accepted; until then it asks, in the native depth meanwhile */
          if (sobreJuego(ui)) {
            const std::string key = gameKeyOf(ui);
            /* (v1.49) a viewer is of one window: once its Steam appid is known it does not change. On closing Stray its process
               was gone before its window, the key became another one for a second and the OEM mode asked again */
            const bool keyStays = !ui.gameKey.empty() && ui.gameKey.find_first_not_of("0123456789") == std::string::npos;
            if (!shRend && !key.empty() && key != ui.gameKey && !keyStays && red.ready()) {
              ui.gameKey = key;
              ++gameGuideProfile;
              const std::string own = depthmem::modeOf(key), mode = own.empty() ? depthmem::modeOf("*") : own;
              const int src = ui.outsideOnly ? 0 : depthmem::sourceOf(mode);
              ui.fromMemory = true;
              if (mode == "rendimiento") {
                if (red.sinRed() == 0 && !own.empty()) ui.modoRedPedido = 1;
              } else {
                if (red.sinRed() != 0 && src > 0 && src != depthmem::kOem && !own.empty()) ui.modoRedPedido = 2;
                if (!ui.outsideOnly) ui.depthSourceAsked = src > 0 && src != depthmem::kOem ? src : depthmem::kNative;
                if (!ui.outsideOnly && src == depthmem::kOem) ui.oemAsked = 1, ui.oemFromMemory = true;
              }
              std::printf("[depth] game %s: %s%s\n", key.c_str(), mode.empty() ? "native" : mode.c_str(),
                          own.empty() ? " (no memory of it)" : "");
              std::fflush(stdout);
            }
          }
        }
        if (ui.outsideOnly) layer = false, ui.layerPresent = false;
        const int src = !layer ? 0 : ui.oemOn ? (int)depthmem::kOem : !red.gameDepthWanted() ? 2 : fuenteJuego() == 1 ? 1 : 3;
        hs.oemPill = layer && g_oemPill;
        hs.oemBase = red.sinRed() ? 5 : !ui.oemBaseWanted ? 2 : ui.oemBaseSource == 1 ? 1 : 3;
        if (hs.oemAsk && !layer) hs.oemAsk = false;   /* the game left with the notice up */
        const bool live = dlss && src == 1;
        /* (2.7.3) where neural rendering acts in this game, for the labels «DLSS» and «Nativa»: read from what a thread of its own saw
           (neural_where.h), which looks once a second; the game's process is asked for in the block above that runs once a second too */
        static long gamePid = 0;
        if (ahoraT == tLayer) gamePid = layer ? depthmem::layerPid() : 0;
        const int shownSrc = src == (int)depthmem::kOem ? hs.oemBase : src;   /* the capsule says the base's while the OEM mode is on */
        const int neuralAt = layer && (shownSrc == 1 || shownSrc == 3) ? (int)neuralwhere::now(ui.gameKey, gamePid) : 0;
        if (src != hs.depthSource || live != hs.dlssLive || neuralAt != hs.neuralAt) ui.inputChanged = true;
        hs.depthSource = src, hs.dlssLive = live, hs.neuralAt = neuralAt;
        /* the keys of the pill in the middle of the screen, on opening: in (0.35 s), 3.5 s in sight, and out (1.5 s) */
        static double tOpen = -1.0;
        static bool repeatVideo = false;
        // Later videos still mark the edges, without repeating the first-run instructions.
        if (tOpen < 0.0 && (ui.gameRelief() || hs.fg.video)) {
          tOpen = ahoraT;
          if (!ui.gameRelief()) {
            const std::string seen = rutaEstadoOdyssey("edges-hint-seen");
            repeatVideo = ::access(seen.c_str(), F_OK) == 0;
            if (!repeatVideo)
              if (FILE *f = std::fopen(seen.c_str(), "we")) std::fclose(f);
          }
        }
        if (tOpen >= 0.0 && ui.hud.setOpeningHints(ahoraT - tOpen, ui.gameRelief(), repeatVideo))
          ui.inputChanged = true;
      }
      if (hs.fpsEstilo != g_fpsEstilo) hs.fpsEstilo = g_fpsEstilo, ui.inputChanged = true;
      /* (v1.18) with the frame generation, those that arrive (the generated ones too). (2.6.17) With Weft over a game too: the
         pictures that reach the screen, real and generated */
      hs.fg.enPantalla = deVideo ? pictures.total() :
          (fgOverGame && fgVideo.abierto() && g_genVideoPorSeg > 0.5f ? g_shownPerSec : fuenteFps);
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
      const bool confirmed = deVideo ? pictures.confirmed : !trackingVideo && trackingWeft && total >= 0.0f;
      if (hs.fg.screenConfirmed != confirmed) ui.inputChanged = true;
      hs.fg.screenConfirmed = confirmed;
      const bool countPictures = total >= 0.0f && (trackingWeft || trackingBeam);
      const float screenTotal = deVideo ? (confirmed ? pictures.total() : -1.0f) : trackingVideo ? -1.0f :
          countPictures ? screenFeedback.real() + screenFeedback.generated() : total;
      if (std::lround(screenTotal) != std::lround(hs.fg.screenTotal)) ui.inputChanged = true;
      hs.fg.screenTotal = screenTotal;
      hs.fg.viewerLatencyMs = confirmed ? screenFeedback.latencyMs() : -1.0f;
      if (!deVideo && trackingWeft && confirmed) {
        hs.fg.reales = screenFeedback.real();
        hs.fg.generados = screenFeedback.generated();
        hs.fg.enPantalla = hs.fg.reales + hs.fg.generados;
      }
#endif
      g_fpsJuego = hs.fg.gameSimulationFps >= 0.0f ? hs.fg.gameSimulationFps : (g_gamePresentFps >= 0.0f ? g_gamePresentFps : fj);
      g_fpsCapa = fc, g_hudJuego = red.hudFrac();
      g_profJuego = red.descJuego();
      /* (v1.18) ShaderBeam's debug view (haz.h): the beam's arithmetic and whether it is working, twice per second. The
         painted refreshes are those the viewer really presented with the beam (its count) */
      {
        static double tDep = 0.0, pintados = 0.0, perdidos = 0.0, delVisor = 0.0;
        static uint64_t cuentaDep = 0, lentosDep = 0, vueltasDep = 0;
        static bool habia = false, shownBefore = false;
        Hud::State::HazDepura d;
        if (wv.hazDepura()) {
          if (!habia) tDep = ahoraT, cuentaDep = wv.hazCuenta(), lentosDep = g_refrescosLentos, vueltasDep = g_vueltasLargas, pintados = 0.0, perdidos = 0.0, delVisor = 0.0;
          else if (ahoraT - tDep >= 1.0) {
            pintados = wv.hazCuenta() >= cuentaDep ? (double)(wv.hazCuenta() - cuentaDep) / (ahoraT - tDep) : 0.0;
            /* (v1.25) the flashes, and how many are the viewer's (its turn took more than one refresh): the rest, the
               compositor's */
            perdidos = (double)(g_refrescosLentos - lentosDep) / (ahoraT - tDep);
            delVisor = std::min(perdidos, (double)(g_vueltasLargas - vueltasDep) / (ahoraT - tDep));
            tDep = ahoraT, cuentaDep = wv.hazCuenta(), lentosDep = g_refrescosLentos, vueltasDep = g_vueltasLargas;
          }
          const haz::Ajustes &ha = wv.hazAjustes();
          const float n = wv.hazRefrescos();
          const bool bfi = ha.modo == haz::BfiSimple;
          /* (v1.25) the Hz it really goes at: in BFI, the whole divisor of the panel's (haz::refrescosDe) */
          const double hzP = wv.hazHzPanel(), hzCrt = haz::hzReales(hzP, n), llegan = hs.fg.screenTotal >= 0 ? hs.fg.screenTotal :
              g_genVideoPorSeg > 0.5f ? (double)g_shownPerSec : (double)fuenteFps;
          auto num = [](double v, int dec) {
            char t[32];
            std::snprintf(t, sizeof t, "%.*f", dec, v);
            return std::string(t);
          };
          /* what is left of the trail against the usual one: a point stays lit one refresh of the panel at least (1/n of
             the frame) and, with the beam, the light ones up to the whole gain */
          const bool byItself = ha.porSiSolo(), shown = wv.hazPuesto();   /* (v1.70) by itself it may be waiting, or aside */
          const bool wasShown = shownBefore;
          shownBefore = shown;
          if (shown != wasShown) tDep = ahoraT, cuentaDep = wv.hazCuenta(), lentosDep = g_refrescosLentos, vueltasDep = g_vueltasLargas, pintados = perdidos = delVisor = 0.0;
          d.split = shown;
          const double estela = 100.0 * haz::estelaMinima(n), estelaClaros = bfi ? estela : std::min(100.0, std::max(estela, 100.0 * (double)ha.ganancia));
          const bool waitingBfi = ha.automaticBfi() && n <= 1.0f;
          d.filas.push_back({idioma::tr("Modo"), idioma::tr(ha.automaticBfi() ? "BFI automático" : bfi ? "BFI manual" : "Haz del CRT")});
          d.filas.push_back({idioma::tr(bfi ? "Hz del BFI" : "Hz del CRT"), waitingBfi ? idioma::tr("Sin cuadros negros") : bfi ? idioma::trf("{} · 1 de cada {} refrescos", {num(hzCrt, 1), num(std::floor((double)n + 0.5), 0)})
                                                               : (byItself || ha.followsOutput()) ? (shown ? num(hzCrt, 1) + " · " + idioma::tr("automático") : std::string("…")) : num(hzCrt, 2)});
          d.filas.push_back({idioma::tr("Hz del monitor"), g_beamHz.changed() ? idioma::trf("{} · a la medida del vídeo (los suyos: {})", {num(hzP, 0), num(g_beamHz.ownHz, 0)}) : num(hzP, 0)});
          d.filas.push_back({idioma::tr("Refrescos por cuadro"), shown ? num(n, 2) : std::string("…")});
          d.filas.push_back({idioma::tr("Estela que queda"), !shown ? std::string("…") : estelaClaros - estela < 1.0 ? idioma::trf("{} %", {num(estela, 0)})
                                                                                         : idioma::trf("del {} % (oscuros) al {} % (claros)", {num(estela, 0), num(estelaClaros, 0)})});
          d.filas.push_back({idioma::tr("Refrescos pintados por segundo"), pintados > 0.0 ? num(pintados, 0) : std::string("…")});
          d.filas.push_back({idioma::tr("Refrescos perdidos por segundo"),
                             !(pintados > 0.0) ? std::string("…")
                             : perdidos > 0.0 ? idioma::trf("{} · {} del visor", {num(perdidos, perdidos < 10.0 ? 1 : 0), num(delVisor, delVisor < 10.0 ? 1 : 0)})
                                              : std::string("0")});
          d.filas.push_back({idioma::tr("Cuadros tomados por segundo"), llegan > 0.5 ? num(llegan, 0) : std::string("…")});
          if (g_tarjetaMs > 0.0 && hz > 0)   /* what the frame costs the viewer, against what a refresh lasts */
            d.filas.push_back({idioma::tr("Tarjeta, por refresco"), idioma::trf("{} de {} ms", {num(g_tarjetaMs, 1), num(1000.0 / (double)hz, 1)})});
          /* (v1.70) by itself: waiting for the video's pace, or aside because there is nothing to remove; and the frames and the CRT are
             always the same, so that is not looked at (what arrives carries extra frames) */
          if (waitingBfi) {
            d.nivel = 1;
            d.titular = idioma::tr("BFI EN ESPERA");
            d.veredicto = idioma::tr("La imagen sigue visible en cada refresco. El BFI espera una salida estable y suficiente margen.");
          } else if (wv.hazModulation() < 0.999f && !bfi) {
            d.nivel = 1;
            d.titular = idioma::tr("BARRIDO REDUCIDO");
            d.veredicto = idioma::tr("El visor ha perdido refrescos. El barrido se recupera cuando la salida se estabiliza.");
          } else if (byItself && !shown && g_haz.beat.tooSlow) {
            d.nivel = 1, d.titular = idioma::tr("NO SE PUEDE AQUÍ");
            d.veredicto = idioma::trf("Con {} cuadros por segundo en un monitor de {} Hz habría que encender cada cuadro una sola vez y se vería parpadear. El haz espera.",
                                      {num(g_haz.pace.fps() * g_haz.mult, 0), num(hzP, 0)});
          } else if (byItself && !shown) {
            d.nivel = g_haz.beat.needless ? 0 : 1;
            d.titular = idioma::tr(g_haz.beat.needless ? "NO HACE FALTA" : "BUSCANDO EL RITMO");
            d.veredicto = g_haz.beat.needless
                              ? idioma::trf("Salen {} cuadros por segundo en un monitor de {} Hz: cada uno dura ya un refresco o poco más, casi lo mínimo. El haz se aparta. Con menos cuadros (cine, o la generación más baja) vuelve solo.",
                                            {num((g_haz.pace.known() ? g_haz.pace.fps() : g_haz.pace.mean) * g_haz.mult, 0), num(hzP, 0)})
                              : std::string(idioma::tr("Buscando el ritmo del vídeo o del juego: tarda dos o tres segundos. Si va a saltos y no tiene ritmo, quita el automático y pon los Hz a mano."));
          } else switch (haz::veredicto(n, hzP, pintados, hzCrt, byItself && !wv.hazDrive().loose ? hzCrt : llegan, perdidos)) {
          case haz::SinEfecto:
            if (ha.followsOutput()) {
              d.nivel = 0;
              d.titular = idioma::tr("UN REFRESCO POR IMAGEN");
              d.veredicto = idioma::tr("El barrido se ajusta cuando hay margen para varios refrescos por imagen.");
              break;
            }
            d.nivel = 2, d.titular = idioma::tr("NO FUNCIONA");
            d.veredicto = idioma::trf("No hace nada: el CRT va a los {} Hz del monitor y no queda ningún refresco que apagar. Baja los Hz del CRT: a {} ya quita la mitad de la estela.",
                                      {num(hzP, 0), num(std::floor(hzP / 2.0), 0)});
            break;
          case haz::VisorLento:
            d.nivel = 2, d.titular = idioma::tr("NO VA FINO");
            d.veredicto = idioma::trf("No va fino: el visor pinta {} de los {} refrescos del monitor por segundo, y el haz se salta franjas (parpadea a destiempo).",
                                      {num(pintados, 0), num(hzP, 0)});
            break;
          case haz::PierdeRefrescos:
            d.nivel = 1, d.titular = idioma::tr("PARPADEA A RATOS");
            d.veredicto = delVisor >= 0.5 * perdidos
                              ? idioma::trf("Parpadea a ratos: se pierden {} refrescos por segundo y cada uno es un destello. Es el visor, que tarda más de un refresco en preparar el cuadro.",
                                            {num(perdidos, 1)})
                              : idioma::trf("Parpadea a ratos: se pierden {} refrescos por segundo y cada uno es un destello. El visor va a tiempo: quien llega tarde es el compositor. Mira si pasa al mover el ratón o con otra ventana encima.",
                                            {num(perdidos, 1)});
            break;
          case haz::Parcial:
            d.nivel = 1, d.titular = idioma::tr("A MEDIAS");
            d.veredicto = byItself ? idioma::trf("Con {} refrescos por cuadro la estela baja al {} % en lo oscuro, y en lo claro baja menos: es lo que da este monitor a {} cuadros por segundo.",
                                                 {num(n, 2), num(estela, 0), num(hzCrt, 0)})
                                   : idioma::trf("Funciona a medias: con {} refrescos por cuadro la estela baja al {} % en lo oscuro, y en lo claro baja menos. Con los Hz del CRT a {} o menos baja a la mitad.",
                                      {num(n, 2), num(estela, 0), num(std::floor(hzP / 2.0), 0)});
            break;
          case haz::FuenteDistinta:
            d.nivel = 1, d.titular = idioma::tr("FUNCIONA, CON UN PERO");
            d.veredicto = llegan < hzCrt
                              ? idioma::trf("Funciona, pero llegan {} cuadros por segundo y el CRT va a {} Hz: cada cuadro se enciende más de una vez y lo que se mueve se ve doble. Iguala los Hz del CRT.",
                                            {num(llegan, 0), num(hzCrt, 0)})
                              : idioma::trf("Funciona, pero llegan {} cuadros por segundo y el CRT va a {} Hz: se saltan cuadros y el movimiento va a tirones. Iguala los Hz del CRT.",
                                            {num(llegan, 0), num(hzCrt, 0)});
            break;
          default:
            d.nivel = 0, d.titular = idioma::tr("FUNCIONA");
            d.veredicto = idioma::tr("Funciona: el haz pinta todos los refrescos del monitor. Las barras de la derecha se tienen que ver más finas que las de la izquierda al seguirlas con la vista.");
          }
          const haz::Zona &z = wv.zonaHaz();
          d.zona[0] = z.x, d.zona[1] = z.y, d.zona[2] = z.w, d.zona[3] = z.h, d.raya = z.raya;
          d.banda[0] = z.bandaY0(), d.banda[1] = z.bandaY1();
        }
        habia = !d.filas.empty();
        if (!(d == hs.hazDepura)) {
          if (d.veredicto != hs.hazDepura.veredicto && !d.veredicto.empty())
            std::printf("[shaderbeam] depuracion: %s\n", d.veredicto.c_str()), std::fflush(stdout);
          hs.hazDepura = d, ui.inputChanged = true;
        }
      }
    }
#endif
    /* (v1.17) what is watched: the sampling reads in its thread once per second (NVML, sysfs, /proc: no processes) and here
       the rows are only put together when there is a new reading or what was chosen changes */
    {
      static monitor::Muestreo muestreo;
      static long vueltaVista = -1;
      static std::string elegidoVisto;
      Hud::State &hs = ui.hud.state();
      /* (v1.18) only over a game (Rodolfo: «no quiero contador de fps en videos tampoco, que se vaya ahi»): over a video
         the box no longer had FPS and came out with only what is watched */
      const bool vigilar = hs.fpsCuadro && !g_monitor.empty() && ui.gameRelief();
      hs.fg.tiempoCuadro = g_monitor.count(monitor::kMs) > 0;   /* (v1.18) */
      muestreo.pedir(vigilar);
      const std::string elegido = monitor::aTexto(g_monitor);
      if (!vigilar) {
        if (!hs.monitor.empty()) hs.monitor.clear(), ui.inputChanged = true;
        elegidoVisto.clear();
      } else if (muestreo.vuelta() != vueltaVista || elegido != elegidoVisto) {
        vueltaVista = muestreo.vuelta(), elegidoVisto = elegido;
        hs.monitor = filasMonitor(muestreo.ultima(), g_monitor, hs.fpsModo != 0 ? hs.fpsJuego : 0.0f);
        ui.inputChanged = true;
      }
    }
    /* the depth's debug view (v1.12): the shortcut changes it in `ui` and here it goes to the lattice; below the pill, what
       each colour is (or that the converter is needed to see it) */
    wv.setVerMezcla(ui.depthDivider.position);
    wv.setDepthBlend(ui.depthBlend);
    wv.setCompactDepthMix(ui.compactDepthMix);
    ui.hud.state().depthDiagnostic = ui.verProfundidad && !wv.panelDepthComparison();
    if (!ui.hud.state().depthDiagnostic) ui.depthPointer.active = false;
    ui.hud.state().depthDivider = ui.depthDivider;
    if (ui.depthPointer.active) ui.hud.state().depthDivider.dragging = true;
    wv.setCompactDepth(ui.compactDepth && !ui.verProfundidad);
    ui.hud.state().compactDepthMissing = ui.compactDepth && !ui.verProfundidad && !wv.converterOn();   /* (v1.18) */
    const bool flatDepthPending = esShaderHub && ui.verProfundidad && !wv.hasDepthMap();
    static bool pendingLastFrame = false;
    if (wv.verProfundidad() != ui.verProfundidad || flatDepthPending != pendingLastFrame) {
      pendingLastFrame = flatDepthPending;
      wv.setVerProfundidad(ui.verProfundidad);
      ui.extraInfo = !ui.verProfundidad ? idioma::tr("vista de profundidad quitada")
                     : opts.desktop ? idioma::tr("Vista de profundidad del escritorio")
                     : esShaderHub ? idioma::tr(!shaderhub::kDepthConverter ? "Esta compilación no incluye el conversor de profundidad."
                                                : !flatDepthPending ? "El mapa de profundidad que leen los efectos (blanco = cerca)"
                                                : convActivo || convPendiente ? "Preparando la vista de profundidad…"
                                                                              : "No hay mapa de profundidad")
                     : wv.converterOn() ? idioma::tr("profundidad: blanco = cerca · naranja = saliencia · cian = plano de la pantalla")
                                        : idioma::tr("la vista de profundidad necesita el conversor (vídeo normal o dividido suavizado)");
      ui.extraHasta = glfwGetTime() + (ui.verProfundidad ? 12.0 : 3.0);
      ui.inputChanged = true;
      std::printf("[depuracion] depth preview %s%s\n", ui.verProfundidad ? "on" : "off", flatDepthPending ? " (waiting for depth)" : "");
      std::fflush(stdout);
    }
    ui.hud.state().hud = rig.hud();
    /* (2.7.9) «Detalle donde miras» in the debug view: this viewer's neural pass's zones, read from its module's status ten
       times a second (the module writes it that often while the foveation runs), drawn over the picture by the HUD */
    {
      auto &zones = ui.hud.state().foveaZones;
      static double zonesAt = -10.0;
      const bool debugView = ui.verProfundidad || ui.hud.state().desktopDepthView || ui.hud.state().depthDiagnostic;
      if (!debugView) {
        zones.visible = false;
      } else if (now - zonesAt >= 0.1) {
        zonesAt = now;
        const neuralviewer::Status ns = neuralviewer::statusNow(0.5);
        zones.visible = ns.found && ns.pid == (long)::getpid() && ns.foveated == "on" && ns.zones;
        if (zones.visible) {
          for (int i = 0; i < 4; i++) zones.full[i] = (float)ns.foveatedFull[i], zones.outer[i] = (float)ns.foveatedOuter[i];
          zones.point[0] = (float)ns.foveatedPoint[0], zones.point[1] = (float)ns.foveatedPoint[1];
          zones.follows = ns.foveatedHead == "direction" || ns.foveatedHead == "position" ? idioma::tr("Tu cabeza")
                          : ns.foveatedHead == "motion"                                   ? idioma::tr("Movimiento")
                                                                                          : idioma::tr("Centro");
          zones.faces = ns.faceBoxes;
          for (int k = 0; k < ns.faceBoxes; k++)
            for (int i = 0; i < 5; i++) zones.face[k][i] = (float)ns.faceBox[k][i];
        }
      }
    }
    /* the video's extra sentence goes away by itself, unless we are paused on purpose */
    if (!ui.extraInfo.empty() && ui.extraHasta > 0.0 && now >= ui.extraHasta) {
      ui.extraInfo.clear();
      ui.extraHasta = 0.0;
    }
    ui.hud.setInfo(infoLine(ui.hud.state(), ui.extraInfo));
    /* The hidden pill comes back by itself as soon as the pointer enters the corner we leave clickable. It is needed
       because whoever hid it is usually handling the video: the browser has the focus and no key of ours reaches us, so the
       mouse is the only door. */
    if (hoverOpensPill(ui)) {
      ui.hud.showOverlay(Hud::PillEntry::Pointer);
      ui.inputChanged = true;
      std::printf("[pastilla] pointer entered the reveal strip, showing playback controls"
                  "  (Ctrl+Shift+2 la oculta otra vez)\n");
      std::fflush(stdout);
    }
    /* (v1.69) the frame generation menu comes out on touching the right edge of the screen and hides when the mouse leaves it: over a
       video or a game, with the pill in sight or hidden, and not under what is on top (the question's card, the OEM mode's notice, the
       pill's own menus, vkDaedalus's menu) */
    {
      Hud::State &hs = ui.hud.state();
      const bool game = viewerGame(ui), below = hs.fg.video || !hs.fg.exe.empty() || game;
      hs.fgEdge = below && !opts.noHud && !hs.ask && !hs.oemAsk && !hs.panel && !hs.menuNormal && !hs.menuRendimiento && !g_ajenas.menuVkd &&
                  ui.dragging == Hud::HitNone && (!game || g_edgeInGames || ui.robando);
      const float mx = (float)ui.mx, my = (float)ui.my;
      /* the mouse taken from the game, which has not got to the veil yet (once it has, leaving it is leaving the menu) */
      bool onItsWay = false;
#ifdef HAVE_WAYLAND_WM
      const bool onVeil = ui.conVelo && ui.velo && ui.velo->ratonEnVelo();
      ui.veilReached = ui.menuTookMouse && (ui.veilReached || onVeil);
      onItsWay = ui.menuTookMouse && ui.conVelo && !ui.veilReached;
#endif
      /* a monitor on that side: the mouse is held a moment at the edge on crossing to it (KWin's edge barrier), and that is not touching */
      static double monitorsSeen = -10.0;
      static bool neighbour = false, leftNeighbour = false;
      if (now - monitorsSeen >= 2.0) {
        monitorsSeen = now, neighbour = leftNeighbour = false;
        int count = 0, x0 = 0, y0 = 0;
        GLFWmonitor **all = glfwGetMonitors(&count), *own = glfwGetWindowMonitor(win);
        if (own) glfwGetMonitorPos(own, &x0, &y0);
        for (int k = 0; own && k < count; k++) {
          int x = 0, y = 0;
          if (all[k] != own) glfwGetMonitorPos(all[k], &x, &y), neighbour = neighbour || x > x0, leftNeighbour = leftNeighbour || x < x0;
        }
      }
      const bool leftStrip = ui.mx >= 0.0 && ui.hud.onFgStrip(mx, my, true);
      const bool rightStrip = ui.mx >= 0.0 && ui.hud.onFgStrip(mx, my);
      const bool strip = hs.menuFg ? (hs.gpu.left ? leftStrip : rightStrip) : (leftStrip || rightStrip);
      const auto part = leftStrip ? hudlayout::Gpu : hudlayout::Frames;
      const auto edge = ui.hud.layout[part].edge(part);
      const bool adjacent = (edge == hudlayout::Left && leftNeighbour) || (edge == hudlayout::Right && neighbour);
      ui.edge.dwell = adjacent ? edgemenu::kDwellNeighbour : edgemenu::kDwell;
      // Allow movement from a relocated reveal strip to a floating or tilted drawer.
      if (hs.menuFg && ui.hud.layout[hs.gpu.left ? hudlayout::Gpu : hudlayout::Frames].custom)
        onItsWay = onItsWay || now-ui.edge.opened < edgemenu::kOnItsWay;
      if (hs.fg.instalando) ui.edge.moved = now;   /* the progress bar is being looked at */
      /* (1.98) with the controller the menu is out while the hub is: the mouse's edge does not take it in */
      switch (hs.pad ? edgemenu::Stay : ui.edge.step(hs.fgEdge && (!hs.menuFg || !hs.gpu.left || hs.gpu.available), hs.menuFg, strip, ui.mx >= 0.0 && ui.hud.onFgMenu(mx, my), onItsWay,
                           ui.mx, ui.my, now)) {
        case edgemenu::Open:
          hs.fgEdgeY = my;
          fgMenu(ui, true, leftStrip ? "GPU distributor" : "frame generation edge", leftStrip);
          ui.edge.opened = ui.edge.moved = glfwGetTime();   /* putting the veil takes its time */
          break;
        case edgemenu::Close:
          fgMenu(ui, false, "the mouse left it, or lay still on it");
          /* the mouse taken with its key and used here: it goes back to the game with the menu (passing by on the way to the pill's
             corner does not count) */
          if (ui.mouseForHub && ui.robando && !ui.hud.overlayVisible() && now - ui.edge.opened >= 1.0)
            ui.mouseForHub = false, devolverCursor(ui, "frame generation menu", ui.conVelo);
          break;
        case edgemenu::Stay: break;
      }
      if (ui.fgMenuWas && !hs.menuFg) hs.fg.aviso.clear();   /* what happened with it hidden is said on opening it */
      if (!hs.menuFg) hs.fg.neuralExpanded = false;
      if (hs.menuFg && hs.fg.neuralExpanded) {
        const VkImg *original = wv.fuenteReal();
        const int width = original ? original->w : 0, height = original ? original->h : 0;
        if (hs.fg.neuralWidth != width || hs.fg.neuralHeight != height) {
          hs.fg.neuralWidth = width, hs.fg.neuralHeight = height;
          ui.inputChanged = true;
        }
      }
      ui.fgMenuWas = hs.menuFg;
    }
    /* the Facetracking row only exists in the viewer: the hub does not track. It is not a button: it says with which camera
       the face is being followed and what it is seeing. */
    /* the icon buttons: which of the two kinds of 3D is really set (the converter says so) */
    ui.hud.state().modoVisible = (kind == SourceKind::Capture) && !ui.hud.state().legado && !opts.desktop;
    ui.hud.state().modo3d = ui.convInfo ? (wv.mediaFuente() ? 3 : 1) : 2;
    /* the performance pill: with the converter on and without a network */
#ifdef HAVE_ORT
    ui.hud.state().rendimiento = convActivo && red.sinRed() && !ui.oemOn;   /* (v1.48) with the OEM mode on, its own controls */
#else
    ui.hud.state().rendimiento = false;   /* without ONNX Runtime there is no converter */
#endif
    if (!ui.hud.state().rendimiento) ui.hud.state().menuRendimiento = false;
    /* the games' cursor (experimental branch): the window manager is read each frame (otherwise its messages pile up in the
       socket); on going into a game's 3D the pill is shown for a few seconds, so that the shortcuts are seen, and it leaves
       by itself without touching the mouse; and after taking the cursor away from the game, the log says whether KWin
       complied */
    {
      static double desde = -1.0;
      if (desde < 0.0) desde = now;
#ifdef HAVE_WAYLAND_WM
      if (ui.wmAbierto) ui.wm.waitAndDispatch(0);
#endif
      // Keep the opening introduction, then dismiss a pointer-opened pill promptly.
      // An open control, a held drag or controller ownership keeps it visible.
      {
        static const bool fija = entornoOdyssey("ODYSSEYVK_PASTILLA_FIJA") != nullptr;
        const Hud::State &hsP = ui.hud.state();
        float px = 0, py = 0, pw = 0, ph = 0;
        const float holgura = 24.0f * ui.hud.scale();
        const bool cerca = ui.mx >= 0.0 && ui.hud.pillBounds(&px, &py, &pw, &ph) && ui.mx >= px - holgura &&
                           ui.mx <= px + pw + holgura && ui.my >= py - holgura && ui.my <= py + ph + holgura;
        /* (v1.18) and with the settings panel open it does not leave either (MEASURED on 28 Nov with the real mouse: it hid
           by itself 5 s after opening it from its gear, with the panel in sight): the panel is another process, whether it
           is still alive is looked at twice per second */
        static double panelMirado = -1.0;
        static bool panelVivo = false;
        if (now - panelMirado >= 0.5) {
          panelMirado = now;
          panelVivo = false;
          if (FILE *fp = std::fopen(ajuste::rutaPanel().c_str(), "re")) {
            long pidP = 0;
            if (std::fscanf(fp, "%ld", &pidP) != 1) pidP = 0;
            std::fclose(fp);
            panelVivo = hubidentity::ownsProcess(pidP);
          }
        }
        /* (v1.25) with the FPS counter on, at the start it comes out and not the pill (Rodolfo: «si el fps counter esta
           activo que se muestre antes que el pill, el pill solo al acercar el mouse cuando el counter este habilitado»): in
           the session's first three seconds, as soon as it is known that the counter goes (the games' by its setting; over
           a video, once it is seen), the pill gives way to the counter. It comes back as always, on taking the
           mouse to its corner */
        const bool busy = cerca || hsP.menuRendimiento || hsP.menuNormal || hsP.menuFg || hsP.panel || panelVivo ||
                          hsP.oemAsk || hsP.ask || hsP.pad || ui.dragging != Hud::HitNone;
        static bool arranqueVisto = false;
        if (!arranqueVisto && !fija) {
          const bool contador = (ui.gameRelief() && hsP.fpsCuadro) || ui.hud.cuadroFps();
          if (now - desde > 3.0) arranqueVisto = true;
          else if (contador && ui.hud.overlayVisible() && !busy) {
            arranqueVisto = true;
            cambioCapa(ui, false, "el contador de FPS esta puesto: la pastilla sale al acercar el raton");
          }
        }
        if (ui.pillIdle.shouldHide(now, ui.hud.overlayVisible(), fija || busy))
          cambioCapa(ui, false, "idle for 2 seconds");
      }
      (void)desde;
#ifdef HAVE_WAYLAND_WM
      if (ui.robando && ui.robadoMirar > 0.0 && now >= ui.robadoMirar) {
        ui.robadoMirar = -1.0;
        bool visorActivo = false, juegoActivo = false;
        for (const WindowInfo &w : ui.wm.windows()) {
          if (w.pid == (uint32_t)::getpid() && w.active()) visorActivo = true;
          if (w.uuid == ui.devolverA && w.active()) juegoActivo = true;
        }
        if (ui.conVelo)   /* (v1.18) measured, not supposed: whether the veil has the mouse and whether the game keeps the focus */
          std::printf("[raton] con el velo: %s · %s\n",
                      ui.velo && ui.velo->ratonEnVelo() ? "el raton esta en el velo (el juego solto el cursor)"
                                                        : "el raton no ha entrado en el velo (sigue encerrado en el juego, o esta en otra pantalla)",
                      juegoActivo ? "el juego sigue siendo la ventana activa" : visorActivo ? "el visor es la ventana activa" : "el juego no es la ventana activa");
        else
        std::printf("[raton] %s\n", visorActivo ? "el visor es la ventana activa: el juego solto el cursor"
                                    : juegoActivo ? "KWin no hizo caso: el juego sigue siendo la ventana activa"
                                                  : "el juego ya no es la ventana activa");
        std::fflush(stdout);
      }
      /* (v1.18) Over a game the viewer does not keep the focus (Rodolfo, with Stray: «it sent stray to the bottom and it
         recovered by reclick», «still misplaces by itself to the bottom or minimize»). MEASURED on 27 Nov at 13:31: when
         the viewer's window appears KWin makes it the active one (foreground_booster: «Switching from steam_app_1332010 to
         odysseyvk»); the game, full screen and below, loses the focus after one second, after 6-9 s it minimises itself
         (what a full-screen Wine game without the focus does) and the service closes the 3D; a click on the game gave it
         back, and the next 3D went back to the same. Except with the pill taking its cursor away (robando), if the viewer
         is the active window the focus goes back to the game, and if it had been minimised, it is taken out. Every half
         second at the beginning; now every tenth: MEASURED on 27 Nov with Cyberpunk, which in that half second without the
         focus had already been minimised (18:26:54.65 to 55.15) and on coming back went through a window, so the service
         closed the 3D and relaunched it in a loop. Looking is dispatching what KWin has said, without waiting. While the
         viewer starts the service gives it back */
      {
        static double miradoFoco = -1.0;
        if ((!ui.robando || (ui.menuTookMouse && ui.conVelo)) && ui.gameRelief() && ui.opts && !ui.opts->captureUuid.empty() && now - miradoFoco >= 0.1 && monitorVentanas(ui)) {
          miradoFoco = now;
          bool visorActivo = false, hay = false, juegoActivo = false, juegoMinimizado = false;
          for (const WindowInfo &w : ui.wm.windows()) {
            if (w.pid == (uint32_t)::getpid() && w.active()) visorActivo = true;
            if (w.uuid == ui.opts->captureUuid) hay = true, juegoActivo = w.active(), juegoMinimizado = w.minimized();
          }
          {   /* (v1.38) to look into a flicker Rodolfo sees on opening Plasma's menu: who takes the game's focus */
            static bool hadFocus = true;
            static int said = 0;
            if (hay && juegoActivo != hadFocus) {
              hadFocus = juegoActivo;
              std::string who = "nobody (a menu or a layer)";
              for (const WindowInfo &w : ui.wm.windows())
                if (w.active()) who = w.appId;
              if (said++ < 60)
                std::printf("[focus] the game %s\n", juegoActivo ? "has it back" : ("lost it to " + who).c_str()), std::fflush(stdout);
            }
          }
          if (visorActivo && hay && !juegoActivo) {
            std::string e;
            if (juegoMinimizado) ui.wm.setState(ui.opts->captureUuid, WindowInfo::Minimized, false, &e);
            const bool ok = ui.wm.setState(ui.opts->captureUuid, WindowInfo::Active, true, &e);
            ui.wm.flush();
            static int dichos = 0;
            if (dichos++ < 5) {
              std::printf("[ventana] el visor se quedo con el foco del juego: se le devuelve%s%s%s\n", juegoMinimizado ? " (y se le saca de minimizado)" : "",
                          ok ? "" : ": no se pudo, ", ok ? "" : e.c_str());
              std::fflush(stdout);
            }
          }
        }
      }
#endif
    }
#ifdef HAVE_ORT
    ui.hud.state().preajuste = rendimiento::cual(red.mezcla(), exGanancia, exTopes, (float)exParalaje);
#endif
    /* Depth and Pop-out per mode (v1.10). By default: the converter and the smoothed split one start at Depth 75 (a fixed
       plane at 0.75, what is seen on moving it to 75) and Pop-out 50; the split one with its own relief, neutral (50 and
       0). As soon as one of the two is moved and left still for a second, THAT value is stored for THAT mode in serve.conf
       (`profundidad_conv`, `salida_conv`, `_suave`, `_sbs`) and from then on it starts with it. `profundidad_conv = auto`
       goes back to the automatic plane (the saliency chooses each scene's plane). It is not touched with the values forced
       by the command line nor in legacy mode. */
    static const bool valoresEnTaller = entornoOdyssey("ODYSSEYVK_VALORES") != nullptr;   /* to try it without a video */
    ui.hud.state().focoVisible = false;
    ui.hud.state().focoAuto = apoyoAuto;
    {
      // A missing map can be temporary. Keep the menu geometry steady while it arrives.
      auto &hs = ui.hud.state();
      const bool available = !opts.desktop && !esShaderHub && opts.track && !opts.trackFixed && !hs.legado &&
                             convActivo && hs.modo3d != 2 && (ui.oemOn || ui.gameRelief() || ui.esJuego == 0 || ui.guestVideo);
      ui.motionVideo = !(ui.oemOn || ui.gameRelief());
      const auto &policy = ui.motionVideo ? ui.motionSettings.video : ui.motionSettings.game;
      const bool guestDefault = (ui.guestVideo || ui.guestGameDepth) && !policy.configured;
      const int shown = !available ? -1 : guestDefault ? (int)parallaxaxes::Both : (int)policy.axes;
      if (shown != hs.parallaxAxes || policy.steady != hs.parallaxSteady)
        hs.parallaxAxes = shown, hs.parallaxSteady = policy.steady, ui.inputChanged = true;
    }
    if (opts.apoyo < 0.0 && opts.relieve < 0 && !ui.hud.state().legado && !opts.desktop &&
        (kind == SourceKind::Capture || valoresEnTaller)) {
      /* (2.0) Full 3D mode has its own, `salida_full3d`; its plane is always that of the window with the focus */
      static int modoValores = -1;
      static int baseDepth = 0, basePop = 0;
      static double cambioDepth = -1.0, cambioPop = -1.0;
      static std::map<std::string, std::string> conf = ajuste::leerServeConf();
      Hud::State &hs = ui.hud.state();
      const int modo = ui.oemOn && hs.modo3d != 2 ? 4 : hs.modo3d;   /* (v1.48) the OEM mode's two bars, `profundidad_oem` and `salida_oem` */
      static const char *kSufijo[] = {"", "conv", "sbs", "suave", "oem"};
      const std::string suf = (modo >= 1 && modo <= 4) ? kSufijo[modo] : "";
      if (!suf.empty() && modo != modoValores) {
        modoValores = modo;
        const bool conConversor = modo != 2;
        auto valor = [&](const std::string &k) {
          const auto it = conf.find(k);
          return it == conf.end() ? std::string() : it->second;
        };
        const std::string vd = valor("profundidad_" + suf), vp = valor("salida_" + suf);
        if (modo == 4) {
          apoyoAuto = true;
          hs.depth = vd.empty() ? oem::kDepthBar : std::max(0, std::min(oem::kDepthBarMax, std::atoi(vd.c_str())));
        } else if (conConversor && (vd == "auto" || vd == "automatico")) {
          apoyoAuto = true;
          hs.depth = 55;
        } else {
          hs.depth = vd.empty() ? (conConversor ? 75 : 50) : std::max(0, std::min(100, std::atoi(vd.c_str())));
          if (conConversor) apoyoAuto = false;
        }
        hs.popout = vp.empty() ? (modo == 4 ? oem::kPopoutBar : conConversor ? 50 : 0) : std::max(-50, std::min(50, std::atoi(vp.c_str())));
        profundidadVista = hs.depth;
        baseDepth = hs.depth, basePop = hs.popout;
        cambioDepth = cambioPop = -1.0;
        std::printf("[valores] %s: profundidad %d%s · salida %d (%s)\n", suf.c_str(), hs.depth,
                    conConversor ? (apoyoAuto ? " (plano automatico)" : " (plano fijo)") : "", hs.popout,
                    vd.empty() && vp.empty() ? "de fabrica" : "recordados");
        std::fflush(stdout);
      } else if (!suf.empty() && !ui.modoPedido && !ui.convWant && !ui.convToggle && !ui.convFuera) {
        /* the user moved it: it is waited until it is left still for a second and only that one is stored */
        auto vigila = [&](int ahora, int &base, double &desde, const char *clave) {
          if (ahora == base) { desde = -1.0; return; }
          static std::map<std::string, int> visto;
          const std::string k = std::string(clave) + "_" + suf;
          if (desde < 0.0 || visto[k] != ahora) { desde = now; visto[k] = ahora; return; }
          if (now - desde < 1.0) return;
          std::string e;
          if (ajuste::fijarEnServeConf(k, std::to_string(ahora), &e)) {
            conf[k] = std::to_string(ahora);
            std::printf("[valores] %s = %d recordado\n", k.c_str(), ahora);
          } else {
            std::fprintf(stderr, "[valores] no se pudo guardar %s: %s\n", k.c_str(), e.c_str());
          }
          std::fflush(stdout);
          base = ahora;
          desde = -1.0;
        };
        vigila(hs.depth, baseDepth, cambioDepth, "profundidad");
        vigila(hs.popout, basePop, cambioPop, "salida");
      }
      /* the automatic Focus (experimental branch): the pill's «AI» chip, with the converter and the network. Set, the
         screen's plane is the automatic one with the saliency and `profundidad_<modo> = auto` is stored; removed, Depth
         comes back with the value where the subject was at that moment (the image does not jump) and that number is
         stored. */
      const bool conConv = modo == 1 || modo == 3;
      hs.focoVisible = !suf.empty() && conConv && convActivo && !red.sinRed();
      /* (v1.50) the margin of reach and the head's parallax over a video: what the sliders say is put to work at once and, with
         the mouse released and half a second still, it is stored */
      {
        static double moved = -1.0, turned = -1.0, pressed = -1.0;   /* a slider moved and not stored: margin, parallax, strength */
        static bool seeded = false;
        /* (v1.68) the figures over a game come out of serve.conf, and of its own line once the game is known (relief_memory.h) */
        auto gameFigures = [&](const std::map<std::string, std::string> &from) {
          ui.oemMargin = oem::kMarginDefault, ui.oemParallax = oem::kHeadDefault;
          ui.gameMargin = oem::kMarginDefault, ui.gameParallax = oem::kHeadDefault, ui.gameStrength = relief::kStrengthDefault;
          const auto om = from.find("alcance_margen_oem"), op = from.find("paralaje_oem");   /* (v1.56) */
          if (om != from.end()) ui.oemMargin = std::max(0, std::min(reach::kMost, std::atoi(om->second.c_str())));
          if (op != from.end()) ui.oemParallax = std::max(0, std::min(oem::kHeadMost, std::atoi(op->second.c_str())));
          const auto gm = from.find("alcance_margen_juego"), gp = from.find("paralaje_juego");   /* (v1.58) */
          if (gm != from.end()) ui.gameMargin = std::max(0, std::min(reach::kMost, std::atoi(gm->second.c_str())));
          if (gp != from.end()) ui.gameParallax = std::max(0, std::min(oem::kHeadMost, std::atoi(gp->second.c_str())));
          if (const auto gs = from.find("relieve_fuerza_juego"); gs != from.end()) ui.gameStrength = relief::strengthFrom(gs->second);
        };
        if (!seeded) {
          seeded = true;
          const auto it = conf.find("alcance_margen");
          if (it != conf.end()) ui.reachMargin = std::max(0, std::min(reach::kMost, std::atoi(it->second.c_str())));
          const auto ip = conf.find("paralaje_video");
          if (ip != conf.end()) ui.videoParallax = std::max(0, std::min(100, std::atoi(ip->second.c_str())));
          if (const auto vs = conf.find("relieve_fuerza"); vs != conf.end()) ui.videoStrength = relief::strengthFrom(vs->second);
          gameFigures(conf);
        }
        /* whose sliders they are: 1 = a video's, 2 = the OEM mode's (v1.56), 3 = a game's in the other modes (v1.58, Rodolfo: «que
           nativa y los otros modos tambien tengan su paralaje como el de samsung»), 0 = there are none */
        const int whose = ui.oemOn && modo == 4 && convActivo ? 2 : !hs.focoVisible || ui.oemOn ? 0 : seguroNoJuego(ui) ? 1 : ui.gameRelief() ? 3 : 0;
        static const char *kWhere[] = {"", "over a video", "in the OEM mode", "over a game"};
        auto marginOf = [&](int of) -> int & { return of == 2 ? ui.oemMargin : of == 3 ? ui.gameMargin : ui.reachMargin; };
        auto headOf = [&](int of) -> int & { return of == 2 ? ui.oemParallax : of == 3 ? ui.gameParallax : ui.videoParallax; };
        static int whoseBefore = 0;
        /* (v1.68) over a game, its three figures go to its own line; the rest (and a game that is not known) to serve.conf */
        static std::string readFor;   /* the game the figures are of; "" = serve.conf's */
        auto ofTheGame = [&](int of) {
          const std::string key = of < relief::kOem ? std::string() : reliefmem::keyOf(readFor, of == relief::kOem);
          if (key.empty()) return false;
          const relief::Preset now3{marginOf(of), of == relief::kOem ? relief::kStrengthDefault : ui.gameStrength, headOf(of)};
          const bool ok = reliefmem::store(key, now3);
          std::printf("[foco] %s, game %s: margin of reach %d %%, strength %d %%, head parallax %d %%%s\n", kWhere[of], key.c_str(), now3.margin, now3.strength, now3.parallax, ok ? "" : " · not stored");
          std::fflush(stdout);
          if (ok) moved = turned = pressed = -1.0;
          return ok;
        };
        auto storeStrength = [&](int of) {
          pressed = -1.0;
          if (ofTheGame(of)) return;
          const int v = of == relief::kGame ? ui.gameStrength : ui.videoStrength;
          std::string e;
          const bool ok = ajuste::fijarEnServeConf(of == relief::kGame ? "relieve_fuerza_juego" : "relieve_fuerza", std::to_string(v), &e);
          std::printf("[foco] strength of the relief %s: %d %%%s\n", kWhere[of], v, ok ? "" : (" · not stored: " + e).c_str());
          std::fflush(stdout);
        };
        auto storeParallax = [&](int of) {
          turned = -1.0;
          if (ofTheGame(of)) return;
          const int v = headOf(of);
          std::string e;
          const bool ok = ajuste::fijarEnServeConf(of == 2 ? "paralaje_oem" : of == 3 ? "paralaje_juego" : "paralaje_video", std::to_string(v), &e);
          std::printf("[foco] head parallax %s: %d %% of the real geometry%s\n", kWhere[of], v, ok ? "" : (" · not stored: " + e).c_str());
          std::fflush(stdout);
        };
        auto storeMargin = [&](int of) {
          moved = -1.0;
          if (ofTheGame(of)) return;
          const int v = marginOf(of);
          std::string e;
          const bool ok = ajuste::fijarEnServeConf(of == 2 ? "alcance_margen_oem" : of == 3 ? "alcance_margen_juego" : "alcance_margen", std::to_string(v), &e);
          std::printf("[foco] margin of reach %s: %d %% (x%.2f now)%s\n", kWhere[of], v,
                      of == 2 ? (double)oem::widened(v) : (double)reach::reachAt(wv.eye().z, v), ok ? "" : (" · not stored: " + e).c_str());
          std::fflush(stdout);
        };
        /* (v1.68) another game is known (or it came late): what was moved belongs to the one before, and this one's figures are its own line's,
           or serve.conf's. Not with a slider being dragged */
        const auto &reliefKey = ui.guestGameDepth ? ui.guestSteam : ui.gameKey;
        if (reliefKey != readFor && ui.dragging == Hud::HitNone) {
          if (turned >= 0.0) storeParallax(whoseBefore);
          if (moved >= 0.0) storeMargin(whoseBefore);
          if (pressed >= 0.0) storeStrength(whoseBefore);
          readFor = reliefKey;
          gameFigures(ajuste::leerServeConf());
          relief::Preset own{};
          if (reliefmem::of(reliefmem::keyOf(readFor, false), &own)) {
            ui.gameMargin = own.margin, ui.gameStrength = own.strength, ui.gameParallax = own.parallax;
            std::printf("[foco] game %s: margin of reach %d %%, strength %d %%, head parallax %d %% (its own)\n", readFor.c_str(), own.margin, own.strength, own.parallax);
            std::fflush(stdout);
          }
          if (reliefmem::of(reliefmem::keyOf(readFor, true), &own)) ui.oemMargin = own.margin, ui.oemParallax = own.parallax;
          hs.reachMargin = hs.headParallax = hs.reliefStrength = -1;
        }
        if (whose != whoseBefore) {   /* what was moved is stored in its own key, and they come out with the other's values */
          if (turned >= 0.0) storeParallax(whoseBefore);
          if (moved >= 0.0) storeMargin(whoseBefore);
          if (pressed >= 0.0) storeStrength(whoseBefore);
          whoseBefore = whose;
          hs.reachMargin = hs.headParallax = hs.reliefStrength = -1;
          hs.headParallaxMost = whose >= 2 ? oem::kHeadMost : 100;
        }
        int &margin = marginOf(whose), &head = headOf(whose);
        if (!whose || hs.reachMargin < 0) {
          const int shown = whose ? margin : -1;
          if (hs.reachMargin != shown) hs.reachMargin = shown, ui.inputChanged = true;
        } else if (hs.reachMargin != margin) {
          margin = hs.reachMargin;
          moved = now;
        }
        const bool tracked = whose && opts.track && !opts.trackFixed;
        const int parallaxNow = head >= 0 ? head : (int)std::lround(std::min(1.0, std::fabs(headParallaxGain())) * 100.0);
        if (!tracked || hs.headParallax < 0) {
          const int shown = tracked ? parallaxNow : -1;
          if (hs.headParallax != shown) hs.headParallax = shown, ui.inputChanged = true;
        } else if (hs.headParallax != parallaxNow) {
          head = hs.headParallax;
          turned = now;
        }
        /* (v1.68) the strength: in Auto, over a video and over a game in the other modes */
        const bool strengthLocked = whose == relief::kVideo && ui.youtubeStrength > 0;
        const bool withStrength = (whose == relief::kVideo || whose == relief::kGame) && apoyoAuto && !strengthLocked;
        int &strengthNow = whose == relief::kGame ? ui.gameStrength : ui.videoStrength;
        if (!withStrength || hs.reliefStrength < 0) {
          const int shown = withStrength ? strengthNow : -1;
          if (hs.reliefStrength != shown) hs.reliefStrength = shown, ui.inputChanged = true;
        } else if (hs.reliefStrength != strengthNow) {
          strengthNow = hs.reliefStrength;
          pressed = now;
        }
        /* a preset asked for: its three figures at once (the parallax, if there is a head to follow), and they are stored */
        if (ui.reliefPresetAsked >= 0) {
          const relief::Preset *presets = relief::presetsOf(whose);
          if (presets && (apoyoAuto || whose == relief::kOem)) {
            const relief::Preset &p = presets[std::min(2, ui.reliefPresetAsked)];
            marginOf(whose) = p.margin, hs.reachMargin = p.margin;
            if (whose != relief::kOem && !strengthLocked) strengthNow = p.strength, hs.reliefStrength = withStrength ? p.strength : -1;
            const bool takes = relief::takesParallax(headOf(whose));
            if (takes) {   /* over a game or in the OEM mode the line keeps it even if nothing follows the head now */
              headOf(whose) = p.parallax;
              if (tracked) hs.headParallax = p.parallax;
            }
            moved = pressed = -1.0;   /* what is pending of the parallax stays: if the preset does not change it, it is stored below */
            if (takes) turned = -1.0;
            if (!ofTheGame(whose)) {
              storeMargin(whose);
              if (whose != relief::kOem && !strengthLocked) storeStrength(whose);
              if (takes && tracked) storeParallax(whose);
            }
            std::printf("[foco] preset %d %s: margin %d %%, strength %d %%, head parallax %d %%\n", std::min(2, ui.reliefPresetAsked), kWhere[whose], p.margin, p.strength, headOf(whose));
            std::fflush(stdout);
            ui.inputChanged = true;
          }
          ui.reliefPresetAsked = -1;
        }
        const int presetNow = relief::which(whose, marginOf(whose), strengthNow, tracked ? headOf(whose) : -1);
        const bool parallaxTakes = tracked && relief::takesParallax(headOf(whose));
        if (hs.reliefWhose != whose || hs.reliefPreset != presetNow || hs.reliefTakesParallax != parallaxTakes)
          hs.reliefWhose = whose, hs.reliefPreset = presetNow, hs.reliefTakesParallax = parallaxTakes, ui.inputChanged = true;
        if (turned >= 0.0 && ui.dragging == Hud::HitNone && now - turned >= 0.5) storeParallax(whose);
        if (moved >= 0.0 && ui.dragging == Hud::HitNone && now - moved >= 0.5) storeMargin(whose);
        if (pressed >= 0.0 && ui.dragging == Hud::HitNone && now - pressed >= 0.5) storeStrength(whose);
      }
      /* (v1.12) the Auto/Manual button's menu is valid without a converter too (only Manual): it is closed in Rendimiento,
         which has its own */
      if (convActivo && red.sinRed() && !ui.oemOn) hs.menuNormal = false;   /* (v1.56) in the OEM mode its bars, whatever it came from */
      if (ui.focoPedido) {
        const bool quiereAuto = ui.focoPedido == 1;
        ui.focoPedido = 0;
        if (hs.focoVisible && quiereAuto != apoyoAuto) {
          const std::string k = "profundidad_" + suf;
          std::string e, valor;
          if (!apoyoAuto) {
            apoyoAuto = true;
            hs.depth = 55;
            valor = "auto";
            if (!red.saliencia()) {
              red.setSaliencia(true);
              ajuste::fijarEnServeConf("saliencia", "si", &e);
            }
          } else {
            /* to Manual: Depth where the subject was and the Pop-out that was being computed (if it fits in the slider), so
               that the image does not jump */
            apoyoAuto = false;
            hs.depth = std::max(0, std::min(100, hs.focoPlano > 0 ? hs.focoPlano : (int)std::lround(red.focusPlane() * 100.0f)));   /* (v1.68) the plane it was at, with its strength */
            valor = std::to_string(hs.depth);
            hs.popout = std::max(-50, std::min(50, hs.focoSalida));
            basePop = hs.popout;
            cambioPop = -1.0;
            std::string e2;
            if (ajuste::fijarEnServeConf("salida_" + suf, std::to_string(hs.popout), &e2)) conf["salida_" + suf] = std::to_string(hs.popout);
          }
          profundidadVista = hs.depth;
          baseDepth = hs.depth;
          cambioDepth = -1.0;
          const bool guardado = ajuste::fijarEnServeConf(k, valor, &e);
          if (guardado) conf[k] = valor;
          std::printf("[foco] %s · %s = %s%s%s\n", apoyoAuto ? "Auto: el plano lo elige la saliencia y la salida se calcula"
                                                            : "Manual: la Profundidad vuelve donde estaba el sujeto y la Salida la que se calculaba",
                      k.c_str(), valor.c_str(), guardado ? "" : " (no se guardo: ", guardado ? "" : (e + ")").c_str());
          std::fflush(stdout);
          ui.inputChanged = true;
        }
      }
      hs.focoAuto = apoyoAuto;
    }
    ui.hud.state().controlOjo = opts.track;   /* since v0.78 it only says whether tracking was ASKED FOR: the row is no longer painted */
#ifdef HAVE_OPENCV
    {
      Hud::State &hs = ui.hud.state();
      const TrackFeedState fs = feed.state();
      hs.rastreoVivo = rastreoVivo;
      hs.rastreoEstudio = fs.esMonitor;
      hs.rastreoCara = fs.cara;
      hs.rastreoCamara = fs.nombre.empty() ? fs.camera : fs.nombre;
      hs.rastreoRespaldo = rastreoVivo ? fs.standInFor : std::string();
      hs.uncalibrated = !rastreoVivo && fs.uncalibrated;
#ifdef HAVE_CAPTURE
      hs.headPosePreview.visible = desktopPreviewOn3D && !opts.no3d && (ui.verProfundidad || ui.compactDepth);
#if defined(__linux__) && defined(HAVE_WAYLAND_WM)
      if (!hs.headPosePreview.visible) {
        stopPoseCapture(ui, opts.desktop);
        ui.poseReturnFocus.clear();
      }
      hs.headPosePreview.captureAvailable = hs.headPosePreview.visible && rastreoVivo;
      hs.headPosePreview.capturing = ui.poseCapture.get() >= 0;
      if (hs.headPosePreview.captureAvailable && !hs.headPosePreview.capturing && monitorVentanas(ui)) {
        for (const auto &window : ui.wm.windows()) {
          if (window.active() && window.mapped && window.pid != (uint32_t)::getpid()) {
            ui.poseReturnFocus = window.uuid;
            break;
          }
        }
      }
#endif
      if (hs.headPosePreview.visible) {
        const auto &sample = fs.sample;
        hs.headPosePreview.valid = rastreoVivo && fs.seen && fs.age >= 0.0 && fs.age <= 0.15 && sample.headAnglesValid;
        hs.headPosePreview.yaw = (float)sample.yawDegrees;
        hs.headPosePreview.pitch = (float)sample.pitchDegrees;
        hs.headPosePreview.roll = (float)sample.rollDegrees;
      }
#endif
      if (hs.uncalibrated)
        hs.rastreoNota = idioma::tr(fs.note.c_str());
      else if (!rastreoVivo)
        hs.rastreoNota = idioma::tr(feed.opening() ? "abriendo la camara: la trama va con la pose de fabrica mientras tanto"
                                                   : "camara sin abrir: la trama va con la pose de fabrica");
      else if (!fs.note.empty())
        hs.rastreoNota = idioma::tr(fs.note.c_str());
      else
        hs.rastreoNota = fs.mode + " · " + idioma::tr(fs.cara ? "cara a la vista" : "sin cara");
    }
#else
    ui.hud.state().rastreoVivo = false;
    ui.hud.state().rastreoNota = idioma::tr("sin rastreo (compilado sin OpenCV)");
#endif
    stretch.mark("the state and the settings");
    if (ui.videoGuidePreference) ui.hud.state().padGuideCollapsed = ui.hud.state().menuFg || *ui.videoGuidePreference;
    ui.hud.begin(fbW, fbH);   /* scale by physical pixels: see the canvas's comment above */
    if (ui.padFocusFrameGen) {
      ui.padFocusFrameGen = false;
      if (ui.hud.padFocusFrameGeneration()) ui.hud.begin(fbW, fbH);
    }
    /* the pill changed places or was hidden: the box that lets the mouse through is updated here */
    /* while taking the cursor away from a game, the viewer keeps the whole mouse */
    /* (v1.23) with the pill in sight, the viewer hears the whole window's clicks: one outside it hides it (clicFuera).
       Hidden, the mouse goes through it again as always. Not with the question's card or with one of the box's menus
       open */
    /* (v1.67) except for the presentation of a video: the pill comes out by itself for a few seconds and the click has to reach the video, not be
       spent on hiding it («inicia en el hub con el cursor y todo, pero debo dar un click para pausa»). Brought by hand, as always */
    // YouTube keeps the rest of the screen clickable while the pill is visible.
    ui.oyeClicFuera = !opts.noPassthrough && !ui.youtube && !ui.robando && (ui.gameRelief() || ui.presentacionHecha) &&
                      ui.hud.pillAcceptsOutsideClick(ui.gameGuide.view());
    aplicarRegionEntrada(win, &ui.region, &ui, !opts.noPassthrough && !ui.robando && !ui.oyeClicFuera);
    /* (v1.17) with the pill hidden too, if the FPS box is there (it stays in the corner); (1.98) or the edges' notice of opening */
    const bool hudVisible = ui.hud.overlayVisible() || ui.hud.cuadroFps() || ui.hud.fgMenuShown() ||
                            ui.hud.state().edgeHint > 0.0f || ui.hud.state().headPosePreview.visible ||
                            ui.hud.state().depthDiagnostic;
    // Keep the reference. A temporary in the other branch of ?: copies all visible vertices.
    if (hudVisible) wv.setHud(ui.hud.vertices());
    else wv.setHud({});
    wv.setHudState(rig.hud());
    /* (v1.58) the hub's cursor: woven, on top of the pill, with the 3D on; without it, the compositor's, with the same shape and the
       same colour (cursor3d.h) */
    // Publish the viewer's accent with its output and PID for the passive guide and desktop pointer.
    {
      static double toldAt = -10.0;
      if (glfwGetTime() - toldAt >= 2.0) {
        toldAt = glfwGetTime();
        std::array<float, 3> tone{};
        ui.hud.cursorAccent(tone.data());
        const std::string &output = g_pantallaVisor.empty() ? opts.output : g_pantallaVisor;
#ifdef HAVE_WAYLAND_WM
        if (!ui.gameGuideInViewer && ui.gameGuide.view() != pad::GameGuideView::Hidden)
          ui.gameGuideLayer.show(ui.gameGuide.view(), output, tone);
#endif
        if (FILE *f = std::fopen(rutaEstadoOdyssey("acento-cursor").c_str(), "we")) {
          std::fprintf(f, "%02x%02x%02x\n%s %ld\n", (int)(tone[0] * 255.0f + 0.5f), (int)(tone[1] * 255.0f + 0.5f),
                       (int)(tone[2] * 255.0f + 0.5f), output.empty() ? "-" : output.c_str(), (long)::getpid());
          std::fclose(f);
        }
      }
    }
    const bool padCursor = ui.hud.state().pad || ui.hud.state().padPointer;
    const int style = Overlay::cursorStyle(padCursor);
    static bool hubCursor = false;
#ifdef HAVE_WAYLAND_WM
    if (ui.velo) ui.velo->controllerCursor(padCursor);
#endif
    if (hubCursor && style == 0) {   /* (v1.59) back to the desktop's */
      hubCursor = false;
      wv.noCursor();
#ifdef HAVE_WAYLAND_WM
      if (ui.velo) ui.velo->cursorHidden(false);
#endif
      glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
      if (arrow) glfwSetCursor(win, arrow);
      ui.inputChanged = true;
    }
    if (style != 0) {
      const bool again = !hubCursor;
      hubCursor = true;
      float rgb[3];
      ui.hud.cursorAccent(rgb);
      const double since = ui.mouseTaken >= 0.0 ? glfwGetTime() - ui.mouseTaken : 1e9;
      const bool ring = since < cursor3d::kPulse;
      const int size = cursor3d::sizeFor(fbH);
      // The controller uses a round pointer at the screen plane.
      const bool woven = wv.tuning().weave && style != 2;
      const bool hideNative = woven || ui.hud.state().padPointer;
      bool in = glfwGetWindowAttrib(win, GLFW_HOVERED) != 0;   /* over the pill, or the mouse taken from the game (the veil) */
#ifdef HAVE_WAYLAND_WM
      if (ui.robando && ui.conVelo && ui.velo) in = ui.velo->ratonEnVelo();
#endif
      double cx = ui.mx, cy = ui.my;
      /* ODYSSEYVK_CURSOR_PRUEBA=x,y (workshop): drawn there, without a mouse */
      static const char *probe = entornoOdyssey("ODYSSEYVK_CURSOR_PRUEBA");
      if (probe && std::sscanf(probe, "%lf,%lf", &cx, &cy) == 2) in = true;
      const bool over = woven && in && cx >= 0.0 && cy >= 0.0;
      if (over) wv.setCursor((float)cx, (float)cy, (float)size, rgb, (float)size * 0.13f, ring ? (float)(since / cursor3d::kPulse) : -1.0f);
      else wv.noCursor();
      if (ring && over) ui.inputChanged = true;   /* it is painted while it opens */
      static int hiddenSeen = -1, styleSeen = -1;
      static float shown[3] = {-1.0f, -1.0f, -1.0f};
      const bool changed = again || style != styleSeen || rgb[0] != shown[0] || rgb[1] != shown[1] || rgb[2] != shown[2];
      styleSeen = style;
#ifdef HAVE_WAYLAND_WM
      if (ui.velo) {
        ui.velo->cursorColour(rgb);
        ui.velo->cursorHidden(hideNative);
      }
#endif
      if ((int)hideNative != hiddenSeen || again)
        hiddenSeen = hideNative, glfwSetInputMode(win, GLFW_CURSOR, hideNative ? GLFW_CURSOR_HIDDEN : GLFW_CURSOR_NORMAL);
      if (changed) {
        static GLFWcursor *jewel = nullptr;
        float sx = 1.0f, sy = 1.0f;
        glfwGetWindowContentScale(win, &sx, &sy);
        const int px = (int)std::lround((double)size / std::max(1.0f, sx));
        cursor3d::Image im = style == 2 ? cursor3d::drawDot(px, rgb) : cursor3d::draw(px, rgb);
        for (size_t k = 0; k + 3 < im.bgra.size(); k += 4) {   /* GLFW wants RGBA, not premultiplied */
          const int a = im.bgra[k + 3];
          std::swap(im.bgra[k], im.bgra[k + 2]);
          for (int q = 0; q < 3 && a > 0; q++) im.bgra[k + (size_t)q] = (uint8_t)std::min(255, im.bgra[k + (size_t)q] * 255 / a);
        }
        GLFWimage gi{im.w, im.h, im.bgra.data()};
        GLFWcursor *c = glfwCreateCursor(&gi, im.hotX, im.hotY);
        if (c) {
          glfwSetCursor(win, c);
          if (jewel) glfwDestroyCursor(jewel);
          jewel = c;
        }
        for (int k = 0; k < 3; k++) shown[k] = rgb[k];
      }
    }

    /* ---- the eye's pose the lattice sees -------------------------------------- The base is the start's nominal one; with
       the tracking on (the pill's button or the T key) the camera keeps moving it, and if it steps aside the nominal one
       comes back. Nothing else: the angle that could be turned by hand with the slider was removed in v0.34 because it
       duplicated what the camera measures. */
    if (!ui.ojoBasePuesto) {
      ui.ojoBasePuesto = true;
      ui.ojoBase = EyePose{opts.eyeX, opts.eyeY, opts.eyeZ};
#ifdef HAVE_OPENCV
      measuredMotionPose = ui.ojoBase;
#endif
    }
    bool fresco = false;
    double awayWeight = 0.0;   /* (4.0) how much of the nominal pose the lattice is aimed at (head_away.h) */
#ifdef HAVE_OPENCV
#ifdef HAVE_CAPTURE
    const bool angularMotion = opts.desktop && deskOptions.angularMotion;
    /* (2.7.13) and while «Detalle donde miras» follows the head on any page: this tracker is the one the parallax and the foveation
       share (headshare.h), so it measures where the head points for the plugin instead of anyone opening the camera again. The
       angles only add to the sample: the head's place, and so the parallax, is the same with them or without. Before, the start
       asked for them and this line took them away on the first frame, and a change in the panel never reached a running viewer */
    static bool foveaHead = false;
    static double foveaLookedAt = -10.0;
    if (now - foveaLookedAt >= 1.0) foveaLookedAt = now, foveaHead = neuralfovea::wantsHead("*") || neuralStage.followsHead(neuralContent());
    const bool headAnglesNeeded = angularMotion || ui.hud.state().headPosePreview.visible || foveaHead || g_headAnglesAsked;
    if (fo.set.sampleHeadAngles != headAnglesNeeded) {
      fo.set.sampleHeadAngles = headAnglesNeeded;
      feed.sampleHeadAngles(headAnglesNeeded);
    }
    if (angularMotionWas != angularMotion) {
      angularMotionWas = angularMotion;
      if (!angularMotion) { headRecenterAt = -1.0; recenterTicket.clear(); }
      headDirection = {};
      angularTarget = angularNow = desktopDirection = {};
      angleSample = -1;
      wv.setGazeTilt(0.0f, 0.0f);
    }
    if (angularMotion && headRecenterAt >= 0.0 && now >= headRecenterAt) {
      headRecenterAt = -1.0;
      headDirection = {};
      angularTarget = {};
      angleSample = -1;
    }
#endif
    /* and if the camera was busy when the session started, it is retried. Whoever usually has it is the settings window's
       preview (`ctl camera-preview`), which on seeing that this session wants the camera releases it within half a second: that way
       the tracking joins halfway through the session instead of staying out the whole session. Few attempts and spaced out,
       so as not to hammer the USB if something else really is using the camera. */
    constexpr int maxCameraRetries = 6;
    if (opts.track && !rastreoVivo) {
      /* every opening, the first one included, runs on the feed's own thread (startInBackground): the loop only asks */
      std::string trk;
      const TrackFeed::Opening opening = feed.poll(&trk);
      if (opening == TrackFeed::Opening::Ready) {
        rastreoVivo = true;
        headcal::markCamera("ready");
        const TrackFeedState arr = feed.state();
        if (intentosCamara == 0) {
          std::printf("[rastreo] %s en %s, buscando la cara\n", arr.camera.c_str(), arr.mode.c_str());
          /* the [arranque] line usually went out already, with the first 3D frame: the camera's moment gets its own */
          std::printf("[arranque] camara lista %.0f ms despues de pedirla, sin parar el visor\n",
                      (now - camaraPedidaEn) * 1000.0);
        } else
          std::printf("[rastreo] tracking started on retry %d: %s in %s\n", intentosCamara, arr.camera.c_str(), arr.mode.c_str());
        std::fflush(stdout);
      } else if (opening == TrackFeed::Opening::Failed) {
        ultimoIntentoCamara = now;
        /* (3.0.56) on a monitor with a lens its camera is looked for until it comes (Rodolfo: «debe rebuscarse si no lo detecta»):
           by its USB ids each time, a hung one skipped until the monitor is turned off and on */
        headcal::markCamera(fo.monitorOnly && !opts.legado ? "searching" : intentosCamara >= maxCameraRetries ? "failed" : "opening");
        if (intentosCamara == 0)
          std::fprintf(stderr, "[rastreo] no arranco: %s\n", trk.c_str());
        else if (fo.monitorOnly && !opts.legado) {   /* (3.1.2) searched for until it comes: the log says so, never «could not start» */
          if (camhang::logSearch(intentosCamara))
            std::fprintf(stderr, "[rastreo] %s\n", camhang::searchNote(intentosCamara, camhang::searchDelay(intentosCamara), trk).c_str());
        } else if (intentosCamara == maxCameraRetries && !feed.state().uncalibrated)
          std::fprintf(stderr, "[rastreo] tracking could not start after %d retries: %s\n", intentosCamara, trk.c_str());
        std::fflush(stderr);
      } else if (opening == TrackFeed::Opening::Idle && (intentosCamara < maxCameraRetries || (fo.monitorOnly && !opts.legado)) &&
                 now - ultimoIntentoCamara >= camhang::searchDelay(intentosCamara)) {
        intentosCamara++;
        const bool finalAttempt = intentosCamara == maxCameraRetries && !(fo.monitorOnly && !opts.legado);
        feed.startInBackground(fo, finalAttempt ? TrackFeed::Attempt::Final : TrackFeed::Attempt::CanRetry);
      }
    }
    if (rastreoVivo) {
      {   /* (3.0.56) the open camera stopped giving frames (the monitor turned off, its camera hung): said to the panel */
        static int said = -1;
        const int now3 = feed.searching() ? 1 : 0;
        if (now3 != said) said = now3, headcal::markCamera(now3 ? "searching" : "ready");
      }
      const TrackFeedState fs = feed.state();
      const double altoCm = (double)fbH * wv.field().pxPcm;
      const bool dentro = fs.sample.panelCentimetres[1] >= -50.0 && fs.sample.panelCentimetres[1] <= 50.0 &&
                          fs.sample.panelCentimetres[2] >= 50.0 && fs.sample.panelCentimetres[2] <= 130.0;
      fresco = fs.seen && fs.age >= 0.0 && fs.age <= 0.15 && dentro;
      {
        /* (2.0) for the rest of the runtime, which cannot open the camera (headshare.h). (2.7.9) With where the head points and the
           panel's size, for the foveated neural rendering (headlook.h) */
        static headlook::Look look;
        double at[2];
        const double panel[2] = {(double)fbW * wv.field().pxPcm, altoCm};
        /* (3.0.22) a webcam measures from itself, at the screen's top edge: the panel's middle is half its height lower (as
           `headstream --share` says it). The headshare is always from the panel's middle */
        double head[3] = {fs.sample.panelCentimetres[0], fs.sample.panelCentimetres[1], fs.sample.panelCentimetres[2]};
        if (fs.mono) head[1] += 0.5 * altoCm;
        const int kind = look.point(head, fs.sample.headAnglesValid, fs.sample.yawDegrees, fs.sample.pitchDegrees, at, panel);
        /* (3.0.44) the user's calibration for this monitor and camera, and «Centrar la postura»: the neutral taken again */
        {
          static headcal::Tracker cal;
          std::string key, model;
          headCalibrationMonitor(g_pantallaVisor, now, &key, &model);
          double mapped[2] = {at[0], at[1]};
          static bool mesh = false;   /* (3.1.2) the angles' source, kept over frames without angles */
          if (fs.sample.headAngleSource) mesh = fs.sample.headAngleSource == 2;
          if (cal.step(key, model, fs.mono, mapped, now, mesh)) look.forget(), std::printf("[head] centred again: the neutral is taken anew\n"), std::fflush(stdout);
          cal.settled(look.ready(), look.withoutAngles(headlook::monotonicSeconds()));   /* (3.0.56) the panel waits for it */
          g_headAnglesAsked = cal.wantsAngles(now);   /* (4.0) the calibration and «Recentrar cara» need the angles measured */
          look.drift(!cal.measuring());
          headshare::Angles angles;   /* (3.0.56) for the head probe */
          angles.valid = fs.sample.headAnglesValid, angles.neutralReady = look.ready();
          angles.yaw = fs.sample.yawDegrees, angles.pitch = fs.sample.pitchDegrees;
          angles.neutralYaw = look.neutralYaw(), angles.neutralPitch = look.neutralPitch();
          angles.raw[0] = at[0], angles.raw[1] = at[1], angles.mesh = mesh;
          headshare::publishAngles(angles);
          if (kind == 2) at[0] = mapped[0], at[1] = mapped[1];
        }
        headshare::publish(fresco, head, kind, at, panel);
        /* (3.0.22) which camera, for the panel (headshare.h, Source) */
        static double sourceAt = -1.0;
        static long long goodBefore = -1;
        static double rate = 0.0;
        if (now - sourceAt >= 1.0) {
          if (goodBefore >= 0 && sourceAt > 0.0) rate = (double)(fs.good - goodBefore) / (now - sourceAt);
          goodBefore = fs.good, sourceAt = now;
          headshare::Source src;
          src.kind = !fs.mono ? headshare::Source::Monitor : fs.standInFor.empty() ? headshare::Source::Webcam : headshare::Source::WebcamStandIn;
          src.camera = fs.nombre, src.why = fs.standInFor, src.posesPerSecond = rate, src.latencyMs = fs.latencyMs;
          headshare::publishSource(src);
        }
      }
#ifdef HAVE_CAPTURE
      if (gazeProbe && opts.desktop && fresco && fs.sample.gazeValid && now - gazeLoggedAt > 0.18) {
        gazeLoggedAt = now;
        std::printf("[gaze] sample %.6f %.6f\n", fs.sample.gazeX, fs.sample.gazeY);
        std::fflush(stdout);
      }
      if (gazeOn || angularMotion) {
        const bool responding = opts.desktop && deskOptions.head > 0 && fresco;
        const bool looking = responding && gazeOn && fs.sample.gazeValid;
        const bool turning = responding && angularMotion && fs.sample.headAnglesValid;
        if (turning && angleSample != fs.good) {
          angleSample = fs.good;
          const bool wasCentered = headDirection.ready();
          /* (4.0) with the time: the resting orientation keeps following the head by itself (head_rest.h) */
          angularTarget = headDirection.update({fs.sample.yawDegrees, fs.sample.pitchDegrees, fs.sample.rollDegrees}, now);
          if (const auto event = headDirection.rest.event(); event != headrest::Rest::Event::None) {
            const auto &center = headDirection.center;
            std::printf("[head angle] %s · yaw %.1f · pitch %.1f · roll %.1f · %d known\n",
                        event == headrest::Rest::Event::Adopted ? "a new resting orientation" : "back at a known resting orientation",
                        center.yaw, center.pitch, center.roll, headDirection.rest.known());
            std::fflush(stdout);
          }
          if (!wasCentered && headDirection.ready()) {
            if (headRecenterAt < 0.0 && !recenterTicket.empty()) {
              ui.confirmedRecenter = recenterTicket;
              recenterTicket.clear();
            }
            const auto &center = headDirection.center;
            std::printf("[head angle] centered · yaw %.1f · pitch %.1f · roll %.1f\n",
                        center.yaw, center.pitch, center.roll);
            std::fflush(stdout);
          }
        }
        if (angularMotion && now - angleLoggedAt >= 1.0) {
          angleLoggedAt = now;
          std::printf("[head angle] valid %d · yaw %.1f · pitch %.1f · roll %.1f · direction %.3f %.3f\n",
                      turning, fs.sample.yawDegrees, fs.sample.pitchDegrees, fs.sample.rollDegrees,
                      desktopDirection.x, desktopDirection.y);
        }
        const gaze::Point gazeTarget = looking ? gazeCalibration.direction({fs.sample.gazeX, fs.sample.gazeY}) : gaze::Point{};
        const double dt = gazeAt < 0.0 ? 0.0 : std::clamp(now - gazeAt, 0.0, 0.1);
        gazeAt = now;
        gazeNow = gazeNow + (gazeTarget - gazeNow) * (1.0 - std::exp(-dt / (looking ? 0.14 : 0.35)));
        angularNow = angularNow + ((turning ? angularTarget : gaze::Point{}) - angularNow) *
                                   (1.0 - std::exp(-dt / (turning ? 0.11 : 0.30)));
        const double strength = std::min(1.25, deskOptions.head / 200.0);
        desktopDirection = angularMotion ? (angularNow + gazeNow * 0.55) * strength : gazeNow;
        desktopDirection.x = std::clamp(desktopDirection.x, -1.0, 1.0);
        desktopDirection.y = std::clamp(desktopDirection.y, -1.0, 1.0);
        if (!angularMotion) wv.setGazeTilt((float)desktopDirection.x, (float)desktopDirection.y);
      }
#endif
      if (opts.legado) {
        if (fresco) ultimoPoseFresca = now;
        const double sinCara = ultimoPoseFresca < 0.0 ? 1e9 : now - ultimoPoseFresca;
        const bool corte = sinCara > 0.5;   /* half a second without a face: the video is seen as it is */
        if (corte != tramaCortada) {
          tramaCortada = corte;
          std::printf("[legado] %s\n", corte ? "la camara ya no ve la cara: el video se ve tal cual, sin trama"
                                             : "cara recuperada: vuelve la trama");
          std::fflush(stdout);
        }
        /* the lens is turned off three quarters of a second later (a little after the lattice, so that the jump is not
           noticed) and it is set again as soon as the face is in sight once more */
        if (lenteViva && sinCara > 0.75 && rig.lensOk) {
          if (rig.lens.off()) {
            lenteViva = false;
            std::printf("[legado] lente apagada hasta volver a ver la cara\n");
            std::fflush(stdout);
          }
        } else if (!lenteViva && fresco && rig.lensOk) {
          if (rig.lens.on()) {
            lenteViva = true;
            std::printf("[legado] lente encendida de nuevo\n");
            std::fflush(stdout);
          }
        }
      }
      /* workshop: ODYSSEYVK_CONGELA=6 keeps the pose of 6 s after the first face, to cover one eye without the tracking noticing */
      static const double kFreeze = [] { const char *e = entornoOdyssey("ODYSSEYVK_CONGELA"); return e ? std::atof(e) : 0.0; }();
      static double firstFace = -1.0;
      if (fresco && firstFace < 0.0) firstFace = now;
      const bool frozen = kFreeze > 0.0 && firstFace >= 0.0 && now - firstFace > kFreeze;
      const bool trackingGame = !opts.desktop && ui.gameRelief();
      const bool guardPose = opts.desktop || trackingGame || ui.guestVideo;
      const auto &axes = ui.oemOn || trackingGame ? ui.motionSettings.game : ui.motionSettings.video;
      // A held measurement contains no new motion. Keep the last game view instead
      // of extrapolating all the way through the tracking gap.
      if (fresco && !opts.trackFixed && !frozen && !(trackingGame && fs.sample.predicted)) {
        const TrackSample &m = fs.sample;
        double x = m.panelCentimetres[0], y = m.panelCentimetres[1], z = m.panelCentimetres[2];
        const auto panelEye = [&](double cameraX, double cameraY) {
          // The tracker measures from the centre upwards; the lens uses the top edge with Y down.
          return EyePose{(opts.trackFlipX ? -cameraX : cameraX) + opts.trackOffsetX,
                         altoCm * 0.5 - (opts.trackFlipY ? -cameraY : cameraY) + opts.trackOffsetY,
                         z + opts.trackOffsetZ};
        };
        const bool relocked = guardPose && fs.relocks > seenRelocks;
        seenRelocks = fs.relocks;
        if (relocked) {
          headBeforeRelock = measuredMotionPose;
          lensBeforeRelock = trackingGame ? ui.ojoBase : headBeforeRelock;
          headRelockAt = now;
          const EyePose measured = panelEye(x, y);
          std::printf("[rastreo] relock: easing the pose change (%+.2f, %+.2f, %+.2f) cm\n",
                      measured.x - headBeforeRelock.x, measured.y - headBeforeRelock.y, measured.z - headBeforeRelock.z);
          std::fflush(stdout);
        }
        const double recovery = headRelockAt >= 0.0 ? headRecoveryBlend(now - headRelockAt) : 1.0;
        const auto recoveredPose = [&](EyePose pose, const EyePose &previous) {
          if (recovery < 1.0 && guardPose) {
            pose.x = previous.x + recovery * (pose.x - previous.x);
            pose.y = previous.y + recovery * (pose.y - previous.y);
            pose.z = previous.z + recovery * (pose.z - previous.z);
          }
          return pose;
        };
        // Aim the lens ahead without multiplying prediction noise by the parallax slider.
        if (guardPose) measuredMotionPose = recoveredPose(panelEye(x, y), headBeforeRelock);
        else if (axes.axes == parallaxaxes::Both && !m.predicted) measuredMotionPose = panelEye(x, y);
        // Use one measured sample per camera frame to aim the lens ahead. Full 3D has its own lead; videos and games
        // keep the lead passed at launch. The distance to the panel stays at its measured value.
        {
          static const double mediaHeadLeadMs = [] {
            const char *a = entornoOdyssey("ODYSSEYVK_ANTICIPACION");
            std::string t = a ? a : "";
            for (char &c : t)
              if (c == ',') c = '.';
            const double v = t.empty() ? 0.0 : std::atof(t.c_str());
            return (v > 0.0 && v <= desk3d::kHeadLeadMax) ? v : 0.0;
          }();
          double headLeadMs = mediaHeadLeadMs;
#ifdef HAVE_CAPTURE
          if (opts.desktop) headLeadMs = deskOptions.headLeadMs;
#endif
          static HeadPredictor predictX, predictY;
          static long long seenSamples = -1;
          static double lastHeadLeadMs = -1.0;
          static bool lastDesktop = opts.desktop, lastTrackingGame = trackingGame;
          const bool switchedMode = lastDesktop != opts.desktop || lastTrackingGame != trackingGame;
          if (relocked || switchedMode || (lastHeadLeadMs == 0.0 && headLeadMs > 0.0)) {
            predictX.reset(), predictY.reset();
            seenSamples = -1;
          }
          if (switchedMode || lastHeadLeadMs != headLeadMs) {
            if (opts.desktop || headLeadMs > 0.0 || lastHeadLeadMs >= 0.0) {
              std::printf("[rastreo] head anticipation of %.0f ms\n", headLeadMs);
              std::fflush(stdout);
            }
            lastHeadLeadMs = headLeadMs;
            lastDesktop = opts.desktop;
            lastTrackingGame = trackingGame;
          }
          if (headLeadMs > 0.0) {
            if (fs.good != seenSamples) {
              seenSamples = fs.good;
              if (!m.predicted) {
                const double takenAt = now - fs.sampleAge;
                if (guardPose) {
                  predictX.addSample(takenAt, m.rawPanelCentimetres[0], m.medianPanelCentimetres[0]);
                  predictY.addSample(takenAt, m.rawPanelCentimetres[1], m.medianPanelCentimetres[1]);
                } else {
                  predictX.addSample(takenAt, m.rawPanelCentimetres[0]);
                  predictY.addSample(takenAt, m.rawPanelCentimetres[1]);
                }
              }
            }
            const auto origin = opts.desktop ? HeadPredictor::Origin::Measured : HeadPredictor::Origin::Regression;
            x = predictX.at(now, x, headLeadMs / 1000.0, origin);
            y = predictY.at(now, y, headLeadMs / 1000.0, origin);
          }
        }
        ui.ojoBase = recoveredPose(panelEye(x, y), lensBeforeRelock);
      }
      {
        /* (4.0) nobody in sight: the last pose is kept three seconds, then the lattice goes to the nominal pose, and it is back
           on the measured one within a second of seeing a face again (head_away.h). Before, it stayed aimed at where the head
           was last seen for as long as nobody came back. Only the lattice: the parallax has its own rest */
        static headaway::Centring away;
        static bool said = false;
        if (opts.trackFixed || frozen || opts.legado) away.reset();
        else awayWeight = away.step(fresco, now);
        if (away.away() != said) {
          said = away.away();
          std::printf("[rastreo] %s\n", said ? "nobody in sight for 3 s: the lattice goes to the nominal pose"
                                             : "a face in sight again: the lattice is on the measured pose");
          std::fflush(stdout);
        }
      }
      /* Motion parallax (v0.67): on moving the head, what is near slides against what is far. It is the strongest depth cue
         there is after that of the two eyes, and until now the tracking only served to aim each view at its eye: the
         contents did not change.
         - It is measured against a «resting» position that follows the head very slowly (6 s): that way it does not matter
           where you sit, and if you stay still elsewhere the image centres again.
         - Half the distance between the eyes (3.25 cm) of movement is one whole extra view; it is capped at +-1 so that the
           stretching of the edges does not exceed double.
         - A short low pass (60 ms) on top of the One-Euro: whatever shake is left in the tracking would move the whole
           image (0.17 cm of shake would be 0.05 views = 0.6 px in the nearest part).
         ODYSSEYVK_PARALAJE / `paralaje` in serve.conf: gain (0 = off, 1 = real geometry, negative = the other way round in
         case the camera's axis were inverted). */
      {
        static double xReposo = 0.0, hSuave = 0.0, tParalaje = 0.0;
        static attract::UpDown upDown;   /* (2.4.1) up and down, Full 3D mode only */
        static bool paralajeListo = false, reposoListo = false;
        /* (v1.50) over a video, the one of its slider (with the sign of `paralaje`) */
        const double gain = headParallaxGain();
        const double ofVideo = ui.videoParallax >= 0 && seguroNoJuego(ui) ? (gain < 0.0 ? -1.0 : 1.0) * ui.videoParallax / 100.0 : gain;
        /* (v1.48) the OEM mode: the real geometry. (v1.56) with its own slider, Rodolfo: «igual ponle algo de parallax al modo oem» */
        /* (v1.58) and over a game in every mode, as in the OEM one: its slider (in the performance mode, the one of its menu), the
           OEM's dead zone and its limit */
        /* (2.0) in Full 3D mode, its own slider, 100 % = the real geometry: the head is what separates the windows */
#ifdef HAVE_CAPTURE
        const int headOfDesktop = deskOptions.head;
        const bool headTiltEnabled = angularMotion;
#else
        const int headOfDesktop = 100;
        const bool headTiltEnabled = false;
#endif
        const bool sinRed = convActivo && red.sinRed() && !ui.oemOn, overGame = ui.oemOn || ui.gameRelief() || opts.desktop;
        const double paralaje = opts.desktop ? (gain < 0.0 ? -1.0 : 1.0) * headOfDesktop / 100.0
                                : ui.oemOn ? (gain < 0.0 ? -1.0 : 1.0) * ui.oemParallax / 100.0
                                : ui.gameRelief() && (!sinRed || ui.guestGameDepth) ? (gain < 0.0 ? -1.0 : 1.0) * ui.gameParallax / 100.0 : ofVideo;
        const double zona = overGame ? 0.25 : 0.6;
        // The desktop slider raises the soft limit only above the original 200% range.
        const double most = opts.desktop ? desk3d::headLimit(headOfDesktop) : overGame ? oem::headLimit(paralaje * (sinRed ? exParalaje : 1.0)) : 1.0;
        const bool depth = wv.converterOn() && wv.hasDepthMap() && !esShaderHub &&
                           !ui.hud.state().legado && ui.hud.state().modo3d != 2;
        const auto source = opts.desktop ? MotionSource::Desktop : ui.guestGameDepth ? MotionSource::GuestGame :
                            ui.guestVideo ? MotionSource::GuestVideo : (trackingGame || ui.oemOn) ? MotionSource::Game :
                            MotionSource::Video;
        if (motionSource != source) {
          sceneMotion = {};
          guestMotionAt = -1;
          motionSource = source;
        }
        if (!opts.desktop && axes.axes == parallaxaxes::Off) {
          // Disable only scene motion, never the lens pose, depth converter or interocular baseline.
          sceneMotion = {};
          guestMotion = {};
          guestMotionAt = -1;
          hSuave = 0.0;
          reposoListo = paralajeListo = false;
          wv.setParalaje(0.0f);
          wv.setParalajeV(0.0f);
        } else if (!opts.desktop && (ui.guestGameDepth || ui.guestVideo)) {
          const auto &pose = measuredMotionPose;
          const double limit = ui.guestGameDepth ? oem::headLimit(paralaje) : 1.0;
          guestMotion.step(now, fresco && !opts.trackFixed, pose.x, pose.y, pose.z, paralaje, limit);
          // Preserve the VM's existing two-axis calibration until the user chooses a policy.
          parallaxaxes::Offset offset{guestMotion.horizontal, guestMotion.vertical.now};
          if (axes.configured)
            offset = sceneMotion.project(axes, depth, fresco && !opts.trackFixed, offset.x, pose.y, pose.z,
                                         paralaje, guestMotionAt < 0 ? 0 : now - guestMotionAt);
          guestMotionAt = now;
          wv.setParalaje(float(offset.x), float(limit));
          wv.setParalajeV(float(offset.y), float(attract::kDesktopVerticalLimit * limit));
        } else if (opts.desktop || paralaje != 0.0 || hSuave != 0.0 || upDown.now != 0.0) {
          double dtp = paralajeListo ? now - tParalaje : 0.0;
          dtp = dtp < 0.0 ? 0.0 : (dtp > 0.25 ? 0.25 : dtp);
          tParalaje = now;
          double objetivo = 0.0;   /* without a face in sight it goes back to zero slowly */
          // Desktop vertical movement follows the same slider, with a soft limit below the horizontal one.
          const double mostV = opts.desktop ? attract::kDesktopVerticalLimit * most : 0.0;
          const double verticalGain = opts.desktop ? attract::kDesktopVerticalGain * std::fabs(paralaje) : 0.0;
          const EyePose &motionPose = guardPose ? measuredMotionPose : ui.ojoBase;
          const double vSuave = upDown.step(fresco && !opts.trackFixed, motionPose.y, motionPose.z, verticalGain, mostV, dtp);
          if (fresco && !opts.trackFixed) {
            const double x = motionPose.x;
            /* (2.4.1) the rest from the first face seen: from the first frame it was 0, before the camera had a face, and the desktop started
               a view off to the side, sliding back for 45 s (see attract::UpDown) */
            if (!reposoListo) xReposo = x, reposoListo = true;
            /* (2.0) in Full 3D mode it follows over 45 s: with 6, after moving the head the wallpaper and its icons, which are the farthest,
               kept sliding back for seconds with the user still («los iconos del escritorio se mueven mucho de lado a lado», «por segundos
               estando quieto», «ya volvió a moverse al moverme un poco») */
            xReposo += (x - xReposo) * (1.0 - std::exp(-dtp / (opts.desktop ? 45.0 : 6.0)));
            /* Soft dead zone (v0.72). Sitting still, the head (and its measurement) drifts 1 to 4 mm per second (measured
               in the log of nine sessions: median of 0.08 to 0.44 cm between one-second samples). Without a dead zone that
               moved what is near up to half a pixel against the background, without rhythm: «una sacudida leve de lado a
               lado, no pareja» (Rodolfo, 25 Nov). The factor d^2 / (d^2 + z^2) leaves millimetres at nothing (0.3 cm -> 20
               %) and a real movement almost whole (3 cm -> 96 %), without a step. */
            const double d = x - xReposo;
            /* performance mode without a network (experimental branch): the head's parallax, exaggerated by
               ODYSSEYVK_SIN_RED_PARALAJE (x1..x4); the cap of one view rises with it, up to two */
            const double ex = sinRed ? exParalaje : 1.0;
            const double topeVistas = std::max(most, std::min(2.0, ex));
            const double raw = d / 3.25 * paralaje * ex;
            const double motion = opts.desktop && !headTiltEnabled ? raw : raw * (d * d / (d * d + zona * zona));
            // Ease into the limit in Full 3D and Performance mode. Performance keeps its dead zone and maximum travel.
            objetivo = opts.desktop || sinRed ? topeVistas * std::tanh(motion / topeVistas)
                                               : std::clamp(motion, -topeVistas, topeVistas);
          }
          paralajeListo = true;
          /* 120 ms low pass (60 before): the parallax is a help, it matters more that it goes smoothly */
          hSuave += (objetivo - hSuave) * (1.0 - std::exp(-dtp / 0.12));
          if (paralaje == 0.0 && std::fabs(hSuave) < 0.002) hSuave = 0.0;
#ifdef HAVE_CAPTURE
          const bool gazeMovesDepth = opts.desktop && gazeOn && deskOptions.head > 0;
          const double gazeX = gazeMovesDepth ? gazeNow.x * 0.35 : 0.0;
          const double gazeY = gazeMovesDepth ? gazeNow.y * 0.28 : 0.0;
          double headX = hSuave + gazeX, headY = vSuave + gazeY;
          if (angularMotion) {
            const auto motion = deskOptions.head > 0
                ? desk3d::windowMotion(hSuave, vSuave, most, mostV, desktopDirection.x, desktopDirection.y)
                : desk3d::WindowMotion{};
            headX = motion.x;
            headY = motion.y;
            wv.setGazeTilt((float)motion.tiltX, (float)motion.tiltY);
          }
#else
          const double headX = hSuave, headY = vSuave;
#endif
          if (opts.desktop) {
            wv.setParalaje((float)headX, (float)most);
            const float maxVertical = (float)std::max(mostV, std::fabs(vSuave));
            wv.setParalajeV((float)headY, maxVertical);
          } else {
            const auto offset = sceneMotion.project(axes, depth, fresco && !opts.trackFixed, headX,
                                                    measuredMotionPose.y, measuredMotionPose.z, paralaje, dtp);
            wv.setParalaje((float)offset.x, (float)most);
            wv.setParalajeV((float)offset.y, (float)parallaxaxes::kLimit);
          }
#ifdef HAVE_CAPTURE
          /* (2.0) where the head is, to KDE's special views in Full 3D mode: they turn towards it (desk3d::turnTowards) */
          if (opts.desktop) {
            const double side = (angularMotion ? headX : hSuave) / std::max(1e-6, most);
            desk.head((float)((gain < 0.0 ? -1.0 : 1.0) * side));
          }
#endif
        } else {
          sceneMotion = {};
          wv.setParalaje(0.0f);
          wv.setParalajeV(0.0f);
        }
      }
      {
        static int restartsSeen = 0;
        if (fs.restarts != restartsSeen) {
          restartsSeen = fs.restarts;
          std::printf("[rastreo] it started over by itself (%d): %s\n", fs.restarts, fs.restartWhy.c_str());
          std::fflush(stdout);
        }
      }
      if (now - ultimoRastreo >= 1.0) {
        ultimoRastreo = now;
        const TrackSample &m = fs.sample;
        std::printf("[rastreo] camara (%6.1f, %6.1f, %6.1f) mm · panel (%6.2f, %6.2f, %6.2f) cm · ipd %.1f mm · "
                    "%lld/%lld cuadros (%.1f fps) · error %.2f px · hace %.2f s · %s · fino %lld (%.2f/%.2f) · de la imagen a la pose %.1f ms (peor %.1f)\n",
                    m.eyeMillimetres[0], m.eyeMillimetres[1], m.eyeMillimetres[2], m.panelCentimetres[0],
                    m.panelCentimetres[1], m.panelCentimetres[2], m.ipdMillimetres, fs.frames, fs.good,
                    fs.cameraFps, m.reprojectionPx, fs.age,
                    fresco ? "siguiendo" : (fs.note.empty() ? "sin pose valida" : fs.note.c_str()), fs.finos,
                    m.puntajeFranja, m.puntajeDisparidad, fs.latencyMs, fs.latencyWorstMs);
        std::fflush(stdout);
      }
      /* the camera's view: the raw frame exactly as it gave it, so that the settings window shows it without opening the
         device (the monitor's camera cannot be open twice). Eight per second while the Preview checkbox is ticked (`vista = 1`),
         which is when that image is being looked at, and none without it. If the tracking did not get to open the camera, there is nothing to dump and the
         window says so with what there is in `estado`. */
      /* (v1.64) only while somebody is looking: it is a picture of whoever sits in front, and it was written every two seconds in
         every session with nobody asking for it. The one left from before goes away */
      static bool shownBefore = true;
      if (!g_vistaRapida && shownBefore) std::remove(ajuste::rutaCamaraVista().c_str());
      shownBefore = g_vistaRapida;
#if defined(__linux__) && defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
      const bool poseCapture = ui.poseCapture.get() >= 0;
#else
      const bool poseCapture = false;
#endif
      if ((g_vistaRapida || poseCapture) && now - ultimoCuadroVisto >= 0.12) {
        ultimoCuadroVisto = now;
        std::vector<uint8_t> crudo;
        if (feed.ultimoCuadro(&crudo)) {
          std::string err;
          if (g_vistaRapida && !ajuste::escribirCamaraVista(crudo, &err))
            std::fprintf(stderr, "[camara] %s\n", err.c_str());
#if defined(__linux__) && defined(HAVE_CAPTURE) && defined(HAVE_WAYLAND_WM)
          if (poseCapture) publishPoseCapture(ui, crudo);
#endif
        }
      }
    }
#endif
    EyePose lensPose = ui.ojoBase;
    if (awayWeight > 0.0) {
      lensPose.x = headaway::mix(lensPose.x, opts.eyeX, awayWeight);
      lensPose.y = headaway::mix(lensPose.y, opts.eyeY, awayWeight);
      lensPose.z = headaway::mix(lensPose.z, opts.eyeZ, awayWeight);
    }
    {
      const EyePose puesto = lensPose;
      if (std::fabs(puesto.x - wv.eye().x) > 1e-4 || std::fabs(puesto.y - wv.eye().y) > 1e-4 ||
          std::fabs(puesto.z - wv.eye().z) > 1e-4)
        wv.setEye(puesto);
    }

    /* (v1.18) «Movie Mode». Rodolfo: «Cuando detectes que un video va a 24 cuadros por segundo, significa que es una
       pelicula. Quiero que automaticamente añadas al hub un boton que diga Movie Mode, para que [...] pongas todo el
       visor a los 24 frames, igual que la pelicula».
       The button comes out by itself in the pill when the video goes at a film's pace (cadencia.h) and it is not a game.
       Set, the videos' frame generation is turned off (above, where its setting is looked at: with it a video of 24 comes
       out at 48, 72 or 96, which is precisely the opposite) and the viewer stops drawing on each refresh of the monitor and
       draws when there is something new to show: a frame of the video (24 per second), the pill in sight or moving, or the
       head elsewhere (the lattice goes with the eyes: if they move more than half a millimetre it is woven again, otherwise
       the 3D would cross over on moving). And ten times per second no matter what. With the beam simulator (ShaderBeam),
       which needs all the refreshes, nothing is touched */
    bool dibujar = true;
    {
      Hud::State &sp = ui.hud.state();
      if (g_cadencia.mirar(now)) {
        std::printf("[pelicula] el video %s (%.2f cuadros por segundo, el %.0f %% a su paso)\n",
                    g_cadencia.pelicula ? "va al ritmo de una pelicula: sale el boton Movie Mode" : "ya no va al ritmo de una pelicula", g_cadencia.fps,
                    100.0 * g_cadencia.alPaso);
        std::fflush(stdout);
      }
      sp.peliVisible = (g_cadencia.pelicula || ui.peli) && !viewerGame(ui);
      sp.peli = ui.peli;
      /* (v1.18) the monitor at a multiple of the film's pace: it is set when asked for and given back when removed */
      if (ui.peliHz && ui.peli && !g_peliHz.puesto && !g_beamHz.job.valid()) {
        std::string dicho;
        if (peliHzPoner(opts.output.empty() ? rig.output : opts.output, g_cadencia.fps > 1.0 ? g_cadencia.fps : 23.976, dicho)) {
          hz = (int)std::lround(g_peliHz.hz);
          std::printf("[pelicula] el monitor, al ritmo de la pelicula: %s\n", dicho.c_str());
        } else {
          ui.peliHz = false;   /* it stays in plain Movie Mode */
          ui.extraInfo = idioma::tr("Este monitor no tiene un modo a la medida de la película");
          ui.extraHasta = now + 5.0;
          std::printf("[pelicula] el monitor se queda como esta: %s\n", dicho.c_str());
        }
        std::fflush(stdout);
      } else if (g_peliHz.puesto && !(ui.peliHz && ui.peli)) {
        const double hzBeforeMovie = g_peliHz.hzAntes;
        if (peliHzQuitar() && hzBeforeMovie > 1.0) hz = (int)std::lround(hzBeforeMovie);
      }
      sp.peliHz = g_peliHz.puesto ? (int)std::lround(g_peliHz.hz) : 0;
      /* (v1.18) and the frames, at a fixed pace (paso.h): while the video goes at a film's pace. ODYSSEYVK_PELI_PASO=0
         leaves it as before (each frame, as soon as it arrives) */
      {
        static const bool kPeliPaso = !(entornoOdyssey("ODYSSEYVK_PELI_PASO") && entornoOdyssey("ODYSSEYVK_PELI_PASO")[0] == '0');
        const bool quiere = ui.peli && kPeliPaso && g_cadencia.pelicula && (!wv.hazPuesto() || wv.hazAjustes().automaticTiming());
        const bool antes = g_paso.activo, anclAntes = g_paso.anclado();
        if (quiere) g_paso.poner(now, g_cadencia.fps, g_peliHz.puesto ? g_peliHz.hz : (double)hz);
        else if (g_paso.activo) g_paso.quitar();
        if (g_paso.activo != antes || g_paso.anclado() != anclAntes) {
          if (!g_paso.activo) std::printf("[pelicula] paso fijo quitado: cada cuadro, en cuanto llega\n");
          else if (g_paso.anclado()) std::printf("[pelicula] a paso fijo, anclado: cada cuadro, %d refrescos justos del monitor (%.2f ms)\n", g_paso.N, 1000.0 * g_paso.T);
          else std::printf("[pelicula] a paso fijo: un cuadro cada %.2f ms, con su propio reloj (el monitor no da un numero entero de refrescos por cuadro)\n", 1000.0 * g_paso.T);
          std::fflush(stdout);
        }
      }
      static EyePose ojoDibujado{};
      static double ultimoDibujo = -1.0;
      static bool peliAntes = false;
      if (ui.peli && (!wv.hazPuesto() || (wv.hazAjustes().automaticTiming() && !wv.hazDepura()))) {
        const EyePose ojo = lensPose;
        const bool cabeza = std::fabs(ojo.x - ojoDibujado.x) > 0.05 || std::fabs(ojo.y - ojoDibujado.y) > 0.05 || std::fabs(ojo.z - ojoDibujado.z) > 0.4;
        /* (a new depth map does not draw on its own: it comes out with the video's next frame, at most 42 ms later;
           MEASURED in the separate compositor with a video of 24: drawing with each map too, 30 per second came out, and
           without that, the 24) */
        /* (anchored to the monitor's refreshes it is drawn on all of them: it is what keeps count of the turns, paso.h) */
        dibujar = newSource || cabeza || sp.overlayOn || ui.hud.animando() || ui.inputChanged || ui.modoPedido || !peliAntes || ultimoDibujo < 0.0 ||
                  now - ultimoDibujo >= 0.10 || g_paso.anclado();
      }
      if (peliAntes != ui.peli) fgVideoMirado = -10.0;   /* so that the videos' frame generation finds out right away */
      peliAntes = ui.peli;
      if (dibujar) ojoDibujado = lensPose, ultimoDibujo = now;
    }
    /* (3.0.22) the pictures done since the last look (VK_KHR_present_wait, without waiting): for Mailbox's lock (LockWatch), and
       with ODYSSEYVK_WEFT_STEPS=1 the steps between the pictures on screen, every 5 s. Looked at every turn, so what is done
       between two looks less than half a refresh apart is one refresh's: its newest picture is the one shown. LockWatch keeps
       to that rule; the steps also take a look that found a single picture done */
    if (wv.presentIds() && fgVideo.abierto() && g_hzPanel > 30.0) {
      static uint64_t looked = 0;
      static double lookedAt = -1.0;
      const double period = 1.0 / g_hzPanel;
      const uint64_t newest = wv.presentCount();
      if (newest < looked || newest - looked > 64) looked = newest > 1 ? newest - 1 : 0;
      uint64_t done = 0;
      for (uint64_t id = looked + 1; id <= newest; id++) {
        if (!wv.presentDone(id)) break;
        done = id;
      }
      const double gap = lookedAt >= 0.0 ? now - lookedAt : 0.0;
      if (done > looked) {
        if (fgVideo.lockDone(done, gap)) {
          const fgpacing::LockWatch &lw = fgVideo.lockWatch();
          std::printf("[weft] Mailbox locked: the grid's points straddled the compositor's latch; moved to %.3f of a pitch (move %ld)\n", lw.offset(), lw.moves);
          std::fflush(stdout);
        }
        static struct {
          double moment = -1.0, at = 0.0, since = -1.0, sq = 0.0, delay = 0.0;
          bool one = false;   /* the group before was one refresh's */
          long steps = 0, repeats = 0, off = 0, groups = 0;
        } st;
        const double m = fgVideo.momentOf(done);
        /* (a single picture done is one refresh's too: FIFO and just in time, whose turns are a refresh apart) */
        const bool one = gap > 0.0 && (gap < 0.5 * period || done - looked == 1) && m >= 0.0;
        /* two groups that were each one refresh's: the refreshes between them (more than one = the screen repeated a picture) */
        if (one && st.one && st.moment >= 0.0 && m >= st.moment && m - st.moment < 0.25) {
          const long n = std::max(1L, std::lround((now - st.at) / period));
          const double e = (m - st.moment) / period - 1.0;
          st.sq += e * e + (double)(n - 1), st.steps += n, st.repeats += n - 1, st.off += (std::fabs(e) > 0.25 ? 1 : 0) + (n - 1);
          st.delay += now - m, st.groups++;
        }
        st.moment = m, st.at = now, st.one = one;
        if (st.since < 0.0) st.since = now;
        static const bool stepsLog = [] {
          const char *e = entornoOdyssey("ODYSSEYVK_WEFT_STEPS");
          return e && e[0] == '1';
        }();
        if (now - st.since >= 5.0) {
          const fgpacing::LockWatch &lw = fgVideo.lockWatch();
          if (stepsLog && st.steps > 0)
            std::printf("[weft] steps on screen (%s%s): %ld refreshes, judder %.3f, repeated %.1f%%, a quarter off or more %.1f%%, %.1f ms from a picture's moment "
                        "to when the compositor says it is shown; a present takes %.2f ms, locked points %.2f ms late on average, %.0f%% over 1 ms\n",
                        wv.mailbox() ? (fgVideo.lockClasses() > 0 ? "Mailbox locked" : "Mailbox") : fgPresent == 2 ? "FIFO just in time" : "FIFO",
                        fgVideo.lockClasses() > 0 ? (", " + std::to_string(fgVideo.lockClasses()) + " points a refresh, class " + std::to_string(lw.keep()) +
                                                     (lw.known() ? " learnt" : " not learnt yet"))
                                                        .c_str()
                                                  : "",
                        st.steps, std::sqrt(st.sq / (double)st.steps), 100.0 * (double)st.repeats / (double)st.steps, 100.0 * (double)st.off / (double)st.steps,
                        1000.0 * st.delay / (double)std::max(1L, st.groups), g_mailboxDrawMs, 1000.0 * g_lockLateSum / (double)std::max(1L, g_lockLateN),
                        100.0 * (double)g_lockLateOver / (double)std::max(1L, g_lockLateN));
          std::fflush(stdout);
          st.sq = st.delay = 0.0, st.steps = st.repeats = st.off = st.groups = 0, st.since = now;
          g_lockLateSum = 0.0, g_lockLateN = g_lockLateOver = 0;
        }
        looked = done;
      }
      lookedAt = now;
    }
    /* (2.6.17) Mailbox (Weft's frames, fg_pacing.h): the present call does not wait for the refresh, so the loop keeps the pace:
       one picture per refresh at most. A picture held back is owed, and drawn in the first turn that may */
    static bool mailboxOwed = false;
    if (mailboxOwed && wv.mailbox()) dibujar = true;
    // The compositor stays in view until the first captured image can cover the output.
    if ((opts.desktop || waitingForOptics) && !wv.fuenteReal()) dibujar = false;
#ifdef HAVE_CAPTURE
    if (videoCaptureChanging) dibujar = false;
    if (returnAt >= 0.0) {
      int x = 0, y = 0, width = 0, height = 0;
      if (!desktopImageReady || !desktopMapReady || desk.misplaced(x, y, width, height)) dibujar = false;
    }
#endif
    if (!wv.mailbox()) mailboxOwed = false;
#ifdef HAVE_CAPTURE
    // A capture can wake us early. If it still selects the previous
    // picture, reserve the draw for the next slot. Allow UI updates
    // and never hold the last frame longer than one extra half-cycle.
    else if (dibujar && fgAdaptiveFill && g_turnFg && g_turnView &&
             !g_fgSlotDue && g_fgNextDue > now && !ui.inputChanged && ultimoPresente > 0.0 &&
             now - ultimoPresente < 1.5 / std::max(1.0, double(g_hzPanel)))
      mailboxOwed = false, dibujar = false;
#endif
    else if (dibujar && ultimoPresente > 0.0 && !fgpacing::mailboxMay(now, ultimoPresente, g_hzPanel, g_fgSlotDue)) mailboxOwed = true, dibujar = false;
    else if (dibujar) mailboxOwed = false;
    if (!wv.mailbox()) g_fgSlotDue = false, g_fgNextDue = -1.0;
    if (!dibujar) {
      /* nothing new: a short turn without drawing (the video's frames, the mouse and the camera keep being looked at).
         (2.7.21) In Mailbox with Weft's batches, until the next slot is due, so that each one is presented on its moment */
      long nap = mailboxOwed ? 400 : 1500;
      if (!mailboxOwed && g_fgNextDue > now)
        nap = std::max(0L, std::min(nap, (long)((g_fgNextDue - glfwGetTime()) * 1e6)));
      g_fgNextDue = -1.0;
      /* (3.5.14) and a capture frame that comes meanwhile ends it (loop_wait.h) */
      loopwait::Turn napTurn;
      napTurn.seen = idleTurn.seen;
      sleepIdle(napTurn, (double)nap * 1e-6);
      continue;
    }
    g_fgSlotDue = false, g_fgNextDue = -1.0;
    ultimoPresente = now;
    ui.inputChanged = false;
    const double tirPresenta0 = glfwGetTime();
    {
      const double periodo = 1.0 / (hz > 0 ? (double)hz : 120.0);
      const double trabajo = tirPresenta0 - tirTrabajo0;
      stretch.mark("the interface and the frame's data");
      if (tirPresenta0 - now > periodo) stretch.say(tirPresenta0 - now, now);
      tirTrabajoMax = std::max(tirTrabajoMax, trabajo);
      if (trabajo > periodo) {
        tirTrabajoLargos++, g_vueltasLargas++;
      }
    }
    if (wv.hazPuesto() && wv.hazAjustes().porSiSolo() && !wv.hazDrive().loose && wv.hazBeam().takes() && g_haz.taken(now, wv.hazDrive())) g_hazGroups++, g_hazEmpty += !newSource;
    /* (2.7.5) the screen's HDR turned on or off: the window follows it, HDR10 with each eye's colour converted or as always */
    if (const int hdrNow = hdrWatch.changed(); hdrNow >= 0 && wv.setScreenHdr(hdrNow == 1)) {
      std::printf("[hdr10] the screen's HDR is now %s: the window is drawn again %s\n", hdrNow ? "on" : "off",
                  hdrNow ? "in HDR10, each eye's colour converted before the weave" : "as always (SDR)");
      std::fflush(stdout);
      if (!wv.resize(fbW, fbH)) std::fprintf(stderr, "[hdr10] the swapchain could not follow the screen's HDR\n");
    }
#ifdef HAVE_CAPTURE
    frame_trace::Presented presented;
    wv.drawOriginalGame(!opts.desktop && ui.gameRelief() && !fgVideo.abierto() && !g_turnFg);
    const bool countVideo = g_turnFg && !fgOverGame;
    auto countSubmission = [&](fgpacing::ShownCount &pictures, const frame_trace::Presented &frame) {
      const bool made = frame.usesGenerated;
      if (countVideo && pictures.selected(made ? frame.generated.current.sequence : frame.capture.sequence,
                                          made ? frame.generated.batch : 0, made ? frame.generated.position : 0, made)) return;
      pictures.turn(g_turnView, g_turnNew, g_turnHeld, fgVideo.fillOriginal());
    };
    neuralLook();   /* (2.7.5) a picture that stands still follows its settings and the hand-off too */
#ifdef HAVE_PRESENTATION_FEEDBACK
    const bool classifyWeft = screenFeedback.available() && fgOverGame && fgVideo.abierto() &&
                               fgVideo.engine() == FgVideo::Engine::Weft && g_turnFg;
    const auto &hud = ui.hud.state();
    const bool measureAuto = !opts.desktop && wv.hazPuesto() &&
                             (wv.hazAjustes().modo == haz::Crt || wv.hazAjustes().automaticBfi());
    // Source priority needs delivery feedback even with the HUD hidden.
    const bool measureBase = g_turnFg && !fgOverGame && fgVideo.abierto() &&
                             (fgAdaptiveFill || fgPhysicalCrt || fgFullSix);
    const bool measureOutput = screenFeedback.available() && (monitorDesktop || measureBase || measureAuto || classifyWeft || (hud.fpsCuadro && hud.fpsModo != 0));
    const bool measureBeam = measureOutput && wv.hazPuesto();
    const int measureVideo = measureOutput && (measureBase || hud.fpsModo == 3 || (measureAuto && ui.esJuego == 0)) ? (g_turnFg && !fgOverGame && fgVideo.abierto() ? 2 : 1) : 0;
    if (measureOutput != trackingOutput || classifyWeft != trackingWeft || measureBeam != trackingBeam ||
        measureVideo != trackingVideo) screenFeedback.reset();
    trackingVideo = measureVideo;
    trackingBeam = measureBeam;
    trackingOutput = measureOutput;
    trackingWeft = classifyWeft;
    struct wp_presentation_feedback *feedback = nullptr;
    VkWeave::BeforePresent beforePresent;
    if (trackingOutput) {
      beforePresent = [&](const frame_trace::Presented &frame) {
        auto fallback = g_pictures;
        countSubmission(fallback, frame);
        const long picture = g_turnFg ? fallback.shown : cuentaFuente;
        const long inputs = trackingVideo == 2 ? fgVideo.reales() : -1;
        feedback = screenFeedback.request(frame, picture, g_turnFg && g_turnView && !g_turnHeld && !fgVideo.fillOriginal(), inputs);
      };
    }
    const bool frameBien = wv.frame(&err, false, (traceFrames || countVideo) ? &presented : nullptr, beforePresent);
    if (!frameBien) screenFeedback.cancel(feedback);
#else
    const bool frameBien = wv.frame(&err, false, (traceFrames || countVideo) ? &presented : nullptr);
#endif
    static uint64_t neuralTurns = 0;
    neuralStage.tick(++neuralTurns);
    if (traceFrames && frameBien) frameTrace.present(presented);
    if (frameBien && pickupArrival != frame_trace::Time{}) {
      pickupSubmitted.add(std::chrono::duration<double, std::milli>(frame_trace::Clock::now() - pickupArrival).count());
      pickupArrival = {};
    }
    /* (2.6.17) the turn's work, from its sleep to here; (2.6.31) stood down, to the present call, which in plain FIFO waits for
       room in the swapchain: that wait is not work */
    if (wv.presentIds() && fgPresent == 2 && !wv.mailbox()) fgJit.end(fgJit.standingDown() ? tirPresenta0 : glfwGetTime(), frameBien ? wv.presentCount() : 0, newSource);
    /* (3.0.22) what was presented, by its number: Mailbox's lock learns from it, and the steps on screen are measured with it */
    if (frameBien && wv.presentIds() && fgVideo.abierto() && g_turnFg) {
      /* how late a locked point went out after its due (for the steps' line) */
      if (fgVideo.lockClasses() > 0 && fgVideo.shownDue() > 0.0) {
        const double late = now - fgVideo.shownDue();
        if (late >= 0.0 && late < 0.05) g_lockLateSum += late, g_lockLateN++, g_lockLateOver += late > 0.001 ? 1 : 0;
      }
      fgVideo.presented(wv.presentCount());
    }
    if (frameBien && wv.mailbox()) {
      /* the 90th percentile of the last turns that presented: the ones that take a real frame do more, and a grid point due in one of
         them goes out late (MEASURED in NINJA GAIDEN 2: a present 3.3 ms, and some 3 ms more with a real frame) */
      static double turns[64] = {};
      static int turnHead = 0, turnCount = 0;
      turns[turnHead] = (glfwGetTime() - now) * 1000.0, turnHead = (turnHead + 1) % 64, turnCount = std::min(turnCount + 1, 64);
      double sorted[64];
      std::copy(turns, turns + turnCount, sorted);
      std::sort(sorted, sorted + turnCount);
      g_mailboxDrawMs = sorted[std::min(turnCount - 1, (turnCount * 9) / 10)];
    }
#else
    const bool frameBien = wv.frame(&err);
#endif
#ifdef HAVE_CAPTURE
    if (frameBien && opts.desktop) desktopPresented = true;
#endif
    if (frameBien && g_turnFg && (pacedGame || fgLimitHz > 0) && fgOverGame && fgFill && !wv.mailbox())
      fgVideo.submittedGame();
    if (frameBien && g_turnFg && fgFullSix) fgVideo.submittedSix();
    if (frameBien && g_turnFg && !fgOverGame && fgAdaptiveFill && !wv.mailbox() &&
        !(wv.hazPuesto() && haz::wholeScan(wv.hazRefrescos()))) fgVideo.submittedVideo();
    if (frameBien && g_turnFg) {
#ifdef HAVE_CAPTURE
      countSubmission(g_pictures, presented);
#else
      g_pictures.turn(g_turnView, g_turnNew, g_turnHeld, fgVideo.fillOriginal());
#endif
      g_turnNew = false;
    }
    if (frameBien && waitingForOptics && (!convActivo || convHechas > 0) && !gTerm) {
      if (videoCoverSubmittedAt < 0.0) marcaArranque("flat frame submitted");
      if (videoCoverReady) {
        if (!rig.enableOpticsAfterFrame()) {
          std::fprintf(stderr, "[transition] The optics did not confirm 3D; restoring the display\n");
          hardwareListo = false;
          break;
        }
        marcaArranque("lente y scaler listos");
        std::printf("[transition] 3D enabled after a flat frame was submitted\n");
        std::fflush(stdout);
      } else if (videoCoverSubmittedAt < 0.0) {
        videoCoverSubmittedAt = glfwGetTime();
        if (!panelhandoff::notify(panelChannel.get(), panelhandoff::Control::VideoFrameSubmitted)) {
          hardwareListo = false;
          break;
        }
      }
    }
#if defined(HAVE_CAPTURE) && defined(HAVE_PLASMA_SHELL) && defined(HAVE_WAYLAND_WM)
    if (frameBien && returnAt >= 0.0) {
      // The same surface is already above the desktop. Leave fullscreen after the first desktop frame.
      overDesktop = true;
      glfwSetWindowAttrib(win, GLFW_DECORATED, GLFW_FALSE);
      glfwSetWindowSizeLimits(win, deskScreen.w, deskScreen.h, deskScreen.w, deskScreen.h);
      glfwSetWindowMonitor(win, nullptr, 0, 0, deskScreen.w, deskScreen.h, GLFW_DONT_CARE);
      aplicarRegionEntrada(win, &ui.region, &ui, true);
      desk.enablePlacement();
      std::printf("[full3d] first desktop frame in the same viewer after %.0f ms\n", (glfwGetTime() - returnAt) * 1000.0);
      std::fflush(stdout);
      returnAt = -1.0;
    }
#endif
    /* (v1.18) Movie Mode: how long each of the film's frames lasts on screen, said every 5 s (measure before supposing) */
    {
      static std::vector<double> dur;
      static double ult = -1.0, parte = -1.0;
      static int resbAntes = 0;
      if (!ui.peli) {
        ult = -1.0, dur.clear();
      } else {
        const double t = glfwGetTime();
        if (newSource && frameBien) {
          if (ult > 0.0) dur.push_back(t - ult);
          ult = t;
        }
        if (parte < 0.0) parte = t;
        if (t - parte >= 5.0) {
          if (dur.size() >= 20) {
            double s1 = 0, s2 = 0, peor = 0;
            for (double x : dur) s1 += x, s2 += x * x;
            const double med = s1 / (double)dur.size();
            for (double x : dur) peor = std::max(peor, std::fabs(x - med));
            std::printf("[pelicula] %s: %zu cuadros en 5 s, cada uno %.2f ms en pantalla · baile %.2f ms · el que mas se aparta, %.1f ms%s\n",
                        !g_paso.activo ? "sin paso fijo" : g_paso.anclado() ? "a paso fijo, anclado" : "a paso fijo", dur.size(), 1000.0 * med,
                        1000.0 * std::sqrt(std::max(0.0, s2 / (double)dur.size() - med * med)), 1000.0 * peor,
                        g_paso.anclado() && g_paso.resbalones != resbAntes ? " · un resbalon de un refresco para seguir al video" : "");
            if (g_paso.activo)
              std::printf("[pelicula]   su reloj: %d cuadros llegaron con otro aun sin tomar (ese se pierde) · %d toques sin cuadro · el toque que mas tarde se atendio, %.1f ms\n",
                          g_paso.pisados, g_paso.vacios, 1000.0 * g_paso.tardeMax);
            std::fflush(stdout);
          }
          g_paso.pisados = g_paso.vacios = 0, g_paso.tardeMax = 0.0;
          resbAntes = g_paso.resbalones;
          dur.clear(), parte = t;
        }
      }
    }
    /* (v1.12) the start's line: on the first frame with relief (or with an image, without a converter) */
    {
      static bool arranqueDicho = false;
      if (!arranqueDicho && frameBien && !waitingForOptics && (convActivo ? convHechas >= 1 : lastFrameCount > 0)) {
        arranqueDicho = true;
        marcaArranque("primer cuadro en 3D");
        std::printf("[arranque] %s\n", resumenArranque().c_str());
        std::fflush(stdout);
      }
    }
    {   /* how long the presentation waited for the card and for the refresh, and the gap between presentations */
      const double t1 = glfwGetTime(), periodo = 1.0 / (hz > 0 ? (double)hz : 120.0);
      tirPresentaMax = std::max(tirPresentaMax, t1 - tirPresenta0);
      if (t1 - tirPresenta0 > 2.0 * periodo) tirPresentaLargas++;
      if (tirPresentaUlt > 0.0) tirPresentaHueco = std::max(tirPresentaHueco, t1 - tirPresentaUlt);
      tirPresentaUlt = t1;
    }
    if (!frameBien) {
      if (wv.lost()) {
        glfwGetFramebufferSize(win, &fbW, &fbH);
        if (!opts.windowed && !opts.borderless && mon) fbW = W, fbH = H;   /* (v1.49) the mode's points, whatever the window measures at that instant */
        if (!wv.resize(fbW, fbH)) {
          std::fprintf(stderr, "[vulkan] el trazador no sobrevivió al cambio de tamaño\n");
          break;
        }
        ui.fbW = fbW;
        ui.fbH = fbH;
      } else if (++errStreak > 30) {
        std::fprintf(stderr, "[vulkan] cuadro: %s\n", err.c_str());
        break;
      }
    } else {
      errStreak = 0;
    }
#ifdef HAVE_PNG
    /* with a capture the compositor's first frame has to be waited for: the portal takes around a second to create the
       flow, and if no frames arrive the dump comes out black */
    bool fuenteLista = true;
#ifdef HAVE_CAPTURE
    if (kind == SourceKind::Capture) fuenteLista = lastFrameCount > 0;
#endif
    /* ODYSSEYVK_VOLCADO_CUADRO=N (workshop, v0.80): the dump waits for frame N instead of 4, to be able to take the lattice
       AFTER a change made live (ODYSSEY_GOLPE) and compare it. */
    static const int cuadroVolcado = [] {
      const char *e = std::getenv("ODYSSEYVK_VOLCADO_CUADRO");
      return (e && std::atoi(e) > 4) ? std::atoi(e) : 4;
    }();
    if (!opts.dumpPath.empty() && !dumpHecho &&
        ((fuenteLista && frames >= cuadroVolcado) || frames >= std::max(150, cuadroVolcado + 146))) {
      std::vector<uint8_t> rgba;
      if (wv.grab(rgba, &err)) {
        std::string a = opts.dumpPath + "-trama-vulkan.png";
        if (glPngSave(a, fbW, fbH, rgba.data()))
          std::printf("[volcado] %s (%dx%d leido de Vulkan)\n", a.c_str(), fbW, fbH);
        else
          std::fprintf(stderr, "[volcado] no se pudo escribir %s\n", a.c_str());
        /* Probe of the frame that comes out of Vulkan: mean and which fraction of points is within +-1.5 of the mean. If
           almost the whole frame is in a single colour, the viewer is painting an even sheet (the "grey background, no
           image at all") and with the UNWOVEN copy of the same frame it is seen whether that colour came from the incoming
           image or from the lattice's computations. */
        const auto sonda = [](const std::vector<uint8_t> &p) {
          const long total = (long)p.size() / 4;
          double s = 0.0;
          long n = 0;
          for (long q = 0; q < total; q += 7) {
            s += ((double)p[(size_t)q * 4] + p[(size_t)q * 4 + 1] + p[(size_t)q * 4 + 2]) / 3.0;
            n++;
          }
          const double m = n ? s / (double)n : 0.0;
          long pareja = 0;
          for (long q = 0; q < total; q += 7) {
            const double l = ((double)p[(size_t)q * 4] + p[(size_t)q * 4 + 1] + p[(size_t)q * 4 + 2]) / 3.0;
            if (std::fabs(l - m) <= 1.5) pareja++;
          }
          return std::make_pair(m, n ? 100.0 * (double)pareja / (double)n : 0.0);
        };
        const auto trama = sonda(rgba);
        std::vector<uint8_t> cruda;
        std::string errCruda;
        if (wv.grab(cruda, &errCruda, true)) {
          const std::string b = opts.dumpPath + "-trama-cruda.png";
          if (glPngSave(b, fbW, fbH, cruda.data())) {
            const auto copia = sonda(cruda);
            std::printf("[volcado] %s (la misma imagen sin tramar, para comparar)\n", b.c_str());
            std::printf("[sonda] trama media %.1f · parejo %.1f%%   copia media %.1f · parejo %.1f%%\n",
                        trama.first, trama.second, copia.first, copia.second);
          }
        } else {
          std::printf("[sonda] trama media %.1f · parejo %.1f%%   sin copia (%s)\n", trama.first,
                      trama.second, errCruda.c_str());
        }
        if (trama.second > 90.0)
          std::fprintf(stderr,
                       "[aviso] el tramado pintó una imagen plana: %.0f%% de los puntos estan en "
                       "%.1f (de 0 a 255) · cuadro %dx%d · miren %s y el volcado sin tramar\n",
                       trama.second, trama.first, fbW, fbH, a.c_str());
        if (kind == SourceKind::Test && !testPx.empty())
          glPngSave(opts.dumpPath + "-origen.png", fbW, fbH, testPx.data());
        if (!wv.hazPuesto() && wv.hazEncendido()) std::printf("[shaderbeam] the beam was waiting for the pace (or aside): not measured\n");
        if (wv.hazPuesto()) medirHaz(wv, opts.dumpPath, fbW, fbH);
#ifdef HAVE_CAPTURE
        if (kind == SourceKind::Capture)
          std::printf("[captura] fotogramas recibidos del compositor: %llu · %s\n",
                      (unsigned long long)lastFrameCount, cap.describe().c_str());
#endif
      } else {
        std::fprintf(stderr, "[volcado] %s\n", err.c_str());
      }
      dumpHecho = true;
      /* if a time was also asked for (--seconds), the dump does not cut the session: it lets the 3D be seen on the panel
         and leaves when the time is up. With --dump-follow the same happens for ever: it is what the hub uses when
         `volcado` is in serve.conf, to be able to look at the screen while the lattice and the depth map are stored. */
      if (opts.segundos <= 0 && !opts.dumpKeep) ui.quit = true;
    }
#endif
    frames++;
    {
      /* frames that take more than one and a half refreshes: each one is a missed refresh */
      const double ahoraM = glfwGetTime();
      /* (v1.18) with «Movie Mode» several refreshes go by between one frame and the next on purpose: they are not missed
         refreshes */
      const bool lento = !ui.peli && medUltimo > 0.0 && ahoraM - medUltimo > 1.5 / (hz > 0 ? (double)hz : 120.0);
      if (lento) medLentos++, g_refrescosLentos++;
#ifdef HAVE_ORT
      if (ev.fase == EvalTarjeta::Midiendo) ev.cuadros++, ev.lentos += lento ? 1 : 0;
#endif
      medUltimo = ahoraM;
    }
    if (now - clock > 5.0) {
      g_fpsVisto = frames / (now - clock);
      /* the usual line and, behind it, the stutters' part (see tirFuente*): fuente = new frames of the game or the video
         per second and their longest gap; vuelta = the viewer's work before presenting (if it exceeds one refresh, the
         viewer misses its turn); presentar = what it waits for the card and the refresh; leer/subir = the small copy for
         the network and the map on its way back */
      {
        const double seg = now - clock;
        const double periodoMs = 1000.0 / (hz > 0 ? (double)hz : 120.0);
        std::printf("[fps] %.1f · fuente %.1f/s hueco max %.0f ms (%lld de mas de 50) · vuelta max %.1f ms (%lld de "
                    "mas de %.1f) · presentar max %.1f ms (%lld de mas de %.1f), hueco max %.0f ms · leer %.1f/%.1f ms · "
                    "subir %.1f/%.1f ms · red %.0f ms\n",
                    g_fpsVisto, seg > 0.0 ? (double)tirFuenteN / seg : 0.0, tirFuenteMax * 1000.0, tirFuenteHuecos,
                    tirTrabajoMax * 1000.0, tirTrabajoLargos, periodoMs, tirPresentaMax * 1000.0, tirPresentaLargas,
                    2.0 * periodoMs, tirPresentaHueco * 1000.0, medLeeN ? medLeeMs / (double)medLeeN : 0.0, medLeeMax,
                    medSubeN ? medSubeMs / (double)medSubeN : 0.0, medSubeMax, tirRedN ? tirRedMs / (double)tirRedN : 0.0);
#ifdef HAVE_CAPTURE
        if (haveCap && kind == SourceKind::Capture) {
          logCapturePath(opts.desktop || monitorVideo, now);
          const uint64_t captured = cap.frameCount();
          std::printf("[captura] %.1f arrived and %.1f used per second\n",
                      (double)(captured - captureCountAtLog) / seg, (double)tirFuenteN / seg);
          captureCountAtLog = captured;
        }
#endif
        /* and within presentar: valla = waiting for the card to end that slot's previous frame, adquirir = waiting for a
           free image (the refresh), entregar; tarjeta = what our frame takes on the card, from start to end (with the game
           sharing it, it includes waiting for its turn) */
        /* (v1.13) what the FPS box next to the pill says, to look at it in the log */
        {
          const Hud::State &hsF = ui.hud.state();
          if (hsF.fpsModo == 1)
            std::printf("[fps] DLSS · game %.0f fps · depth %.0f maps/s · incoming %.0f%s\n", hsF.fpsJuego, hsF.fpsCapa, hsF.fg.enPantalla,
                        hsF.fpsCuadro ? "" : " (oculto en los ajustes)");
          else if (hsF.fpsModo == 2)
            std::printf("[cuadrito] %s · %.0f fps arrive%s%s\n", hsF.pastilla2D ? "ShaderHub" : "stock model", hsF.fpsJuego,
                        hsF.fg.reales > 0.5f
                            ? (" · " + std::to_string((int)std::lround(hsF.fg.reales)) + " real + " + std::to_string((int)std::lround(hsF.fg.generados)) +
                               (hsF.fg.weftLive ? " generated by Weft in the viewer · " + std::to_string((int)std::lround(hsF.fg.enPantalla)) + " on screen"
                                                : std::string(" generated (counted in the game)")))
                                  .c_str()
                            : (hsF.fg.enJuego && hsF.fg.puesta ? " · generating, without the game's count (split by the multiplier)" : ""),
                        hsF.fpsCuadro ? "" : " (hidden in the settings)");
          else if (hsF.fpsModo == 3) {
            char input[64] = "";
            if (hsF.fg.videoInput >= 0.0f)
              std::snprintf(input, sizeof input, " · %.1f input to %s", hsF.fg.videoInput, hsF.fg.videoWeft ? "Weft" : "MAKO");
            std::printf("[cuadrito] video · %.1f original + %.1f generated = %.1f distinct fps (%s)%s\n",
                        hsF.fpsJuego, hsF.fpsCapa, hsF.fg.enPantalla, hsF.fg.screenConfirmed ? "confirmed" : "submitted", input);
          }
        }
        const VkWeave::TiemposCuadro tc = wv.tomaTiempos();
        // KWin may expire the screencast surface's FIFO barrier at 50 ms. Check a whole interval,
        // not a single long frame or a slow source. Keep the decision across statistics resets.
        const bool requestedBefore = desktopMailbox;
        if (kwinSession && opts.desktop && !desktopMailbox && !wv.mailbox() && !fgVideo.abierto() &&
            !(wv.hazEncendido() && wv.hazRefrescos() > 1.05f) && hz >= 50 && tc.n >= 30 && tc.gpuN > 0 &&
            g_fpsVisto <= 25.0 && tc.acquireMs >= 30.0 * tc.n && tc.gpuMedia < 15.0) {
          desktopMailbox = true;
          std::printf("[presentation] KWin desktop FIFO stalled at %.1f FPS (mean acquire %.1f ms), requesting paced Mailbox\n",
                      g_fpsVisto, tc.acquireMs / tc.n);
        }
        bool delayedDesktop = opts.desktop && desktopMailbox == requestedBefore && !wv.mailbox() && tc.gpuN > 0 && g_fpsVisto < hz * 0.6 &&
                              tc.adquirirMax > periodoMs * 2 && tc.gpuMedia < periodoMs * 1.5;
        /* (2.7.5) the wait holds itself: with the capture taken after the image, the loop goes at the pace of that wait, and what
           made the presents slow (MEASURED 6 Dec: another program's 38 ms kernels on the same card for a minute) is never looked at
           again. Rodolfo, dragging windows: Full 3D stayed at 29 presents a second, the acquire at 35 ms, for good. After 10 s it is
           left off for one turn of this log: if the presents were slow on their own, it comes back */
        static double desktopWaitSince = -1.0;
        if (desktopWaitBeforeCapture && delayedDesktop && desktopWaitSince >= 0.0 && now - desktopWaitSince >= 10.0) {
          delayedDesktop = false;
          std::printf("[presentation] Desktop capture after image acquisition: off for one turn, to see whether the presents are slow without it\n");
        }
        if (desktopWaitBeforeCapture != delayedDesktop) {
          std::printf("[presentation] Desktop capture after image acquisition: %s (%.1f FPS, %d Hz)\n",
                      delayedDesktop ? "enabled" : "disabled", g_fpsVisto, hz);
          desktopWaitSince = delayedDesktop ? now : -1.0;
        }
        desktopWaitBeforeCapture = delayedDesktop;
        g_tarjetaMs = tc.gpuN > 0 ? tc.gpuMedia : 0.0;
        std::printf("[tirones] valla max %.1f · adquirir max %.1f · entregar max %.1f ms · tarjeta %.2f media / %.1f max "
                    "ms (%ld cuadros) · cola %s\n",
                    tc.vallaMax, tc.adquirirMax, tc.presentarMax, tc.gpuMedia, tc.gpuMax, tc.gpuN,
                    dev.prioridad().c_str());
        if (tc.gpuN > 0)   /* (3.2.36) that card time by stage: the last one is where a wait for the compositor's image falls */
          std::printf("[stages] of the card time: copies %.2f · fine edges and effects %.2f · weave and interface %.2f · output pass %.2f ms\n",
                      tc.stage[0], tc.stage[1], tc.stage[2], tc.stage[3]);
        if (tc.desktopFrames)
          std::printf("[full3d] desktop reuse: %ld/%ld frames, %ld candidates before UI and pose check, %ld patches (%llu stereo pixels)\n",
                      tc.desktopReused, tc.desktopFrames, tc.desktopStable, tc.desktopPatched,
                      (unsigned long long)tc.desktopPatchPixels);
        if (tc.gameFrames)
          std::printf("[game] original frames: %ld/%ld stereo compositions reused, %ld patches (%llu stereo pixels)\n",
                      tc.gameReused, tc.gameFrames, tc.gamePatched, (unsigned long long)tc.gamePatchPixels);
        {   /* (v1.18) ShaderBeam: how many refreshes the beam painted since last time (they have to be the panel's) */
          static uint64_t hazAntes = 0;
          static double tHazAntes = 0.0;
          const double tH = glfwGetTime();
          if (wv.hazPuesto() && tHazAntes > 0.0 && wv.hazCuenta() >= hazAntes) {
            std::printf("[shaderbeam] %.1f refreshes per second with the beam (the panel goes at %d Hz)",
                        (double)(wv.hazCuenta() - hazAntes) / (tH - tHazAntes), hz);
            if (wv.hazAjustes().porSiSolo())
              std::printf(" · by itself: %.2f frames x%d, CRT at %.2f Hz, %ld of %ld frames did not come in time · gathered %.2f, seen %.2f refreshes later", g_haz.pace.fps(),
                          g_haz.mult, g_haz.beat.hz, g_hazEmpty, g_hazGroups, g_haz.pace.gathered, g_haz.late);
            std::printf("\n");
          }
          g_hazGroups = g_hazEmpty = 0;
          hazAntes = wv.hazCuenta(), tHazAntes = tH;
        }
        tirFuenteMax = tirTrabajoMax = tirPresentaMax = tirPresentaHueco = 0.0;
        tirFuenteN = tirFuenteHuecos = tirTrabajoLargos = tirPresentaLargas = 0;
        medLeeMax = medSubeMax = 0.0;
        tirRedMs = 0.0;
        tirRedN = 0;
      }
      /* Every 20 s, what the fine edges' refining pass has done (v0.89): that way a session's log says whether it was on
         and how many times it had to be repeated. */
      {
        static int vueltaCantos = 0;
        static long hechosAntes = 0, ahorradosAntes = 0;
        if (g_cantosFinos && wv.converterOn() && ++vueltaCantos % 4 == 1) {
          long hechos = 0, ahorrados = 0;
          wv.cuentaAfinado(&hechos, &ahorrados);
          const long dh = hechos - hechosAntes, da = ahorrados - ahorradosAntes;
          hechosAntes = hechos, ahorradosAntes = ahorrados;
          if (dh + da > 0)
            std::printf("[cantos] finos: el mapa se afino en %ld de %ld cuadros (en los demas no habia cambiado ni la "
                        "imagen ni el mapa)\n", dh, dh + da);
        }
      }
      /* ODYSSEYVK_MEDIR: where the frame goes. `leer` is bringing down the small copy for the network and `subir` is
         sending the new map to the card; both run in the drawing thread. */
      static const bool kMedir = entornoOdyssey("ODYSSEYVK_MEDIR") != nullptr;
      if (kMedir)
        std::printf("[medir] cuadros lentos %.1f%% (%lld de %lld) · leer %.2f ms x %lld · subir %.2f ms x %lld\n",
                    frames ? 100.0 * (double)medLentos / (double)frames : 0.0, medLentos, (long long)frames,
                    medLeeN ? medLeeMs / (double)medLeeN : 0.0, medLeeN,
                    medSubeN ? medSubeMs / (double)medSubeN : 0.0, medSubeN);
      medLentos = 0; medLeeMs = medSubeMs = 0.0; medLeeN = medSubeN = 0;
      std::fflush(stdout);
      frames = 0;
      clock = now;
    }
  }

  // Use the last source without a weave if KWin can still display it. A hidden surface must not delay the optical switch.
#ifdef HAVE_CAPTURE
  if (opts.desktop) hideDesktopMedia();
#endif
  const bool releaseOptics = kind == SourceKind::Capture && !opts.no3d && gTerm != SIGUSR1 && !desktopReturnFailed &&
                             returnAt < 0.0 && !g_beamHz.job.valid() && g_peliHz.originalMode.empty() && !g_beamHz.touched;
  std::thread opticsOff;
  if (releaseOptics) {
    if (!apartado && !ui.entregada && wv.tuning().weave && wv.fuenteReal() &&
        glfwGetWindowAttrib(win, GLFW_VISIBLE) && !glfwGetWindowAttrib(win, GLFW_ICONIFIED)) {
      wv.tuning().weave = false;
      if (wv.frame(nullptr, true)) {
        std::printf("[transition] Flat frame submitted before returning to 2D\n");
        std::fflush(stdout);
      }
    }
    opticsOff = std::thread([&rig] { rig.stopOptics(); });
  }
#if defined(__linux__) && defined(HAVE_CAPTURE) && defined(HAVE_OPENCV) && defined(HAVE_WAYLAND_WM)
  stopPoseCapture(ui, opts.desktop);
#endif
  devolverCursor(ui, "el visor se cierra");   /* if it had been taken away, the game recovers the cursor */
  wv.setFuenteGenerada(VK_NULL_HANDLE);
  fgVideo.cerrar();   /* (v1.18) before the lattice and the device */
#ifdef HAVE_CAPTURE
#ifdef HAVE_WAYLAND_WM
  cancelComparison = true;
#endif
  if (haveCap) cap.stop();
  cap.beforeStop({});
  if (opts.desktop) desk.stop();
  desktopReturnFailed = desktopReturnFailed || returnAt >= 0.0;
#endif
  if (opticsOff.joinable()) opticsOff.join();
  hdrWatch.stop();
#if defined(HAVE_PRESENTATION_FEEDBACK) && defined(HAVE_CAPTURE)
  screenFeedback.close();
#endif
  /* a Guesthouse VM's link: its copies, slots and buffers before the source images and the device. A copy that does not end
     within a second leaves them to the device's end */
  if (ghmirror::ViewerLink *&guestLink = ghmirror::viewerLink(); guestLink) {
    if (guestLink->link.shutdown(1000000000ull)) delete guestLink;
    guestLink = nullptr;
  }
  if (forgeSource) forgeSource->shutdown();   /* (3.5.6) END to Neural Forge, its pools freed while the device is still there */
  forgeSource.reset(), forgeImporter.reset();
  wv.destroy();
  neuralStage.stop();   /* (2.7.5) the device is idle: the module's side of it goes first */
  vkDestroySurfaceKHR(dev.instance(), surface, nullptr);
  dev.destroy();
  if (arrow) glfwDestroyCursor(arrow);
  glfwDestroyWindow(win);
  borrarEntregada();   /* if we left minimised, the notice is no longer worth anything */
  const bool keepPanel = !releaseOptics && ((gTerm == SIGUSR1 && !opts.desktop) || (desktopReturnFailed && !gTerm)) && canKeepPanel() &&
                         panelhandoff::send(panelChannel.get(), rig.lens.deviceFd(), rig.scaler.deviceFd());
  if (!keepPanel) {
    if (gTerm == SIGUSR1) std::fprintf(stderr, "[full3d] the video viewer could not hand off the active display\n");
    rig.rateOwed = !monitorHzBack();
    rig.shutDown();
  }
  glfwTerminate();
  if (keepPanel) return kPanelHeldForFull3D;
  /* (3.5.10) the lens board's port could not be used while starting, or the board was gone when the screen came back */
  if (rig.lensLost() || rig.lensAway()) return kLensAway;
  return hardwareListo ? 0 : 1;   /* (v1.16, PR #2) 1 if the scaler did not confirm the 3D */
}
