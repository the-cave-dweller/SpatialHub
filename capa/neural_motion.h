/* neural_motion.h — (3.1.2) which image an upscaler's evaluate reads as its motion vectors, from what its launches name
   (capa/neural_hook.h, neuralLearn). Alone so it can be tested without the layer.

   Rodolfo, Cyberpunk 2077 with SpatialHub's renderer inside the game: «hay texturas parpadeando con el modelo». MEASURED
   (19:16-19:33, its layer log): every hold said «motion vectors none: no history», «with its history 0, without 75201»,
   although the settings asked for the history. Cyberpunk hands DLSS its vectors in R16G16B16A16_SFLOAT (Neural Forge, which
   reads NGX's parameters, named that image), and only R16G16 / R32G32 were taken as vectors here. Without vectors the plugin
   runs every frame on its own, on DLSS's jittered input, with no history to keep what the network adds still: the detail
   changes from frame to frame and DLSS shows it as flickering textures. The edit cache needs the vectors too, so «Modelo
   cada» changed nothing either.

   The rule: a two-channel float texture, never a surface, is the vectors (as before; one of the colour input's size first).
   Without one, a four-channel float texture of the colour input's size, never a surface, that is not the colour input, when
   it is the only such image: Super Resolution reads nothing else like it (its masks are one or two channels), while
   Ray Reconstruction's guides are several of them, and then none is taken. */
#pragma once

#include <cstdint>
#include <vector>

#include <vulkan/vulkan.h>

namespace neuralmotion {

struct Candidate {
  VkFormat format = VK_FORMAT_UNDEFINED;
  uint32_t width = 0, height = 0;
  bool texture = false, everSurface = false;
  bool isColor = false;   /* the evaluate's colour input itself */
};

inline bool twoChannel(VkFormat f) { return f == VK_FORMAT_R16G16_SFLOAT || f == VK_FORMAT_R32G32_SFLOAT; }
inline bool fourChannelFloat(VkFormat f) { return f == VK_FORMAT_R16G16B16A16_SFLOAT || f == VK_FORMAT_R32G32B32A32_SFLOAT; }

/* the index in `seen` of the motion vectors, or -1. `colorW`/`colorH`: the colour input's size */
inline int pick(const std::vector<Candidate> &seen, uint32_t colorW, uint32_t colorH) {
  int two = -1, four = -1, fours = 0;
  for (size_t i = 0; i < seen.size(); i++) {
    const Candidate &c = seen[i];
    if (c.isColor || !c.texture || c.everSurface) continue;
    const bool same = c.width == colorW && c.height == colorH;
    if (twoChannel(c.format) && (two < 0 || same)) two = (int)i;
    if (fourChannelFloat(c.format) && same) four = (int)i, fours++;
  }
  if (two >= 0) return two;
  return fours == 1 ? four : -1;
}

}  // namespace neuralmotion
