/* scene_pass.cpp — see scene_pass.h */
#include "scene_pass.h"

#include "card_frag_sp.h"
#include "card_vert_sp.h"
#include "mesh_frag_sp.h"
#include "mesh_vert_sp.h"
#include "weave_vert_sp.h"

#include <cstddef>
#include <cstring>

bool ScenePass::init(VkDev &dev, VkFormat colour, VkFormat depth, int uses, std::string *err) {
  dev_ = &dev, colour_ = colour, depth_ = depth;
  auto fail = [&](const char *what) {
    if (err) *err = std::string("the screen saver's pass: ") + what;
    destroy();
    return false;
  };
  VkDescriptorSetLayoutBinding b[3]{};
  for (uint32_t i = 0; i < 3; i++) {
    b[i].binding = i, b[i].descriptorCount = 1, b[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | (i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : 0);   /* the solids place themselves with the block */
    b[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  }
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount = 3, li.pBindings = b;
  if (vkCreateDescriptorSetLayout(dev.device(), &li, nullptr, &setLay_) != VK_SUCCESS) return fail("its set");
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount = 1, pl.pSetLayouts = &setLay_;
  if (vkCreatePipelineLayout(dev.device(), &pl, nullptr, &lay_) != VK_SUCCESS) return fail("its layout");
  const VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 96};
  pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pc;
  if (vkCreatePipelineLayout(dev.device(), &pl, nullptr, &meshLay_) != VK_SUCCESS) return fail("its layout");
  const VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2 * (uint32_t)uses}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * (uint32_t)uses}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pi.maxSets = 2 * (uint32_t)uses, pi.poolSizeCount = 2, pi.pPoolSizes = ps;
  if (vkCreateDescriptorPool(dev.device(), &pi, nullptr, &pool_) != VK_SUCCESS) return fail("its pool");
  uses_.resize((size_t)uses);
  for (Use &u : uses_) {
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = pool_, ai.descriptorSetCount = 1, ai.pSetLayouts = &setLay_;
    std::string e;
    if (vkAllocateDescriptorSets(dev.device(), &ai, &u.set) != VK_SUCCESS || vkAllocateDescriptorSets(dev.device(), &ai, &u.mesh) != VK_SUCCESS ||
        !dev.createBuffer(sizeof(SceneBlock), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, u.buf, u.mem, &e))
      return fail("its buffers");
  }
  return true;
}

void ScenePass::destroy() {
  if (!dev_) return;
  const VkDevice d = dev_->device();
  dropCards();
  dropSolids();
  if (meshLay_) vkDestroyPipelineLayout(d, meshLay_, nullptr);
  meshLay_ = VK_NULL_HANDLE;
  if (pipe_) vkDestroyPipeline(d, pipe_, nullptr);
  for (Use &u : uses_) {
    if (u.buf) vkDestroyBuffer(d, u.buf, nullptr);
    if (u.mem) vkFreeMemory(d, u.mem, nullptr);
  }
  if (pool_) vkDestroyDescriptorPool(d, pool_, nullptr);
  if (lay_) vkDestroyPipelineLayout(d, lay_, nullptr);
  if (setLay_) vkDestroyDescriptorSetLayout(d, setLay_, nullptr);
  uses_.clear();
  pipe_ = VK_NULL_HANDLE, pool_ = VK_NULL_HANDLE, lay_ = VK_NULL_HANDLE, setLay_ = VK_NULL_HANDLE, dev_ = nullptr;
}

bool ScenePass::setShader(const uint32_t *words, size_t n, std::string *err, const meshes::File *solids, bool smooth) {
  if (!dev_) return false;
  const VkDevice d = dev_->device();
  if (pipe_) vkDestroyPipeline(d, pipe_, nullptr);
  pipe_ = VK_NULL_HANDLE;
  dropSolids();
  if (!words || n < 5) return false;
  if (solids && smooth) {
    VkPhysicalDeviceProperties pp{};
    vkGetPhysicalDeviceProperties(dev_->phys(), &pp);
    if (pp.limits.framebufferColorSampleCounts & pp.limits.framebufferDepthSampleCounts & VK_SAMPLE_COUNT_4_BIT) samples_ = VK_SAMPLE_COUNT_4_BIT;
  }
  auto module = [&](const uint32_t *w, size_t bytes) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes, ci.pCode = w;
    VkShaderModule m = VK_NULL_HANDLE;
    vkCreateShaderModule(d, &ci, nullptr, &m);
    return m;
  };
  auto embedded = [&](const unsigned char *bytes, size_t len) {
    std::vector<uint32_t> w((len + 3) / 4);
    std::memcpy(w.data(), bytes, len);
    return module(w.data(), len);
  };
  auto make = [&](VkShaderModule vs, VkShaderModule fs, bool mesh, VkPipeline &out, bool card = false) {
    if (!vs || !fs) return VK_ERROR_INITIALIZATION_FAILED;
    VkPipelineShaderStageCreateInfo st[2]{};
    for (int i = 0; i < 2; i++) {
      st[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
      st[i].stage = i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
      st[i].module = i == 0 ? vs : fs, st[i].pName = "main";
    }
    const VkFormat fmts[2] = {colour_, depth_};
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = depth_ == VK_FORMAT_UNDEFINED ? 1 : 2, ri.pColorAttachmentFormats = fmts;
    if (solids) ri.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    const VkVertexInputBindingDescription vb{0, 24, VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription va[2] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12}};
    if (mesh && !card) vin.vertexBindingDescriptionCount = 1, vin.pVertexBindingDescriptions = &vb, vin.vertexAttributeDescriptionCount = 2, vin.pVertexAttributeDescriptions = va;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = samples_;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    if (mesh) ds.depthTestEnable = ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState cba[2]{};
    cba[0].colorWriteMask = cba[1].colorWriteMask = 0xF;   /* it is alone on its image: it comes out already premultiplied */
    if (mesh) {   /* over what there is, those that are far through them */
      cba[0].blendEnable = VK_TRUE;
      cba[0].srcColorBlendFactor = cba[0].srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
      cba[0].dstColorBlendFactor = cba[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    }
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = ri.colorAttachmentCount, cb.pAttachments = cba;
    const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &ri, gp.stageCount = 2, gp.pStages = st, gp.pVertexInputState = &vin, gp.pInputAssemblyState = &ia, gp.pViewportState = &vp;
    gp.pRasterizationState = &rs, gp.pMultisampleState = &ms, gp.pDepthStencilState = &ds, gp.pColorBlendState = &cb, gp.pDynamicState = &dy, gp.layout = mesh ? meshLay_ : lay_;
    return vkCreateGraphicsPipelines(d, VK_NULL_HANDLE, 1, &gp, nullptr, &out);
  };
  const VkShaderModule vs = embedded(weaveVertSpv, weaveVertSpv_len), fs = module(words, n * 4);
  VkResult r = make(vs, fs, false, pipe_);
  if (vs) vkDestroyShaderModule(d, vs, nullptr);
  if (fs) vkDestroyShaderModule(d, fs, nullptr);
  if (r != VK_SUCCESS) {
    pipe_ = VK_NULL_HANDLE;
    if (err) *err = std::string("the screen saver's drawing: ") + vkResultName(r);
    return false;
  }
  if (!solids) return true;
  const VkShaderModule mv = embedded(meshVertSpv, meshVertSpv_len), mf = embedded(meshFragSpv, meshFragSpv_len);
  r = make(mv, mf, true, meshPipe_);
  if (mv) vkDestroyShaderModule(d, mv, nullptr);
  if (mf) vkDestroyShaderModule(d, mf, nullptr);
  const VkShaderModule cv = embedded(cardVertSpv, cardVertSpv_len), cf = embedded(cardFragSpv, cardFragSpv_len);
  if (r == VK_SUCCESS) r = make(cv, cf, true, cardPipe_, true);
  if (cv) vkDestroyShaderModule(d, cv, nullptr);
  if (cf) vkDestroyShaderModule(d, cf, nullptr);
  std::string e;
  bool ok = r == VK_SUCCESS && dev_->createBuffer(solids->verts.size() * 4, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, verts_, vertsMem_, &e);
  void *p = nullptr;
  ok = ok && vkMapMemory(d, vertsMem_, 0, VK_WHOLE_SIZE, 0, &p) == VK_SUCCESS;
  if (ok) std::memcpy(p, solids->verts.data(), solids->verts.size() * 4), vkUnmapMemory(d, vertsMem_);
  static const meshes::Picture kWhite{1, 1, {255, 255, 255, 255}};
  for (size_t k = 0; ok && k < 2; k++) {
    const meshes::Picture &pic = k < solids->pictures.size() ? solids->pictures[k] : kWhite;
    VkBuffer b = VK_NULL_HANDLE;
    VkDeviceMemory m = VK_NULL_HANDLE;
    ok = dev_->createImage(pic.w, pic.h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, pictures_[k], &e) &&
         dev_->uploadBytes(pic.rgba.data(), pic.rgba.size(), b, m, &e);
    VkCommandBuffer cb = ok ? dev_->beginOneTime(&e) : VK_NULL_HANDLE;
    if (cb) {
      VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
      ib.image = pictures_[k].img, ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}, ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, ib.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
      VkBufferImageCopy c{};
      c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)pic.w, (uint32_t)pic.h, 1};
      vkCmdCopyBufferToImage(cb, b, pictures_[k].img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
      ib.oldLayout = ib.newLayout, ib.newLayout = VK_IMAGE_LAYOUT_GENERAL, ib.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, ib.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
      ok = dev_->endOneTime(cb, &e);
    } else {
      ok = false;
    }
    if (b) vkDestroyBuffer(d, b, nullptr);
    if (m) vkFreeMemory(d, m, nullptr);
  }
  if (!ok) {
    if (err) *err = "the screen saver's solids: " + e;
    dropSolids();
    vkDestroyPipeline(d, pipe_, nullptr);
    pipe_ = VK_NULL_HANDLE;
  }
  return ok;
}

void ScenePass::dropTarget(Target &t) {
  if (t.view) vkDestroyImageView(dev_->device(), t.view, nullptr);
  if (t.img) vkDestroyImage(dev_->device(), t.img, nullptr);
  if (t.mem) vkFreeMemory(dev_->device(), t.mem, nullptr);
  t = Target{};
}
void ScenePass::dropCards() {
  if (!dev_) return;
  if (cardPool_) vkDestroyDescriptorPool(dev_->device(), cardPool_, nullptr);
  cardPool_ = VK_NULL_HANDLE;
  for (VkImg &p : cardPics_) dev_->destroyImg(p);
  cardPics_.clear(), cardSets_.clear();
}
bool ScenePass::setCards(const std::vector<Picture> &pictures, int uses, std::string *err) {
  vkDeviceWaitIdle(dev_->device());
  dropCards();
  if (pictures.empty() || !cardPipe_) return true;
  const VkDevice d = dev_->device();
  const uint32_t n = (uint32_t)(pictures.size() * (size_t)uses);
  const VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, n}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * n}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pi.maxSets = n, pi.poolSizeCount = 2, pi.pPoolSizes = ps;
  std::string e;
  bool ok = vkCreateDescriptorPool(d, &pi, nullptr, &cardPool_) == VK_SUCCESS;
  for (const Picture &p : pictures) {
    if (!ok) break;
    VkImg img;
    VkBuffer b = VK_NULL_HANDLE;
    VkDeviceMemory m = VK_NULL_HANDLE;
    ok = dev_->createImage(p.w, p.h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, img, &e) && dev_->uploadBytes(p.rgba, (VkDeviceSize)p.w * p.h * 4, b, m, &e);
    VkCommandBuffer cb = ok ? dev_->beginOneTime(&e) : VK_NULL_HANDLE;
    if (cb) {
      VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
      ib.image = img.img, ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}, ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, ib.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
      VkBufferImageCopy c{};
      c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)p.w, (uint32_t)p.h, 1};
      vkCmdCopyBufferToImage(cb, b, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
      ib.oldLayout = ib.newLayout, ib.newLayout = VK_IMAGE_LAYOUT_GENERAL, ib.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, ib.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
      ok = dev_->endOneTime(cb, &e);
    } else {
      ok = false;
    }
    if (b) vkDestroyBuffer(d, b, nullptr);
    if (m) vkFreeMemory(d, m, nullptr);
    cardPics_.push_back(img);
  }
  cardSets_.assign((size_t)uses, std::vector<VkDescriptorSet>(pictures.size(), VK_NULL_HANDLE));
  for (int u = 0; ok && u < uses && (size_t)u < uses_.size(); u++)
    for (size_t k = 0; ok && k < pictures.size(); k++) {
      VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
      ai.descriptorPool = cardPool_, ai.descriptorSetCount = 1, ai.pSetLayouts = &setLay_;
      ok = vkAllocateDescriptorSets(d, &ai, &cardSets_[(size_t)u][k]) == VK_SUCCESS;
      if (!ok) break;
      const VkDescriptorBufferInfo bi{uses_[(size_t)u].buf, 0, sizeof(SceneBlock)};
      const VkDescriptorImageInfo ii{dev_->sampler(), cardPics_[k].view, VK_IMAGE_LAYOUT_GENERAL};
      VkWriteDescriptorSet w[3]{};
      for (uint32_t i = 0; i < 3; i++) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, w[i].dstSet = cardSets_[(size_t)u][k], w[i].dstBinding = i, w[i].descriptorCount = 1;
        w[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        if (i == 0) w[i].pBufferInfo = &bi;
        else w[i].pImageInfo = &ii;
      }
      vkUpdateDescriptorSets(d, 3, w, 0, nullptr);
    }
  if (!ok) {
    if (err) *err = "the windows' pictures: " + e;
    dropCards();
  }
  return ok;
}
void ScenePass::dropSolids() {
  const VkDevice d = dev_->device();
  if (cardPipe_) vkDestroyPipeline(d, cardPipe_, nullptr);
  cardPipe_ = VK_NULL_HANDLE;
  dropCards();
  if (meshPipe_) vkDestroyPipeline(d, meshPipe_, nullptr);
  if (verts_) vkDestroyBuffer(d, verts_, nullptr);
  if (vertsMem_) vkFreeMemory(d, vertsMem_, nullptr);
  for (VkImg &p : pictures_) {
    if (p.valid()) dev_->destroyImg(p);
    p = VkImg{};
  }
  dropTarget(z_), dropTarget(many_);
  zw_ = zh_ = 0;
  meshPipe_ = VK_NULL_HANDLE, verts_ = VK_NULL_HANDLE, vertsMem_ = VK_NULL_HANDLE, samples_ = VK_SAMPLE_COUNT_1_BIT;
}
bool ScenePass::makeTarget(Target &t, VkFormat f, VkImageUsageFlags usage, VkImageAspectFlags aspect, int w, int h) {
  const VkDevice d = dev_->device();
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D, ci.format = f, ci.extent = {(uint32_t)w, (uint32_t)h, 1}, ci.mipLevels = ci.arrayLayers = 1, ci.samples = samples_;
  ci.tiling = VK_IMAGE_TILING_OPTIMAL, ci.usage = usage, ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (vkCreateImage(d, &ci, nullptr, &t.img) != VK_SUCCESS) return false;
  VkMemoryRequirements rq{};
  vkGetImageMemoryRequirements(d, t.img, &rq);
  VkPhysicalDeviceMemoryProperties mp{};
  vkGetPhysicalDeviceMemoryProperties(dev_->phys(), &mp);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = rq.size, ai.memoryTypeIndex = 0xFFFFFFFFu;
  for (uint32_t k = 0; k < mp.memoryTypeCount && ai.memoryTypeIndex == 0xFFFFFFFFu; k++)
    if ((rq.memoryTypeBits & (1u << k)) && (mp.memoryTypes[k].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) ai.memoryTypeIndex = k;
  if (ai.memoryTypeIndex == 0xFFFFFFFFu || vkAllocateMemory(d, &ai, nullptr, &t.mem) != VK_SUCCESS || vkBindImageMemory(d, t.img, t.mem, 0) != VK_SUCCESS) return false;
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = t.img, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = f, vi.subresourceRange = {aspect, 0, 1, 0, 1};
  return vkCreateImageView(d, &vi, nullptr, &t.view) == VK_SUCCESS;
}
bool ScenePass::ensureDepth(int w, int h, std::string *err) {
  if (!solid() || (z_.img && zw_ == w && zh_ == h)) return true;
  vkDeviceWaitIdle(dev_->device());
  dropTarget(z_), dropTarget(many_);
  bool ok = makeTarget(z_, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, w, h);
  if (ok && samples_ != VK_SAMPLE_COUNT_1_BIT) ok = makeTarget(many_, colour_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, w, h);
  zw_ = w, zh_ = h;
  if (!ok) {
    dropTarget(z_), dropTarget(many_);
    zw_ = zh_ = 0;
    if (err) *err = "no memory for the screen saver's solids";
  }
  return ok;
}
void ScenePass::beforeSolids(VkCommandBuffer cb, VkRenderingAttachmentInfo &first, VkRenderingAttachmentInfo &z) {
  /* what was in them does not matter: each frame starts them again, once the previous one has finished with them */
  VkImageMemoryBarrier b[2]{};
  for (int k = 0; k < 2; k++) {
    b[k].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b[k].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b[k].newLayout = VK_IMAGE_LAYOUT_GENERAL, b[k].srcQueueFamilyIndex = b[k].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b[k].srcAccessMask = b[k].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b[k].image = k == 0 ? z_.img : many_.img;
    b[k].subresourceRange = {(VkImageAspectFlags)(k == 0 ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, 1, 0, 1};
  }
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, many_.img ? 2 : 1, b);
  z = VkRenderingAttachmentInfo{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  z.imageView = z_.view, z.imageLayout = VK_IMAGE_LAYOUT_GENERAL, z.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, z.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  z.clearValue.depthStencil = {1.0f, 0};
  if (!many_.img) return;
  first.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT, first.resolveImageView = first.imageView, first.resolveImageLayout = first.imageLayout;
  first.imageView = many_.view, first.imageLayout = VK_IMAGE_LAYOUT_GENERAL, first.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, first.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
}

void ScenePass::set(int use, const SceneBlock &b, VkImageView back, VkImageView video) {
  if (use < 0 || (size_t)use >= uses_.size()) return;
  Use &u = uses_[(size_t)use];
  void *p = nullptr;
  if (vkMapMemory(dev_->device(), u.mem, 0, sizeof b, 0, &p) == VK_SUCCESS) {
    std::memcpy(p, &b, sizeof b);
    vkUnmapMemory(dev_->device(), u.mem);
  }
  const VkDescriptorBufferInfo bi{u.buf, 0, sizeof b};
  const VkDescriptorImageInfo ii[2] = {{dev_->sampler(), back, VK_IMAGE_LAYOUT_GENERAL}, {dev_->sampler(), video, VK_IMAGE_LAYOUT_GENERAL}};
  VkWriteDescriptorSet w[3]{};
  for (uint32_t i = 0; i < 3; i++) {
    w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, w[i].dstSet = u.set, w[i].dstBinding = i, w[i].descriptorCount = 1;
    w[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    if (i == 0) w[i].pBufferInfo = &bi;
    else w[i].pImageInfo = &ii[i - 1];
  }
  vkUpdateDescriptorSets(dev_->device(), 3, w, 0, nullptr);
  if (!solid()) return;
  const VkDescriptorImageInfo pi[2] = {{dev_->sampler(), pictures_[0].view, VK_IMAGE_LAYOUT_GENERAL}, {dev_->sampler(), pictures_[1].view, VK_IMAGE_LAYOUT_GENERAL}};
  for (uint32_t i = 0; i < 3; i++) {
    w[i].dstSet = u.mesh;
    if (i > 0) w[i].pImageInfo = &pi[i - 1];
  }
  vkUpdateDescriptorSets(dev_->device(), 3, w, 0, nullptr);
}

void ScenePass::draw(VkCommandBuffer cb, int use, const std::vector<meshes::Draw> *solids, const std::vector<Card> *cards) {
  if (!pipe_ || use < 0 || (size_t)use >= uses_.size()) return;
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, lay_, 0, 1, &uses_[(size_t)use].set, 0, nullptr);
  vkCmdDraw(cb, 3, 1, 0, 0);
  if (!solid()) return;
  if (cards && cardPipe_ && (size_t)use < cardSets_.size()) {   /* the windows, from the bottom to the top */
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, cardPipe_);
    for (const Card &c : *cards) {
      if (c.picture < 0 || (size_t)c.picture >= cardPics_.size()) continue;
      const float push[12] = {c.rect[0], c.rect[1], c.rect[2], c.rect[3], 0, 0, c.far, c.amount, (float)cardPics_[(size_t)c.picture].w, (float)cardPics_[(size_t)c.picture].h, 0, 0};
      vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLay_, 0, 1, &cardSets_[(size_t)use][(size_t)c.picture], 0, nullptr);
      vkCmdPushConstants(cb, meshLay_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, push);
      vkCmdDraw(cb, 6, 1, 0, 0);
    }
  }
  if (!solids) return;
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPipe_);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLay_, 0, 1, &uses_[(size_t)use].mesh, 0, nullptr);
  const VkDeviceSize none = 0;
  vkCmdBindVertexBuffers(cb, 0, 1, &verts_, &none);
  static_assert(offsetof(meshes::Draw, first) == 96, "what the card takes of a part");
  for (const meshes::Draw &s : *solids) {
    vkCmdPushConstants(cb, meshLay_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 96, &s);
    vkCmdDraw(cb, s.n, 1, s.first, 0);
  }
}
