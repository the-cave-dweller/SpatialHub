/* Windows stub for M-C of docs/PORT-WINDOWS.md: the depth network (depth.cpp) links with the layer's depth reader, which
   answers «no game depth» until profjuego.cpp reads the hook's depth region from the session's numbered sections (the
   viewer's M1 work). DepthNet then estimates every map with the network, as on Linux for a game without the layer. */
#include "profjuego.h"

ProfundidadJuego::~ProfundidadJuego() = default;
bool ProfundidadJuego::leer(std::vector<float> &, int, FineDepth *, const std::vector<float> *, game_depth::GuideCapture, bool,
                            int) {
  return false;
}
bool ProfundidadJuego::leerHud(std::vector<uint8_t> &, int &w, int &h) {
  w = h = 0;
  return false;
}
void ProfundidadJuego::fuenteHud(int &w, int &h) const { w = h = 0; }
GameDepth gameDepthMode() { return GameDepth::kNow; }
int fuenteJuego() { return 2; }   /* profjuego.cpp's default: the most used buffer */
