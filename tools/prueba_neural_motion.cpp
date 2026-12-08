/* prueba_neural_motion.cpp — which image the layer hands the neural plugin as motion vectors (capa/neural_motion.h).
     g++ -std=c++17 -O1 -Icapa tools/prueba_neural_motion.cpp -o /tmp/prueba_neural_motion && /tmp/prueba_neural_motion */
#include "neural_motion.h"

#include <cstdio>

using neuralmotion::Candidate;
static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  const VkFormat rgba16 = VK_FORMAT_R16G16B16A16_SFLOAT, rg16 = VK_FORMAT_R16G16_SFLOAT;
  /* Cyberpunk 2077's Super Resolution evaluate, as its layer log named it (19:16): colour and vectors both RGBA16F at
     853x480, depth, a 1x1 exposure, DLSS's own surfaces and the 2560x1440 history read as a texture */
  const std::vector<Candidate> cyberpunk = {
      {rgba16, 853, 480, true, false, true},          /* the colour input */
      {VK_FORMAT_R16_SFLOAT, 1, 1, true, true, false},
      {rgba16, 2560, 1440, true, false, false},       /* its history: another size */
      {rgba16, 853, 480, true, false, false},         /* the vectors */
      {VK_FORMAT_D32_SFLOAT, 853, 480, true, false, false},
      {rgba16, 640, 384, true, true, false},
      {rgba16, 2560, 1440, false, true, false},
  };
  check(neuralmotion::pick(cyberpunk, 853, 480) == 3, "Cyberpunk: the four-channel image of the input's size is the vectors");

  /* two-channel vectors win, as before (Raji) */
  std::vector<Candidate> raji = cyberpunk;
  raji.push_back({rg16, 853, 480, true, false, false});
  check(neuralmotion::pick(raji, 853, 480) == 7, "two-channel vectors are taken before a four-channel image");

  /* two-channel of another size, then one of the input's size: the input's size */
  const std::vector<Candidate> sizes = {{rgba16, 800, 450, true, false, true}, {rg16, 400, 225, true, false, false}, {rg16, 800, 450, true, false, false}};
  check(neuralmotion::pick(sizes, 800, 450) == 2, "of two-channel images, the one of the input's size");
  const std::vector<Candidate> onlyOther = {{rgba16, 800, 450, true, false, true}, {rg16, 400, 225, true, false, false}};
  check(neuralmotion::pick(onlyOther, 800, 450) == 1, "a two-channel image of another size when it is the only one (as before)");

  /* Ray Reconstruction: several four-channel guides of the input's size; none is taken for vectors */
  const std::vector<Candidate> guides = {{rgba16, 853, 480, true, false, true},  {rgba16, 853, 480, true, false, false},
                                         {rgba16, 853, 480, true, false, false}, {rgba16, 853, 480, true, false, false}};
  check(neuralmotion::pick(guides, 853, 480) == -1, "several four-channel images (guides): no vectors");

  /* never the colour itself, never a surface, never another size */
  check(neuralmotion::pick({{rgba16, 853, 480, true, false, true}}, 853, 480) == -1, "the colour input alone: no vectors");
  check(neuralmotion::pick({{rgba16, 853, 480, true, false, true}, {rgba16, 853, 480, true, true, false}}, 853, 480) == -1,
        "an image DLSS writes (a surface) is not the vectors");
  check(neuralmotion::pick({{rgba16, 853, 480, true, false, true}, {rgba16, 2560, 1440, true, false, false}}, 853, 480) == -1,
        "a four-channel image of another size is not the vectors");
  check(neuralmotion::pick({{rgba16, 853, 480, true, false, true}, {VK_FORMAT_R8G8B8A8_UNORM, 853, 480, true, false, false}}, 853, 480) == -1,
        "an eight-bit image is not the vectors");

  std::printf(bad ? "%d BAD\n" : "all ok\n", bad);
  return bad ? 1 : 0;
}
