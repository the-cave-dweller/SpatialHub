/* scene_pass.h — (2.0) draws a screen saver (screensavers/NAME.frag, already compiled): for the weave, once per eye and with how near each point is; for
   a screen without 3D, straight on its window. The block it takes is that of screensavers/head.glsl */
#pragma once

#include "meshes.h"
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
  /* what is drawn: SPIR-V, and the solids that go over it, if it has any (meshes.h), with their edges smoothed if `smooth`. With the card idle if there
     was another one */
  bool setShader(const uint32_t *words, size_t n, std::string *err, const meshes::File *solids = nullptr, bool smooth = false);
  bool solid() const { return meshPipe_ != VK_NULL_HANDLE; }
  /* with solids: the images they need for that size, and the attachments to begin with: `z`, and the first one changed if its edges are smoothed */
  bool ensureDepth(int w, int h, std::string *err);
  void beforeSolids(VkCommandBuffer cb, VkRenderingAttachmentInfo &first, VkRenderingAttachmentInfo &z);
  bool ready() const { return pipe_ != VK_NULL_HANDLE; }
  /* what the use-th draw takes; its previous one has finished */
  void set(int use, const SceneBlock &b, VkImageView back, VkImageView video);
  /* inside a vkCmdBeginRendering, with the viewport and the scissor set */
  void draw(VkCommandBuffer cb, int use, const std::vector<meshes::Draw> *solids = nullptr);

private:
  void dropSolids();
  VkDev *dev_ = nullptr;
  VkFormat colour_ = VK_FORMAT_UNDEFINED, depth_ = VK_FORMAT_UNDEFINED;
  VkDescriptorSetLayout setLay_ = VK_NULL_HANDLE;
  VkPipelineLayout lay_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkPipeline pipe_ = VK_NULL_HANDLE;
  /* the solids */
  VkPipelineLayout meshLay_ = VK_NULL_HANDLE;
  VkPipeline meshPipe_ = VK_NULL_HANDLE;
  VkBuffer verts_ = VK_NULL_HANDLE;
  VkDeviceMemory vertsMem_ = VK_NULL_HANDLE;
  VkImg pictures_[2];
  VkSampleCountFlagBits samples_ = VK_SAMPLE_COUNT_1_BIT;
  struct Target {
    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
  } z_, many_;
  int zw_ = 0, zh_ = 0;
  bool makeTarget(Target &t, VkFormat f, VkImageUsageFlags usage, VkImageAspectFlags aspect, int w, int h);
  void dropTarget(Target &t);
  struct Use {
    VkDescriptorSet set = VK_NULL_HANDLE, mesh = VK_NULL_HANDLE;
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
  };
  std::vector<Use> uses_;
};
