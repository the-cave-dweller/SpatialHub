/* weft.cpp — see weft.h */
#include "weft.h"

#include "weft_luma_comp_sp.h"
#include "weft_down_comp_sp.h"
#include "weft_search_comp_sp.h"
#include "weft_median_comp_sp.h"
#include "weft_fill_comp_sp.h"
#include "weft_project_comp_sp.h"
#include "weft_compose_comp_sp.h"
#include "weft_scene_comp_sp.h"
#include "weft_region_comp_sp.h"

#include <algorithm>
#include <cstring>

namespace {
/* bindings 0 to 3 sampled, 4 and 5 storage images (4 written; 5, where a pass has one, read: pass 3's `regions`), 6 and 7
   sampled again (the pass that needs more than four to read; (3.2.22) in passes 3 and 6, the two frames' depth) */
/* (3.0.22) where pass 5b calls the two real frames two scenes (weft_scene.comp) */
constexpr float kSceneAgreeLow = 0.62f, kSceneAgreeHigh = 0.68f, kSceneRestLow = 0.09f, kSceneRestHigh = 0.13f;
/* (3.2.16) a window of pass 5c is followed when this share of it agrees (weft_region.comp) */
constexpr float kRegionAgree = 0.7f;
/* (3.2.22) with depth maps (1 = near, over the whole range). What a whole step of depth between a texel and where a vector
   takes it adds to pass 3's cost (a luminance difference of the same size adds 1); how far apart in depth two sources of
   pass 6 are two surfaces (none below the first, surely above the second); and the second one is also how much nearer
   the surface under the game's vector has to be for the texel to be hidden behind it (passes 3 and 5) */
constexpr float kDepthCost = 0.5f, kDepthApartLow = 0.03f, kDepthApartHigh = 0.10f;
constexpr uint32_t kSampledBindings = 4, kStoredBindings = 2, kMoreBindings = 2, kBindings = 8;

uint32_t memoryType(VkPhysicalDevice phys, uint32_t bits, VkMemoryPropertyFlags wanted) {
  VkPhysicalDeviceMemoryProperties mp;
  vkGetPhysicalDeviceMemoryProperties(phys, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
    if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
  return UINT32_MAX;
}

bool fail(std::string *err, const char *what) {
  if (err) *err = what;
  return false;
}
}  // namespace

bool Weft::makeTexture(Texture &t, VkFormat format, int w, int h, VkImageUsageFlags extra, std::string *err) {
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D, ci.format = format, ci.extent = {(uint32_t)w, (uint32_t)h, 1};
  ci.mipLevels = 1, ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | extra;
  ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (vkCreateImage(device_, &ci, nullptr, &t.image) != VK_SUCCESS) return fail(err, "Weft: vkCreateImage");
  all_.push_back(t);
  VkMemoryRequirements mr;
  vkGetImageMemoryRequirements(device_, t.image, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size;
  ai.memoryTypeIndex = memoryType(phys_, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(device_, &ai, nullptr, &t.memory) != VK_SUCCESS)
    return fail(err, "Weft: out of video memory");
  all_.back() = t;
  if (vkBindImageMemory(device_, t.image, t.memory, 0) != VK_SUCCESS) return fail(err, "Weft: vkBindImageMemory");
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = t.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = format;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (vkCreateImageView(device_, &vi, nullptr, &t.view) != VK_SUCCESS) return fail(err, "Weft: vkCreateImageView");
  all_.back() = t;
  return true;
}

VkDescriptorSet Weft::makeSet(const std::vector<VkImageView> &sampled, const std::vector<VkImageView> &stored, const std::vector<VkImageView> &more) {
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = pool_, ai.descriptorSetCount = 1, ai.pSetLayouts = &layout_;
  VkDescriptorSet set = VK_NULL_HANDLE;
  if (vkAllocateDescriptorSets(device_, &ai, &set) != VK_SUCCESS) return VK_NULL_HANDLE;
  VkDescriptorImageInfo info[kBindings];
  VkWriteDescriptorSet writes[kBindings];
  uint32_t n = 0;
  auto add = [&](uint32_t binding, VkImageView view, bool written) {
    info[n] = {written ? VK_NULL_HANDLE : sampler_, view, VK_IMAGE_LAYOUT_GENERAL};
    writes[n] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[n].dstSet = set, writes[n].dstBinding = binding, writes[n].descriptorCount = 1;
    writes[n].descriptorType = written ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, writes[n].pImageInfo = &info[n];
    n++;
  };
  for (size_t i = 0; i < sampled.size() && i < kSampledBindings; i++) add((uint32_t)i, sampled[i], false);
  for (size_t i = 0; i < stored.size() && i < kStoredBindings; i++) add(kSampledBindings + (uint32_t)i, stored[i], true);
  for (size_t i = 0; i < more.size() && i < kMoreBindings; i++) add(kSampledBindings + kStoredBindings + (uint32_t)i, more[i], false);
  vkUpdateDescriptorSets(device_, n, writes, 0, nullptr);
  return set;
}

bool Weft::init(VkPhysicalDevice phys, VkDevice device, int w, int h, const VkImageView frames[2], uint32_t outputs,
                const Options &options, std::string *err, const Depth *depth, const Target *targets) {
  destroy();
  const bool whole = !options.analysisOnly;   /* with the frames and the outputs; if not, the flow alone (weft_remote.h) */
  if (!whole) outputs = 0;
  if (w < 64 || h < 64 || (whole && (outputs < 1 || !frames))) return fail(err, "Weft: frame too small");
  phys_ = phys, device_ = device, w_ = w, h_ = h, options_ = options, fresh_ = true;
  const bool guided = whole && depth && depth->views[0] && depth->views[1] && depth->w > 0 && depth->h > 0;
  depthW_ = guided ? depth->w : 0, depthH_ = guided ? depth->h : 0;
  auto broken = [&](const char *what) {
    if (err && err->empty()) *err = what;
    destroy();
    return false;
  };
  if (err) err->clear();
  {
    VkFormatProperties fp{};
    vkGetPhysicalDeviceFormatProperties(phys, VK_FORMAT_R16_SFLOAT, &fp);
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    if ((fp.optimalTilingFeatures & need) != need) return broken("Weft: this card cannot write R16F from a compute shader");
  }
  /* the pyramid: the finest level about `analysisRows` rows (a whole reduction of the frame: half of 1080 and of 1200, a
     quarter of 2160), each next one half */
  const int rows = std::max(64, options.analysisRows);
  const int factor = std::max(1, (h + rows / 2) / rows);
  int lw = std::max(8, w / factor), lh = std::max(8, h / factor);
  while (true) {
    sizes_.push_back({(uint32_t)lw, (uint32_t)lh});
    if (std::min(lw, lh) <= 20 || sizes_.size() >= 8) break;
    lw = std::max(1, (lw + 1) / 2), lh = std::max(1, (lh + 1) / 2);
  }
  const int count = (int)sizes_.size();
  const int last = std::max(0, std::min(options.flowLevel, count - 1));   /* the level the flow stops at */
  flowW_ = (int)sizes_[(size_t)last].width, flowH_ = (int)sizes_[(size_t)last].height;

  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.magFilter = sci.minFilter = VK_FILTER_LINEAR, sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  if (vkCreateSampler(device, &sci, nullptr, &sampler_) != VK_SUCCESS) return broken("Weft: vkCreateSampler");

  VkDescriptorSetLayoutBinding bindings[kBindings]{};
  for (uint32_t i = 0; i < kBindings; i++) {
    const bool written = i >= kSampledBindings && i < kSampledBindings + kStoredBindings;
    bindings[i].binding = i, bindings[i].descriptorCount = 1, bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[i].descriptorType = written ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  }
  VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  lci.bindingCount = kBindings, lci.pBindings = bindings;
  if (vkCreateDescriptorSetLayout(device, &lci, nullptr, &layout_) != VK_SUCCESS) return broken("Weft: descriptor layout");
  VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
  VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pli.setLayoutCount = 1, pli.pSetLayouts = &layout_, pli.pushConstantRangeCount = 1, pli.pPushConstantRanges = &range;
  if (vkCreatePipelineLayout(device, &pli, nullptr, &pipelineLayout_) != VK_SUCCESS) return broken("Weft: pipeline layout");

  const struct {
    const unsigned char *code;
    unsigned size;
  } sources[kPasses] = {{weftLumaCompSpv, weftLumaCompSpv_len},     {weftDownCompSpv, weftDownCompSpv_len}, {weftSearchCompSpv, weftSearchCompSpv_len},
                        {weftMedianCompSpv, weftMedianCompSpv_len}, {weftFillCompSpv, weftFillCompSpv_len}, {weftProjectCompSpv, weftProjectCompSpv_len},
                        {weftComposeCompSpv, weftComposeCompSpv_len}, {weftSceneCompSpv, weftSceneCompSpv_len}, {weftRegionCompSpv, weftRegionCompSpv_len},
                        {weftSearchCompSpv, weftSearchCompSpv_len}};
  /* (3.2.22) pass 3 a second time, for the pairs whose two frames came with their depth map: the same shader with its
     constant set (weft_search.comp, kDepthMaps), made only when there are maps to come */
  const int32_t withDepth = 1;
  const VkSpecializationMapEntry depthEntry{0, 0, sizeof withDepth};
  const VkSpecializationInfo depthConstant{1, &depthEntry, sizeof withDepth, &withDepth};
  for (int i = 0; i < kPasses; i++) {
    if (i == kSearchDepth && !guided) continue;
    std::vector<uint32_t> words((sources[i].size + 3) / 4);
    std::memcpy(words.data(), sources[i].code, sources[i].size);
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize = sources[i].size, mi.pCode = words.data();
    if (vkCreateShaderModule(device, &mi, nullptr, &modules_[i]) != VK_SUCCESS) return broken("Weft: shader module");
    VkComputePipelineCreateInfo pi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pi.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    pi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT, pi.stage.module = modules_[i], pi.stage.pName = "main";
    if (i == kSearchDepth) pi.stage.pSpecializationInfo = &depthConstant;
    pi.layout = pipelineLayout_;
    if (vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pi, nullptr, &pipelines_[i]) != VK_SUCCESS)
      return broken("Weft: compute pipeline");
  }

  const uint32_t sets = 24 + 20 * (uint32_t)count + 4 * outputs;
  const VkDescriptorPoolSize poolSizes[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets * (kSampledBindings + kMoreBindings)},
                                             {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, sets * kStoredBindings}};
  VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpi.maxSets = sets, dpi.poolSizeCount = 2, dpi.pPoolSizes = poolSizes;
  if (vkCreateDescriptorPool(device, &dpi, nullptr, &pool_) != VK_SUCCESS) return broken("Weft: descriptor pool");

  /* the images */
  all_.reserve((size_t)count * 7 + 2 * outputs + 4);
  for (int k = 0; k < 2; k++) pyramid_[k].resize((size_t)count), guide_[k].resize(guided ? (size_t)count : 0);
  rough_.resize((size_t)count), median_.resize((size_t)count), flow_.resize((size_t)count);
  for (int l = 0; l < count; l++) {
    const int sw = (int)sizes_[(size_t)l].width, sh = (int)sizes_[(size_t)l].height;
    /* (2.6.20) each frame's luminance can cross to another card: read back here, or uploaded here (weft_remote.h) */
    const VkImageUsageFlags crosses = l == 0 ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0;
    for (int k = 0; k < 2; k++) {
      if (!makeTexture(pyramid_[k][(size_t)l], VK_FORMAT_R16_SFLOAT, sw, sh, crosses, err)) return broken("");
      if (guided && !makeTexture(guide_[k][(size_t)l], VK_FORMAT_R16_SFLOAT, sw, sh, 0, err)) return broken("");
    }
    if (l < last) continue;
    if (!makeTexture(rough_[(size_t)l], VK_FORMAT_R16G16B16A16_SFLOAT, sw, sh, 0, err) ||
        !makeTexture(median_[(size_t)l], VK_FORMAT_R16G16B16A16_SFLOAT, sw, sh, 0, err) ||
        !makeTexture(flow_[(size_t)l], VK_FORMAT_R16G16B16A16_SFLOAT, sw, sh,
                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT | (l == last ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0), err))
      return broken("");
  }
  flowLast_ = flow_[(size_t)last].image;
  if (!makeTexture(regions_, VK_FORMAT_R16G16B16A16_SFLOAT, kRegions, 2 * kRegions, VK_IMAGE_USAGE_TRANSFER_SRC_BIT, err)) return broken("");
  if (whole && (!makeTexture(offsets_, VK_FORMAT_R16G16B16A16_SFLOAT, flowW_, flowH_, 0, err) ||
                !makeTexture(weights_, VK_FORMAT_R8G8B8A8_UNORM, flowW_, flowH_, 0, err) ||
                !makeTexture(scene_, VK_FORMAT_R16G16B16A16_SFLOAT, 2, 1, VK_IMAGE_USAGE_TRANSFER_SRC_BIT, err) ||
                !makeTexture(prior_, VK_FORMAT_R16G16B16A16_SFLOAT, kPriorW, kPriorH, VK_IMAGE_USAGE_TRANSFER_DST_BIT, err)))
    return broken("");
  outputs_.resize(outputs), depthOutputs_.resize(guided && depth->outputs ? outputs : 0);
  // Borrowed outputs are not part of all_: neither transition nor destroy them.
  for (uint32_t i = 0; i < outputs; ++i) {
    if (targets) {
      if (!targets[i].image || !targets[i].view) return broken("Weft: missing target");
      outputs_[i] = {targets[i].image, VK_NULL_HANDLE, targets[i].view};
    } else if (!makeTexture(outputs_[i], VK_FORMAT_R8G8B8A8_UNORM, w, h, VK_IMAGE_USAGE_TRANSFER_SRC_BIT, err)) {
      return broken("");
    }
  }
  for (Texture &o : depthOutputs_)
    if (!makeTexture(o, VK_FORMAT_R8G8B8A8_UNORM, depthW_, depthH_, VK_IMAGE_USAGE_TRANSFER_SRC_BIT, err)) return broken("");

  /* the descriptor sets: `k` is which of the two frames is the newest */
  medianSet_.assign((size_t)count, VK_NULL_HANDLE);
  bool allSets = true;
  for (int l = last; l < count; l++) allSets = (medianSet_[(size_t)l] = makeSet({rough_[(size_t)l].view}, {median_[(size_t)l].view})) && allSets;
  regionSet_.assign((size_t)count, VK_NULL_HANDLE);
  for (int l = last + 1; l < count; l++) allSets = (regionSet_[(size_t)l] = makeSet({flow_[(size_t)l].view}, {regions_.view})) && allSets;
  for (int k = 0; k < 2; k++) {
    const std::vector<Texture> &newer = pyramid_[k], &older = pyramid_[1 - k];
    /* what tells two surfaces apart: the depth maps' pyramid if there is one, the luminance if not */
    const std::vector<Texture> &guideNewer = guided ? guide_[k] : pyramid_[k], &guideOlder = guided ? guide_[1 - k] : pyramid_[1 - k];
    if (whole) {
      lumaSet_[k] = makeSet({frames[k]}, {newer[0].view});
      allSets = allSets && lumaSet_[k];
    }
    if (guided) allSets = (guideLumaSet_[k] = makeSet({depth->views[k]}, {guide_[k][0].view})) && allSets;
    downSet_[k].assign((size_t)count, VK_NULL_HANDLE), guideDownSet_[k].assign((size_t)count, VK_NULL_HANDLE);
    searchSet_[k].assign((size_t)count, VK_NULL_HANDLE), polishSet_[k].assign((size_t)count, VK_NULL_HANDLE);
    fillSet_[k].assign((size_t)count, VK_NULL_HANDLE), fillPlainSet_[k].assign((size_t)count, VK_NULL_HANDLE);
    for (int l = 1; l < count; l++) {
      allSets = (downSet_[k][(size_t)l] = makeSet({newer[(size_t)l - 1].view}, {newer[(size_t)l].view})) && allSets;
      if (guided) allSets = (guideDownSet_[k][(size_t)l] = makeSet({guide_[k][(size_t)l - 1].view}, {guide_[k][(size_t)l].view})) && allSets;
    }
    for (int l = last; l < count; l++) {
      /* the coarsest level has no level before: any image fills those bindings */
      const size_t up = l + 1 < count ? (size_t)l + 1 : (size_t)l;
      /* (3.1.4) binding 3: the game's prior; the half on another card has none, and the same flow fills the binding */
      const VkImageView prior = whole ? prior_.view : flow_[up].view;
      /* (3.2.16) binding 5, read and not written: what each part of the picture does (pass 5c, from the level before),
         which the coarsest level's own passes are told not to read (aroundKnown) */
      const VkImageView regions = regions_.view;
      /* (3.2.22) bindings 6 and 7 of passes 3 and 6: each frame's depth at the level (the luminance fills them where there
         is none: they are read only when told to) */
      const std::vector<VkImageView> depths = {guideOlder[(size_t)l].view, guideNewer[(size_t)l].view};
      searchSet_[k][(size_t)l] = makeSet({older[(size_t)l].view, newer[(size_t)l].view, flow_[up].view, prior}, {rough_[(size_t)l].view, regions}, depths);
      polishSet_[k][(size_t)l] = makeSet({older[(size_t)l].view, newer[(size_t)l].view, flow_[(size_t)l].view, prior}, {rough_[(size_t)l].view, regions}, depths);
      const VkImageView above = l + 1 < count ? flow_[up].view : rough_[(size_t)l].view;
      fillSet_[k][(size_t)l] = makeSet({median_[(size_t)l].view, guideOlder[(size_t)l].view, guideNewer[(size_t)l].view, above},
                                       {flow_[(size_t)l].view}, {guideOlder[up].view, guideNewer[up].view});
      /* (3.2.22) and pass 5 by the picture, for a pair with a frame that came without its map */
      fillPlainSet_[k][(size_t)l] = !guided ? fillSet_[k][(size_t)l]
                                            : makeSet({median_[(size_t)l].view, older[(size_t)l].view, newer[(size_t)l].view, above},
                                                      {flow_[(size_t)l].view}, {older[up].view, newer[up].view});
      allSets = allSets && searchSet_[k][(size_t)l] && polishSet_[k][(size_t)l] && fillSet_[k][(size_t)l] && fillPlainSet_[k][(size_t)l];
    }
    if (!whole) continue;
    projectSet_[k] = makeSet({flow_[(size_t)last].view, older[(size_t)last].view, newer[(size_t)last].view, scene_.view}, {offsets_.view, weights_.view},
                             {guideOlder[(size_t)last].view, guideNewer[(size_t)last].view});
    sceneSet_[k] = makeSet({flow_[(size_t)last].view, older[(size_t)last].view, newer[(size_t)last].view}, {scene_.view});
    allSets = allSets && projectSet_[k] && sceneSet_[k];
    composeSet_[k].resize(outputs), depthComposeSet_[k].resize(depthOutputs_.size());
    for (uint32_t i = 0; i < outputs; i++) {
      allSets = (composeSet_[k][i] = makeSet({frames[1 - k], frames[k], offsets_.view, weights_.view}, {outputs_[i].view})) && allSets;
      if (i < depthOutputs_.size())
        allSets = (depthComposeSet_[k][i] = makeSet({depth->views[1 - k], depth->views[k], offsets_.view, weights_.view}, {depthOutputs_[i].view})) && allSets;
    }
  }
  if (!allSets) return broken("Weft: descriptor sets");
  built_ = true;
  return true;
}

int Weft::coarseLevel() const {
  /* the level with about 34 rows: enough texels to tell a camera's turn from its HUD, 16 KB to read back */
  for (size_t l = 0; l < sizes_.size(); l++)
    if (sizes_[l].height <= 40 && l < flow_.size() && flow_[l].image) return (int)l;
  return flow_.empty() || !flow_.back().image ? -1 : (int)flow_.size() - 1;
}

bool Weft::addAhead(VkImageView frame, std::string *err) {
  if (!ready() || options_.analysisOnly || !frame || !fresh_ || ahead_.image) return fail(err, "Weft: the waiting frame's luminance is asked for right after init");
  if (!makeTexture(ahead_, VK_FORMAT_R16_SFLOAT, (int)sizes_[0].width, (int)sizes_[0].height, VK_IMAGE_USAGE_TRANSFER_SRC_BIT, err)) return false;
  aheadSet_ = makeSet({frame}, {ahead_.view});
  return aheadSet_ ? true : fail(err, "Weft: descriptor sets");
}

void Weft::destroy() {
  if (device_ != VK_NULL_HANDLE) {
    for (Texture &t : all_) {
      if (t.view) vkDestroyImageView(device_, t.view, nullptr);
      if (t.image) vkDestroyImage(device_, t.image, nullptr);
      if (t.memory) vkFreeMemory(device_, t.memory, nullptr);
    }
    for (int i = 0; i < kPasses; i++) {
      if (pipelines_[i]) vkDestroyPipeline(device_, pipelines_[i], nullptr);
      if (modules_[i]) vkDestroyShaderModule(device_, modules_[i], nullptr);
    }
    if (pool_) vkDestroyDescriptorPool(device_, pool_, nullptr);
    if (pipelineLayout_) vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
    if (layout_) vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
    if (sampler_) vkDestroySampler(device_, sampler_, nullptr);
  }
  all_.clear(), sizes_.clear(), rough_.clear(), median_.clear(), flow_.clear(), outputs_.clear(), depthOutputs_.clear(), medianSet_.clear();
  for (int k = 0; k < 2; k++) {
    pyramid_[k].clear(), guide_[k].clear(), downSet_[k].clear(), guideDownSet_[k].clear(), searchSet_[k].clear(), polishSet_[k].clear();
    fillSet_[k].clear(), fillPlainSet_[k].clear(), composeSet_[k].clear(), depthComposeSet_[k].clear();
    guideHas_[k] = guideCurrent_[k] = false;
  }
  depthOn_ = currentDepth_ = true;
  for (int i = 0; i < kPasses; i++) pipelines_[i] = VK_NULL_HANDLE, modules_[i] = VK_NULL_HANDLE;
  offsets_ = weights_ = ahead_ = scene_ = prior_ = regions_ = Texture{};
  priorOn_ = false;
  sceneSet_[0] = sceneSet_[1] = VK_NULL_HANDLE;
  regionSet_.clear();
  aheadSet_ = VK_NULL_HANDLE, built_ = false, deep_[0] = deep_[1] = false, sceneStale_ = true;
  flowLast_ = VK_NULL_HANDLE;
  pool_ = VK_NULL_HANDLE, pipelineLayout_ = VK_NULL_HANDLE, layout_ = VK_NULL_HANDLE, sampler_ = VK_NULL_HANDLE;
  device_ = VK_NULL_HANDLE, phys_ = VK_NULL_HANDLE;
  w_ = h_ = flowW_ = flowH_ = depthW_ = depthH_ = 0;
}

void Weft::run(VkCommandBuffer cb, Pass pass, VkDescriptorSet set, const Push &push) {
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines_[pass]);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout_, 0, 1, &set, 0, nullptr);
  vkCmdPushConstants(cb, pipelineLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof push, &push);
  vkCmdDispatch(cb, ((uint32_t)push.size[0] + 7) / 8, ((uint32_t)push.size[1] + 7) / 8, 1);
  /* what this pass wrote, readable by the next one (and, the generated frame, by the caller's copy) */
  VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &mb, 0,
                       nullptr, 0, nullptr);
}

void Weft::recordFirst(VkCommandBuffer cb) {
  if (!ready() || !fresh_) return;
  fresh_ = false;
  std::vector<VkImageMemoryBarrier> first;
  for (const Texture &t : all_) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = t.image;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    first.push_back(b);
  }
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                       (uint32_t)first.size(), first.data());
}

/* one level of a frame's pyramid from the level before it (and its depth guide's, if there is one) */
void Weft::recordDown(VkCommandBuffer cb, int k, int l) {
  Push p{};
  p.size[0] = (int32_t)sizes_[(size_t)l].width, p.size[1] = (int32_t)sizes_[(size_t)l].height;
  p.other[0] = (int32_t)sizes_[(size_t)l - 1].width, p.other[1] = (int32_t)sizes_[(size_t)l - 1].height;
  run(cb, kDown, downSet_[k][(size_t)l], p);
  if (guideHas_[k]) run(cb, kDown, guideDownSet_[k][(size_t)l], p);
}

void Weft::recordLuma(VkCommandBuffer cb, int newest) {
  if (!ready() || options_.analysisOnly) return;
  const int k = newest & 1;
  recordFirst(cb);
  const int count = (int)sizes_.size();
  const int last = std::max(0, std::min(options_.flowLevel, count - 1));
  Push p{};
  p.size[0] = (int32_t)sizes_[0].width, p.size[1] = (int32_t)sizes_[0].height;
  p.other[0] = w_, p.other[1] = h_, p.f[0] = options_.bgr ? 1.0f : 0.0f;
  run(cb, kLuma, lumaSet_[k], p);
  guideHas_[k] = !guide_[0].empty() && depthOn_;
  guidePid_[k] = depthPid_;
  guideCurrent_[k] = currentDepth_;
  if (guideHas_[k]) {
    p.other[0] = depthW_, p.other[1] = depthH_, p.f[0] = 2.0f;
    run(cb, kLuma, guideLumaSet_[k], p);
  }
  /* down to the level the flow stops at: recordGenerate reads both frames there */
  for (int l = 1; l <= last; l++) recordDown(cb, k, l);
  deep_[k] = false;
  sceneStale_ = true;
}

void Weft::recordAheadLuma(VkCommandBuffer cb) {
  if (!ready() || !aheadSet_) return;
  recordFirst(cb);
  Push p{};
  p.size[0] = (int32_t)sizes_[0].width, p.size[1] = (int32_t)sizes_[0].height;
  p.other[0] = w_, p.other[1] = h_, p.f[0] = options_.bgr ? 1.0f : 0.0f;
  run(cb, kLuma, aheadSet_, p);
}

void Weft::recordFlow(VkCommandBuffer cb, int newest, bool gameEdges) {
  if (!ready()) return;
  sceneStale_ = true;
  const int k = newest & 1;
  recordFirst(cb);
  const int count = (int)sizes_.size();
  const int last = std::max(0, std::min(options_.flowLevel, count - 1));
  const bool guided = depthInUse();   /* (3.2.22) both frames of this pair came with their depth map */
  auto sized = [&](int l) {
    Push p{};
    p.size[0] = (int32_t)sizes_[(size_t)l].width, p.size[1] = (int32_t)sizes_[(size_t)l].height;
    return p;
  };
  /* the rest of the newest frame's pyramid: recordLuma left it at the level the flow stops at; on the card without the
     frames, where the luminance came by upload, all of it. And the older frame's, if no flow was measured here when it
     was the newest (the other card's came, or none was asked for): it was left at its luminance */
  for (int side = 0; side < 2; side++) {
    const int which = side == 0 ? k : 1 - k;
    if (side == 1 && deep_[which]) continue;
    for (int l = options_.analysisOnly ? 1 : last + 1; l < count; l++) recordDown(cb, which, l);
    deep_[which] = true;
  }
  const float smoothness = 0.004f;
  // A reduced flow field can lose the spacing between repeated bars.
  // Use the regional motion as an extra candidate, never as a forced match.
  const bool regionalSearch = gameEdges && !guided && !priorOn_ && flowW_ < w_ && flowH_ < h_;
  /* (3.2.16) what the picture around a texel does is known once the coarsest level is done (pass 5c) */
  auto aroundKnown = [&](Push &p, int l) {
    p.g[1] = l < count - 1 ? (regionalSearch ? 2.0f : 1.0f) : 0.0f;
    p.g[2] = kDepthCost, p.g[3] = kDepthApartHigh;   /* (3.2.22) read by kSearchDepth alone */
  };
  /* the median and then the filling of one level: the level's flow, for the next level, the polish or the generated frames */
  auto settle = [&](int l) {
    run(cb, kMedian, medianSet_[(size_t)l], sized(l));
    Push p = sized(l);
    if (l + 1 < count) p.other[0] = (int32_t)sizes_[(size_t)l + 1].width, p.other[1] = (int32_t)sizes_[(size_t)l + 1].height;
    /* a depth map says «another surface» with a step; luminance, with less to go by, needs a sharper ear. Without the
       filling the same pass only copies: nothing is unanswered below a threshold nothing reaches */
    p.f[0] = options_.fill ? (guided ? 40.0f : 14.0f) : -1.0f, p.f[1] = guided ? 1.0f : 0.0f;
    p.f[2] = guided && priorOn_ ? kDepthApartHigh : 0.0f;   /* (3.2.22) what pass 3 found hidden with the game's vector is left as it is */
    run(cb, kFill, (guided ? fillSet_ : fillPlainSet_)[k][(size_t)l], p);
  };
  for (int l = count - 1; l >= last; l--) {
    Push p = sized(l);
    const bool coarsest = l == count - 1;
    if (!coarsest) p.other[0] = (int32_t)sizes_[(size_t)l + 1].width, p.other[1] = (int32_t)sizes_[(size_t)l + 1].height;
    /* the coarsest level looks four texels around with nothing to start from; the others, one around what the level
       before found */
    p.f[0] = 1.0f, p.f[1] = coarsest ? 4.0f : 1.0f, p.f[2] = coarsest ? 0.0f : options_.wideSeeds ? 3.0f : 1.0f, p.f[3] = smoothness;
    // At the coarsest level there is no seed yet. Penalizing displacement
    // as strongly as at the finer levels favours a stationary foreground.
    if (regionalSearch && coarsest) p.f[3] = 0.00055f;
    p.g[0] = priorOn_ ? 1.0f : 0.0f;
    aroundKnown(p, l);
    run(cb, guided ? kSearchDepth : kSearch, searchSet_[k][(size_t)l], p);
    settle(l);
    if (l > last) {   /* (3.2.16) pass 5c: what each part of the picture does, for the level after this one */
      Push r{};
      r.size[0] = r.size[1] = 8 * kRegions, r.other[0] = p.size[0], r.other[1] = p.size[1];   /* one group of 64 per window */
      r.f[0] = regionalSearch ? 0.34f : kRegionAgree;
      run(cb, kRegion, regionSet_[(size_t)l], r);
    }
    const int rounds = l == last ? options_.polish : 0;
    for (int r = 0; r < rounds; r++) {
      Push q = sized(l);
      q.f[0] = 0.5f / (float)(1 << r), q.f[1] = 1.0f, q.f[2] = 2.0f, q.f[3] = smoothness;   /* half a texel, then a quarter... */
      aroundKnown(q, l);
      run(cb, guided ? kSearchDepth : kSearch, polishSet_[k][(size_t)l], q);
      settle(l);
    }
  }
}

void Weft::recordGenerate(VkCommandBuffer cb, int newest, float t, uint32_t index, bool gameEdges) {
  if (!ready() || index >= outputs_.size() || fresh_) return;
  const int k = newest & 1;
  /* (3.0.22) one scene or two: once for each pair of real frames, before its first generated frame (by then the flow is
     in place, the other card's too). One group over a coarse grid of the flow: about 14 microseconds on the RTX 5080 at 3840x2160 */
  const bool estimatePan = depthInUse() && guideCurrent_[0] && guideCurrent_[1] && !priorOn_;
  if (sceneStale_) {
    Push s{};
    s.size[0] = s.size[1] = 1, s.other[0] = flowW_, s.other[1] = flowH_;
    s.f[0] = kSceneAgreeLow, s.f[1] = kSceneAgreeHigh, s.f[2] = kSceneRestLow, s.f[3] = kSceneRestHigh;
    // The second texel holds the pan only for a pair of depth maps without motion vectors.
    s.g[0] = estimatePan ? 1.0f : 0.0f;
    run(cb, kScene, sceneSet_[k], s);
    sceneStale_ = false;
  }
  Push p{};
  p.size[0] = flowW_, p.size[1] = flowH_, p.f[0] = std::max(0.0f, std::min(1.0f, t)), p.f[2] = edgeSources_ ? 0.0f : 1.0f;
  /* (3.2.22) the nearer source wins: by the two frames' depth at the flow's level, which recordLuma leaves made whoever measured the flow */
  p.f[3] = depthInUse() ? 1.0f : 0.0f, p.g[0] = kDepthApartLow, p.g[1] = kDepthApartHigh;
  p.g[2] = estimatePan ? 1.0f : 0.0f;
  // Only repair optical flow when the game provides neither depth nor motion.
  p.f[1] = gameEdges && !depthInUse() && !priorOn_ ? 1.0f : 0.0f;
  p.g[3] = p.f[1] > 0.5f && flowW_ < w_ && flowH_ < h_ ? 1.0f : 0.0f;
  run(cb, kProject, projectSet_[k], p);
  Push c{};
  c.size[0] = w_, c.size[1] = h_, c.f[0] = p.f[0], c.f[1] = gameEdges ? 1.0f : 0.0f;
  c.f[2] = p.g[3];
  run(cb, kCompose, composeSet_[k][index], c);
  if (index < depthOutputs_.size()) {   /* its depth map, through the same offsets */
    c.size[0] = depthW_, c.size[1] = depthH_, c.f[1] = c.f[2] = 0.0f;
    run(cb, kCompose, depthComposeSet_[k][index], c);
  }
}
