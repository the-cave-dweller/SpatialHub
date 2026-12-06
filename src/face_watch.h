/* face_watch.h — (2.7.9) the viewer looks for faces in what it shows, for «Caras con detalle» (faceshare.h says why here).

   YuNet (the head tracker's own model, modelos/face_detection_yunet_2023mar.onnx) on the viewer's small copy of the frame
   (the one its depth and bar detectors read), brought back to the frame's shape at 480 points wide, on the CPU in a thread
   of its own, about ten times a second and only while a page asks for faces (neural_fovea.h, wantsFaces). The same face
   keeps its number from one look to the next (the boxes that overlap most). Without OpenCV it does nothing. */
#pragma once

#include <cstdint>
#include <string>

namespace facewatch {

#ifndef HAVE_OPENCV
inline bool wanted() { return false; }
inline bool due(double) { return false; }
inline void offer(const uint8_t *, int, int, double, int, const std::string &, double) {}
inline void setModel(const std::string &) {}
#else
/* whether a page asks for faces now (the plugin's settings, looked at every two seconds) */
bool wanted();
/* time for another look: wanted, the last one done, and a tenth of a second since it was asked for */
bool due(double now);
/* a small copy of the frame (RGBA, `w` x `h`, the whole frame squashed to it), the frame's own width over height, what it
   shows (0 desktop · 1 video · 2 game) and the game's id. Copied; looked at in the thread */
void offer(const uint8_t *rgba, int w, int h, double aspect, int content, const std::string &app, double now);
/* the model's path (once; empty: the usual places) */
void setModel(const std::string &path);
#endif

}  // namespace facewatch
