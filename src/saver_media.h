/* saver_media.h — (2.6.27) what a screen saver takes from its monitor's wallpaper. Rodolfo: «si la persona elige un video [como fondo], en la
   sección de salvapantallas, en la opción del fondo de pantalla, el fondo de pantalla tiene que ser un video, porque ya elegiste un video de
   fondo» and «si deja colocar el screensaver de figuras animadas en un fondo regular, debe de dejar colocarlo en un fondo de video [...] Debe
   ser el mismo video». A scene with the wallpaper behind it («Detrás», screensavers::kSystem) had Plasma's picture there even when the
   desktop's wallpaper was a video: the picture there was before the video. It has that same video now, playing.

   «tiene que recordar que el video tiene que tener el relieve en todas las secciones» and «si puede mantener el relieve sin que choque el
   salvapantallas, mejor»: a video of one image has its relief in the 3D desktop wherever it is shown. Behind a scene it keeps it in the
   wallpaper's own band of depth, with the scene's figures in front of that band (kBackdropNear and kFigureFar, the same numbers as
   screensavers/head.glsl), so nothing of the video comes nearer than a figure. A video of two images goes behind a scene as its left
   image, flat: its own depth would reach the figures.

   The part here does not touch the system (tools/prueba_screensavers.cpp); saver.cpp and the viewer draw what it says */
#pragma once

#include "screensavers.h"
#include "wallpaper.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace screensavers {

/* what is behind it as it is drawn: a video covers the screen by itself, and solids that your windows get out of the way of fly over the
   wallpaper, with the windows' pictures on it (dodge.h) */
inline int behindShown(const Choice &c) {
  if (isVideo(c)) return kBlack;
  const int behind = behindOf(c);
  return behind == kWindows && isSolid(folkOf(c.mode)) && !goesAround(c) ? (int)kSystem : behind;
}

struct Media {
  std::string own;        /* the video it plays as what it is: the wallpaper's («El vídeo del fondo») or one of the folder's */
  std::string backdrop;   /* the wallpaper's video behind a scene; empty: the system's picture, if the wallpaper is what is behind */
  bool loop = true;       /* that video starts again when it ends */
  bool stereo = false;    /* that video brings two images side by side */
  const std::string &video() const { return own.empty() ? backdrop : own; }
  /* it gets its depth from the desktop's network in Full 3D mode (desk3d::Session::saverVideo): a video of one image, alone or behind a scene */
  bool relief() const { return !video().empty() && !stereo; }
};
inline Media mediaOf(const Choice &c, const wallpaper::Choice &w) {
  Media m;
  const bool wallVideo = wallpaper::videoOn(w);
  if (c.mode == kVideo) {
    m.own = c.file, m.loop = c.loop, m.stereo = !c.file.empty() && wallpaper::fileStereo(c.file);
  } else if (c.mode == kWallpaper) {
    if (wallVideo) m.own = w.file, m.loop = c.loop, m.stereo = wallpaper::isStereo(w);
  } else if (wallVideo && behindShown(c) == kSystem) {
    m.backdrop = w.file, m.loop = w.loop, m.stereo = wallpaper::isStereo(w);
  }
  return m;
}

/* ---- the video's relief behind a scene, in Full 3D mode. On the desktop the wallpaper's relief goes from the farthest (0) to
   desk3d::kBackdropNear, where the windows begin; behind a scene it keeps that band, and the scene's figures, which by themselves go
   from 0.05 to 0.93, are drawn from kFigureFar on. tools/prueba_screensavers.cpp holds these to the drawings' and the desktop's ---- */
constexpr double kBackdropNear = 0.36, kFigureFar = 0.40;
/* where a figure of that depth is drawn while the video behind it has its relief */
inline double figureDepth(double d) { return kFigureFar + (1.0 - kFigureFar) * d; }
/* and the video's own, out of its map (0 far, 1 near) */
inline double backdropDepth(double map) { return kBackdropNear * map; }

/* the left image of a frame that brings two side by side (RGBX, w x h), in place and with its own proportion: what goes behind a scene, which
   fills the screen with the picture it is given. Two whole images (a frame wider than 2.4 to 1, as Plasma's lock video tells them apart) leave
   their left half as it is; two squeezed into one frame's width leave it stretched back to that width */
inline void leftImage(std::vector<uint8_t> &rgbx, int &w, int h) {
  const int half = w / 2;
  if (half < 1 || h < 1 || rgbx.size() < (size_t)w * h * 4) return;
  if (w * 10 >= h * 24) {
    for (int y = 1; y < h; ++y) std::memmove(&rgbx[(size_t)y * half * 4], &rgbx[(size_t)y * w * 4], (size_t)half * 4);
    w = half;
    rgbx.resize((size_t)half * h * 4);
    return;
  }
  for (int y = 0; y < h; ++y) {
    uint8_t *row = &rgbx[(size_t)y * w * 4];
    for (int x = w - 1; x > 0; --x) std::memcpy(row + (size_t)x * 4, row + (size_t)(x / 2) * 4, 4);   /* from the right: its source is never past it */
  }
}

}  // namespace screensavers
