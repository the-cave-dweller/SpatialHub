/* scene_pass.cpp — see scene_pass.h */
#include "scene_pass.h"

#include "weave_vert_sp.h"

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
    b[i].binding = i, b[i].descriptorCount = 1, b[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    b[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  }
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount = 3, li.pBindings = b;
  if (vkCreateDescriptorSetLayout(dev.device(), &li, nullptr, &setLay_) != VK_SUCCESS) return fail("its set");
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount = 1, pl.pSetLayouts = &setLay_;
  if (vkCreatePipelineLayout(dev.device(), &pl, nullptr, &lay_) != VK_SUCCESS) return fail("its layout");
  const VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, (uint32_t)uses}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * (uint32_t)uses}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pi.maxSets = (uint32_t)uses, pi.poolSizeCount = 2, pi.pPoolSizes = ps;
  if (vkCreateDescriptorPool(dev.device(), &pi, nullptr, &pool_) != VK_SUCCESS) return fail("its pool");
  uses_.resize((size_t)uses);
  for (Use &u : uses_) {
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = pool_, ai.descriptorSetCount = 1, ai.pSetLayouts = &setLay_;
    std::string e;
    if (vkAllocateDescriptorSets(dev.device(), &ai, &u.set) != VK_SUCCESS ||
        !dev.createBuffer(sizeof(SceneBlock), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, u.buf, u.mem, &e))
      return fail("its buffers");
  }
  return true;
}

void ScenePass::destroy() {
  if (!dev_) return;
  const VkDevice d = dev_->device();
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

bool ScenePass::setShader(const uint32_t *words, size_t n, std::string *err) {
  if (!dev_) return false;
  const VkDevice d = dev_->device();
  if (pipe_) vkDestroyPipeline(d, pipe_, nullptr);
  pipe_ = VK_NULL_HANDLE;
  if (!words || n < 5) return false;
  auto module = [&](const uint32_t *w, size_t bytes) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes, ci.pCode = w;
    VkShaderModule m = VK_NULL_HANDLE;
    vkCreateShaderModule(d, &ci, nullptr, &m);
    return m;
  };
  std::vector<uint32_t> vert((weaveVertSpv_len + 3) / 4);
  std::memcpy(vert.data(), weaveVertSpv, weaveVertSpv_len);
  const VkShaderModule vs = module(vert.data(), weaveVertSpv_len), fs = module(words, n * 4);
  VkResult r = VK_ERROR_INITIALIZATION_FAILED;
  if (vs && fs) {
    VkPipelineShaderStageCreateInfo st[2]{};
    for (int i = 0; i < 2; i++) {
      st[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
      st[i].stage = i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
      st[i].module = i == 0 ? vs : fs, st[i].pName = "main";
    }
    const VkFormat fmts[2] = {colour_, depth_};
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = depth_ == VK_FORMAT_UNDEFINED ? 1 : 2, ri.pColorAttachmentFormats = fmts;
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState cba[2]{};
    cba[0].colorWriteMask = cba[1].colorWriteMask = 0xF;   /* it is alone on its image: it comes out already premultiplied */
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = ri.colorAttachmentCount, cb.pAttachments = cba;
    const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &ri, gp.stageCount = 2, gp.pStages = st, gp.pVertexInputState = &vin, gp.pInputAssemblyState = &ia, gp.pViewportState = &vp;
    gp.pRasterizationState = &rs, gp.pMultisampleState = &ms, gp.pDepthStencilState = &ds, gp.pColorBlendState = &cb, gp.pDynamicState = &dy, gp.layout = lay_;
    r = vkCreateGraphicsPipelines(d, VK_NULL_HANDLE, 1, &gp, nullptr, &pipe_);
  }
  if (vs) vkDestroyShaderModule(d, vs, nullptr);
  if (fs) vkDestroyShaderModule(d, fs, nullptr);
  if (r != VK_SUCCESS) {
    pipe_ = VK_NULL_HANDLE;
    if (err) *err = std::string("the screen saver's drawing: ") + vkResultName(r);
    return false;
  }
  return true;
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
}

void ScenePass::draw(VkCommandBuffer cb, int use) {
  if (!pipe_ || use < 0 || (size_t)use >= uses_.size()) return;
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, lay_, 0, 1, &uses_[(size_t)use].set, 0, nullptr);
  vkCmdDraw(cb, 3, 1, 0, 0);
}
