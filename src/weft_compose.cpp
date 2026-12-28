/* weft_compose.cpp — see weft_compose.h */
#include "weft_compose.h"

#include "game_motion.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

VkImageMemoryBarrier general(VkImage image, VkAccessFlags from, VkAccessFlags to) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = from, b.dstAccessMask = to;
  b.oldLayout = b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  return b;
}
VkBufferImageCopy whole(int w, int h) {
  VkBufferImageCopy r{};
  r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  r.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
  return r;
}
/* the buffer's bytes, written by a copy, for the processor and the other card (they are ordinary memory) */
void toHost(VkCommandBuffer cb, VkBuffer buffer) {
  VkBufferMemoryBarrier b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.buffer = buffer, b.size = VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &b, 0, nullptr);
}
bool beginOnce(VkCommandBuffer cb) {
  if (vkResetCommandBuffer(cb, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  return vkBeginCommandBuffer(cb, &bi) == VK_SUCCESS;
}
bool submit(VkDevice device, VkQueue queue, VkCommandBuffer cb, VkFence fence, VkSemaphore wait = VK_NULL_HANDLE) {
  if (vkEndCommandBuffer(cb) != VK_SUCCESS || vkResetFences(device, 1, &fence) != VK_SUCCESS) return false;
  const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1, si.pCommandBuffers = &cb;
  if (wait) si.waitSemaphoreCount = 1, si.pWaitSemaphores = &wait, si.pWaitDstStageMask = &stage;
  return vkQueueSubmit(queue, 1, &si, fence) == VK_SUCCESS;
}
uint32_t memoryType(VkPhysicalDevice phys, uint32_t bits, VkMemoryPropertyFlags want) {
  VkPhysicalDeviceMemoryProperties mp;
  vkGetPhysicalDeviceMemoryProperties(phys, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
    if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
  return UINT32_MAX;
}
double smooth(double old, double now, long n) { return n > 0 ? old * 0.9 + now * 0.1 : now; }
}  // namespace

bool WeftCompose::open(VkDev &here, const std::string &pciThere, int w, int h, const Weft::Options &options, uint32_t most, std::string *err,
                       int index) {
  close();
  auto fail = [&](const char *what) {
    if (err && err->empty()) *err = what;
    close();
    return false;
  };
  if (err) err->clear();
  if (!here.ok() || (pciThere.empty() && index < 0) || most == 0) return fail("Weft whole on another card: nothing to open it with");
  here_ = &here, pciThere_ = pciThere, index_ = index, w_ = w, h_ = h, most_ = most, options_ = options;
  frameBytes_ = (VkDeviceSize)w * (VkDeviceSize)h * 4;
  const VkDevice d = here.device();
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pci.queueFamilyIndex = here.copyQueue() != VK_NULL_HANDLE ? here.copyFamily() : here.queueFamily();
  /* two pools: the frames' read-backs are recorded by the viewer's thread, the pictures' uploads under the lock by either
     thread, and a pool is not to be used by two threads at once */
  if (vkCreateCommandPool(d, &pci, nullptr, &poolHere_) != VK_SUCCESS || vkCreateCommandPool(d, &pci, nullptr, &poolUploads_) != VK_SUCCESS)
    return fail("Weft whole on another card: vkCreateCommandPool");
  std::vector<VkCommandBuffer> cbs(kJobs + kMaxPictures);
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = poolHere_, cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, cai.commandBufferCount = kJobs;
  if (vkAllocateCommandBuffers(d, &cai, cbs.data()) != VK_SUCCESS) return fail("Weft whole on another card: vkAllocateCommandBuffers");
  cai.commandPool = poolUploads_, cai.commandBufferCount = kMaxPictures;
  if (vkAllocateCommandBuffers(d, &cai, cbs.data() + kJobs) != VK_SUCCESS) return fail("Weft whole on another card: vkAllocateCommandBuffers");
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
  VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  for (int i = 0; i < kJobs; i++) {
    Job &job = jobs_[i];
    job.sendCb = cbs[(size_t)i];
    if (!WeftRemote::makeBuffer(here, frameBytes_, VK_BUFFER_USAGE_TRANSFER_DST_BIT, job.frame, err)) return fail("Weft whole on another card: no memory for its frames");
    if (vkCreateFence(d, &fci, nullptr, &job.sent) != VK_SUCCESS) return fail("Weft whole on another card: vkCreateFence");
    if (here.copyQueue() != VK_NULL_HANDLE && vkCreateSemaphore(d, &sci, nullptr, &job.ready) != VK_SUCCESS)
      return fail("Weft whole on another card: vkCreateSemaphore");
  }
  for (int i = 0; i < kMaxPictures; i++) {
    Picture &p = pictures_[i];
    p.uploadCb = cbs[(size_t)(kJobs + i)];
    if (!WeftRemote::makeBuffer(here, frameBytes_, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, p.host, err)) return fail("Weft whole on another card: no memory for its pictures");
    if (vkCreateFence(d, &fci, nullptr, &p.uploaded) != VK_SUCCESS) return fail("Weft whole on another card: vkCreateFence");
  }
  thread_ = std::thread(&WeftCompose::run, this);
  return true;
}

void WeftCompose::close(bool deviceAlive) {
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
      WeftRemote::dropBuffer(d, job.frame);
      if (job.sent) vkDestroyFence(d, job.sent, nullptr);
      if (job.ready) vkDestroySemaphore(d, job.ready, nullptr);
    }
    for (Picture &p : pictures_) {
      WeftRemote::dropBuffer(d, p.host);
      if (p.uploaded) vkDestroyFence(d, p.uploaded, nullptr);
    }
    if (poolHere_) vkDestroyCommandPool(d, poolHere_, nullptr);
    if (poolUploads_) vkDestroyCommandPool(d, poolUploads_, nullptr);
  }
  for (Job &job : jobs_) {
    if (job.frame.owned) std::free(job.frame.pages);
    job = Job{};
  }
  for (Picture &p : pictures_) {
    if (p.host.owned) std::free(p.host.pages);
    p = Picture{};
  }
  poolHere_ = poolUploads_ = VK_NULL_HANDLE, here_ = nullptr;
  queue_.clear();
  stop_ = false, up_ = false, failed_ = false, failureTold_ = false, shared_ = false;
  failure_.clear(), cardName_.clear();
  sequence_ = tickets_ = lastQueued_ = 0, lastSlot_ = -1, reserved_ = -1;
  figures_ = Figures{};
  speed_ = -1.0f, speeds_ = 0;
}

bool WeftCompose::failed(std::string *why) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!failed_ || failureTold_) return false;
  failureTold_ = true;
  if (why) *why = failure_;
  return true;
}
std::string WeftCompose::cardName() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return cardName_;
}
WeftCompose::Figures WeftCompose::figures() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return figures_;
}
float WeftCompose::speed(uint64_t *measured) const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (measured) *measured = speeds_;
  return speed_;
}

/* ---- the viewer's thread ---- */
bool WeftCompose::reserve(VkSemaphore *signal) {
  if (signal) *signal = VK_NULL_HANDLE;
  reserved_ = -1;
  if (!here_ || !up_.load()) return false;
  const VkDevice d = here_->device();
  std::lock_guard<std::mutex> lock(mutex_);
  for (int i = 0; i < kJobs; i++)
    if ((jobs_[i].stage == Stage::Free || jobs_[i].stage == Stage::Done) && vkGetFenceStatus(d, jobs_[i].sent) == VK_SUCCESS) {
      jobs_[i].stage = Stage::Reserved, reserved_ = i;
      if (signal) *signal = jobs_[i].ready;
      return true;
    }
  return false;
}

uint64_t WeftCompose::send(VkImage frame, int slot, const std::vector<float> &moments, const std::vector<VkImage> &rings, bool gameEdges) {
  const uint64_t sequence = ++sequence_;
  if (!here_ || frame == VK_NULL_HANDLE || reserved_ < 0) return 0;
  slot &= 1;
  Job &job = jobs_[reserved_];
  reserved_ = -1;
  const VkDevice d = here_->device();
  /* the frame into the job's pages: on the copy queue after the submission that wrote it (its semaphore), or on the viewer's
     queue right after it */
  bool ok = beginOnce(job.sendCb);
  if (ok) {
    const VkImageMemoryBarrier take = general(frame, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    vkCmdPipelineBarrier(job.sendCb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &take);
    const VkBufferImageCopy region = whole(w_, h_);
    vkCmdCopyImageToBuffer(job.sendCb, frame, VK_IMAGE_LAYOUT_GENERAL, job.frame.buffer, 1, &region);
    toHost(job.sendCb, job.frame.buffer);
    std::lock_guard<std::mutex> lock(mutex_);   /* the display card's queue is also the thread's, for the uploads */
    ok = submit(d, hereQueue(), job.sendCb, job.sent, job.ready);
  }
  const bool good = lastQueued_ != 0 && lastQueued_ + 1 == sequence && lastSlot_ == 1 - slot;
  lastQueued_ = ok ? sequence : 0, lastSlot_ = slot;
  std::lock_guard<std::mutex> lock(mutex_);
  if (!ok || failed_) {
    job.stage = Stage::Free;
    return 0;
  }
  pumpLocked();
  job.pictures.clear(), job.moments.clear();
  const uint64_t ticket = good && !moments.empty() ? ++tickets_ : 0;
  if (ticket) {
    for (size_t i = 0; i < moments.size() && i < rings.size() && i < (size_t)most_; i++) {
      int free = -1;
      for (int p = 0; p < kMaxPictures && free < 0; p++)
        if (pictures_[p].state == Pic::Free && vkGetFenceStatus(d, pictures_[p].uploaded) == VK_SUCCESS) free = p;
      if (free < 0) {
        figures_.skipped += (long)(moments.size() - i);
        break;
      }
      Picture &p = pictures_[free];
      p.state = Pic::Waiting, p.ticket = ticket, p.index = i, p.ring = rings[i], p.wanted = true, p.began = seconds(), p.readyAt = 0.0;
      job.pictures.push_back(free), job.moments.push_back(moments[i]);
    }
  }
  job.gameEdges = gameEdges;
  job.stage = Stage::Queued, job.ticket = ticket, job.slot = slot, job.good = good, job.began = seconds();
  queue_.push_back((int)(&job - jobs_));
  wake_.notify_one();
  return ticket;
}

/* under mutex_: the pictures back from the other card go up to their ring images, and the uploads done are noted */
void WeftCompose::pumpLocked() {
  if (!here_) return;
  const VkDevice d = here_->device();
  for (Picture &p : pictures_) {
    if (p.state == Pic::Ready && !p.wanted) p.state = Pic::Free;
    if (p.state == Pic::Lost && !p.wanted) p.state = Pic::Free;
    if (p.state == Pic::Ready) {
      bool ok = beginOnce(p.uploadCb);
      if (ok) {
        const VkImageMemoryBarrier take = general(p.ring, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
        vkCmdPipelineBarrier(p.uploadCb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &take);
        const VkBufferImageCopy region = whole(w_, h_);
        vkCmdCopyBufferToImage(p.uploadCb, p.host.buffer, p.ring, VK_IMAGE_LAYOUT_GENERAL, 1, &region);
        ok = submit(d, hereQueue(), p.uploadCb, p.uploaded);
      }
      p.state = ok ? Pic::Uploading : Pic::Lost;
      continue;
    }
    if (p.state == Pic::Uploading && vkGetFenceStatus(d, p.uploaded) == VK_SUCCESS) {
      const double now = seconds();
      figures_.pictureMs = smooth(figures_.pictureMs, (now - p.readyAt) * 1000.0, figures_.pictures);
      if (p.index == 0) figures_.first = smooth(figures_.first, (now - p.began) * 1000.0, figures_.batches);
      figures_.pictures++;
      p.state = p.wanted ? Pic::Here : Pic::Free;
    }
    if (p.state == Pic::Here && !p.wanted) p.state = Pic::Free;
  }
}

bool WeftCompose::here(uint64_t ticket, size_t i) {
  if (!ticket) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  pumpLocked();
  for (const Picture &p : pictures_)
    if (p.ticket == ticket && p.index == i && p.state != Pic::Free) return p.state == Pic::Here;
  return false;
}

bool WeftCompose::batchDone(uint64_t ticket) {
  if (!ticket) return true;
  std::lock_guard<std::mutex> lock(mutex_);
  pumpLocked();
  for (const Picture &p : pictures_)
    if (p.ticket == ticket && (p.state == Pic::Waiting || p.state == Pic::Ready || p.state == Pic::Uploading)) return false;
  return true;
}

void WeftCompose::forget(uint64_t ticket) {
  if (!ticket) return;
  std::lock_guard<std::mutex> lock(mutex_);
  for (Picture &p : pictures_)
    if (p.ticket == ticket && p.state != Pic::Free) {
      p.wanted = false;
      if (p.state == Pic::Here || p.state == Pic::Ready || p.state == Pic::Lost) p.state = Pic::Free;   /* Waiting: the thread; Uploading: its fence */
    }
  pumpLocked();
}

/* ---- the thread: the other card ---- */
bool WeftCompose::openThere(std::string *err) {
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
  const VkDevice d = there_.device();
  /* the two real frames, as FgVideo keeps them on the viewer's card: RGBA8 holding the frame's bytes as they come */
  VkImageView views[2] = {};
  for (int k = 0; k < 2; k++) {
    Input &in = inputs_[k];
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D, ci.format = VK_FORMAT_R8G8B8A8_UNORM;
    ci.extent = {(uint32_t)w_, (uint32_t)h_, 1}, ci.mipLevels = 1, ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (vkCreateImage(d, &ci, nullptr, &in.image) != VK_SUCCESS) return (*err = "Weft whole: vkCreateImage", false);
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(d, in.image, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size, ai.memoryTypeIndex = memoryType(there_.phys(), mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(d, &ai, nullptr, &in.memory) != VK_SUCCESS ||
        vkBindImageMemory(d, in.image, in.memory, 0) != VK_SUCCESS)
      return (*err = "Weft whole: out of video memory on the other card", false);
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = in.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = ci.format, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(d, &vi, nullptr, &in.view) != VK_SUCCESS) return (*err = "Weft whole: vkCreateImageView", false);
    views[k] = in.view;
  }
  Weft::Options options = options_;
  options.analysisOnly = false;
  if (!weftThere_.init(there_.phys(), d, w_, h_, views, most_, options, err)) return false;
  /* (3.6.30) the coarse flow's read-back, for the speed the guard against fast motion goes by. Without it Weft composes the
     same and the speed is not known */
  coarseLevel_ = weftThere_.coarseLevel();
  if (const VkDeviceSize bytes = (VkDeviceSize)weftThere_.levelWidth(coarseLevel_) * (VkDeviceSize)weftThere_.levelHeight(coarseLevel_) * 8;
      bytes == 0 || !WeftRemote::makeBuffer(there_, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, coarseThere_, nullptr)) {
    WeftRemote::dropBuffer(d, coarseThere_);
    coarseLevel_ = -1;
  }
  /* the display card's pages, taken by this card too: all of them or none (then a buffer of its own each and a copy) */
  shared_ = true;
  for (int i = 0; i < kJobs && shared_; i++)
    shared_ = jobs_[i].frame.pages &&
              WeftRemote::takePages(there_, jobs_[i].frame.pages, jobs_[i].frame.pagesSize, frameBytes_, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, jobs_[i].frameThere);
  for (int i = 0; i < kMaxPictures && shared_; i++)
    shared_ = pictures_[i].host.pages &&
              WeftRemote::takePages(there_, pictures_[i].host.pages, pictures_[i].host.pagesSize, frameBytes_, VK_BUFFER_USAGE_TRANSFER_DST_BIT, pictures_[i].there);
  if (!shared_) {
    for (Job &job : jobs_) {
      WeftRemote::dropBuffer(d, job.frameThere);
      if (!WeftRemote::makeBuffer(there_, frameBytes_, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, job.frameThere, err)) return false;
    }
    for (Picture &p : pictures_) {
      WeftRemote::dropBuffer(d, p.there);
      if (!WeftRemote::makeBuffer(there_, frameBytes_, VK_BUFFER_USAGE_TRANSFER_DST_BIT, p.there, err)) return false;
    }
  }
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = there_.queueFamily();
  if (vkCreateCommandPool(d, &pci, nullptr, &poolThere_) != VK_SUCCESS) return (*err = "Weft whole: vkCreateCommandPool", false);
  cbsThere_.assign(1 + most_, VK_NULL_HANDLE), fencesThere_.assign(1 + most_, VK_NULL_HANDLE);
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = poolThere_, cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, cai.commandBufferCount = (uint32_t)cbsThere_.size();
  if (vkAllocateCommandBuffers(d, &cai, cbsThere_.data()) != VK_SUCCESS) return (*err = "Weft whole: vkAllocateCommandBuffers", false);
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
  for (VkFence &f : fencesThere_)
    if (vkCreateFence(d, &fci, nullptr, &f) != VK_SUCCESS) return (*err = "Weft whole: vkCreateFence", false);
  /* the inputs to GENERAL, once */
  VkCommandBuffer cb = cbsThere_[0];
  if (!beginOnce(cb)) return (*err = "Weft whole: its command buffer", false);
  weftThere_.recordFirst(cb);
  for (Input &in : inputs_) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = in.image;
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
  }
  if (!submit(d, there_.queue(), cb, fencesThere_[0]) || vkWaitForFences(d, 1, &fencesThere_[0], VK_TRUE, 2000000000ull) != VK_SUCCESS)
    return (*err = "Weft whole: the other card did not answer", false);
  return true;
}

void WeftCompose::closeThere() {
  if (there_.ok()) {
    const VkDevice d = there_.device();
    vkDeviceWaitIdle(d);
    weftThere_.destroy();
    for (Job &job : jobs_) WeftRemote::dropBuffer(d, job.frameThere);   /* over the display card's pages: those are not freed here */
    for (Picture &p : pictures_) WeftRemote::dropBuffer(d, p.there);
    WeftRemote::dropBuffer(d, coarseThere_);
    for (Input &in : inputs_) {
      if (in.view) vkDestroyImageView(d, in.view, nullptr);
      if (in.image) vkDestroyImage(d, in.image, nullptr);
      if (in.memory) vkFreeMemory(d, in.memory, nullptr);
      in = Input{};
    }
    for (VkFence f : fencesThere_)
      if (f) vkDestroyFence(d, f, nullptr);
    if (poolThere_) vkDestroyCommandPool(d, poolThere_, nullptr);
  }
  weftThere_.abandon();
  for (Job &job : jobs_) job.frameThere = WeftRemote::Buffer{};
  for (Picture &p : pictures_) p.there = WeftRemote::Buffer{};
  coarseThere_ = WeftRemote::Buffer{}, coarseLevel_ = -1;
  cbsThere_.clear(), fencesThere_.clear(), poolThere_ = VK_NULL_HANDLE;
  there_.destroy();
}

void WeftCompose::broke(const std::string &why) {
  std::lock_guard<std::mutex> lock(mutex_);
  failed_ = true, failure_ = why, up_ = false;
  for (Job &job : jobs_)
    if (job.stage == Stage::Queued || job.stage == Stage::Working) job.stage = Stage::Done;
  for (Picture &p : pictures_)
    if (p.state == Pic::Waiting) p.state = p.wanted ? Pic::Lost : Pic::Free;
  queue_.clear();
}

/* one real frame on the other card: up, its analysis, and each generated frame asked for, read back into its picture's pages */
bool WeftCompose::work(Job &job, double *upMs) {
  if (vkWaitForFences(here_->device(), 1, &job.sent, VK_TRUE, 1000000000ull) != VK_SUCCESS) return false;
  const double handed = seconds();
  *upMs = (handed - job.began) * 1000.0;
  const VkDevice d = there_.device();
  if (!shared_) std::memcpy(job.frameThere.mapped, job.frame.mapped, (size_t)frameBytes_);
  VkCommandBuffer cb = cbsThere_[0];
  if (vkWaitForFences(d, (uint32_t)fencesThere_.size(), fencesThere_.data(), VK_TRUE, 2000000000ull) != VK_SUCCESS || !beginOnce(cb)) return false;
  const VkImage input = inputs_[job.slot].image;
  const VkImageMemoryBarrier take = general(input, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &take);
  const VkBufferImageCopy region = whole(w_, h_);
  vkCmdCopyBufferToImage(cb, job.frameThere.buffer, input, VK_IMAGE_LAYOUT_GENERAL, 1, &region);
  const VkImageMemoryBarrier give = general(input, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &give);
  weftThere_.recordAnalysis(cb, job.slot, job.gameEdges);
  /* (3.6.30) this pair's coarse flow, for its speed: only when the frame before went there too (the flow is of a pair) */
  const bool measured = job.good && coarseLevel_ >= 0 && coarseThere_.buffer;
  if (measured) {
    const VkImage coarse = weftThere_.levelFlow(coarseLevel_);
    const VkBufferImageCopy level = whole(weftThere_.levelWidth(coarseLevel_), weftThere_.levelHeight(coarseLevel_));
    const VkImageMemoryBarrier t = general(coarse, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &t);
    vkCmdCopyImageToBuffer(cb, coarse, VK_IMAGE_LAYOUT_GENERAL, coarseThere_.buffer, 1, &level);
    toHost(cb, coarseThere_.buffer);
    const VkImageMemoryBarrier g = general(coarse, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &g);
  }
  const size_t n = job.good ? job.pictures.size() : 0;
  for (size_t i = 0; i < n; i++) weftThere_.recordGenerate(cb, job.slot, job.moments[i], (uint32_t)i, job.gameEdges);
  if (!submit(d, there_.queue(), cb, fencesThere_[0])) return false;
  /* each picture in a submission of its own, so that the first one is back before the last is read */
  for (size_t i = 0; i < n; i++) {
    VkCommandBuffer rb = cbsThere_[1 + i];
    if (!beginOnce(rb)) return false;
    const VkImage out = weftThere_.output((uint32_t)i);
    const VkImageMemoryBarrier t = general(out, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    vkCmdPipelineBarrier(rb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &t);
    vkCmdCopyImageToBuffer(rb, out, VK_IMAGE_LAYOUT_GENERAL, pictures_[job.pictures[i]].there.buffer, 1, &region);
    toHost(rb, pictures_[job.pictures[i]].there.buffer);
    const VkImageMemoryBarrier g = general(out, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdPipelineBarrier(rb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &g);
    if (!submit(d, there_.queue(), rb, fencesThere_[1 + i])) return false;
  }
  for (size_t i = 0; i < n; i++) {
    if (vkWaitForFences(d, 1, &fencesThere_[1 + i], VK_TRUE, 2000000000ull) != VK_SUCCESS) return false;
    Picture &p = pictures_[job.pictures[i]];
    if (!shared_) std::memcpy(p.host.mapped, p.there.mapped, (size_t)frameBytes_);
    std::lock_guard<std::mutex> lock(mutex_);
    p.readyAt = seconds();
    p.state = p.wanted ? Pic::Ready : Pic::Free;
    if (here_->copyQueue() != VK_NULL_HANDLE) pumpLocked();   /* its upload starts now, not at the viewer's next turn (only on a queue of ours alone) */
  }
  if (vkWaitForFences(d, 1, &fencesThere_[0], VK_TRUE, 2000000000ull) != VK_SUCCESS) return false;
  float speed = -1.0f;
  if (measured) {
    const int lw = weftThere_.levelWidth(coarseLevel_), lh = weftThere_.levelHeight(coarseLevel_);
    std::vector<float> flow((size_t)lw * lh * 4);
    const uint16_t *half = (const uint16_t *)coarseThere_.mapped;
    for (size_t i = 0; i < flow.size(); i++) flow[i] = gamemotion::halfToFloat(half[i]);
    speed = gamemotion::speedOfFlow(flow.data(), lw, lh);
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (measured) speed_ = speed, speeds_++;
  for (size_t i = n; i < job.pictures.size(); i++) {   /* not good: none of them comes */
    Picture &p = pictures_[job.pictures[i]];
    p.state = p.wanted ? Pic::Lost : Pic::Free;
  }
  figures_.there = smooth(figures_.there, (seconds() - handed) * 1000.0, figures_.batches);
  return true;
}

void WeftCompose::run() {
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
    {
      std::unique_lock<std::mutex> lock(mutex_);
      wake_.wait(lock, [&] { return stop_ || !queue_.empty(); });
      if (stop_) break;
      index = queue_.front();
      queue_.pop_front();
      jobs_[index].stage = Stage::Working;
    }
    Job &job = jobs_[index];
    double upMs = 0.0;
    if (!work(job, &upMs)) {
      broke("the card did not answer in time");
      break;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    figures_.up = smooth(figures_.up, upMs, figures_.batches);
    figures_.batches++;
    job.stage = Stage::Done;
  }
  closeThere();
}
