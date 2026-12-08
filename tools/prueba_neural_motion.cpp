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
  check(neuralmotion::pick(guides, 853, 480) == 1, "three four-channel guides (Ray Reconstruction): the first is the vectors");

  /* never the colour itself, never a surface, never another size */
  check(neuralmotion::pick({{rgba16, 853, 480, true, false, true}}, 853, 480) == -1, "the colour input alone: no vectors");
  check(neuralmotion::pick({{rgba16, 853, 480, true, false, true}, {rgba16, 853, 480, true, true, false}}, 853, 480) == -1,
        "an image DLSS writes (a surface) is not the vectors");
  check(neuralmotion::pick({{rgba16, 853, 480, true, false, true}, {rgba16, 2560, 1440, true, false, false}}, 853, 480) == -1,
        "a four-channel image of another size is not the vectors");
  check(neuralmotion::pick({{rgba16, 853, 480, true, false, true}, {VK_FORMAT_R8G8B8A8_UNORM, 853, 480, true, false, false}}, 853, 480) == -1,
        "an eight-bit image is not the vectors");

  /* Cyberpunk 2077 with path tracing and Ray Reconstruction, its layer log (21:27, command buffer 57507, 16 launches): what
     the launches name at the input's size and the output's, DLSS's own working images left out but for one of each kind.
     the vectors are the first RGBA16F guide launch 4 names (Neural Forge's journal, by handle, in the same variant at 21:50) */
  const VkFormat rgba8 = VK_FORMAT_R8G8B8A8_UNORM, r16 = VK_FORMAT_R16_SFLOAT;
  const std::vector<Candidate> rr = {
      {rgba16, 1280, 720, true, false, true},                 /* the colour input, [0-15] */
      {r16, 1, 1, true, true, false},                         /* DLSS's 1x1, written */
      {rgba16, 1280, 736, true, true, false},                 /* its working images */
      {rgba16, 1280, 720, true, false, false},                /* [4-4] */
      {rgba16, 1280, 720, true, false, false},                /* [4-4] */
      {r16, 1, 1, true, false, false},                        /* the exposure */
      {rgba16, 1280, 720, true, false, false},                /* [4-4] */
      {rgba8, 1280, 720, true, false, false},                 /* the albedos, [4-15] */
      {rgba8, 1280, 720, true, false, false},
      {VK_FORMAT_R32_SFLOAT, 1280, 720, true, false, false},
      {VK_FORMAT_R8_UNORM, 1280, 720, true, false, false},
      {r16, 1280, 720, true, false, false},
      {rgba16, 1280, 720, true, true, false},                 /* DLSS's, written in launch 4 */
      {VK_FORMAT_R8G8B8A8_SNORM, 1280, 720, true, true, false},
      {rgba16, 3840, 2160, true, true, false},                /* its history */
      {VK_FORMAT_D32_SFLOAT, 1280, 720, true, false, false},  /* the depth */
      {rgba16, 3840, 2160, false, true, false},               /* the outputs */
      {rgba16, 3840, 2160, true, false, false},
      {rgba16, 1280, 720, true, false, false},                /* [15-15] */
  };
  const int rrMotion = neuralmotion::pick(rr, 1280, 720);
  check(rrMotion == 3, "Ray Reconstruction (Cyberpunk, 16 launches): the first RGBA16F guide is the vectors");
  const int rrGuides = neuralmotion::guides(rr, 1280, 720, rrMotion);
  check(rrGuides == 5, "Ray Reconstruction (Cyberpunk): its five other colour guides of the input's size are counted");
  check(neuralmotion::rayReconstruction(rrGuides), "Ray Reconstruction (Cyberpunk): handed over as guided");
  /* RR's other variant (21:48, command buffer 2, 50 launches; the guides packed in launch 2, the albedos first). Neural
     Forge: «evaluate on 0x7f6bcc867580 (…; depth 0x7f6c087979c0, motion vectors 0x7f6bcc85f860); Ray Reconstruction» */
  const std::vector<Candidate> rr50 = {
      {rgba16, 1280, 720, true, false, true},                 /* 0x7f6bcc867580, the colour input [1-47] */
      {r16, 1, 1, true, true, false},
      {r16, 1, 1, true, false, false},
      {rgba8, 1280, 720, true, false, false},                 /* the albedos [2-2] */
      {rgba8, 1280, 720, true, false, false},
      {rgba16, 1280, 720, true, false, false},                /* 0x7f6bcc85f860 [2-2]: the vectors */
      {rgba16, 1280, 720, true, false, false},                /* 0x7f6c087c50a0 [2-2] */
      {rgba16, 1280, 720, true, true, false},                 /* [2-2], once a surface */
      {VK_FORMAT_R32_SFLOAT, 1280, 720, true, false, false},
      {r16, 1280, 720, true, false, false},
      {rgba16, 1280, 720, true, true, false},                 /* DLSS's own */
      {rg16, 1280, 720, true, true, false},
      {rg16, 1280, 720, true, true, false},
      {VK_FORMAT_D32_SFLOAT, 1280, 720, true, false, false},  /* 0x7f6c087979c0, the depth */
      {rgba16, 3840, 2160, false, true, false},
      {rgba16, 1280, 720, true, false, false},                /* 0x7f6bcc86ae80 [20-49] */
      {rgba16, 3840, 2160, true, true, false},
  };
  const int rr50Motion = neuralmotion::pick(rr50, 1280, 720);
  check(rr50Motion == 5, "Ray Reconstruction (Cyberpunk, 50 launches): the first RGBA16F guide, after the albedos, is the vectors");
  check(neuralmotion::rayReconstruction(neuralmotion::guides(rr50, 1280, 720, rr50Motion)), "Ray Reconstruction (50 launches): guided");
  /* two four-channel images and no other guide: not RR, none taken (as before) */
  const std::vector<Candidate> twoFours = {{rgba16, 853, 480, true, false, true}, {rgba16, 853, 480, true, false, false}, {rgba16, 853, 480, true, false, false}};
  check(neuralmotion::pick(twoFours, 853, 480) == -1, "two four-channel images without RR's guides: no vectors");
  /* the same game's Super Resolution evaluate: the vectors, and no guide */
  const int srMotion = neuralmotion::pick(cyberpunk, 853, 480);
  check(neuralmotion::guides(cyberpunk, 853, 480, srMotion) == 0, "Super Resolution (Cyberpunk): no guides");
  check(!neuralmotion::rayReconstruction(neuralmotion::guides(cyberpunk, 853, 480, srMotion)), "Super Resolution (Cyberpunk): not guided");
  /* a mask or two is still Super Resolution */
  std::vector<Candidate> masks = cyberpunk;
  masks.push_back({rgba8, 853, 480, true, false, false});
  masks.push_back({rgba8, 853, 480, true, false, false});
  check(!neuralmotion::rayReconstruction(neuralmotion::guides(masks, 853, 480, neuralmotion::pick(masks, 853, 480))), "two masks are not Ray Reconstruction");

  std::printf(bad ? "%d BAD\n" : "all ok\n", bad);
  return bad ? 1 : 0;
}
