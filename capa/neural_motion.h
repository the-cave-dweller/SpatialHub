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
   Ray Reconstruction's guides are several of them, and then none is taken.

   (3.1.2, Ray Reconstruction) Cyberpunk 2077 with path tracing, its layer log (21:13-21:34): the RR evaluate reads,
   besides its colour input, three more RGBA16F images of the input's size in one launch only (the one that packs the
   network's inputs), one more in the last launch, two RGBA8 (the albedos, also read in the last launch, where RR puts
   them back), an R32F, an R8 and an R16F. Vectors, normals and another guide: the same format, the same size, the same
   launch. MEASURED (21:48 and 21:50, the layer's lists with each image's handle against Neural Forge's journal, which
   reads NGX's parameters and names the vectors by the same VkImage): in both of RR's variants (50 launches, the guides
   packed in launch 2; 16 launches, in launch 4) the vectors are the FIRST four-channel float guide that launch names,
   i.e. the one at the lowest place in its parameters (0x7f6bcc85f860 and 0x7f6c0cedc930). The 3.1.2 build before took
   none, the plugin kept its history in place, and moving the camera left a ghost trail. Rule: with three or more guides
   (Ray Reconstruction), the first four-channel float image of the input's size, never a surface, after the colour. */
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

/* how many of `seen` are guides: colour images of the input's size that the evaluate reads, never writes, besides the colour
   input and the vectors (`motion`: the index pick gave, or -1). Super Resolution reads none or a mask; Ray Reconstruction
   reads its albedos, normals and the rest, so three or more is RR (SHN_FRAME_GUIDED) */
inline bool colourLike(VkFormat f) {
  switch (f) {
    case VK_FORMAT_R16G16B16A16_SFLOAT:
    case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
    case VK_FORMAT_R32G32B32A32_SFLOAT:
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
    case VK_FORMAT_A2R10G10B10_UNORM_PACK32:
    case VK_FORMAT_R8G8B8A8_UNORM:
    case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_B8G8R8A8_UNORM:
    case VK_FORMAT_B8G8R8A8_SRGB:
      return true;
    default:
      return false;
  }
}
inline int guides(const std::vector<Candidate> &seen, uint32_t colorW, uint32_t colorH, int motion) {
  int n = 0;
  for (size_t i = 0; i < seen.size(); i++) {
    const Candidate &c = seen[i];
    if (c.isColor || (int)i == motion || !c.texture || c.everSurface) continue;
    if (colourLike(c.format) && c.width == colorW && c.height == colorH) n++;
  }
  return n;
}
inline bool rayReconstruction(int guideCount) { return guideCount >= 3; }

/* the index in `seen` of the motion vectors, or -1. `colorW`/`colorH`: the colour input's size. `seen` is in the order the
   launches first name each image, and within a launch in the order of its parameters */
inline int pick(const std::vector<Candidate> &seen, uint32_t colorW, uint32_t colorH) {
  int two = -1, four = -1, firstFour = -1, fours = 0;
  for (size_t i = 0; i < seen.size(); i++) {
    const Candidate &c = seen[i];
    if (c.isColor || !c.texture || c.everSurface) continue;
    const bool same = c.width == colorW && c.height == colorH;
    if (twoChannel(c.format) && (two < 0 || same)) two = (int)i;
    if (fourChannelFloat(c.format) && same) {
      four = (int)i, fours++;
      if (firstFour < 0) firstFour = (int)i;
    }
  }
  if (two >= 0) return two;
  if (fours == 1) return four;
  /* (3.1.2) Ray Reconstruction: its vectors are the first of its four-channel float guides (see the top of this file) */
  if (fours > 1 && rayReconstruction(guides(seen, colorW, colorH, -1))) return firstFour;
  return -1;
}

}  // namespace neuralmotion
