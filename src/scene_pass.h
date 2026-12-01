/* scene_pass.h — (2.0) draws a screen saver (screensavers/NAME.frag, already compiled): for the weave, once per eye and with how near each point is; for
   a screen without 3D, straight on its window. The block it takes is that of screensavers/head.glsl */
#pragma once

#include "vkdev.h"

#include <cstdint>
#include <string>
#include <vector>

struct SceneBlock {   /* screensavers/head.glsl, Pack */
  float res[4] = {0, 0, 0, 0}, how[4] = {1, 0, 1, 0}, shift[4] = {0, 0, 1, 1}, limits[4] = {0, 0, 0, 0}, mode[4] = {0, 0, 0, 0};
  float folk[24 * 4] = {}, box[32 * 4] = {}, near[8 * 4] = {};
};
static_assert(sizeof(SceneBlock) == 80 + 24 * 16 + 32 * 16 + 8 * 16, "the block of head.glsl");

class ScenePass {
public:
  /* `depth`: the format of the second output, or VK_FORMAT_UNDEFINED without it; `uses`: how many draws there may be on the way at once */
  bool init(VkDev &dev, VkFormat colour, VkFormat depth, int uses, std::string *err);
  void destroy();
  /* what is drawn: SPIR-V. With the card idle if there was another one */
  bool setShader(const uint32_t *words, size_t n, std::string *err);
  bool ready() const { return pipe_ != VK_NULL_HANDLE; }
  /* what the use-th draw takes; its previous one has finished */
  void set(int use, const SceneBlock &b, VkImageView back, VkImageView video);
  /* inside a vkCmdBeginRendering, with the viewport and the scissor set */
  void draw(VkCommandBuffer cb, int use);

private:
  VkDev *dev_ = nullptr;
  VkFormat colour_ = VK_FORMAT_UNDEFINED, depth_ = VK_FORMAT_UNDEFINED;
  VkDescriptorSetLayout setLay_ = VK_NULL_HANDLE;
  VkPipelineLayout lay_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkPipeline pipe_ = VK_NULL_HANDLE;
  struct Use {
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
  };
  std::vector<Use> uses_;
};
