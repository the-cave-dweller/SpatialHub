/* viewer.h — GL window, hardware start-up and drawing loop. */
#ifndef ODYSSEY_VIEWER_H
#define ODYSSEY_VIEWER_H

#include "weave.h"

#include <string>

struct ViewerOpts {
  std::string output;      /* name of the panel's output (DP-4); empty = autodetect */
  double hz = 0.0;         /* target rate for the panel's mode; (3.2.20) 0 = the monitor's own, the one its desktop is at */
  int w = 0, h = 0;        /* 0 = the panel's native mode */
  bool windowed = false;
  /* borderless and maximised window instead of full screen: it covers the whole output without entering the compositor's
     "fullscreen" state (so the video underneath does not stop repainting). */
  bool borderless = false;
  int posX = 0, posY = 0;   /* window placement (with --borderless) */
  bool alwaysRender = false;  /* --always: present at the panel's pace even if nothing new arrives */
  bool noLens = false;
  bool noScaler = false;
  bool noPanel = false;
  /* --no-layout: do not move the other outputs when the panel goes to scale 1. By default they are moved, because as the
     panel's logical area grows it climbs over the monitor next to it and that strip is seen duplicated on both screens. */
  bool noLayout = false;
  /* the mouse goes through the viewer's window except over the pill: that way one can pause the video, move the bar or
     handle the browser without removing the 3D. With --no-mouse-passthrough the viewer swallows all the clicks again, which was
     what always happened. */
  bool noPassthrough = false;
  bool no3d = false;       /* start in 2D pass */
  /* converter of normal (2D) video to 3D: the depth network says how much to shift each eye.
     empty = the model in ~/.local/share/odysseyvk/models */
  bool conver = false;
  /* `--detect` (experimental branch): the kind of video is decided by the viewer looking at the first seconds (normal,
     side by side or top and bottom) and then it stops looking */
  bool detectar = false;
  std::string modelPath;
  /* the other depth network, the one of the pill's 1 / 2 button (--alt-model PATH) */
  std::string altModel;
  /* (v1.16) the network only for videos (--video-model PATH): the service only sends it when what is underneath is not a
     game */
  std::string modeloVideo;
  int convEach = 3;          /* every how many frames the depth is computed again */
  int convGpu = 0;           /* 0 = first NVIDIA card, 1 = the other one (the first may be full) */
  bool redAuto = false;      /* (v1.18) `--net-gpu auto`: the network's card is measured (see EvalTarjeta in vkview.cpp) */
  /* fixed depth map to measure in the workshop (--fixed-map F.pgm): the depth is tested with a map we already know, without
     a network and without sitting in front of the panel. empty = as always. */
  std::string mapaFijo;
  /* forced rest plane (--support-plane 0..1): it is exactly Ctrl+Shift+3/4, but written on the command line to be able to repeat a
     measurement the same way. -1 = let the network say, as always. */
  double apoyo = -1.0;
  /* forced "3D Output" (--relief 0..100): without it the depth map moves nothing, and to measure the two planes it has to
     be set by hand. -1 = as always (0 without a converter, 50 with it). */
  int relieve = -1;
  /* «Do not ask again» inside the video (--remember APP:MODO, and --remembered if it is already noted): passed by the
     service, which is the one that keeps the choice per application. With this the pill shows the checkbox; empty = no
     checkbox (viewer launched by hand). */
  std::string recordarApp, recordarModo;
  bool recordado = false;
  /* Softened split video (--smooth, v0.83): the window brings two images side by side, but instead of weaving them as they
     are only the left one is taken and the depth is set by the normal video converter. It is for videos whose own depth
     goes beyond what this panel stands. */
  bool suave = false;
  /* What the pill's «split video» button does (v0.84): normally it sets it SOFTENED; with `--no-smoothing` (suavizado = no
     in the settings) it weaves it as it is, with the depth it brings. */
  bool suavizado = true;
  /* `--auto-smoothing` (dividido_suavizado = auto, v0.88): the split video is woven with its own depth while it fits what
     the panel stands, and goes to softened by itself while something exceeds it (the separation meter says so). */
  bool suavizadoAuto = false;
  bool noCorr = false;     /* without the panel's correction maps */
  bool solid = false;      /* flat source (to measure the weave) */
  bool topBottom = false;  /* top and bottom video */
  bool fmtGiven = false;   /* the format was already chosen by the hub: no need to ask again */
  float uiScale = 0.0f;    /* pill size by hand (0 = the panel's automatic one) */
  bool noHud = false;
  bool cpuPattern = false;   /* test pattern generated on the CPU (to compare GL and Vulkan) */
  double eyeX = 0.0;       /* cm */
  double eyeY = 8.391599655;  /* cm downwards from the screen's centre */
  double eyeZ = 65.11128998; /* cm of distance */
  double align = 0.0;      /* initial phase offset (cycles) */
  double pitch = 1.0;      /* scale of the phase ramp */
  double filtro = 10.0;    /* slope of the weave's filter (weave.h): Samsung's */
  /* Hardness with which the depth map is squashed towards the only two values in the frame (background and foreground): the
     image is left in two sheets with their own shift, as on the Nintendo 3DS. 0 = the usual continuous depth, and it is
     what it starts with. */
  double planos = 0.0;
  /* Intermediate samples between the two sheets (--samples 1): the middle stretch stops being a ramp and gets a level of
     its own, which looks solid instead of graded. 0 = as always. */
  int muestras = 0;
  /* head tracking with the monitor's infrared camera (needs OpenCV) */
  bool track = false;
  std::string trackDevice, trackModel, trackCalibDir;
  double trackOffsetX = 0.0, trackOffsetY = 0.0, trackOffsetZ = 0.0;  /* cm */
  bool trackFlipX = false, trackFlipY = false;
  bool trackFixed = false;   /* ignores what the camera measures (to compare) */
  float trackScore = 0.6f;
  double trackSmoothing = 0.35;
  /* fallback with any webcam: -1 = look at the device and decide, 0 = force the monitor camera's two views, 1 = force the
     single-view way */
  int trackMono = -1;
  double trackCampo = 65.0;  /* the webcam's horizontal field, in degrees */
  double trackCara = 140.0;  /* face width from ear to ear, in millimetres (Samsung uses 140) */

  /* Legacy mode (--legacy, `legado = si` in serve.conf): the usual way of watching a video that ALREADY comes in two views.
     Without the 2D to 3D converter, without the weave's fine numbers (they stay at the factory ones), with the monitor's
     camera and no webcam, and with the pill reduced to what that path can touch: the 3D, the output and the rest plane. If
     the camera does not see the face, the image goes back to 2D and the lens turns off, instead of going on weaving with a
     borrowed pose. */
  bool legado = false;

  /* signs and subtitles: 1 rests them on the screen plane (so they do not slide with the head), 0 leaves them with the
     depth the network gives them, -1 = rested (the default) */
  int textoPanel = -1;

  std::string corrA, corrB, corrDir;
  std::string file;
  std::string captureUuid;   /* window to capture (SourceKind::Capture) */
  /* (2.0) Full 3D mode (desk_session.h): instead of a window, the whole screen of `output`, each window at its depth */
  bool desktop = false;
  bool desktopReturn = false;   /* managed YouTube viewer allowed to change to Full 3D in place */
  std::string outPath;     /* output of `weave` */
  std::string dumpPath;    /* save PNG frames (diagnosis) and exit */
  bool dumpKeep = false;   /* ... but go on: the hub uses it when `volcado` is in serve.conf */
  int segundos = 0;      /* exit by itself after N seconds (for sequences and tests) */
};

/* (2.8.5) files are no longer played here: `spatialhub play` hands them to mpv and the service captures its window */
enum class SourceKind { Test, Capture };

int runViewer(const ViewerOpts &opts, SourceKind kind);      /* OpenGL path  */
int runViewerVk(const ViewerOpts &opts, SourceKind kind);    /* Vulkan path  */

#endif
