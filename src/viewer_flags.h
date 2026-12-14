/* viewer_flags.h — the viewer's command-line options (ViewerOpts, viewer.h), read the same way by Linux's main.cpp and the
   Windows viewer (src/windows/viewer_main.cpp): `spatialhub test`, `capture3d`, `weave`, `attrs`, `doctor` and `full3d` take
   them. Moved out of main.cpp unchanged (docs/PORT-WINDOWS.md, M1). */
#pragma once

#include "calib.h"
#include "face_watch.h"
#include "pantallas.h"
#include "util.h"
#include "viewer.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#ifndef _WIN32
#include <unistd.h>
#endif

/* The panel's correction maps, the two from the same folder. They are from the factory PER UNIT: each G90XF's are written on
   its own assembly line, so the user's come first and then the default ones (calib.h). Without any the weave uses flat ones:
   kFlatCorrA in weave.h. `ownOnly`: not the default ones, which are a G90XF's and are no good for another monitor */
inline bool findPanelMaps(const std::string &calibDir, std::string &a, std::string &b, bool ownOnly = false) {
  for (const std::string &d : calibDirs(calibDir)) {
    if (ownOnly && d != calibDir && isDefaultCalib(d)) continue;
    a = d + "/3DStackCorrection_A.png";
    b = d + "/3DStackCorrection_B.png";
    if (fileExists(a) && fileExists(b)) return true;
  }
  a.clear(), b.clear();
  return false;
}

/* A number written with a point or with a comma: in this house both forms are normal and a "0,6" read as 0 would have
   looked as if the new control did nothing. */
inline double leerNumero(const char *s) {
  char tmp[64];
  size_t k = 0;
  for (; s[k] && k + 1 < sizeof tmp; k++) tmp[k] = (s[k] == ',') ? '.' : s[k];
  tmp[k] = '\0';
  return std::atof(tmp);
}

/* `usage`: the program's help, for --help; `faceModelPath`: the face model's default path, for --track */
inline bool parseViewerFlagsWith(int argc, char **argv, ViewerOpts &o, const char *usage, std::string (*faceModelPath)()) {
  bool enEspera = false;   /* --converter-standby: the network travels, but the converter starts off */
  for (int i = 0; i < argc; i++) {
    std::string a = argv[i];
    auto need = [&](const char *what) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "%s needs a value\n", a.c_str());
        return false;
      }
      return true;
    };
    if (a == "--output") { if (!need("output")) return false; o.output = argv[++i]; }
    else if (a == "--hz") { if (!need("hz")) return false; o.hz = atof(argv[++i]); }
    else if (a == "--w") { if (!need("w")) return false; o.w = atoi(argv[++i]); }
    else if (a == "--h") { if (!need("h")) return false; o.h = atoi(argv[++i]); }
    else if (a == "--windowed") o.windowed = true;
    else if (a == "--no-panel") o.noPanel = true;
    else if (a == "--no-layout") o.noLayout = true;
    else if (a == "--no-mouse-passthrough") o.noPassthrough = true;
    else if (a == "--no-lens") o.noLens = true;
    else if (a == "--no-scaler") o.noScaler = true;
    else if (a == "--2d") { o.no3d = true; o.fmtGiven = true; }
    else if (a == "--tb" || a == "--top-bottom") { o.topBottom = true; o.fmtGiven = true; }
    else if (a == "--sbs" || a == "--side-by-side") o.fmtGiven = true;
    else if (a == "--detect") o.detectar = true;
    else if (a == "--convert") {
      o.conver = true;
      o.fmtGiven = true;   /* the format is already chosen: there is no need to ask again */
    }
    else if (a == "--model") {
      if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a path\n", a.c_str()); return 2; }
      o.modelPath = argv[++i];
      o.conver = true;
    } else if (a == "--video-model") {   /* (v1.16) the videos-only network */
      if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a path\n", a.c_str()); return 2; }
      o.modeloVideo = argv[++i];
    } else if (a == "--alt-model") {
      if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a path\n", a.c_str()); return 2; }
      o.altModel = argv[++i];
      o.conver = true;   /* the other network of the viewer's button 1 / 2 */
    }
    else if (a == "--net-gpu") {
      if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a number\n", a.c_str()); return 2; }
      const std::string v = strLower(argv[++i]);
      o.redAuto = v == "auto";   /* (v1.18) the network's card, measured */
      o.convGpu = o.redAuto ? 0 : std::max(0, std::atoi(v.c_str()));
    } else if (a == "--every") {
      if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a number\n", a.c_str()); return 2; }
      o.convEach = std::max(1, std::atoi(argv[++i]));
    }
    else if (a == "--ui-scale") {
      if (!need("ui-scale")) return false;
      o.uiScale = (float)std::atof(argv[++i]);
    }
    else if (a == "--no-hud") o.noHud = true;
    else if (a == "--borderless") o.borderless = true;
    else if (a == "--always") o.alwaysRender = true;
    else if (a == "--pos") {
      if (!need("pos")) return false;
      const char *v = argv[++i];
      const char *c = std::strchr(v, ',');
      if (c) { o.posX = std::atoi(v); o.posY = std::atoi(c + 1); }
    }
    else if (a == "--cpu-pattern") o.cpuPattern = true;
    else if (a == "--no-corr") o.noCorr = true;
    else if (a == "--solid") o.solid = true;
    else if (a == "--out") { if (!need("out")) return false; o.outPath = argv[++i]; }
    else if (a == "--dump") { if (!need("dump")) return false; o.dumpPath = argv[++i]; }
    else if (a == "--hwdec") { if (!need("hwdec")) return false; ::setenv("ODYSSEY_HWDEC", argv[++i], 1); }
    else if (a == "--eye-x") { if (!need("eye-x")) return false; o.eyeX = atof(argv[++i]); }
    else if (a == "--eye-y") { if (!need("eye-y")) return false; o.eyeY = atof(argv[++i]); }
    else if (a == "--eye-z") { if (!need("eye-z")) return false; o.eyeZ = atof(argv[++i]); }
    else if (a == "--track") o.track = true;
    else if (a == "--legacy") o.legado = true;
    else if (a == "--track-fixed") o.trackFixed = true;
    else if (a == "--track-flip-x") o.trackFlipX = true;
    else if (a == "--track-flip-y") o.trackFlipY = true;
    else if (a == "--track-dev") { if (!need("track-dev")) return false; o.trackDevice = argv[++i]; }
    else if (a == "--track-model") { if (!need("track-model")) return false; o.trackModel = argv[++i]; }
    else if (a == "--track-calib-dir") { if (!need("track-calib-dir")) return false; o.trackCalibDir = argv[++i]; }
    else if (a == "--track-offset-x") { if (!need("track-offset-x")) return false; o.trackOffsetX = atof(argv[++i]); }
    else if (a == "--track-offset-y") { if (!need("track-offset-y")) return false; o.trackOffsetY = atof(argv[++i]); }
    else if (a == "--track-offset-z") { if (!need("track-offset-z")) return false; o.trackOffsetZ = atof(argv[++i]); }
    else if (a == "--track-score") { if (!need("track-score")) return false; o.trackScore = (float)atof(argv[++i]); }
    else if (a == "--track-smoothing") { if (!need("track-smoothing")) return false; o.trackSmoothing = atof(argv[++i]); }
    else if (a == "--track-mono") {
      if (!need("track-mono")) return false;
      const std::string v = argv[++i];
      if (v == "yes" || v == "1") o.trackMono = 1;
      else if (v == "no" || v == "0") o.trackMono = 0;
      else if (v == "auto") o.trackMono = -1;
      else { std::fprintf(stderr, "--track-mono takes yes, no or auto\n"); return false; }
    }
    else if (a == "--track-fov") { if (!need("track-fov")) return false; o.trackCampo = atof(argv[++i]); }
    else if (a == "--track-face") { if (!need("track-face")) return false; o.trackCara = atof(argv[++i]); }
    else if (a == "--text-on-panel") {
      if (!need("text-on-panel")) return false;
      const std::string v = argv[++i];
      if (v == "yes" || v == "1") o.textoPanel = 1;
      else if (v == "no" || v == "0") o.textoPanel = 0;
      else if (v == "auto") o.textoPanel = -1;
      else { std::fprintf(stderr, "--text-on-panel takes yes, no or auto\n"); return false; }
    }
    else if (a == "--align") { if (!need("align")) return false; o.align = atof(argv[++i]); }
    else if (a == "--pitch") { if (!need("pitch")) return false; o.pitch = atof(argv[++i]); }
    else if (a == "--filter") { if (!need("filter")) return false; o.filtro = atof(argv[++i]); }
    else if (a == "--planes") { if (!need("planes")) return false; o.planos = (float)leerNumero(argv[++i]); }
    else if (a == "--samples") { if (!need("samples")) return false; o.muestras = (int)leerNumero(argv[++i]); }
    else if (a == "--fixed-map") { if (!need("fixed-map")) return false; o.mapaFijo = argv[++i]; }
    else if (a == "--support-plane") { if (!need("support-plane")) return false; o.apoyo = leerNumero(argv[++i]); }
    else if (a == "--relief") { if (!need("relief")) return false; o.relieve = (int)leerNumero(argv[++i]); }
    else if (a == "--calib-dir") { if (!need("calib-dir")) return false; o.corrDir = argv[++i]; }
    else if (a == "--dump-follow") o.dumpKeep = true;
    else if (a == "--uuid") { if (!need("uuid")) return false; o.captureUuid = argv[++i]; }
    else if (a == "--remember") {
      if (!need("remember")) return false;
      const std::string par = argv[++i];
      const size_t dd = par.rfind(':');
      if (dd != std::string::npos) o.recordarApp = par.substr(0, dd), o.recordarModo = par.substr(dd + 1);
    }
    else if (a == "--remembered") o.recordado = true;
    else if (a == "--converter-standby") enEspera = true;
    else if (a == "--no-smoothing") o.suavizado = false;
    else if (a == "--auto-smoothing") o.suavizadoAuto = true;
    else if (a == "--smooth") {
      /* smoothed split video: one of its two images and the converter's relief */
      o.suave = true;
      o.conver = true;
      o.fmtGiven = true;
    }
    else if (a == "--seconds") { if (!need("seconds")) return false; o.segundos = atoi(argv[++i]); }
    else if (a == "--help" || a == "-h") { std::fputs(usage, stdout); std::exit(0); }
    else if (!a.empty() && a[0] == '-') { std::fprintf(stderr, "unknown option: %s\n", a.c_str()); return false; }
    else if (o.file.empty()) o.file = a;
    else { std::fprintf(stderr, "only one file is taken; %s is ignored\n", a.c_str()); }
  }
  if (o.track && o.trackModel.empty()) o.trackModel = faceModelPath();
#ifdef HAVE_OPENCV
  facewatch::setModel(o.trackModel.empty() ? faceModelPath() : o.trackModel);   /* (2.7.9) «Caras con detalle» */
#endif
  /* `--model` and `--alt-model` turn the converter on by themselves (it is what whoever writes them by hand expects). The
     service passes them with split video too, so that the pill's normal video button opens serve.conf's network, and there
     the converter has to wait off. */
  if (enEspera) o.conver = false;
  /* `calib = DIR` in serve.conf with the folder gone is no reason not to start: there are the others */
  if (!findPanelMaps(o.corrDir, o.corrA, o.corrB, !pantallas::monitorOf(o.output)->correctionMaps) && !o.noCorr)
    std::fprintf(stderr, "[correccion] no correction maps: flat ones are used\n");
  if (!o.corrA.empty() && !o.corrB.empty() && !o.noCorr) {
    /* the correction maps are a serial number: saying where they came from is the only way to see whose they are */
    std::printf("[correccion] from %s and %s%s\n", o.corrA.c_str(), o.corrB.c_str(),
                isDefaultCalib(o.corrA.substr(0, o.corrA.rfind('/'))) ? " (the default ones)" : "");
  }
  return true;
}
