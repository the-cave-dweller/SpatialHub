/* see_split.h — (3.6.32) what is seen through a translucent window, with the desktop's effects on.

   The effects run over the source before the weave, and the weave then moves the desktop behind a window to its own depth by
   taking it off and putting it back (desk_see_through.h). With a filter that is not linear that does not come out: RGBSharpening
   limits what it adds, so it sharpens an icon at 15 % behind a window more than what is taken off, and each letter left a
   second one (SEEN on 21 Dec in the separate compositor, with Rodolfo's effects). So the desktop's detail comes off BEFORE the
   effects, and the weave puts back the detail of the desktop's own picture, which has gone through the same effects. */
#pragma once
#include "vkdev.h"
#include <array>

class SeeSplit {
public:
  /* the images for a source of w x h; false if it could not (it is not tried again) */
  bool prepare(VkDev &dev, int w, int h);
  void destroy(VkDev &dev);
  /* the averages of the desktop's picture, as it came and with the effects. Images in GENERAL */
  void recordAverage(VkCommandBuffer cb, size_t slot, VkImageView picture, bool withEffects) {
    record(cb, slot, withEffects ? 1 : 0, picture, {}, {}, average_[withEffects]);
  }
  /* the source without the desktop's detail, in image() */
  void recordSource(VkCommandBuffer cb, size_t slot, VkImageView source, VkImageView map, VkImageView backdrop,
                    const std::array<float, 8> &rects, int screenHeight) {
    record(cb, slot, 2, source, map, backdrop, source_, rects, screenHeight);
  }
  bool fresh() const { return fresh_[0]; }   /* there are no averages yet */
  VkImage image() const { return source_.img; }
  VkImageView average() const { return average_[1].view; }

private:
  static constexpr int kPasses = 3, kSlots = 8, kSets = kSlots * kPasses;   /* one of each per frame in flight: a set in use is not written */
  static constexpr int kSquare = 32;
  void record(VkCommandBuffer cb, size_t slot, int pass, VkImageView picture, VkImageView map, VkImageView backdrop, const VkImg &out,
              const std::array<float, 8> &rects = {}, int screenHeight = 0);
  bool build(VkDev &dev);
  VkImg average_[2], source_;
  VkDevice device_ = VK_NULL_HANDLE;
  VkSampler sampler_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
  VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkDescriptorSet sets_[kSets] = {};
  VkPipeline pipeline_ = VK_NULL_HANDLE;
  bool failed_ = false, fresh_[kPasses] = {};
};
