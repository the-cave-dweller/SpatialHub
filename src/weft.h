#pragma once
/* weft.h — Weft (prototype): our own frame interpolator, as Vulkan compute shaders inside the viewer.

   Why: the frame generation there is comes from others (MAKO's layer inside the game, with its model or Lossless Scaling's,
   and mako-fg-host for the videos), all Linux only and, for the games, injected. This one works on CAPTURED frames (no motion
   vectors and no depth from the game), needs nothing but Vulkan 1.1 compute and carries no network weights, so the same
   code can run on the Windows port.

   How (shaders/weft_*.comp):
     once per real frame
       1. weft_luma     the newest frame to luminance at the analysis size (about 540 rows whatever the frame's size)
       2. weft_down     its pyramid, each level half the one before, down to about 16 rows (the previous frame keeps its own)
       3. weft_search   from the coarsest level to the finest: block matching in both directions at once, seeded by the level
                        before, with a fraction of a texel from a parabola through the costs
       4. weft_median   3x3 median of each level's flow
       5. weft_fill     where the two directions do not answer each other (what one frame hides), the flow of the answered
                        texels of the same surface, around it and on the level before
     once per generated frame, for its moment t
       6. weft_project  the flow seen from t: where to read each real frame and how much each one counts (what is hidden in
                        one frame is read from the other; where the flow is not to be trusted, nothing)
       7. weft_compose  the frame, at full size: both real frames read through those offsets and mixed, or a plain blend
   Luminance in R16F, flow and offsets in RGBA16F, weights and frames in RGBA8: all formats every Vulkan card can write from
   a compute shader except R16F, which needs shaderStorageImageExtendedFormats on the device (every desktop card has it).

   Optional, for a caller that has a depth map of each real frame (the viewer's network, or the game's own depth): `depth`
   in init. Then «the same surface» of pass 5 is told by depth instead of luminance, and each generated frame also gets
   its depth map, the two real ones read through the same offsets as the picture (depthOutput).
   (2.6.17) The viewer does NOT use that yet, on purpose: FgVideo gives Weft no depth maps and takes none back, so a generated
   frame is drawn with the depth map the weave holds, the last real frame's (the network's, the game's buffer or performance
   mode's estimator alike). MEASURED in weft_test synth (WEFT_DEPTH=1): the generated frame's own map is 30.0 dB against the
   true one, where the nearest real frame's is 25.65. Wiring it is not a small step: FgVideo has no depth input (it would
   need each real frame's map as a card image, in step with its colour), and the weave holds one depth map for whatever it
   draws, not one per generated frame. Left for when it is worth its cost.

   Where it runs, and what that spares it. Only in the viewer's process, on the viewer's own Vulkan device, and only on
   frames that are already captured. It is never loaded into the game, wraps none of the game's Vulkan calls and never sees
   the game's swapchain, its semaphores or its explicit-sync timeline. So the trouble MAKO's and Lossless Scaling's
   generation have inside a game under gamescope (gamescope's WSI layer failing to import the layer's semaphores, «timeline:
   SyncobjFdToHandle failed», the GPU faults after turning generation on, with or without DISABLE_GAMESCOPE_WSI or
   __NV_DISABLE_EXPLICIT_SYNC) has nowhere to happen: for Weft a game under gamescope's WSI, under Xwayland or native is the
   same captured picture. And when Weft is a game's model the launcher keeps MAKO out of that game altogether
   (weftprofile::makoStaysOut), so MAKO's side of that clash does not come along either.

   The class owns no queue and submits nothing: it records into the caller's command buffer. The two real frames live in two
   images of the caller (`init` takes their views, sampled in GENERAL), written in turn; the generated ones come out in images
   of its own, in GENERAL, for the caller to copy. That is all a backend needs to share with it, on any system. */
#include <vulkan/vulkan.h>

#include <string>
#include <vector>

class Weft {
public:
  struct Options {
    int analysisRows = 540;   /* the finest pyramid level has about this many rows */
    int flowLevel = 0;        /* the pyramid level the flow stops at (0 = the finest; 1 = half of it, cheaper) */
    int polish = 1;           /* extra search rounds at the last flow level, half a texel each */
    bool bgr = false;         /* the frames' bytes are B, G, R, A (a capture) and not R, G, B, A */
    bool wideSeeds = true;    /* each level starts from the 3x3 texels of the level before, not only the 2x2 nearest */
    bool fill = true;         /* pass 5 */
  };
  /* the caller's depth maps of the two real frames (their first channel; any size), written in turn like the frames */
  struct Depth {
    VkImageView views[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    int w = 0, h = 0;
  };

  Weft() = default;
  ~Weft() { destroy(); }
  Weft(const Weft &) = delete;
  Weft &operator=(const Weft &) = delete;

  /* `frames`: views (R8G8B8A8_UNORM) of the two images the caller writes the real frames to, in turn */
  bool init(VkPhysicalDevice phys, VkDevice device, int w, int h, const VkImageView frames[2], uint32_t outputs, const Options &options,
            std::string *err, const Depth *depth = nullptr);
  void destroy();
  /* forgets everything without touching the device: for a caller whose device is already gone */
  void abandon() {
    device_ = VK_NULL_HANDLE;
    destroy();
  }
  bool ready() const { return device_ != VK_NULL_HANDLE && !outputs_.empty(); }

  /* the analysis of a new real frame, already written to frames[newest] (and readable from a compute shader). The other
     one must hold the frame before it */
  void recordAnalysis(VkCommandBuffer cb, int newest);
  /* one generated frame at `t` (0 = the previous real frame, 1 = the newest) into output `index`; after recordAnalysis.
     It is left readable for a transfer or a shader */
  void recordGenerate(VkCommandBuffer cb, int newest, float t, uint32_t index);

  VkImage output(uint32_t index) const { return outputs_[index].image; }
  VkImageView outputView(uint32_t index) const { return outputs_[index].view; }
  uint32_t outputCount() const { return (uint32_t)outputs_.size(); }
  /* with depth maps: the generated frame's (RGBA8, the depth in its first channel, at the maps' size) */
  bool hasDepth() const { return !depthOutputs_.empty(); }
  VkImage depthOutput(uint32_t index) const { return depthOutputs_[index].image; }
  /* the last analysis's flow (RGBA16F at flowWidth x flowHeight, in GENERAL): xy where each texel of the previous frame went,
     zw where each texel of the newest came from, in texels. For whoever wants to look at it */
  VkImage flowImage() const { return flowLast_; }
  int flowWidth() const { return flowW_; }
  int flowHeight() const { return flowH_; }
  int levels() const { return (int)sizes_.size(); }

private:
  struct Texture {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
  };
  struct Push {
    int32_t size[2];
    int32_t other[2];
    float f[4];
  };
  enum Pass { kLuma, kDown, kSearch, kMedian, kFill, kProject, kCompose, kPasses };

  bool makeTexture(Texture &t, VkFormat format, int w, int h, VkImageUsageFlags extra, std::string *err);
  VkDescriptorSet makeSet(const std::vector<VkImageView> &sampled, const std::vector<VkImageView> &stored,
                          const std::vector<VkImageView> &more = {});
  void run(VkCommandBuffer cb, Pass pass, VkDescriptorSet set, const Push &push);

  VkPhysicalDevice phys_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  Options options_;
  int w_ = 0, h_ = 0, flowW_ = 0, flowH_ = 0, depthW_ = 0, depthH_ = 0;
  bool fresh_ = true;   /* its images have not been given their layout yet */
  std::vector<VkExtent2D> sizes_;           /* of each pyramid level */
  std::vector<Texture> all_;                /* everything made, to destroy it */
  std::vector<Texture> pyramid_[2];         /* luminance of each real frame, by level */
  std::vector<Texture> guide_[2];           /* with depth maps: their pyramid, what pass 5 tells surfaces apart by */
  std::vector<Texture> rough_, median_, flow_;   /* each level's flow: as searched, after its median and filled */
  Texture offsets_, weights_;
  std::vector<Texture> outputs_, depthOutputs_;
  VkImage flowLast_ = VK_NULL_HANDLE;
  VkSampler sampler_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
  VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkShaderModule modules_[kPasses] = {};
  VkPipeline pipelines_[kPasses] = {};
  /* the descriptor sets, by which of the two frames is the newest */
  VkDescriptorSet lumaSet_[2] = {}, guideLumaSet_[2] = {};
  std::vector<VkDescriptorSet> downSet_[2], guideDownSet_[2], searchSet_[2], polishSet_[2], fillSet_[2], medianSet_;
  VkDescriptorSet projectSet_[2] = {};
  std::vector<VkDescriptorSet> composeSet_[2], depthComposeSet_[2];
};
