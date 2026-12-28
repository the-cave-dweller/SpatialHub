/* see_split.cpp — see see_split.h */
#include "see_split.h"
#include "see_split_comp_sp.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
struct Push {
  int32_t w, h, pass, screenHeight;
  std::array<float, 8> rects;
};
static_assert(sizeof(Push) == 48);
}  // namespace

bool SeeSplit::build(VkDev &dev) {
  device_ = dev.device(), sampler_ = dev.sampler();
  VkDescriptorSetLayoutBinding b[5]{};
  for (uint32_t i = 0; i < 5; i++)
    b[i] = {i, i < 4 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  lci.bindingCount = 5, lci.pBindings = b;
  if (vkCreateDescriptorSetLayout(device_, &lci, nullptr, &layout_) != VK_SUCCESS) return false;
  const VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
  VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pli.setLayoutCount = 1, pli.pSetLayouts = &layout_, pli.pushConstantRangeCount = 1, pli.pPushConstantRanges = &range;
  if (vkCreatePipelineLayout(device_, &pli, nullptr, &pipelineLayout_) != VK_SUCCESS) return false;
  const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * kSets}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kSets}};
  VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pci.maxSets = kSets, pci.poolSizeCount = 2, pci.pPoolSizes = sizes;
  if (vkCreateDescriptorPool(device_, &pci, nullptr, &pool_) != VK_SUCCESS) return false;
  const std::vector<VkDescriptorSetLayout> layouts(kSets, layout_);
  VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dai.descriptorPool = pool_, dai.descriptorSetCount = kSets, dai.pSetLayouts = layouts.data();
  if (vkAllocateDescriptorSets(device_, &dai, sets_) != VK_SUCCESS) return false;
  std::vector<uint32_t> words((seeSplitCompSpv_len + 3) / 4);
  std::memcpy(words.data(), seeSplitCompSpv, seeSplitCompSpv_len);
  VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  mi.codeSize = seeSplitCompSpv_len, mi.pCode = words.data();
  VkShaderModule module = VK_NULL_HANDLE;
  if (vkCreateShaderModule(device_, &mi, nullptr, &module) != VK_SUCCESS) return false;
  VkComputePipelineCreateInfo pi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  pi.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
  pi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT, pi.stage.module = module, pi.stage.pName = "main";
  pi.layout = pipelineLayout_;
  const bool made = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pi, nullptr, &pipeline_) == VK_SUCCESS;
  vkDestroyShaderModule(device_, module, nullptr);
  return made;
}

bool SeeSplit::prepare(VkDev &dev, int w, int h) {
  if (failed_ || w <= 0 || h <= 0) return false;
  if (source_.valid() && source_.w == w && source_.h == h) return true;
  if (source_.valid()) vkDeviceWaitIdle(dev.device()), destroy(dev);
  std::string err;
  const VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  const int aw = (w + kSquare - 1) / kSquare, ah = (h + kSquare - 1) / kSquare;
  bool made = build(dev);
  for (VkImg &a : average_) made = made && dev.createImage(aw, ah, VK_FORMAT_R8G8B8A8_UNORM, usage, a, &err);
  made = made && dev.createImage(w, h, VK_FORMAT_R8G8B8A8_UNORM, usage, source_, &err);
  if (!made) {
    std::fprintf(stderr, "[full3d] what is seen through the windows stays with them while there are effects: %s\n", err.c_str());
    destroy(dev);
    failed_ = true;
    return false;
  }
  for (bool &f : fresh_) f = true;
  return true;
}

void SeeSplit::destroy(VkDev &dev) {
  for (VkImg &a : average_) dev.destroyImg(a), a = VkImg{};
  dev.destroyImg(source_), source_ = VkImg{};
  if (pipeline_) vkDestroyPipeline(device_, pipeline_, nullptr);
  if (pool_) vkDestroyDescriptorPool(device_, pool_, nullptr);
  if (pipelineLayout_) vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
  if (layout_) vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
  pipeline_ = VK_NULL_HANDLE, pool_ = VK_NULL_HANDLE, pipelineLayout_ = VK_NULL_HANDLE, layout_ = VK_NULL_HANDLE;
  failed_ = false;
}

void SeeSplit::record(VkCommandBuffer cb, size_t slot, int pass, VkImageView picture, VkImageView map, VkImageView backdrop, const VkImg &out,
                      const std::array<float, 8> &rects, int screenHeight) {
  const VkDescriptorSet set = sets_[(slot % kSlots) * kPasses + pass];
  VkDescriptorImageInfo info[5];
  const VkImageView views[4] = {picture, map ? map : picture, backdrop ? backdrop : picture, pass == 2 ? average_[0].view : picture};
  VkWriteDescriptorSet writes[5]{};
  for (uint32_t i = 0; i < 5; i++) {
    info[i] = {i < 4 ? sampler_ : VK_NULL_HANDLE, i < 4 ? views[i] : out.view, VK_IMAGE_LAYOUT_GENERAL};
    writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[i].dstSet = set, writes[i].dstBinding = i, writes[i].descriptorCount = 1, writes[i].pImageInfo = &info[i];
    writes[i].descriptorType = i < 4 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
  }
  vkUpdateDescriptorSets(device_, 5, writes, 0, nullptr);
  /* what comes from other passes, and the frame before that may still be reading what is written here */
  VkMemoryBarrier before{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  before.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, before.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
  VkImageMemoryBarrier layout{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  layout.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, layout.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  layout.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
  layout.srcQueueFamilyIndex = layout.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  layout.image = out.img, layout.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &before, 0, nullptr, fresh_[pass] ? 1 : 0, &layout);
  fresh_[pass] = false;
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout_, 0, 1, &set, 0, nullptr);
  const Push push{out.w, out.h, pass == 2 ? 1 : 0, screenHeight, rects};
  vkCmdPushConstants(cb, pipelineLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof push, &push);
  vkCmdDispatch(cb, (uint32_t)(out.w + 7) / 8, (uint32_t)(out.h + 7) / 8, 1);
  VkMemoryBarrier after{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  after.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, after.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &after, 0,
                       nullptr, 0, nullptr);
}
