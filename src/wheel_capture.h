#pragma once

#include <string>

/* (3.1.2) The controller wheel and the viewer's picture: what keeps the wheel from being shown a second time under itself.

   Rodolfo, over Cyberpunk 2077 after 3.0.50: «aún hay rastro al arrastrar». Over a game or a video the viewer shows the game's
   window stream, which never holds the wheel; the only part of the wheel in that picture was the patch of the depth map that 3.0.42
   flattened under it. That patch was written into the map, and the map is remade every third captured frame (about 40 ms at the
   game's 70 frames per second) from a wheel area read every 80 ms, so while the right stick carried the wheel (up to 1100 points per
   second) the flat patch followed 50 to 130 ms behind it: a trail of the game losing and regaining its relief. The wheel is now
   never written into the depth map, and on every route where the screen itself may be captured it is kept out of that capture. */
namespace wheelcapture {

/* The sessions (the hub's `sesion`) whose viewer may show a capture of the screen with the wheel in it: Full 3D always captures the
   desktop, and a game or a video falls back to the monitor stream when its window stream stalls or loses focus. The forced desktop
   session draws a pattern, with nothing captured */
inline bool keepOutOfCapture(const std::string &session) { return session == "full3d" || session == "video"; }

/* Whether the viewer flattens its depth map under the wheel. Never: the map arrives late on every route, and the wheel is a layer
   above the viewer, not part of the picture the map belongs to */
inline constexpr bool kFlattenDepthUnderWheel = false;

}  // namespace wheelcapture
