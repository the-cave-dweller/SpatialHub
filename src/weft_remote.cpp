/* weft_remote.cpp — see weft_remote.h */
#include "weft_remote.h"

#include "game_motion.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/* an image that stays in GENERAL, from one use to another */
VkImageMemoryBarrier general(VkImage image, VkAccessFlags from, VkAccessFlags to) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = from, b.dstAccessMask = to;
  b.oldLayout = b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  return b;
}
constexpr VkAccessFlags kShader = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;

VkBufferImageCopy whole(int w, int h) {
  VkBufferImageCopy r{};
  r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  r.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
  return r;
}
/* image → buffer, the image readable by a shader before and after */
void recordReadBack(VkCommandBuffer cb, VkImage image, VkBuffer buffer, int w, int h) {
  const VkImageMemoryBarrier take = general(image, kShader, VK_ACCESS_TRANSFER_READ_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &take);
  const VkBufferImageCopy region = whole(w, h);
  vkCmdCopyImageToBuffer(cb, image, VK_IMAGE_LAYOUT_GENERAL, buffer, 1, &region);
  const VkImageMemoryBarrier give = general(image, VK_ACCESS_TRANSFER_READ_BIT, kShader);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &give);
}
/* buffer → image, the same */
void recordUpload(VkCommandBuffer cb, VkBuffer buffer, VkImage image, int w, int h) {
  const VkImageMemoryBarrier take = general(image, kShader, VK_ACCESS_TRANSFER_WRITE_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &take);
  const VkBufferImageCopy region = whole(w, h);
  vkCmdCopyBufferToImage(cb, buffer, image, VK_IMAGE_LAYOUT_GENERAL, 1, &region);
  const VkImageMemoryBarrier give = general(image, VK_ACCESS_TRANSFER_WRITE_BIT, kShader);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &give);
}
bool beginOnce(VkCommandBuffer cb) {
  if (vkResetCommandBuffer(cb, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  return vkBeginCommandBuffer(cb, &bi) == VK_SUCCESS;
}
bool submitOnce(VkDevice device, VkQueue queue, VkCommandBuffer cb, VkFence fence) {
  if (vkEndCommandBuffer(cb) != VK_SUCCESS || vkResetFences(device, 1, &fence) != VK_SUCCESS) return false;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1, si.pCommandBuffers = &cb;
  return vkQueueSubmit(queue, 1, &si, fence) == VK_SUCCESS;
}
}  // namespace

/* ordinary memory both the card and the processor reach: cached where there is such a kind, because a read-back is read
   from it and uncached memory is read very slowly */
bool WeftRemote::takePages(VkDev &dev, void *pages, size_t pagesSize, VkDeviceSize size, VkBufferUsageFlags usage, Buffer &out) {
  const VkDeviceSize align = dev.hostPointerAlign();
  if (!align || !pages || (uintptr_t)pages % align != 0 || pagesSize % align != 0 || size > pagesSize) return false;
  const VkDevice d = dev.device();
  {   /* the card says whether a buffer used this way can sit on memory taken by its address: asked, not assumed */
    VkPhysicalDeviceExternalBufferInfo what{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO};
    what.usage = usage, what.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    VkExternalBufferProperties can{VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
    vkGetPhysicalDeviceExternalBufferProperties(dev.phys(), &what, &can);
    if (!(can.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) ||
        !(can.externalMemoryProperties.compatibleHandleTypes & VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT))
      return false;
  }
  auto asked = (PFN_vkGetMemoryHostPointerPropertiesEXT)vkGetDeviceProcAddr(d, "vkGetMemoryHostPointerPropertiesEXT");
  VkMemoryHostPointerPropertiesEXT kinds{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
  if (!asked || asked(d, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, pages, &kinds) != VK_SUCCESS) return false;
  VkExternalMemoryBufferCreateInfo external{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
  external.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.pNext = &external, bi.size = size, bi.usage = usage, bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  Buffer made;
  if (vkCreateBuffer(d, &bi, nullptr, &made.buffer) != VK_SUCCESS) return false;
  VkMemoryRequirements need{};
  vkGetBufferMemoryRequirements(d, made.buffer, &need);
  VkImportMemoryHostPointerInfoEXT import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
  import.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, import.pHostPointer = pages;
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.pNext = &import, ai.allocationSize = pagesSize;
  const uint32_t fit = need.size <= pagesSize ? (need.memoryTypeBits & kinds.memoryTypeBits) : 0;
  for (uint32_t t = 0; t < 32 && made.memory == VK_NULL_HANDLE; t++) {
    if (!(fit & (1u << t))) continue;
    ai.memoryTypeIndex = t;
    if (vkAllocateMemory(d, &ai, nullptr, &made.memory) != VK_SUCCESS) made.memory = VK_NULL_HANDLE;
  }
  if (made.memory == VK_NULL_HANDLE || vkBindBufferMemory(d, made.buffer, made.memory, 0) != VK_SUCCESS) {
    if (made.memory) vkFreeMemory(d, made.memory, nullptr);
    vkDestroyBuffer(d, made.buffer, nullptr);
    return false;
  }
  made.mapped = made.pages = pages, made.pagesSize = pagesSize;
  out = made;
  return true;
}

bool WeftRemote::makeBuffer(VkDev &dev, VkDeviceSize size, VkBufferUsageFlags usage, Buffer &out, std::string *err) {
  /* pages of our own, where the card takes them: the other card can then take the very same ones (takePages). A whole
     number of the larger of the card's alignment and 64 KiB, so that another card's alignment divides it too */
  /* ODYSSEYVK_OFFLOAD_SHARED=0: a buffer of each card's own and a copy between them, to measure one way against the other */
  static const bool wanted = [] {
    const char *e = std::getenv("ODYSSEYVK_OFFLOAD_SHARED");
    return !(e && *e == '0');
  }();
  if (const VkDeviceSize align = dev.hostPointerAlign(); wanted && align > 0 && align <= 65536) {
    const size_t unit = 65536, bytes = ((size_t)size + unit - 1) / unit * unit;
    void *pages = nullptr;
    if (posix_memalign(&pages, unit, bytes) == 0) {
      std::memset(pages, 0, bytes);
      if (takePages(dev, pages, bytes, size, usage, out)) {
        out.owned = true;
        return true;
      }
      std::free(pages);
    }
  }
  const VkMemoryPropertyFlags reachable = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  if (!dev.createBuffer(size, usage, reachable | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, out.buffer, out.memory, nullptr) &&
      !dev.createBuffer(size, usage, reachable, out.buffer, out.memory, err))
    return false;
  if (vkMapMemory(dev.device(), out.memory, 0, VK_WHOLE_SIZE, 0, &out.mapped) != VK_SUCCESS) {
    if (err) *err = "Weft on another card: vkMapMemory";
    return false;
  }
  return true;
}
void WeftRemote::dropBuffer(VkDevice device, Buffer &b) {
  if (b.buffer) vkDestroyBuffer(device, b.buffer, nullptr);
  if (b.memory) vkFreeMemory(device, b.memory, nullptr);   /* freeing it unmaps it */
  if (b.owned) std::free(b.pages);   /* after the card let go of them */
  b = Buffer{};
}

bool WeftRemote::open(VkDev &here, const Weft &local, const std::string &pciThere, int w, int h, const Weft::Options &options,
                      std::string *err, int index) {
  close();
  auto fail = [&](const char *what) {
    if (err && err->empty()) *err = what;
    close();
    return false;
  };
  if (err) err->clear();
  if (!here.ok() || !local.ready() || (pciThere.empty() && index < 0)) return fail("Weft on another card: nothing to open it with");
  here_ = &here, pciThere_ = pciThere, index_ = index, w_ = w, h_ = h, options_ = options;
  lumaW_ = local.lumaWidth(), lumaH_ = local.lumaHeight(), flowW_ = local.flowWidth(), flowH_ = local.flowHeight();
  lumaBytes_ = (VkDeviceSize)lumaW_ * (VkDeviceSize)lumaH_ * 2, flowBytes_ = (VkDeviceSize)flowW_ * (VkDeviceSize)flowH_ * 8;
  const VkDevice d = here.device();
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = here.queueFamily();
  if (vkCreateCommandPool(d, &pci, nullptr, &poolHere_) != VK_SUCCESS) return fail("Weft on another card: vkCreateCommandPool");
  VkCommandBuffer cbs[2 * kJobs] = {};
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = poolHere_, cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, cai.commandBufferCount = 2 * kJobs;
  if (vkAllocateCommandBuffers(d, &cai, cbs) != VK_SUCCESS) return fail("Weft on another card: vkAllocateCommandBuffers");
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
  for (int i = 0; i < kJobs; i++) {
    Job &job = jobs_[i];
    job.sendCb = cbs[2 * i], job.receiveCb = cbs[2 * i + 1];
    if (!makeBuffer(here, lumaBytes_, VK_BUFFER_USAGE_TRANSFER_DST_BIT, job.luma, err) ||
        !makeBuffer(here, flowBytes_, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, job.flow, err))
      return fail("Weft on another card: no memory for its buffers");
    if (vkCreateFence(d, &fci, nullptr, &job.sent) != VK_SUCCESS || vkCreateFence(d, &fci, nullptr, &job.received) != VK_SUCCESS)
      return fail("Weft on another card: vkCreateFence");
  }
  thread_ = std::thread(&WeftRemote::run, this);
  return true;
}

void WeftRemote::close(bool deviceAlive) {
  if (thread_.joinable()) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
  }
  if (here_ && deviceAlive && here_->ok()) {
    const VkDevice d = here_->device();
    vkDeviceWaitIdle(d);
    for (Job &job : jobs_) {
      dropBuffer(d, job.luma), dropBuffer(d, job.flow);
      if (job.sent) vkDestroyFence(d, job.sent, nullptr);
      if (job.received) vkDestroyFence(d, job.received, nullptr);
    }
    if (poolHere_) vkDestroyCommandPool(d, poolHere_, nullptr);   /* its command buffers go with it */
  }
  for (Job &job : jobs_) {
    /* with the device gone its handles went with it; the pages are still ours */
    if (job.luma.owned) std::free(job.luma.pages);
    if (job.flow.owned) std::free(job.flow.pages);
    job = Job{};
  }
  poolHere_ = VK_NULL_HANDLE, here_ = nullptr;
  queue_.clear();
  stop_ = false, up_ = false, failed_ = false, failureTold_ = false;
  failure_.clear(), cardName_.clear();
  sequence_ = tickets_ = lastQueued_ = 0, lastSlot_ = -1;
  figures_ = Figures{};
}

bool WeftRemote::failed(std::string *why) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!failed_ || failureTold_) return false;
  failureTold_ = true;
  if (why) *why = failure_;
  return true;
}
std::string WeftRemote::cardName() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return cardName_;
}
WeftRemote::Figures WeftRemote::figures() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return figures_;
}
WeftRemote::Job *WeftRemote::byTicket(uint64_t ticket) {
  for (Job &job : jobs_)
    if (ticket && job.ticket == ticket && job.stage != Stage::Free) return &job;
  return nullptr;
}

uint64_t WeftRemote::send(VkImage luma, int slot, bool gameEdges) {
  if (!here_ || luma == VK_NULL_HANDLE) return 0;
  /* every real frame counts, sent or not: a flow is only good if the frame before went too */
  const uint64_t sequence = ++sequence_;
  if (!up_.load()) return 0;
  slot &= 1;
  const VkDevice d = here_->device();
  int taken = -1;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < kJobs && taken < 0; i++) {
      /* free, and the upload of the flow it carried last is done on the card: its buffer can be written again */
      if (jobs_[i].stage == Stage::Free && vkGetFenceStatus(d, jobs_[i].received) == VK_SUCCESS) taken = i;
    }
  }
  if (taken < 0) return 0;   /* the other card is behind: this frame's flow is measured here, and the next one's too */
  Job &job = jobs_[taken];
  if (!beginOnce(job.sendCb)) return 0;
  recordReadBack(job.sendCb, luma, job.luma.buffer, lumaW_, lumaH_);
  if (!submitOnce(d, here_->queue(), job.sendCb, job.sent)) return 0;
  const bool good = lastQueued_ != 0 && lastQueued_ + 1 == sequence && lastSlot_ == 1 - slot;
  lastQueued_ = sequence, lastSlot_ = slot;
  uint64_t ticket = 0;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (failed_) return 0;   /* it stopped meanwhile; the fence is left to signal by itself */
    ticket = good ? ++tickets_ : 0;
    job.gameEdges = gameEdges;
    job.stage = Stage::Queued, job.sequence = sequence, job.slot = slot, job.good = job.wanted = good, job.ticket = ticket, job.began = seconds();
    queue_.push_back(taken);
  }
  wake_.notify_one();
  return ticket;
}

WeftRemote::State WeftRemote::wait(uint64_t ticket, double waitMs) {
  std::unique_lock<std::mutex> lock(mutex_);
  Job *job = byTicket(ticket);
  if (!job) return State::Lost;
  const auto settled = [&] { return job->ticket != ticket || job->stage == Stage::Ready || job->stage == Stage::Lost; };
  if (!settled() && waitMs > 0.0) done_.wait_for(lock, std::chrono::duration<double, std::milli>(waitMs), settled);
  if (job->ticket != ticket) return State::Lost;
  return job->stage == Stage::Ready ? State::Ready : job->stage == Stage::Lost ? State::Lost : State::Late;
}

bool WeftRemote::receive(uint64_t ticket, VkImage flow) {
  Job *job = nullptr;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    job = byTicket(ticket);
    if (!job || job->stage != Stage::Ready) return false;
  }
  /* only this thread takes a job out of Ready, so it is still there */
  bool ok = here_ && flow != VK_NULL_HANDLE && beginOnce(job->receiveCb);
  if (ok) {
    recordUpload(job->receiveCb, job->flow.buffer, flow, flowW_, flowH_);
    ok = submitOnce(here_->device(), here_->queue(), job->receiveCb, job->received);
  }
  std::lock_guard<std::mutex> lock(mutex_);
  job->stage = Stage::Free, job->ticket = 0, job->wanted = false;
  return ok;
}

float WeftRemote::speed(uint64_t ticket) {
  const Job *job = nullptr;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    job = byTicket(ticket);
    if (!job || job->stage != Stage::Ready) return -1.0f;
  }
  /* only this thread takes a job out of Ready, and the other card is done with its flow */
  return gamemotion::speedOfFlowHalf((const uint16_t *)job->flow.mapped, flowW_, flowH_);
}

void WeftRemote::forget(uint64_t ticket) {
  std::lock_guard<std::mutex> lock(mutex_);
  Job *job = byTicket(ticket);
  if (!job) return;
  job->wanted = false, job->ticket = 0;
  if (job->stage == Stage::Ready || job->stage == Stage::Lost) job->stage = Stage::Free;   /* if not, the thread frees it when it is done */
}

/* ---- the thread: the other card ---- */
bool WeftRemote::openThere(std::string *err) {
  if (!there_.init({}, err)) return false;
  if (!there_.createDevice({}, VK_NULL_HANDLE, err, index_, index_ >= 0 ? std::string() : pciThere_)) return false;
  if (index_ < 0 && there_.pci() != pciThere_) {
    *err = "Vulkan does not offer the card at " + pciThere_ + " (the one it gave is " + (there_.pci().empty() ? there_.deviceName() : there_.pci()) + ")";
    return false;
  }
  if (!there_.storageExtendedFormats()) {
    *err = there_.deviceName() + " cannot write R16F from a compute shader (shaderStorageImageExtendedFormats)";
    return false;
  }
  Weft::Options options = options_;
  options.analysisOnly = true;
  if (!weftThere_.init(there_.phys(), there_.device(), w_, h_, nullptr, 0, options, err)) return false;
  if (weftThere_.lumaWidth() != lumaW_ || weftThere_.lumaHeight() != lumaH_ || weftThere_.flowWidth() != flowW_ || weftThere_.flowHeight() != flowH_) {
    *err = "the two halves of Weft do not agree on their sizes";
    return false;
  }
  /* each job's pages, taken by this card too: all of them or none (then a buffer of its own each way, and a copy) */
  shared_ = true;
  for (int i = 0; i < kJobs && shared_; i++)
    shared_ = jobs_[i].luma.pages && jobs_[i].flow.pages &&
              takePages(there_, jobs_[i].luma.pages, jobs_[i].luma.pagesSize, lumaBytes_, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, lumaShared_[i]) &&
              takePages(there_, jobs_[i].flow.pages, jobs_[i].flow.pagesSize, flowBytes_, VK_BUFFER_USAGE_TRANSFER_DST_BIT, flowShared_[i]);
  if (!shared_) {
    for (int i = 0; i < kJobs; i++) dropBuffer(there_.device(), lumaShared_[i]), dropBuffer(there_.device(), flowShared_[i]);
    if (!makeBuffer(there_, lumaBytes_, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, lumaThere_, err) ||
        !makeBuffer(there_, flowBytes_, VK_BUFFER_USAGE_TRANSFER_DST_BIT, flowThere_, err))
      return false;
  }
  const VkDevice d = there_.device();
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = there_.queueFamily();
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, cai.commandBufferCount = 1;
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  bool made = vkCreateCommandPool(d, &pci, nullptr, &poolThere_) == VK_SUCCESS;
  cai.commandPool = poolThere_;
  made = made && vkAllocateCommandBuffers(d, &cai, &cbThere_) == VK_SUCCESS && vkCreateFence(d, &fci, nullptr, &fenceThere_) == VK_SUCCESS;
  if (!made) *err = "Weft on another card: its command buffer";
  return made;
}

void WeftRemote::closeThere() {
  if (there_.ok()) {
    const VkDevice d = there_.device();
    vkDeviceWaitIdle(d);
    weftThere_.destroy();
    dropBuffer(d, lumaThere_), dropBuffer(d, flowThere_);
    for (int i = 0; i < kJobs; i++) dropBuffer(d, lumaShared_[i]), dropBuffer(d, flowShared_[i]);   /* the pages are the jobs': not freed here */
    if (fenceThere_) vkDestroyFence(d, fenceThere_, nullptr);
    if (poolThere_) vkDestroyCommandPool(d, poolThere_, nullptr);
  }
  weftThere_.abandon();
  lumaThere_ = flowThere_ = Buffer{};
  for (int i = 0; i < kJobs; i++) lumaShared_[i] = flowShared_[i] = Buffer{};
  shared_ = false;
  fenceThere_ = VK_NULL_HANDLE, poolThere_ = VK_NULL_HANDLE, cbThere_ = VK_NULL_HANDLE;
  there_.destroy();
}

void WeftRemote::broke(const std::string &why) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    failed_ = true, failure_ = why;
    up_ = false;
    for (Job &job : jobs_)
      if (job.stage == Stage::Queued || job.stage == Stage::Working) job.stage = job.wanted ? Stage::Lost : Stage::Free;
    queue_.clear();
  }
  done_.notify_all();
}

/* one real frame on the other card: its luminance up, and if the frame before is there too, the flow between them and its
   read-back into the job's buffer on the viewer's side */
bool WeftRemote::work(Job &job, bool good, double *hereMs, double *thereMs) {
  if (vkWaitForFences(here_->device(), 1, &job.sent, VK_TRUE, 1000000000ull) != VK_SUCCESS) return false;
  const double handed = seconds();
  *hereMs = (handed - job.began) * 1000.0;
  /* with the pages shared, the viewer's read-back IS this card's upload, and this card's read-back the viewer's upload */
  const size_t index = (size_t)(&job - jobs_);
  const VkBuffer lumaFrom = shared_ ? lumaShared_[index].buffer : lumaThere_.buffer;
  const VkBuffer flowTo = shared_ ? flowShared_[index].buffer : flowThere_.buffer;
  if (!shared_) std::memcpy(lumaThere_.mapped, job.luma.mapped, (size_t)lumaBytes_);
  const VkDevice d = there_.device();
  if (!beginOnce(cbThere_)) return false;
  weftThere_.recordFirst(cbThere_);
  recordUpload(cbThere_, lumaFrom, weftThere_.lumaImage(job.slot), lumaW_, lumaH_);
  weftThere_.lumaWritten(job.slot);
  if (good) {
    /* a frame before that only left its luminance (no flow was asked of it) has its pyramid built now, by Weft itself */
    weftThere_.recordFlow(cbThere_, job.slot, job.gameEdges);
    recordReadBack(cbThere_, weftThere_.flowImage(), flowTo, flowW_, flowH_);
  }
  if (!submitOnce(d, there_.queue(), cbThere_, fenceThere_)) return false;
  if (vkWaitForFences(d, 1, &fenceThere_, VK_TRUE, 2000000000ull) != VK_SUCCESS) return false;
  if (good && !shared_) std::memcpy(job.flow.mapped, flowThere_.mapped, (size_t)flowBytes_);
  *thereMs = (seconds() - handed) * 1000.0;
  return true;
}

void WeftRemote::run() {
  std::string err;
  if (!openThere(&err)) {
    closeThere();
    broke(err.empty() ? std::string("the other card could not be opened") : err);
    return;
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    cardName_ = there_.deviceName();
  }
  up_ = true;
  for (;;) {
    int index = -1;
    bool good = false;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      wake_.wait(lock, [&] { return stop_ || !queue_.empty(); });
      if (stop_) break;
      index = queue_.front();
      queue_.pop_front();
      jobs_[index].stage = Stage::Working;
      good = jobs_[index].good;   /* a flow forgotten since it was sent is measured all the same: the next one starts from its pyramid */
    }
    Job &job = jobs_[index];
    double hereMs = 0.0, thereMs = 0.0;
    const bool ok = work(job, good, &hereMs, &thereMs);
    if (!ok) {
      broke("the card did not answer in time");
      break;
    }
    {
      std::lock_guard<std::mutex> lock(mutex_);
      job.stage = good && job.wanted ? Stage::Ready : Stage::Free;
      if (job.stage == Stage::Free) job.ticket = 0;
      if (good) {
        const double total = hereMs + thereMs;
        Figures &f = figures_;
        f.total = f.done ? f.total * 0.9 + total * 0.1 : total;
        f.here = f.done ? f.here * 0.9 + hereMs * 0.1 : hereMs;
        f.there = f.done ? f.there * 0.9 + thereMs * 0.1 : thereMs;
        f.done++;
      } else {
        figures_.lost++;
      }
    }
    done_.notify_all();
  }
  closeThere();
}
