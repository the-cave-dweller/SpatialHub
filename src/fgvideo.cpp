/* fgvideo.cpp — see fgvideo.h */
#include "fgvideo.h"

#include "mako.h"
#include "offload.h"

#include <spawn.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern char **environ;

namespace {
/* mako-fg-host's protocol (engine/mako-backend/src/mako_fg_protocol.hpp, hostProtocol = 3) */
constexpr uint32_t kProtocolo = 3, kMaxSalidas = 32;
enum Op : uint32_t { Hello = 1, Devices, Supports, Open, Schedule, Ready, EnableProfiling, ReadProfile };
struct alignas(8) Peticion {
  uint32_t op, count;
  uint64_t timeout;
  int32_t device, encoding, period;
  uint32_t half, width, height;
  float flow, times[kMaxSalidas], interval;
};
struct Respuesta {
  int32_t failed;
  uint32_t first, second;
  char text[4084];
};
struct InfoGpu {
  int32_t index;
  uint32_t vendor, id;
  char pci[32], name[256];
  uint8_t driverUuid[16], deviceUuid[16];
};
static_assert(sizeof(Peticion) == 176, "el protocolo 3 de mako-fg-host");

bool recibir(int s, Respuesta &r) {
  ssize_t n;
  do n = recv(s, &r, sizeof r, 0);
  while (n < 0 && errno == EINTR);
  return n >= (ssize_t)offsetof(Respuesta, text);
}
bool pedir(int s, const Peticion &q, Respuesta &r) {
  return send(s, &q, sizeof q, MSG_NOSIGNAL) == (ssize_t)sizeof q && recibir(s, r);
}
void plazo(int s, int segundos) {
  const timeval t{segundos, 0};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
}

/* the program: MAKO's, the one OdysseyVK installed or $MAKO_FG_HOST */
std::string programaHost() {
  if (const char *h = std::getenv("MAKO_FG_HOST"); h && *h) return h;
  const std::string s = mako::hostSistema();
  return s.empty() ? mako::hostPropio() : s;
}

uint32_t tipoMemoria(VkPhysicalDevice f, uint32_t bits, VkMemoryPropertyFlags quiero) {
  VkPhysicalDeviceMemoryProperties mp;
  vkGetPhysicalDeviceMemoryProperties(f, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
    if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & quiero) == quiero) return i;
  return UINT32_MAX;
}

VkImageMemoryBarrier barrera(VkImage img, uint32_t de, uint32_t a, VkAccessFlags src, VkAccessFlags dst) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = src, b.dstAccessMask = dst;
  b.oldLayout = b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  b.srcQueueFamilyIndex = de, b.dstQueueFamilyIndex = a, b.image = img;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  return b;
}
}  // namespace

bool FgVideo::crearExportada(Img &im, VkImageUsageFlags uso, int *fd, std::string *err) {
  const VkDevice d = dev_->device();
  VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
  ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.pNext = &ext, ci.imageType = VK_IMAGE_TYPE_2D, ci.format = VK_FORMAT_R8G8B8A8_UNORM;
  ci.extent = {(uint32_t)w_, (uint32_t)h_, 1}, ci.mipLevels = 1, ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.usage = uso, ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (vkCreateImage(d, &ci, nullptr, &im.img) != VK_SUCCESS) return (err && (*err = "vkCreateImage (exportada)", true)), false;
  VkMemoryRequirements mr;
  vkGetImageMemoryRequirements(d, im.img, &mr);
  VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
  ded.image = im.img;
  VkExportMemoryAllocateInfo exp{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO};
  exp.pNext = &ded, exp.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.pNext = &exp, ai.allocationSize = mr.size;
  ai.memoryTypeIndex = tipoMemoria(dev_->phys(), mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(d, &ai, nullptr, &im.mem) != VK_SUCCESS ||
      vkBindImageMemory(d, im.img, im.mem, 0) != VK_SUCCESS) {
    if (err) *err = "sin memoria para las imagenes de MAKO FG";
    return false;
  }
  auto getFd = (PFN_vkGetMemoryFdKHR)vkGetDeviceProcAddr(d, "vkGetMemoryFdKHR");
  VkMemoryGetFdInfoKHR gi{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR};
  gi.memory = im.mem, gi.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
  if (!getFd || getFd(d, &gi, fd) != VK_SUCCESS) {
    if (err) *err = "no se pudo exportar la memoria (vkGetMemoryFdKHR)";
    return false;
  }
  return true;
}

/* (3.0.28) with Weft whole on another card the frames and the ring are also read and written by the copy queue (weft_compose.h):
   shared by both families, so that no image changes hands between them */
void FgVideo::shareWithCopies(VkImageCreateInfo &ci) const {
  ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE, ci.queueFamilyIndexCount = 0, ci.pQueueFamilyIndices = nullptr;
  if (!shareCopies_ || !dev_ || dev_->copyQueue() == VK_NULL_HANDLE) return;
  static thread_local uint32_t families[2];
  families[0] = dev_->queueFamily(), families[1] = dev_->copyFamily();
  ci.sharingMode = VK_SHARING_MODE_CONCURRENT, ci.queueFamilyIndexCount = 2, ci.pQueueFamilyIndices = families;
}

bool FgVideo::crearAnillo(Img &im, std::string *err, bool storage) {
  /* where each generated one is copied to draw it: B8G8R8A8 like the capture (the bytes travel as they are through the
     host's RGBA8 images, so the colour order is the capture's) and in GENERAL, like the weave's source */
  const VkDevice d = dev_->device();
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D, ci.format = formato_;
  ci.extent = {(uint32_t)w_, (uint32_t)h_, 1}, ci.mipLevels = 1, ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  if (storage) {
    ci.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
    if (formato_ != VK_FORMAT_R8G8B8A8_UNORM) ci.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
  }
  shareWithCopies(ci);
  if (vkCreateImage(d, &ci, nullptr, &im.img) != VK_SUCCESS) return (err && (*err = "vkCreateImage (anillo)", true)), false;
  VkMemoryRequirements mr;
  vkGetImageMemoryRequirements(d, im.img, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size;
  ai.memoryTypeIndex = tipoMemoria(dev_->phys(), mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(d, &ai, nullptr, &im.mem) != VK_SUCCESS ||
      vkBindImageMemory(d, im.img, im.mem, 0) != VK_SUCCESS) {
    if (err) *err = "sin memoria para el anillo de MAKO FG";
    return false;
  }
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = im.img, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = ci.format;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (vkCreateImageView(d, &vi, nullptr, &im.view) != VK_SUCCESS) return (err && (*err = "vkCreateImageView (anillo)", true)), false;
  if (storage && formato_ != VK_FORMAT_R8G8B8A8_UNORM) {
    // The compute shader always writes RGBA8 bytes. A second, unswizzled
    // BGRA8 view samples exactly the same bytes as the old image copy.
    vi.format = VK_FORMAT_R8G8B8A8_UNORM;
    if (vkCreateImageView(d, &vi, nullptr, &im.storage) != VK_SUCCESS) return false;
  }
  return true;
}

bool FgVideo::openDirectRing(std::vector<Weft::Target> &targets) {
  const char *opt = std::getenv("ODYSSEYVK_WEFT_DIRECT");
  if ((opt && *opt == '0') || !n_ || shareCopies_ ||
      (formato_ != VK_FORMAT_B8G8R8A8_UNORM && formato_ != VK_FORMAT_R8G8B8A8_UNORM)) return false;
  const VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                  VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  const VkImageCreateFlags flags = formato_ == VK_FORMAT_R8G8B8A8_UNORM ? 0 : VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
  for (VkFormat fmt : {formato_, VK_FORMAT_R8G8B8A8_UNORM}) {
    VkImageFormatProperties caps{};
    if (vkGetPhysicalDeviceImageFormatProperties(dev_->phys(), fmt, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
                                                  usage, flags, &caps) != VK_SUCCESS ||
        caps.maxExtent.width < (uint32_t)w_ || caps.maxExtent.height < (uint32_t)h_) return false;
  }
  for (Img &i : anillo_) {
    if (!crearAnillo(i, nullptr, true)) {
      for (Img &im : anillo_) destruir(im);
      targets.clear();
      return false;
    }
    targets.push_back({i.img, i.storage ? i.storage : i.view});
  }
  return true;
}

bool FgVideo::createOwn(Img &im, VkFormat format, VkImageUsageFlags usage, const char *what, std::string *err) {
  const VkDevice d = dev_->device();
  auto fail = [&](const char *step) {
    if (err) *err = std::string(step) + " (" + what + ")";
    return false;
  };
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D, ci.format = format;
  ci.extent = {(uint32_t)w_, (uint32_t)h_, 1}, ci.mipLevels = 1, ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.usage = usage;
  shareWithCopies(ci);
  if (vkCreateImage(d, &ci, nullptr, &im.img) != VK_SUCCESS) return fail("vkCreateImage");
  VkMemoryRequirements mr;
  vkGetImageMemoryRequirements(d, im.img, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size;
  ai.memoryTypeIndex = tipoMemoria(dev_->phys(), mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(d, &ai, nullptr, &im.mem) != VK_SUCCESS ||
      vkBindImageMemory(d, im.img, im.mem, 0) != VK_SUCCESS)
    return fail("out of video memory");
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = im.img, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = format;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (vkCreateImageView(d, &vi, nullptr, &im.view) != VK_SUCCESS) return fail("vkCreateImageView");
  return true;
}

/* Weft's side of preparar: two inputs and the ring, all ours, and the engine. The bytes of the frame go into RGBA8 images as
   they are (a capture's are B, G, R, A: Weft is told, for its luminance) and come out the same way into the ring */
bool FgVideo::openWeft(std::string *err) {
  const VkDevice d = dev_->device();
  if (!dev_->storageExtendedFormats()) {
    if (err) *err = "this card cannot write R16F from a compute shader (shaderStorageImageExtendedFormats)";
    return false;
  }
  fuente_.resize(2);
  for (Img &i : fuente_)
    if (!createOwn(i, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "Weft input", err))
      return false;
  /* (2.7.5) the waiting frame of filling, and the ring for both ways, whichever this opens in: batches and filling are switched
     in place (switchFill) */
  // Locally the waiting frame and the probe can trade places. Keep both
  // views in the capture format, including when switching back to batches.
  // A helper binds waiting_ to its lookahead descriptor and needs raw RGBA.
  if (remoteWantPci_.empty() && remoteWantIndex_ < 0) {
    if (!crearAnillo(waiting_, err)) return false;
  } else if (!createOwn(waiting_, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                        "Weft waiting frame", err)) {
    return false;
  }
  if (!openProbe(err) || !crearAnillo(lastReal_, err) || !crearAnillo(beforeReal_, err)) return false;
  /* filling to the refresh, every refresh takes a ring image: what may be in flight, and room */
  anillo_.resize(std::max<size_t>((size_t)n_ * 3 + 1, 6));
  std::vector<Weft::Target> targets;
  directRing_ = openDirectRing(targets);
  if (!directRing_) {
    for (Img &i : anillo_)
      if (!crearAnillo(i, err)) return false;
  }
  Weft::Options options;
  options.bgr = formato_ == VK_FORMAT_B8G8R8A8_UNORM;
  const VkImageView views[2] = {fuente_[0].view, fuente_[1].view};
  /* (3.2.22) and two inputs for the game's depth of each real frame, which Weft is told of frame by frame (depthBefore):
     without a map it goes by the picture alone, as before. No depth map is made for the generated frames: nothing reads it */
  Weft::Depth depth;
  std::string depthError;
  auto engine = [&](std::string *why, const Weft::Depth *guide) {
    if (directRing_) {
      std::string directError;
      if (weft_.init(dev_->phys(), d, w_, h_, views, (uint32_t)targets.size(), options, &directError, guide, targets.data()))
        return true;
      directRing_ = false;
    }
    return weft_.init(dev_->phys(), d, w_, h_, views, n_, options, why, guide);
  };
  bool guided = openDepth(&depthError);
  if (guided) {
    depth.views[0] = depthIn_[0].view, depth.views[1] = depthIn_[1].view;
    depth.w = gamedepth::kMapW, depth.h = gamedepth::kMapH, depth.outputs = false;
    guided = engine(&depthError, &depth);
  }
  if (!guided) {
    for (Img &im : depthIn_) destruir(im);
    depthIn_.clear();
    std::printf("[weft] game depth unavailable (%s), using picture analysis\n", depthError.c_str());
    if (!engine(err, nullptr)) return false;
  }
  std::printf("[weft] local output: %s (%s)\n", directRing_ ? "direct ring" : "copy",
              formato_ == VK_FORMAT_B8G8R8A8_UNORM ? "BGRA8" : formato_ == VK_FORMAT_R8G8B8A8_UNORM ? "RGBA8" : "other");
  weft_.useDepth(false);
  /* (2.6.20) its analysis on another card, if one was asked for (offloadTo). Nothing here waits for it: the other card is
     opened by a thread, and until it answers the flow is measured on this one */
  remotePci_ = remoteWantPci_, remoteIndex_ = remoteWantIndex_, remoteWhole_ = remoteWantWhole_;
  remoteSaid_ = false, flowTicket_ = aheadTicket_ = 0, aheadSent_ = false, flowHere_ = true, remoteUsed_ = remoteLate_ = 0, lateRow_ = 0;
  heldReady_ = false, heldFrom_ = -1.0, bringWaitMs_ = -1.0, heldBatches_ = 0;
  composeTicket_ = composeBefore_ = 0, composeSaid_ = false, composeRow_ = 0, composeShownLast_ = 0, composeDelayMs_ = 15.0;
  owed_ = Owed{};
  if ((!remotePci_.empty() || remoteIndex_ >= 0) && remoteWhole_) {
    /* (3.0.28) Weft whole there: the real frame goes, and only the generated frames that will be shown come back */
    std::string why;
    if (!compose_.open(*dev_, remotePci_, w_, h_, options, n_, &why, remoteIndex_))
      std::printf("[offload] Weft stays whole on the display card: %s\n", why.c_str());
    else
      std::printf("[offload] Weft whole: opening the card at %s (until it answers, Weft composes on the display card)%s\n",
                  remotePci_.empty() ? "the number given" : remotePci_.c_str(),
                  dev_->copyQueue() != VK_NULL_HANDLE ? "; the display card's crossings go on its copy engine" : "");
  } else if (!remotePci_.empty() || remoteIndex_ >= 0) {
    /* how long a flow is waited for before it is measured here: in batches the first generated frame is due at once, and is
       waited for as MAKO FG's is; filling to the refresh the flow has had a while to come, and the refresh does not wait */
    const char *byHand = std::getenv("ODYSSEYVK_OFFLOAD_WAIT_MS");
    manualFlowWait_ = byHand && *byHand;
    remoteWaitMs_ = byHand && *byHand ? std::max(0.0, std::atof(byHand)) : 10.0;
    remoteFillWaitMs_ = byHand && *byHand ? remoteWaitMs_ : 3.0;
    std::string why;
    /* (2.6.31) in batches, the picture shown while a flow is on its way: without it the flow is waited for, as before */
    if (!crearAnillo(held_, &why)) {
      std::printf("[offload] Weft: no image for the frame held while a flow comes (%s): each flow is waited for\n", why.c_str());
      destruir(held_), held_ = Img{};
    }
    if (!weft_.addAhead(waiting_.view, &why)) {
      std::printf("[offload] Weft's analysis stays on the display card: %s\n", why.c_str());
    } else if (!remote_.open(*dev_, weft_, remotePci_, w_, h_, options, &why, remoteIndex_)) {
      std::printf("[offload] Weft's analysis stays on the display card: %s\n", why.c_str());
    } else {
      std::printf("[offload] Weft: opening the card at %s for its analysis (until it answers, the flow is measured on the display card)\n",
                  remotePci_.empty() ? "the number given" : remotePci_.c_str());
    }
  }
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = dev_->queueFamily();
  if (vkCreateCommandPool(d, &pci, nullptr, &pool_) != VK_SUCCESS) return (err && (*err = "vkCreateCommandPool", true)), false;
  cbs_.resize(8), vallas_.resize(8);
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = pool_, cai.commandBufferCount = (uint32_t)cbs_.size();
  if (vkAllocateCommandBuffers(d, &cai, cbs_.data()) != VK_SUCCESS) return (err && (*err = "vkAllocateCommandBuffers", true)), false;
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
  for (VkFence &f : vallas_) vkCreateFence(d, &fci, nullptr, &f);
  /* (2.6.17) the card's clock around each buffer, for costMs(): only where this queue gives timestamps. Without them Weft
     works the same and the cost is not said */
  stamped_.assign(cbs_.size(), 0), costMs_ = 0.0, stampNs_ = 0.0, stampMask_ = 0;
  {
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(dev_->phys(), &props);
    uint32_t families = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(dev_->phys(), &families, nullptr);
    std::vector<VkQueueFamilyProperties> family(families);
    vkGetPhysicalDeviceQueueFamilyProperties(dev_->phys(), &families, family.data());
    const uint32_t bits = dev_->queueFamily() < families ? family[dev_->queueFamily()].timestampValidBits : 0;
    VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = (uint32_t)(2 * cbs_.size());
    if (bits > 0 && props.limits.timestampPeriod > 0.0f && vkCreateQueryPool(d, &qi, nullptr, &stamps_) == VK_SUCCESS)
      stampNs_ = (double)props.limits.timestampPeriod, stampMask_ = bits >= 64 ? ~0ull : (1ull << bits) - 1ull;
    else stamps_ = VK_NULL_HANDLE;
  }
  /* the inputs and the ring, to GENERAL once */
  VkCommandBuffer cb = cbs_[0];
  vkResetFences(d, 1, &vallas_[0]);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cb, &bi);
  std::vector<VkImageMemoryBarrier> bs;
  std::vector<Img> waiting = {waiting_, held_, trial_, lastReal_, beforeReal_};
  for (const std::vector<Img> *group : {&fuente_, &anillo_, &waiting, &depthIn_})
    for (const Img &i : *group) {
      if (!i.img) continue;
      VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
      b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
      b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = i.img;
      b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
      b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      bs.push_back(b);
    }
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, (uint32_t)bs.size(),
                       bs.data());
  vkEndCommandBuffer(cb);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1, si.pCommandBuffers = &cb;
  if (vkQueueSubmit(dev_->queue(), 1, &si, vallas_[0]) != VK_SUCCESS) return (err && (*err = "vkQueueSubmit", true)), false;
  if (fill_)
    std::printf("[weft] open on the viewer's card: %dx%d, filling to the screen's refresh (a frame for each one), flow %dx%d in %d levels\n", w_, h_,
                weft_.flowWidth(), weft_.flowHeight(), weft_.levels());
  else
    std::printf("[weft] open on the viewer's card: %dx%d, x%d, room for %u generated per real frame, flow %dx%d in %d levels\n", w_, h_, mult_, n_,
                weft_.flowWidth(), weft_.flowHeight(), weft_.levels());
  std::fflush(stdout);
  return true;
}

/* Weft's side of nuevoReal: everything in one command buffer on the viewer's queue, so there is nothing to wait for and
   nothing to bring later: what the viewer draws after this comes after it */
bool FgVideo::newRealWeft(const VkImg &src, double ahora, std::string *err, const std::vector<float> *times, frame_trace::Capture capture, gamedepth::Map &depth) {
  const VkDevice d = dev_->device();
  if (trialOn_ && trialCb_ == cbSig_ && !settle(trialAt_, true, err)) return false;   /* (2.7.5) its buffer comes round: the trial first */
  const size_t k = cbSig_;
  cbSig_ = (cbSig_ + 1) % cbs_.size();
  VkCommandBuffer cb = cbs_[k];
  if (vkWaitForFences(d, 1, &vallas_[k], VK_TRUE, 1000000000ull) != VK_SUCCESS) {
    if (err) *err = "Weft: the card did not finish in time";
    return false;
  }
  stampRead(k);
  vkResetFences(d, 1, &vallas_[k]);
  vkResetCommandBuffer(cb, 0);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cb, &bi);
  stampOpen(cb, k);
  const int newest = (int)(lote_ % 2);
  const Img &in = fuente_[(size_t)newest];
  const uint32_t same = VK_QUEUE_FAMILY_IGNORED;
  const VkImageMemoryBarrier pre[2] = {barrera(in.img, same, same, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT),
                                       barrera(src.img, same, same, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT)};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, pre);
  VkImageCopy c{};
  c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  c.extent = {(uint32_t)w_, (uint32_t)h_, 1};
  vkCmdCopyImage(cb, src.img, VK_IMAGE_LAYOUT_GENERAL, in.img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
  const VkImageMemoryBarrier post[2] = {barrera(in.img, same, same, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
                                        barrera(src.img, same, same, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT)};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 2, post);
  /* (3.0.28) Weft whole on the other card: the frame goes there (after this buffer, on the copy queue) and the generated frames
     come back. Not with ShaderBeam's moments (each refresh asks for its frame at once). Only the luminance is made here, so
     that if the other card stops the analysis comes back with its history */
  VkSemaphore readySignal = VK_NULL_HANDLE;
  const bool whole = !times && composeLive() && compose_.reserve(&readySignal);
  if (!whole && compose_.opened()) compose_.skip();
  /* (2.6.20) with the other card measuring the flow, only the luminance is made here; the flow comes later (bringWeft) */
  const bool away = !whole && (!budgetVideoFlow() || flowBudget_.probe(ahora)) && remoteLive();
  depthBefore(cb, k, newest, !away && !whole, depth);
  motionBefore(cb, k, !away && !whole);   /* (3.1.4) the game's vectors as the analysis's prior, and the last pair's verdict */
  if (away || whole) weft_.recordLuma(cb, newest);
  else weft_.recordAnalysis(cb, newest, overGame_);
  /* the first one only starts the history; the others generate the N between the previous real one and this */
  uint32_t count = std::min(n_, times ? (uint32_t)times->size() : (uint32_t)std::max(0, mult_ - 1));
  /* (3.0.12) adaptive: as many as this moment needs, up to the multiplier (0: the real frame alone, its analysis still made) */
  const bool adaptiveNow = adaptiveCount_ >= 0 && !times;
  if (adaptiveNow) count = std::min(count, (uint32_t)adaptiveCount_);
  adaptiveCount_ = -1;
  /* (3.1.4) fewer while the picture moves fast (game_motion.h, Guard): by the game's vectors of this pair when their units
     are known, by the flow of the pair before otherwise. Not with ShaderBeam's moments, which are its own */
  if (overGame_ && !times && lote_ > 0) {
    /* (3.6.30) with the flow measured on the other card, its speed comes from there: from the flow no turn brought (none of
       its batch was shown), or from the card that composes Weft whole. A speed that was last measured more than two real
       frames ago says nothing about this one: the guard is told it is not known (and ends its cap after four of those) */
    if (flowTicket_ && !flowHere_)
      if (const float there = remote_.speed(flowTicket_); there >= 0.0f) noteSpeed(there);
    if (compose_.opened()) {
      uint64_t measured = 0;
      const float there = compose_.speed(&measured);
      if (measured != composeSpeeds_ && there >= 0.0f) noteSpeed(there);
      composeSpeeds_ = measured;
    }
    float speed = speedAge_ <= 2 ? flowSpeed_ : -1.0f;
    if (speedAge_ < 1000) speedAge_++;
    if (fieldHere_ && fieldSteps_ > 0.0f && units_.known()) speed = gamemotion::speedOf(field_, units_.reading(), fieldSteps_);
    lastSpeed_ = speed;
    std::string said;
    count = (uint32_t)guard_.count((int)count, speed, &said);
    if (!said.empty()) std::printf("[weft] %s\n", said.c_str()), std::fflush(stdout);
  }
  // The guard above is the last reader of this field. Hand it to the
  // next pair's comparison without copying its vector array.
  motionAfter(cb, k, !away && !whole);
  fieldHere_ = false;
  /* (3.0.22) Mailbox locked to the refresh (fg_pacing.h, locked): the batch's points on the refresh's grid, each generated for its
     own moment, as many as the multiplier asks for (the batch's count plus its real frame) */
  std::vector<fgpacing::Slot> lockedPlan;
  const double lockStartAt = times ? ahora : std::max(ahora, batchStart_);
  lockClasses_ = lockOn_ && !manualMultiplier_ && !times && !whole && count > 0 && intervalo_ > 0.0
                     ? fgpacing::lockedClasses(1.0 / intervalo_, (int)count + 1, lockHz_, lockClasses_, lockDrawMs_)
                     : 0;
  if (lockClasses_ > 0 && lote_ > 0) {
    const double pitch = 1.0 / lockHz_ / (double)lockClasses_;
    lockedPlan = fgpacing::locked(lockStartAt, intervalo_, (int)count + 1, pitch, lockWatch_.offset() * pitch, lockClasses_, lockWatch_.keep());
    /* never more generated than the room Weft was opened with: the earliest go */
    auto made = [&] { return (uint32_t)std::count_if(lockedPlan.begin(), lockedPlan.end(), [](const fgpacing::Slot &slot) { return slot.frame >= 0; }); };
    while (!lockedPlan.empty() && made() > n_) lockedPlan.erase(lockedPlan.begin());
    uint32_t i = 0;
    for (fgpacing::Slot &slot : lockedPlan)
      if (slot.frame >= 0) slot.frame = (int)i++;
    count = made();
    if (lockedPlan.empty()) count = 0;
  }
  const bool generates = lote_ > 0 && count > 0;
  const bool paceSix = manualMultiplier_ == 6 && generates && !whole && !away && !times && count == 5 &&
                       !fill_ && refreshHz_ > 1.0 && intervalo_ > 0.0;
  if (!paceSix) six_ = {};
  const auto previous = traceInput_;
  tracePrevious_ = previous;
  traceInput_ = capture;
  /* (2.7.21) the batch before, which goes on until this one's beat (fgpacing::carry) */
  std::vector<fgpacing::Slot> planBefore;
  std::vector<VkImageView> batchBefore;
  planBefore.swap(plan_), batchBefore.swap(batch_);
  pending_.clear();
  dropFlow(flowTicket_);   /* the batch before never came to be shown: its flow is not wanted */
  owed_ = Owed{};
  flowHere_ = !away;
  /* (3.0.28) Weft whole there. The batch before's pictures stay while it is carried; the one before that is over, and it
     counts as missed if none of its pictures was shown. Each batch is shown a little later than it would be here: by what
     its first picture takes to come up (measured, and a few milliseconds more), so that the batch before goes on meanwhile
     (fgpacing::carry) and no turn waits */
  if (composeBefore_ && composeShownLast_ < composeBefore_) composeRow_++;
  else if (composeBefore_) composeRow_ = 0;
  compose_.forget(composeBefore_);
  composeBefore_ = composeTicket_, composeTicket_ = 0;
  if (whole) {
    const double first = compose_.figures().first;
    /* never a whole interval: the batch before must still be on when this one starts (fgpacing::carry keeps one batch) */
    if (first > 0.0) composeDelayMs_ = std::max(4.0, std::min(first + 2.0, 0.9 * intervalo_ * 1000.0));
  }
  const double composeStart = std::max(ahora + composeDelayMs_ / 1000.0, batchStart_);
  std::vector<int> kept;   /* (3.0.28) with Weft whole there, the generated frames that will be shown: the only ones composed */
  if (generates && whole) {
    const double start = composeStart;
    std::vector<double> dues;
    for (const fgpacing::Slot &slot : fgpacing::plan(start, intervalo_, (int)count)) dues.push_back(slot.due);
    // Only adaptive generation may trim remote work to the display rate.
    kept = offload::keptSlots(dues, adaptiveNow && refreshHz_ > 0.0 ? 1.0 / refreshHz_ : 0.0);
  }
  std::vector<VkImage> composeRings;
  std::vector<float> composeMoments;
  if (generates) {
    const uint64_t batch = capture.sequence ? ++traceBatch_ : 0;
    std::vector<float> moments;
    std::vector<size_t> ring;
    std::vector<float> lockedAt;
    for (const fgpacing::Slot &slot : lockedPlan)
      if (slot.frame >= 0) lockedAt.push_back(slot.at);
    for (uint32_t i = 0; i < count; i++) {
      if (whole && std::find(kept.begin(), kept.end(), (int)i) == kept.end()) continue;
      moments.push_back(times ? (*times)[i] : i < lockedAt.size() ? lockedAt[i] : (float)(i + 1) / (float)(count + 1));
      const size_t a = anilloSig_;
      anilloSig_ = (anilloSig_ + 1) % anillo_.size();
      ring.push_back(a);
      anillo_[a].identity = {batch, i, previous, capture};
      batch_.push_back(anillo_[a].view);
    }
    if (whole) {
      for (size_t a : ring) composeRings.push_back(anillo_[a].img);
      composeMoments = moments;
    } else if (away) {
      owed_.any = true, owed_.newest = newest, owed_.moments = moments, owed_.ring = ring;
      /* (2.6.31) what the turns show until the flow is in: the real frame before this one, which the other input still holds */
      if (held_.img) {
        recordCopy(cb, fuente_[(size_t)(1 - newest)].img, held_.img);
        held_.identity = {0, 0, previous, previous};
        heldReady_ = true;
      }
    } else {
      recordBatch(cb, newest, moments, ring);
    }
    const double start = whole ? composeStart : lockStartAt;
    if (whole) {
      /* (3.0.28) Weft whole there: only the kept ones, numbered as they are in the batch's ring (not locked to the refresh) */
      std::vector<fgpacing::Slot> only;
      for (const fgpacing::Slot &slot : fgpacing::plan(start, intervalo_, (int)count, times)) {
        if (slot.frame < 0) {
          only.push_back(slot);
          continue;
        }
        const auto at = std::find(kept.begin(), kept.end(), slot.frame);
        if (at != kept.end()) only.push_back({slot.due, (int)(at - kept.begin()), false});
      }
      plan_ = fgpacing::carry(planBefore, ahora, start, only);
    } else if (paceSix) {
      plan_ = six_.begin(planBefore, long(lote_), ahora, start, intervalo_, refreshHz_);
    } else if (!lockedPlan.empty()) {
      plan_ = fgpacing::carry(planBefore, ahora, fgpacing::lockedStart(lockedPlan, start), lockedPlan);
    } else {
      // Remote composition and locked Mailbox have their own queue. Never
      // change the caller's sample times or the source cadence estimate.
      const double delivery = overGame_ && !times && !away && !fill_
                                  ? fgpacing::latencyInterval(intervalo_, (int)count, latencyHz_)
                                  : intervalo_;
      plan_ = fgpacing::carry(planBefore, ahora, start, fgpacing::plan(start, delivery, (int)count, times));
    }
    beforeFrom_ = planFrom_, beforeTo_ = planTo_, beforeCount_ = planCount_;
    planFrom_ = realBeforeAt_, planTo_ = ultimoReal_, planCount_ = (int)count;
  } else if (adaptiveNow && lote_ > 0) {
    /* (3.0.12) a real-only frame of the adaptive target: a plan of the real frame alone, so the view goes to it (an empty
       plan keeps the last view, which would be the batch before's last generated frame), on the beat as a batch would */
    const double start = std::max(ahora, batchStart_);
    plan_ = fgpacing::carry(planBefore, ahora, start, {fgpacing::Slot{start, -1, false}});
  }
  batchBefore_.clear();
  bool carryReal = false;
  for (const auto &slot : plan_) {
    if (!slot.before) continue;
    if (slot.frame < 0) carryReal = true;
    else if (batchBefore_.empty()) batchBefore_.swap(batchBefore);
  }
  if (carryReal && beforeReal_.img) {
    // The pending tail uses the very same original as the previous trial.
    // Move ownership of its image, view and identity together.
    if (lastRealBatch_ == lote_) {
      std::swap(beforeReal_, lastReal_);
      lastRealBatch_ = -1;
    } else {
      recordCopy(cb, fuente_[(size_t)(1 - newest)].img, beforeReal_.img);
      beforeReal_.identity = {0, 0, previous, previous};
    }
  }
  heldFrom_ = -1.0;
  stampClose(cb, k, generates && !away && !whole ? (int)count : 0);
  vkEndCommandBuffer(cb);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1, si.pCommandBuffers = &cb;
  if (readySignal) si.signalSemaphoreCount = 1, si.pSignalSemaphores = &readySignal;
  if (vkQueueSubmit(dev_->queue(), 1, &si, vallas_[k]) != VK_SUCCESS) {
    if (err) *err = "Weft: vkQueueSubmit";
    return false;
  }
  if (manualMultiplier_ && !times) {
    if (whole) production_ = {};  // no local completion fence for a remote composition
    else production_.submitted(k, 1, generates && !away ? int(count) : 0);
  }
  /* after the buffer that made it: the luminance's read-back, and the other card's turn */
  if (away) flowTicket_ = remote_.send(weft_.lumaImage(newest), newest, overGame_);
  else if (remote_.opened()) remote_.skip();
  if (whole) {
    composeTicket_ = compose_.send(fuente_[(size_t)newest].img, newest, composeMoments, composeRings, overGame_);
    if (!composeTicket_ && generates) {
      /* nothing will come of this batch (the frame before did not go there): the real frame alone, on its beat */
      batch_.clear();
      plan_ = fgpacing::carry(planBefore, ahora, composeStart, {fgpacing::Slot{composeStart, -1, false}});
    }
  }
  lote_++;
  // Commands already refer to the underlying images. Recycle the old
  // holder as the next trial only when the viewer isn't still showing it.
  // The queue orders its previous reads before the next transfer write.
  if (src.img == trial_.img && lastReal_.view != ultimaVista_) {
    std::swap(trial_, lastReal_);
    lastReal_.identity = {0, 0, capture, capture};
    lastRealBatch_ = lote_;
  }
  return true;
}

/* ---- (3.1.4) the game's motion vectors (game_motion.h) ---- */
void FgVideo::gameMotion(bool overGame, const gamemotion::Field *field, float steps, bool guard) {
  overGame_ = overGame;
  if (guard != guardWanted_ || guard != guard_.enabled()) guard_.enable(guard);
  guardWanted_ = guard;
  fieldHere_ = overGame && field && field->valid() && steps > 0.0f;
  if (fieldHere_) field_ = *field, fieldSteps_ = steps;
}

/* ---- (3.2.22) the game's depth of each real frame (game_depth_reader.h) ---- */
void FgVideo::gameDepth(const gamedepth::Map *map) {
  if (map && map->seq && map->near.size() == (size_t)gamedepth::kMapW * gamedepth::kMapH) depthMap_ = *map;
  else depthMap_.seq = 0;
}

/* Weft's two depth inputs: one byte a point, the reader's size, in GENERAL like the frames */
bool FgVideo::openDepth(std::string *err) {
  const VkDevice d = dev_->device();
  depthIn_.assign(2, Img{});
  for (Img &im : depthIn_) {
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D, ci.format = VK_FORMAT_R8_UNORM;
    ci.extent = {(uint32_t)gamedepth::kMapW, (uint32_t)gamedepth::kMapH, 1}, ci.mipLevels = 1, ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkMemoryRequirements mr{};
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    if (vkCreateImage(d, &ci, nullptr, &im.img) != VK_SUCCESS) return (err && (*err = "vkCreateImage (Weft's depth input)", true)), false;
    vkGetImageMemoryRequirements(d, im.img, &mr);
    ai.allocationSize = mr.size, ai.memoryTypeIndex = tipoMemoria(dev_->phys(), mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(d, &ai, nullptr, &im.mem) != VK_SUCCESS || vkBindImageMemory(d, im.img, im.mem, 0) != VK_SUCCESS)
      return (err && (*err = "out of video memory (Weft's depth input)", true)), false;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = im.img, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = ci.format, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(d, &vi, nullptr, &im.view) != VK_SUCCESS) return (err && (*err = "vkCreateImageView (Weft's depth input)", true)), false;
  }
  return true;
}

/* before the analysis of a new real frame, in its command buffer `k`: its depth map, if the viewer handed one in for it
   (gameDepth), uploaded into the input the frame's slot reads, and Weft told whether this frame has one. A map is one
   frame's: the next real frame needs its own. `local`: the analysis is made here, in this buffer; with it on another card
   (weft_remote.h, weft_compose.h) no depth goes there, and none is used here either, so that the picture does not depend
   on which card answered */
void FgVideo::depthBefore(VkCommandBuffer cb, size_t k, int slot, bool local, gamedepth::Map &map) {
  const bool here = map.seq != 0;
  map.seq = 0;
  weft_.useDepth(false);
  if (!local || !overGame_ || !here || depthIn_.size() != 2) return;
  if (depthUp_.size() != cbs_.size()) {
    for (HostBuffer &b : depthUp_) dropBuffer(b);
    depthUp_.assign(cbs_.size(), HostBuffer{});
  }
  const VkDeviceSize bytes = (VkDeviceSize)gamedepth::kMapW * gamedepth::kMapH;
  if (!hostBuffer(depthUp_[k], bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false, nullptr)) return;
  std::memcpy(depthUp_[k].map, map.near.data(), (size_t)bytes);
  const VkImage to = depthIn_[(size_t)(slot & 1)].img;
  const uint32_t same = VK_QUEUE_FAMILY_IGNORED;
  const VkImageMemoryBarrier pre = barrera(to, same, same, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
  VkBufferImageCopy c{};
  c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)gamedepth::kMapW, (uint32_t)gamedepth::kMapH, 1};
  vkCmdCopyBufferToImage(cb, depthUp_[k].buf, to, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
  const VkImageMemoryBarrier post = barrera(to, same, same, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
  weft_.useDepth(true, map.pid, map.late == 0);
  if (map.late) depthLate_++;
  if (depthUsed_++ == 0) {
    std::printf("[weft] first real frame analysed with the game's own depth (pid %d, %ux%u, %s, %s)\n", map.pid, map.sourceW, map.sourceH,
                map.origin == 1 ? "the game's most used depth buffer" : "the depth the game hands DLSS", map.late ? "one game frame late" : "in step");
    std::fflush(stdout);
  }
}

FgVideo::MotionFigures FgVideo::motionFigures() const {
  MotionFigures f;
  f.priors = priorsUsed_, f.judged = pairsJudged_, f.capped = guard_.cappedFrames(), f.units = units_.index(), f.capping = guard_.capping(), f.speed = lastSpeed_;
  return f;
}

bool FgVideo::hostBuffer(HostBuffer &b, VkDeviceSize size, VkBufferUsageFlags usage, bool cached, std::string *err) {
  if (b.buf) return true;
  const VkDevice d = dev_->device();
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = size, bi.usage = usage, bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (vkCreateBuffer(d, &bi, nullptr, &b.buf) != VK_SUCCESS) return b.buf = VK_NULL_HANDLE, (err && (*err = "vkCreateBuffer (Weft's motion)", true)), false;
  VkMemoryRequirements mr;
  vkGetBufferMemoryRequirements(d, b.buf, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size;
  const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  ai.memoryTypeIndex = cached ? tipoMemoria(dev_->phys(), mr.memoryTypeBits, host | VK_MEMORY_PROPERTY_HOST_CACHED_BIT) : UINT32_MAX;
  if (ai.memoryTypeIndex == UINT32_MAX) ai.memoryTypeIndex = tipoMemoria(dev_->phys(), mr.memoryTypeBits, host);
  if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(d, &ai, nullptr, &b.mem) != VK_SUCCESS || vkBindBufferMemory(d, b.buf, b.mem, 0) != VK_SUCCESS ||
      vkMapMemory(d, b.mem, 0, VK_WHOLE_SIZE, 0, &b.map) != VK_SUCCESS) {
    dropBuffer(b);
    if (err) *err = "no memory for Weft's motion";
    return false;
  }
  return true;
}

void FgVideo::dropBuffer(HostBuffer &b) {
  if (dev_ && dev_->ok()) {
    if (b.map) vkUnmapMemory(dev_->device(), b.mem);
    if (b.buf) vkDestroyBuffer(dev_->device(), b.buf, nullptr);
    if (b.mem) vkFreeMemory(dev_->device(), b.mem, nullptr);
  }
  b = HostBuffer{};
}

/* before the analysis of a new real frame, in its command buffer `k` (whose fence was just waited for):
     1. the last pair's coarse flow, if its buffer is done: compared with the game's field it was measured with, a vote on
        the units (game_motion.h, Units), and its speed for the guard when there are no vectors;
     2. this pair's prior, if the units are known: the field as UV backward motion, uploaded into Weft's prior image */
void FgVideo::motionBefore(VkCommandBuffer cb, size_t k, bool local) {
  if (readbackPending_ && readback_.map && (readbackCb_ == k || vkGetFenceStatus(dev_->device(), vallas_[readbackCb_]) == VK_SUCCESS)) {
    readbackPending_ = false;
    const int lw = weft_.levelWidth(readbackLevel_), lh = weft_.levelHeight(readbackLevel_);
    const uint16_t *half = (const uint16_t *)readback_.map;
    if (judgedSteps_ <= 0.0f || !judgedField_.valid()) {
      noteSpeed(gamemotion::speedOfFlowHalf(half, lw, lh, true));
    } else {
      // Both the speed and the game's field use only the backward flow.
      std::vector<float> flow((size_t)lw * lh * 4);
      for (size_t i = 2; i < flow.size(); i += 4) {
        flow[i] = gamemotion::halfToFloat(half[i]);
        flow[i + 1] = gamemotion::halfToFloat(half[i + 1]);
      }
      noteSpeed(gamemotion::speedOfFlow(flow.data(), lw, lh));
      const char *said = nullptr;
      if (units_.compare(judgedField_, judgedSteps_, flow.data(), lw, lh, &said)) pairsJudged_++;
      if (said) {
        const gamemotion::Reading r = units_.reading();
        if (units_.known())
          std::printf("[weft] the game's motion vectors are in %s%s%s (%ux%u, learnt from Weft's own flow): from now on they guide it\n", gamemotion::unitName(r.unit),
                      r.sx < 0 ? ", x reversed" : "", r.sy < 0 ? ", y reversed" : "", judgedField_.renderW, judgedField_.renderH);
        else
          std::printf("[weft] the game's motion vectors stopped agreeing with the picture (7 of the last 10 pairs): Weft goes on with its own flow until they are learnt again\n");
        std::fflush(stdout);
      }
    }
  }
  weft_.usePrior(false);
  if (!local || !overGame_ || !fieldHere_ || !units_.known() || !weft_.priorImage()) return;
  if (priorUp_.size() != cbs_.size()) {
    for (HostBuffer &b : priorUp_) dropBuffer(b);
    priorUp_.assign(cbs_.size(), HostBuffer{});
  }
  if (!hostBuffer(priorUp_[k], (VkDeviceSize)Weft::kPriorW * Weft::kPriorH * 8, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false, nullptr)) return;
  gamemotion::prior(field_, units_.reading(), fieldSteps_, Weft::kPriorW, Weft::kPriorH, priorBytes_);
  std::memcpy(priorUp_[k].map, priorBytes_.data(), priorBytes_.size() * 2);
  weft_.recordFirst(cb);
  const uint32_t same = VK_QUEUE_FAMILY_IGNORED;
  const VkImageMemoryBarrier pre = barrera(weft_.priorImage(), same, same, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
  VkBufferImageCopy c{};
  c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)Weft::kPriorW, (uint32_t)Weft::kPriorH, 1};
  vkCmdCopyBufferToImage(cb, priorUp_[k].buf, weft_.priorImage(), VK_IMAGE_LAYOUT_GENERAL, 1, &c);
  const VkImageMemoryBarrier post = barrera(weft_.priorImage(), same, same, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
  weft_.usePrior(true);
  priorsUsed_++;
  if (priorsUsed_ == 1) std::printf("[weft] first real frame analysed with the game's motion vectors\n"), std::fflush(stdout);
}

/* after the analysis (made here): its coarse flow, read back for the next real frame's motionBefore */
void FgVideo::motionAfter(VkCommandBuffer cb, size_t k, bool local) {
  if (!local || !overGame_) return;
  recordFlowReadBack(cb, k);
  /* the field this pair's flow is to be compared with: while the units are not known, the flow was measured without it */
  if (readbackPending_ && readbackCb_ == k && fieldHere_) {
    std::swap(judgedField_, field_);
    judgedSteps_ = fieldSteps_;
  }
}

/* the coarse flow of the analysis just recorded in `cb` (buffer `k`), into ordinary memory: its speed is read by the next
   real frame's motionBefore. No field to compare it with unless motionAfter names one */
void FgVideo::recordFlowReadBack(VkCommandBuffer cb, size_t k) {
  readbackLevel_ = weft_.coarseLevel();
  const int lw = weft_.levelWidth(readbackLevel_), lh = weft_.levelHeight(readbackLevel_);
  if (readbackLevel_ < 0 || lw <= 0 || lh <= 0) return;
  if (!hostBuffer(readback_, (VkDeviceSize)lw * lh * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, nullptr)) return;
  VkBufferImageCopy c{};
  c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)lw, (uint32_t)lh, 1};
  vkCmdCopyImageToBuffer(cb, weft_.levelFlow(readbackLevel_), VK_IMAGE_LAYOUT_GENERAL, readback_.buf, 1, &c);
  VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  host.srcQueueFamilyIndex = host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, host.buffer = readback_.buf, host.size = VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &host, 0, nullptr);
  readbackPending_ = true, readbackCb_ = k;
  judgedSteps_ = 0.0f;  // Keep the storage for the next field even across a gap.
}

// Wait for prior use of the ring slots. The final Weft::run barrier then
// publishes the compute writes to the compositor, effects and transfers.
static void reuseRing(VkCommandBuffer cb) {
  VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       0, 1, &b, 0, nullptr, 0, nullptr);
}

/* the generated frames of a batch, each at its moment */
void FgVideo::recordBatch(VkCommandBuffer cb, int newest, const std::vector<float> &moments, const std::vector<size_t> &ring) {
  const uint32_t same = VK_QUEUE_FAMILY_IGNORED;
  if (directRing_) {
    if (ring.empty()) return;
    reuseRing(cb);
    for (size_t i = 0; i < ring.size(); ++i) weft_.recordGenerate(cb, newest, moments[i], (uint32_t)ring[i], overGame_);
    return;
  }
  std::vector<VkImageMemoryBarrier> take, give;
  for (size_t i = 0; i < ring.size(); i++) {
    weft_.recordGenerate(cb, newest, moments[i], (uint32_t)i, overGame_);
    take.push_back(barrera(anillo_[ring[i]].img, same, same, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT));
    give.push_back(barrera(anillo_[ring[i]].img, same, same, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT));
  }
  if (ring.empty()) return;
  VkImageCopy c{};
  c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  c.extent = {(uint32_t)w_, (uint32_t)h_, 1};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, (uint32_t)take.size(),
                       take.data());
  for (size_t i = 0; i < ring.size(); i++)
    vkCmdCopyImage(cb, weft_.output((uint32_t)i), VK_IMAGE_LAYOUT_GENERAL, anillo_[ring[i]].img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, (uint32_t)give.size(),
                       give.data());
}

/* ---- (2.6.20) Weft's analysis on another card (weft_remote.h) ---- */
/* whether the other card measures the flow now. It also says, once each, that it came up or why it will not */
bool FgVideo::remoteLive() {
  if (pauseVideoHelper_ || !remote_.opened()) return false;
  if (std::string why; remote_.failed(&why)) {
    std::printf("[offload] Weft's analysis stays on the display card: %s\n", why.c_str());
    std::fflush(stdout);
  }
  if (!remote_.working()) return false;
  if (!remoteSaid_) {
    remoteSaid_ = true;
    std::printf("[offload] Weft's analysis on the %s: each real frame's luminance goes (%dx%d, %.1f MB) and its flow comes back once (%dx%d, %.1f MB); "
                "the generated frames are composed, woven and presented on the display card. %s\n",
                remote_.cardName().c_str(), weft_.lumaWidth(), weft_.lumaHeight(), (double)weft_.lumaWidth() * weft_.lumaHeight() * 2.0 / 1e6,
                weft_.flowWidth(), weft_.flowHeight(), (double)weft_.flowWidth() * weft_.flowHeight() * 8.0 / 1e6,
                remote_.sharesMemory() ? "Both cards take the same ordinary memory: nothing is copied between them"
                                       : "The cards do not take the same ordinary memory: each crossing is copied once in between");
    std::fflush(stdout);
  }
  return true;
}

/* (3.0.28) whether the other card composes Weft whole now. It also says, once each, that it came up or why it will not, and
   gives the composing back to this card when no picture of 120 batches in a row came in time */
bool FgVideo::composeLive() {
  if (!compose_.opened()) return false;
  if (std::string why; compose_.failed(&why)) {
    std::printf("[offload] Weft stays whole on the display card: %s\n", why.c_str());
    std::fflush(stdout);
  }
  if (!compose_.working()) return false;
  if (composeRow_ >= 120) {
    const WeftCompose::Figures f = compose_.figures();
    std::printf("[offload] Weft whole goes back to the display card: no picture of the last 120 batches came in time from the %s "
                "(the first one %.1f ms after its frame; %.1f ms there)\n",
                compose_.cardName().c_str(), f.first, f.there);
    std::fflush(stdout);
    compose_.close(true);
    composeTicket_ = composeBefore_ = 0, composeRow_ = 0;
    return false;
  }
  if (!composeSaid_) {
    composeSaid_ = true;
    std::printf("[offload] Weft whole on the %s: each real frame goes (%dx%d, %.1f MB) and only the generated frames that will be shown come "
                "back, at most one per refresh (%.0f Hz). %s. %s\n",
                compose_.cardName().c_str(), w_, h_, (double)w_ * h_ * 4.0 / 1e6, refreshHz_,
                compose_.copyEngine() ? "The display card's side goes on its copy engine" : "The display card's side goes on its own queue",
                compose_.sharesMemory() ? "Both cards take the same ordinary memory: nothing is copied between them"
                                        : "The cards do not take the same ordinary memory: each crossing is copied once in between");
    std::fflush(stdout);
  }
  return true;
}

void FgVideo::dropFlow(uint64_t &ticket) {
  if (ticket) remote_.forget(ticket);
  ticket = 0;
}

/* The flow of the engine's pair, where recordGenerate reads it. The other card's is waited for up to `waitMs` and uploaded
   (a submission of its own, ahead of `cb` on the queue); if it does not come, or none was promised, it is measured here in
   `cb`, from the luminance this card made of both frames */
void FgVideo::flowIn(VkCommandBuffer cb, size_t k, int newest, double waitMs, double now) {
  if (flowHere_) return;
  flowHere_ = true;
  /* (3.6.30) the guard against fast motion goes by this pair's speed whoever measured its flow (batches over a game) */
  const bool guarded = overGame_ && !fill_;
  if (flowTicket_) {
    // In automatic video mode spend no extra refresh on a late
    // helper. The local fallback uses this pair's luminance.
    const bool automatic = now >= 0.0 && budgetVideoFlow();
    const bool ready = remote_.wait(flowTicket_, automatic ? 0.0 : waitMs) == WeftRemote::State::Ready;
    if (ready && guarded)
      if (const float there = remote_.speed(flowTicket_); there >= 0.0f) noteSpeed(there);
    const bool came = ready && remote_.receive(flowTicket_, weft_.flowImage());
    if (!came) remote_.forget(flowTicket_);
    flowTicket_ = 0;
    if (automatic && flowBudget_.record(now, came)) {
      lateRow_ = 0;
      std::printf("[offload] Weft video: at least half of 96 flows missed their deadline, measuring locally for %d s\n", flowBudget_.cooldownSeconds());
      std::fflush(stdout);
    }
    if (came) {
      remoteUsed_++, lateRow_ = 0;
      return;
    }
    remoteLate_++, lateRow_++;
    /* it never comes in time: the other card (or its link) cannot keep up with these frames, and sending them is only
       work. Said once, and the analysis stays here for as long as this is open */
    if (lateRow_ == 120) {
      const WeftRemote::Figures f = remote_.figures();
      std::printf("[offload] Weft's analysis goes back to the display card: the flow of the last 120 real frames did not come in time from the %s "
                  "(%.1f ms each: %.1f on the display card, %.1f there and back)\n",
                  remote_.cardName().c_str(), f.total, f.here, f.there);
      std::fflush(stdout);
      aheadTicket_ = 0, aheadSent_ = false;
      remote_.close(true);
    }
  }
  weft_.recordFlow(cb, newest, overGame_);
  if (guarded) recordFlowReadBack(cb, k);
}

/* in batches, with the other card: the generated frames of the last real one, now that one of them is to be shown */
bool FgVideo::bringWeft(std::string *err) {
  if (!owed_.any) return true;
  owed_.any = false;
  size_t k = 0;
  VkCommandBuffer cb = beginOwn(&k, err);
  if (!cb) return false;
  flowIn(cb, k, owed_.newest, bringWaitMs_ >= 0.0 ? bringWaitMs_ : remoteWaitMs_, ultimoReal_);
  bringWaitMs_ = -1.0;
  recordBatch(cb, owed_.newest, owed_.moments, owed_.ring);
  if (!submitOwn(k, err, (int)owed_.ring.size())) return false;
  if (manualMultiplier_) production_.submitted(k, 0, (int)owed_.ring.size());
  return true;
}

/* (2.6.31) the batch owed is still waiting for its flow from the other card, and the wait it is given is not over: the turn
   goes on with the frame before (vista). Looking does not wait */
bool FgVideo::flowPending(double ahora) {
  if (budgetVideoFlow() || !owed_.any || flowHere_ || !flowTicket_ || !heldReady_ || !held_.view) return false;
  if (remote_.wait(flowTicket_, 0.0) != WeftRemote::State::Late) return false;
  return (ahora - heldFrom_) * 1000.0 < remoteWaitMs_;
}

/* ---- Weft filling to the refresh (fg_pacing.h, Filler) ---- */
VkCommandBuffer FgVideo::beginOwn(size_t *k, std::string *err) {
  const VkDevice d = dev_->device();
  if (trialOn_ && trialCb_ == cbSig_ && !settle(trialAt_, true, err)) return VK_NULL_HANDLE;   /* (2.7.5) as in newRealWeft */
  *k = cbSig_;
  cbSig_ = (cbSig_ + 1) % cbs_.size();
  if (vkWaitForFences(d, 1, &vallas_[*k], VK_TRUE, 1000000000ull) != VK_SUCCESS) {
    if (err) *err = "Weft: the card did not finish in time";
    return VK_NULL_HANDLE;
  }
  stampRead(*k);
  vkResetFences(d, 1, &vallas_[*k]);
  vkResetCommandBuffer(cbs_[*k], 0);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cbs_[*k], &bi);
  stampOpen(cbs_[*k], *k);
  return cbs_[*k];
}

/* (2.6.17) what buffer k cost the last time it was used, into costMs(). Its fence has been waited for: its two timestamps are
   there. Both are taken once everything before them has finished, so the first one does not count the viewer's own drawing
   queued ahead of it */
void FgVideo::stampRead(size_t k) {
  production_.completed(k);
  if (!stamps_ || k >= stamped_.size() || stamped_[k] <= 0) return;
  uint64_t t[2] = {0, 0};
  const int made = stamped_[k];
  stamped_[k] = 0;
  if (vkGetQueryPoolResults(dev_->device(), stamps_, (uint32_t)(2 * k), 2, sizeof t, t, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return;
  const double ms = (double)((t[1] - t[0]) & stampMask_) * stampNs_ / 1e6 / (double)made;
  if (ms <= 0.0 || ms > 1000.0) return;   /* a clock that wrapped or was reset: not a measure */
  costMs_ = costMs_ > 0.0 ? costMs_ * 0.85 + ms * 0.15 : ms;
}
const fgpacing::Production &FgVideo::production(double now) {
  if (!manualMultiplier_ || !dev_ || !production_.due(now)) return production_;
  for (size_t k = 0; k < vallas_.size(); ++k)
    if (production_.waiting(k) && vkGetFenceStatus(dev_->device(), vallas_[k]) == VK_SUCCESS)
      production_.completed(k);
  production_.sample(now);
  return production_;
}
void FgVideo::stampOpen(VkCommandBuffer cb, size_t k) {
  if (!stamps_) return;
  vkCmdResetQueryPool(cb, stamps_, (uint32_t)(2 * k), 2);
  vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, stamps_, (uint32_t)(2 * k));
}
void FgVideo::stampClose(VkCommandBuffer cb, size_t k, int made) {
  if (!stamps_ || k >= stamped_.size()) return;
  stamped_[k] = std::max(0, made);
  if (made > 0) vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, stamps_, (uint32_t)(2 * k + 1));
}

bool FgVideo::submitOwn(size_t k, std::string *err, int made) {
  stampClose(cbs_[k], k, made);
  vkEndCommandBuffer(cbs_[k]);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1, si.pCommandBuffers = &cbs_[k];
  if (vkQueueSubmit(dev_->queue(), 1, &si, vallas_[k]) == VK_SUCCESS) return true;
  if (err) *err = "Weft: vkQueueSubmit";
  return false;
}

/* a whole image to another of the same size, both in GENERAL and both left readable */
void FgVideo::recordCopy(VkCommandBuffer cb, VkImage from, VkImage to) {
  const uint32_t same = VK_QUEUE_FAMILY_IGNORED;
  const VkImageMemoryBarrier pre[2] = {barrera(to, same, same, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT),
                                       barrera(from, same, same, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT)};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, pre);
  VkImageCopy c{};
  c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  c.extent = {(uint32_t)w_, (uint32_t)h_, 1};
  vkCmdCopyImage(cb, from, VK_IMAGE_LAYOUT_GENERAL, to, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
  const VkImageMemoryBarrier post[2] = {barrera(to, same, same, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
                                        barrera(from, same, same, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT)};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 2, post);
}

void FgVideo::recordPromote(VkCommandBuffer cb, size_t k) {
  tracePrevious_ = traceInput_;
  traceInput_ = waiting_.identity.current;
  const int slot = (int)(lote_ % 2);
  depthBefore(cb, k, slot, !aheadSent_, waitingDepth_);
  recordCopy(cb, waiting_.img, fuente_[(size_t)slot].img);
  dropFlow(flowTicket_);   /* the pair before is over; a flow of its own that was never needed is not wanted */
  if (aheadSent_) {
    /* (2.6.20) its luminance went to the other card when it arrived: its flow is on its way or here already (flowIn) */
    weft_.recordLuma(cb, slot);
    flowTicket_ = aheadTicket_, flowHere_ = false;
    aheadTicket_ = 0, aheadSent_ = false;
  } else {
    weft_.recordAnalysis(cb, slot, overGame_);
    flowHere_ = true;
  }
  lote_++;
}

/* a real frame, filling: the first two go straight to the engine; the others wait until the picture reaches the end of the
   pair the engine holds (the Filler says when), because the frames between the two before it are still being made */
bool FgVideo::newRealFill(const VkImg &src, double ahora, std::string *err, frame_trace::Capture capture) {
  const fgpacing::Filler::Arrival a = filler_.arrived(ahora);
  if (filler_.newest >= 0) fillTimes_[filler_.newest % 64] = ahora;
  // Keep remote_.skip() below while local so no flow spans a gap.
  const bool away = (!budgetVideoFlow() || flowBudget_.probe(ahora)) && remoteLive();
  // A settled video probe already owns the full original. Once the previous
  // waiting image is promoted, the queue orders its reads before reuse as
  // the next probe. Never rotate a view bound for the remote helper, even
  // when the helper is temporarily inactive.
  const bool recycle = !a.direct && src.img == trial_.img && directRing_ &&
                       remotePci_.empty() && remoteIndex_ < 0 && !away;
  size_t k = 0;
  VkCommandBuffer cb = VK_NULL_HANDLE;
  if (!recycle || a.promote) {
    cb = beginOwn(&k, err);
    if (!cb) return false;
  }
  if (a.promote) recordPromote(cb, k);
  const int slot = (int)(lote_ % 2);   /* the one this frame takes: now, or when its turn comes */
  if (a.direct) {
    tracePrevious_ = traceInput_;
    traceInput_ = capture;
    depthBefore(cb, k, slot, !away, depthMap_);
    recordCopy(cb, src.img, fuente_[(size_t)slot].img);
    dropFlow(flowTicket_);
    if (away) weft_.recordLuma(cb, slot);
    else weft_.recordAnalysis(cb, slot, overGame_);
    flowHere_ = !away;
    lote_++;
  } else {
    if (recycle) std::swap(trial_, waiting_);
    else recordCopy(cb, src.img, waiting_.img);
    waiting_.identity = {0, 0, capture, capture};
    if (away) depthMap_.seq = 0;
    std::swap(waitingDepth_, depthMap_);
    depthMap_.seq = 0;
    /* it waits its turn, and its flow is measured meanwhile: its luminance goes to the other card now */
    dropFlow(aheadTicket_);
    aheadSent_ = away;
    if (away) weft_.recordAheadLuma(cb);
  }
  if (cb && !submitOwn(k, err)) return false;
  if (away && a.direct) flowTicket_ = remote_.send(weft_.lumaImage(slot), slot, overGame_);
  else if (away) aheadTicket_ = remote_.send(weft_.aheadLumaImage(), slot, overGame_);
  else if (remote_.opened()) remote_.skip();
  return true;
}

VkImageView FgVideo::vistaRefresh(double ahora, double refreshHz, bool *cambio, int every, int ceiling, bool mailbox, double targetHz) {
  if (cambio) *cambio = false;
  if (!fill_ || !weft_.ready()) return VK_NULL_HANDLE;
  if (std::string e; !settle(ahora, false, &e)) return ultimaVista_;   /* (2.7.5) the frame that came last turn, if its rows are back */
  if (!(targetHz > 0) && !filler_.fills(refreshHz / (double)std::max(1, every))) {   /* nothing to fill: the real frames, as they come */
    if (cambio) *cambio = ultimaVista_ != VK_NULL_HANDLE;
    return ultimaVista_ = VK_NULL_HANDLE;
  }
  const fgpacing::Filler::Turn turn = filler_.turn(ahora, refreshHz, every, ceiling, mailbox, targetHz);
  if (!turn.fresh) return ultimaVista_;
  // The refresh filler can keep returning the same endpoint after the
  // player stops. Reuse it instead of copying a new ring slot every turn.
  const double picture = fgpacing::fillPicture(turn, filler_.held);
  const bool reuse = ultimaVista_ && (picture == lastFillPicture_ || ((!overGame_ || targetHz > 0) && priority_.spare(turn)));
  if (!turn.promote && reuse) return ultimaVista_;
  std::string e;
  size_t k = 0;
  VkCommandBuffer cb = beginOwn(&k, &e);
  if (!cb) return ultimaVista_;
  if (turn.promote) recordPromote(cb, k);
  // A repeated endpoint can cross from the newer image of one pair
  // to the older image of the next. Promote the pair without a copy,
  // a different ring slot or a second count for that same original.
  if (reuse) {
    submitOwn(k, &e);
    return ultimaVista_;
  }
  const int newest = (int)((lote_ + 1) % 2);   /* the slot the engine's newest frame went to */
  const size_t a = anilloSig_;
  anilloSig_ = (anilloSig_ + 1) % anillo_.size();
  if (turn.kind == fgpacing::Filler::Between) {
    flowIn(cb, k, newest, remoteFillWaitMs_, ahora);   /* (2.6.20) the other card's flow for this pair, if it is the one measuring */
    if (directRing_) reuseRing(cb);
    weft_.recordGenerate(cb, newest, turn.t, directRing_ ? (uint32_t)a : 0, overGame_);
    if (!directRing_) recordCopy(cb, weft_.output(0), anillo_[a].img);
  } else {
    recordCopy(cb, fuente_[(size_t)(turn.kind == fgpacing::Filler::Newer ? newest : 1 - newest)].img, anillo_[a].img);
  }
  if (!submitOwn(k, &e, turn.kind == fgpacing::Filler::Between ? 1 : 0)) return ultimaVista_;
  lastFillPicture_ = picture;
  fillOriginal_ = turn.kind != fgpacing::Filler::Between;
  if (fillOriginal_) {
    const auto &real = turn.kind == fgpacing::Filler::Older ? tracePrevious_ : traceInput_;
    anillo_[a].identity = {0, 0, real, real};
  } else {
    anillo_[a].identity = {traceInput_.sequence ? ++traceBatch_ : 0, 0, tracePrevious_, traceInput_};
    generadosVistos_++;
  }
  fillPlace_ = turn.place;
  {   /* (3.0.22) the moment it stands for, between the take times of its two real frames */
    const long i = (long)std::floor(turn.place);
    const double f = turn.place - (double)i;
    shownMoment_ = i >= 0 && i + 1 <= filler_.newest && filler_.newest - i < 60 ? fillTimes_[i % 64] + f * (fillTimes_[(i + 1) % 64] - fillTimes_[i % 64]) : -1.0;
    shownPoint_ = -1, freshView_ = true;
  }
  if (cambio) *cambio = true;
  return ultimaVista_ = anillo_[a].view;
}

void FgVideo::destruir(Img &im) {
  if (!dev_) return;
  const VkDevice d = dev_->device();
  if (im.storage) vkDestroyImageView(d, im.storage, nullptr);
  if (im.view) vkDestroyImageView(d, im.view, nullptr);
  if (im.img) vkDestroyImage(d, im.img, nullptr);
  if (im.mem) vkFreeMemory(d, im.mem, nullptr);
  im = Img{};
}

void FgVideo::cerrar() {
  if (ctx_ >= 0) {
    /* the host closes its side when it finishes what it had on the card (mako_fg.cpp, ~FGContext) */
    shutdown(ctx_, SHUT_WR);
    plazo(ctx_, 2);
    char c;
    recv(ctx_, &c, 1, 0);
    close(ctx_);
    ctx_ = -1;
  }
  if (control_ >= 0) close(control_), control_ = -1;
  /* the destructor closes again on leaving the viewer, when the device is no longer there: it is only touched if still
     alive, and then forgotten (MEASURED: vkDeviceWaitIdle with the device destroyed aborted on closing) */
  /* (2.6.20) the other card first: its thread is stopped before anything of this device is destroyed */
  flowBudget_.reset();
  six_ = {};
  manualMultiplier_ = 0;
  production_ = {};
  priority_.clear();
  remote_.close(dev_ && dev_->ok());
  compose_.close(dev_ && dev_->ok());   /* (3.0.28) */
  composeTicket_ = composeBefore_ = 0, composeSaid_ = false, composeRow_ = 0, composeShownLast_ = 0, composeDelayMs_ = 15.0, shareCopies_ = false, remoteWhole_ = false;
  flowTicket_ = aheadTicket_ = 0, aheadSent_ = false, flowHere_ = true, remoteSaid_ = false, lateRow_ = 0;
  owed_ = Owed{};
  remotePci_.clear(), remoteIndex_ = -1;
  if (dev_ && dev_->ok()) {
    vkDeviceWaitIdle(dev_->device());
    weft_.destroy();
    destruir(waiting_);
    destruir(held_);
    destruir(trial_);
    destruir(lastReal_);
    destruir(beforeReal_);
    for (HostBuffer &b : priorUp_) dropBuffer(b);
    for (HostBuffer &b : depthUp_) dropBuffer(b);
    for (Img &i : depthIn_) destruir(i);
    dropBuffer(readback_);
    if (probeMap_) vkUnmapMemory(dev_->device(), probeMem_);
    if (probe_) vkDestroyBuffer(dev_->device(), probe_, nullptr);
    if (probeMem_) vkFreeMemory(dev_->device(), probeMem_, nullptr);
    for (Img &i : fuente_) destruir(i);
    for (Img &i : destino_) destruir(i);
    for (Img &i : anillo_) destruir(i);
    for (VkFence f : vallas_) vkDestroyFence(dev_->device(), f, nullptr);
    if (pool_) vkDestroyCommandPool(dev_->device(), pool_, nullptr);
    if (stamps_) vkDestroyQueryPool(dev_->device(), stamps_, nullptr);
    if (tl_) vkDestroySemaphore(dev_->device(), tl_, nullptr);
  }
  stamps_ = VK_NULL_HANDLE, stamped_.clear(), costMs_ = 0.0;
  weft_.abandon();   /* if the device was gone already, its handles went with it */
  waiting_ = held_ = trial_ = lastReal_ = beforeReal_ = Img{};
  lastRealBatch_ = -1;
  directRing_ = false;
  probe_ = VK_NULL_HANDLE, probeMem_ = VK_NULL_HANDLE, probeMap_ = nullptr, probeSlot_ = 0, probeBefore_ = false, trialOn_ = false;
  priorUp_.clear(), readback_ = HostBuffer{}, readbackPending_ = false, readbackLevel_ = -1, fieldHere_ = false, flowSpeed_ = -1.0f;   /* (3.1.4) */
  speedAge_ = 0, composeSpeeds_ = 0;
  depthUp_.clear(), depthIn_.clear();
  depthMap_ = {}, waitingDepth_ = {};
  cadence_.reset(), realBeforeAt_ = -1.0, batchStart_ = 0.0, batchBefore_.clear();
  planFrom_ = planTo_ = beforeFrom_ = beforeTo_ = shownMoment_ = -1.0, planCount_ = beforeCount_ = 0, lockClasses_ = 0, shownPoint_ = -1, freshView_ = false;
  heldReady_ = false, heldFrom_ = -1.0, bringWaitMs_ = -1.0;
  filler_.reset();
  fill_ = false;
  fuente_.clear(), destino_.clear(), anillo_.clear(), cbs_.clear(), vallas_.clear(), plan_.clear(), pending_.clear(), batch_.clear();
  pool_ = VK_NULL_HANDLE, tl_ = VK_NULL_HANDLE, ultimaVista_ = VK_NULL_HANDLE;
  valor_ = 1, ultimoFin_ = 0, lote_ = 0, w_ = h_ = 0, n_ = 0, mult_ = 1;
  tracePrevious_ = traceInput_ = {};
  fillOriginal_ = false, lastFillPicture_ = -1.0;
  adaptive_.reset(), adaptiveCount_ = -1;   /* (3.0.12) opened again: from its warm-up */
  /* the positions of the ring and the buffers, to zero: on changing the multiplier the ring changes size. MEASURED on
     27 Nov: from x4 (10 images) to x2 (4) it kept writing on the 7th and the viewer crashed */
  anilloSig_ = 0, cbSig_ = 0;
  dev_ = nullptr;
}

bool FgVideo::preparar(VkDev &dev, int w, int h, int mult, VkFormat formato, std::string *err, int most, Engine engine, bool fill) {
  /* (2.7.5) Weft up to x6 regardless of the panel refresh; MAKO FG's host stays at x4 */
  mult = std::max(2, std::min(engine == Engine::Weft ? fgpacing::kWeftMost : 4, mult));
  fill = fill && engine == Engine::Weft;
  /* (2.7.5) the same room filling (which takes one) as in batches: the two are switched in place */
  const uint32_t n = (uint32_t)std::max(mult - 1, std::min(most, (int)kMaxSalidas));
  /* (2.6.20) and with Weft's analysis where it was asked to be (offloadTo): another card, or none, is opening again */
  const bool sameCard =
      engine != Engine::Weft || keepIdleHelper() || (remoteWantPci_ == remotePci_ && remoteWantIndex_ == remoteIndex_ && remoteWantWhole_ == remoteWhole_);
  // A fill turn writes only output 0. Raising the selector while
  // filling does not require a larger ring or a new optical flow history.
  if (abierto() && engine == engine_ && dev_ == &dev && w == w_ && h == h_ && (n <= n_ || (fill && n_ > 0)) && formato == formato_ && sameCard) {
    mult_ = mult;
    if (fill != fill_) switchFill(fill);
    return true;
  }
  cerrar();
  dev_ = &dev, w_ = w, h_ = h, n_ = n, mult_ = mult, formato_ = formato, engine_ = engine, fill_ = fill;
  shareCopies_ = engine == Engine::Weft && remoteWantWhole_ && (!remoteWantPci_.empty() || remoteWantIndex_ >= 0);
  if (engine == Engine::Weft) {
    if (openWeft(err)) return true;
    const std::string why = err ? *err : std::string();
    cerrar();
    if (err) *err = why;
    return false;
  }
  const std::string prog = programaHost();
  if (prog.empty()) {
    if (err) *err = "MAKO FG no esta instalado (pestana FG)";
    return false;
  }
  /* the host, with its socket on fd 3 (mako_fg.cpp: startHost). Its first process exits right away */
  int sk[2];
  if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sk) != 0) return (err && (*err = "socketpair", true)), false;
  std::vector<std::string> entorno;
  for (char **e = environ; e && *e; e++)
    if (std::strncmp(*e, "LD_PRELOAD=", 11) != 0) entorno.emplace_back(*e);
  std::vector<char *> envp;
  for (std::string &s : entorno) envp.push_back(s.data());
  envp.push_back(nullptr);
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_adddup2(&fa, sk[1], 3);
  pid_t pid = 0;
  std::string p = prog;
  char *argv[] = {p.data(), nullptr};
  const int r0 = posix_spawn(&pid, prog.c_str(), &fa, nullptr, argv, envp.data());
  posix_spawn_file_actions_destroy(&fa);
  close(sk[1]);
  if (r0 != 0) {
    close(sk[0]);
    if (err) *err = "no arranco " + prog;
    return false;
  }
  int st = 0;
  while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
  }
  control_ = sk[0];
  plazo(control_, 60);
  auto falla = [&](const std::string &m) {
    if (err) *err = m;
    cerrar();
    return false;
  };
  Peticion q{};
  Respuesta r{};
  q.op = Hello;
  if (!pedir(control_, q, r) || r.failed) return falla("mako-fg-host no contesta");
  if (r.first != kProtocolo || r.second != sizeof(Peticion)) return falla("mako-fg-host habla otro protocolo");
  /* the viewer's card, by its deviceUUID */
  VkPhysicalDeviceIDProperties idp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
  VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
  p2.pNext = &idp;
  vkGetPhysicalDeviceProperties2(dev.phys(), &p2);
  q = {};
  q.op = Devices;
  if (!pedir(control_, q, r) || r.failed) return falla("mako-fg-host no da sus tarjetas");
  int indice = -1;
  for (uint32_t i = 0; i < r.first && i < 8; i++) {
    InfoGpu g;
    std::memcpy(&g, r.text + i * sizeof(InfoGpu), sizeof g);
    if (std::memcmp(g.deviceUuid, idp.deviceUUID, 16) == 0) indice = g.index;
  }
  if (indice < 0) return falla("mako-fg-host no ve la tarjeta del visor");
  /* the images and the semaphore, exported */
  const VkDevice d = dev.device();
  std::vector<int> fds;
  fuente_.resize(2), destino_.resize(n_);
  for (Img &i : fuente_) {
    int fd = -1;
    if (!crearExportada(i, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, &fd, err)) return falla(err ? *err : "");
    fds.push_back(fd);
  }
  for (Img &i : destino_) {
    int fd = -1;
    if (!crearExportada(i, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, &fd, err)) return falla(err ? *err : "");
    fds.push_back(fd);
  }
  VkExportSemaphoreCreateInfo esc{VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO};
  esc.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
  VkSemaphoreTypeCreateInfo stc{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
  stc.pNext = &esc, stc.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE, stc.initialValue = 0;
  VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  sci.pNext = &stc;
  if (vkCreateSemaphore(d, &sci, nullptr, &tl_) != VK_SUCCESS) return falla("vkCreateSemaphore (linea de tiempo)");
  auto getSemFd = (PFN_vkGetSemaphoreFdKHR)vkGetDeviceProcAddr(d, "vkGetSemaphoreFdKHR");
  VkSemaphoreGetFdInfoKHR sgi{VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR};
  sgi.semaphore = tl_, sgi.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
  int tlFd = -1;
  if (!getSemFd || getSemFd(d, &sgi, &tlFd) != VK_SUCCESS) return falla("no se pudo exportar el semaforo");
  /* Open, with the descriptors: [the context's socket, input A, input B, semaphore, outputs...] */
  int cs[2];
  if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, cs) != 0) return falla("socketpair (contexto)");
  std::vector<int> todos = {cs[1], fds[0], fds[1], tlFd};
  for (size_t i = 2; i < fds.size(); i++) todos.push_back(fds[i]);
  Peticion op{};
  op.op = Open, op.count = n_, op.device = indice, op.encoding = 0 /* 8-bit SDR */, op.period = 2, op.half = 1;
  op.width = (uint32_t)w_, op.height = (uint32_t)h_, op.flow = 0.85f;
  alignas(cmsghdr) std::array<char, CMSG_SPACE(sizeof(int) * (kMaxSalidas + 4))> espacio{};
  iovec parte{&op, sizeof op};
  msghdr m{};
  m.msg_iov = &parte, m.msg_iovlen = 1, m.msg_control = espacio.data(), m.msg_controllen = CMSG_SPACE(sizeof(int) * todos.size());
  cmsghdr *cm = CMSG_FIRSTHDR(&m);
  cm->cmsg_level = SOL_SOCKET, cm->cmsg_type = SCM_RIGHTS, cm->cmsg_len = CMSG_LEN(sizeof(int) * todos.size());
  std::memcpy(CMSG_DATA(cm), todos.data(), sizeof(int) * todos.size());
  const bool salio = sendmsg(control_, &m, MSG_NOSIGNAL) == (ssize_t)sizeof op;
  for (int fd : todos) close(fd);   /* the host keeps its own */
  if (!salio) {
    close(cs[0]);
    return falla("Open no llego a mako-fg-host");
  }
  ctx_ = cs[0];
  plazo(ctx_, 60);
  if (!recibir(ctx_, r)) return falla("mako-fg-host no abrio el contexto");
  if (r.failed) return falla(std::string("mako-fg-host: ") + r.text);
  plazo(ctx_, 3);
  /* the ring: what may be in flight (three viewer frames) for each generated one, and one to spare */
  anillo_.resize((size_t)n_ * 3 + 1);
  for (Img &i : anillo_)
    if (!crearAnillo(i, err)) return falla(err ? *err : "");
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = dev.queueFamily();
  if (vkCreateCommandPool(d, &pci, nullptr, &pool_) != VK_SUCCESS) return falla("vkCreateCommandPool");
  cbs_.resize(16), vallas_.resize(16);
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = pool_, cai.commandBufferCount = (uint32_t)cbs_.size();
  if (vkAllocateCommandBuffers(d, &cai, cbs_.data()) != VK_SUCCESS) return falla("vkAllocateCommandBuffers");
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
  for (VkFence &f : vallas_) vkCreateFence(d, &fci, nullptr, &f);
  /* the ring, to GENERAL once */
  {
    VkCommandBuffer cb = cbs_[0];
    vkWaitForFences(d, 1, &vallas_[0], VK_TRUE, UINT64_MAX);
    vkResetFences(d, 1, &vallas_[0]);
    vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb, &bi);
    std::vector<VkImageMemoryBarrier> bs;
    for (Img &i : anillo_) {
      VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
      b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
      b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = i.img;
      b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
      b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      bs.push_back(b);
    }
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                         (uint32_t)bs.size(), bs.data());
    vkEndCommandBuffer(cb);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1, si.pCommandBuffers = &cb;
    vkQueueSubmit(dev.queue(), 1, &si, vallas_[0]);
  }
  std::printf("[fg-video] MAKO FG (%s) abierto en la tarjeta %d: %dx%d, x%d, analisis %ux%u\n", prog.c_str(), indice, w_, h_,
              mult_, r.first, r.second);
  std::fflush(stdout);
  return true;
}

bool FgVideo::enviar(size_t k, uint64_t espera, uint64_t senal, std::string *err) {
  VkCommandBuffer cb = cbs_[k];
  VkTimelineSemaphoreSubmitInfo ts{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
  ts.waitSemaphoreValueCount = espera ? 1 : 0, ts.pWaitSemaphoreValues = &espera;
  ts.signalSemaphoreValueCount = senal ? 1 : 0, ts.pSignalSemaphoreValues = &senal;
  const VkPipelineStageFlags etapa = VK_PIPELINE_STAGE_TRANSFER_BIT;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.pNext = &ts, si.commandBufferCount = 1, si.pCommandBuffers = &cb;
  si.waitSemaphoreCount = espera ? 1 : 0, si.pWaitSemaphores = &tl_, si.pWaitDstStageMask = &etapa;
  si.signalSemaphoreCount = senal ? 1 : 0, si.pSignalSemaphores = &tl_;
  if (vkQueueSubmit(dev_->queue(), 1, &si, vallas_[k]) != VK_SUCCESS) {
    if (err) *err = "vkQueueSubmit";
    return false;
  }
  return true;
}

/* ---- (2.7.5) over a video, a frame that is the same picture as the one before (fg_pacing.h, samePicture) ---- */
/* the frame in trial and where its rows are read back: two slots of kProbeRows rows of the frame's width, in memory the
   processor reads (coherent, mapped once) */
bool FgVideo::openProbe(std::string *err) {
  const VkDevice d = dev_->device();
  // The probe reads raw bytes. Keep the capture's actual format too, so a
  // confirmed trial can become the held original without another 4K copy.
  if (!crearAnillo(trial_, err)) return false;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = (VkDeviceSize)2 * kProbeRows * (VkDeviceSize)w_ * 4, bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT, bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (vkCreateBuffer(d, &bi, nullptr, &probe_) != VK_SUCCESS) return (err && (*err = "vkCreateBuffer (Weft's rows read back)", true)), false;
  VkMemoryRequirements mr;
  vkGetBufferMemoryRequirements(d, probe_, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size;
  /* cached, where there is such memory: the processor reads all of it at each frame, and uncached reads are slow */
  const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  ai.memoryTypeIndex = tipoMemoria(dev_->phys(), mr.memoryTypeBits, host | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
  if (ai.memoryTypeIndex == UINT32_MAX) ai.memoryTypeIndex = tipoMemoria(dev_->phys(), mr.memoryTypeBits, host);
  void *mapped = nullptr;
  if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(d, &ai, nullptr, &probeMem_) != VK_SUCCESS || vkBindBufferMemory(d, probe_, probeMem_, 0) != VK_SUCCESS ||
      vkMapMemory(d, probeMem_, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS)
    return (err && (*err = "no memory for Weft's rows read back", true)), false;
  probeMap_ = static_cast<uint8_t *>(mapped), probeSlot_ = 0, probeBefore_ = false, trialOn_ = false;
  return true;
}

/* kProbeRows rows of `from` (in GENERAL, just written by a copy), spread over its height, into slot probeSlot_ */
void FgVideo::recordProbe(VkCommandBuffer cb, VkImage from) {
  const uint32_t same = VK_QUEUE_FAMILY_IGNORED;
  const VkImageMemoryBarrier pre = barrera(from, same, same, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
  const VkDeviceSize row = (VkDeviceSize)w_ * 4;
  VkBufferImageCopy regions[kProbeRows];
  for (int i = 0; i < kProbeRows; i++) {
    VkBufferImageCopy &r = regions[i];
    r = VkBufferImageCopy{};
    r.bufferOffset = ((VkDeviceSize)probeSlot_ * kProbeRows + (VkDeviceSize)i) * row;
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    r.imageOffset = {0, (int32_t)(((long)i * 2 + 1) * h_ / (2 * kProbeRows)), 0};
    r.imageExtent = {(uint32_t)w_, 1, 1};
  }
  vkCmdCopyImageToBuffer(cb, from, VK_IMAGE_LAYOUT_GENERAL, probe_, kProbeRows, regions);
  VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  host.srcQueueFamilyIndex = host.dstQueueFamilyIndex = same, host.buffer = probe_, host.size = VK_WHOLE_SIZE;
  const VkImageMemoryBarrier post = barrera(from, same, same, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 1, &host, 1, &post);
}

/* The frame in trial, once the buffer that copied it has finished (looking does not wait, unless `wait`): the same picture as
   the frame before is let go; any other is a real frame, dated `ahora` (the turn that takes it: the arrivals the batches and
   the Filler are paced by are the turns that take them, as before) */
bool FgVideo::settle(double ahora, bool wait, std::string *err) {
  if (!trialOn_) return true;
  const VkDevice d = dev_->device();
  const VkResult r = wait ? vkWaitForFences(d, 1, &vallas_[trialCb_], VK_TRUE, 1000000000ull) : vkGetFenceStatus(d, vallas_[trialCb_]);
  if (r == VK_NOT_READY) return true;
  if (r != VK_SUCCESS) {
    if (err) *err = "Weft: the card did not finish in time";
    return false;
  }
  trialOn_ = false;
  const size_t slot = (size_t)kProbeRows * (size_t)w_ * 4;
  const uint8_t *rows = probeMap_ + (size_t)probeSlot_ * slot, *before = probeMap_ + (size_t)(1 - probeSlot_) * slot;
  const bool repeat = probeBefore_ && fgpacing::samePicture(rows, before, (size_t)kProbeRows * (size_t)w_);
  probeBefore_ = true, probeSlot_ = 1 - probeSlot_;
  if (repeat) {
    repeats_++;
    return true;
  }
  VkImg frame;
  frame.img = trial_.img, frame.view = trial_.view, frame.w = w_, frame.h = h_;
  return takeReal(frame, ahora, err, nullptr, trialCapture_);
}

/* Filling to the refresh and batches, one to the other, keeping the engine: its pair of real frames and their flow stay as
   they are. To filling, that pair is the Filler's first two frames; to batches, a frame that was waiting its turn to fill
   is the first batch's real frame (with none, the picture stays until the next real frame brings a batch) */
void FgVideo::switchFill(bool fill) {
  std::string e;
  const long waitingFrame = fill_ ? filler_.pending : -1;
  dropFlow(aheadTicket_), aheadSent_ = false;
  plan_.clear(), pending_.clear(), batch_.clear(), owed_ = Owed{}, heldReady_ = false, heldFrom_ = -1.0, bringWaitMs_ = -1.0;
  filler_.reset();
  fillOriginal_ = false, lastFillPicture_ = -1.0;
  // Preserve a late helper's backoff across video route changes.
  fill_ = fill;
  if (fill) weft_.usePrior(false);   /* a batch's motion prior belongs to that batch */
  if (fill && lote_ >= 2 && realBeforeAt_ > 0.0 && ultimoReal_ > realBeforeAt_) {
    filler_.arrived(realBeforeAt_), filler_.arrived(ultimoReal_);
  } else if (!fill && waitingFrame >= 0) {
    VkImg frame;
    frame.img = waiting_.img, frame.view = waiting_.view, frame.w = w_, frame.h = h_;
    if (!newRealWeft(frame, ultimoReal_, &e, nullptr, waiting_.identity.current, waitingDepth_)) std::printf("[weft] the waiting frame to the first batch: %s\n", e.c_str());
  }
  std::printf("[weft] %s, in place: Weft was not closed and opened again\n", fill ? "filling to the screen's refresh" : "back to batches");
  std::fflush(stdout);
}

bool FgVideo::nuevoReal(const VkImg &src, double ahora, std::string *err, const std::vector<float> *times,
                       frame_trace::Capture capture) {
  if (!abierto() || !src.valid()) return false;
  if (src.w != w_ || src.h != h_) return true;   /* another size: whoever calls prepares again */
  arrivals_++;
  if (engine_ == Engine::Weft && trialOn_ && !settle(ahora, true, err)) return false;   /* the one before, if no turn has settled it */
  /* (2.7.5) over a video: copied aside and its rows read back; the next turn takes it as real or lets it go (settle) */
  if (engine_ == Engine::Weft && watchRepeats_ && !times && trial_.img && probeMap_) {
    size_t k = 0;
    VkCommandBuffer cb = beginOwn(&k, err);
    if (!cb) return false;
    recordCopy(cb, src.img, trial_.img);
    recordProbe(cb, trial_.img);
    /* in batches, the real frame that closes the one on screen, to show while this one is in trial (vista) */
    if (!fill_ && lote_ >= 1 && lastReal_.img && lastRealBatch_ != lote_) {
      // Direct inputs and transitions out of fill mode have no retained trial.
      recordCopy(cb, fuente_[(size_t)((lote_ + 1) % 2)].img, lastReal_.img);
      lastReal_.identity = {0, 0, traceInput_, traceInput_};
      lastRealBatch_ = lote_;
    }
    if (!submitOwn(k, err)) return false;
    trialOn_ = true, trialCb_ = k, trialAt_ = ahora, trialCapture_ = capture;
    return true;
  }
  return takeReal(src, ahora, err, times, capture);
}

bool FgVideo::takeReal(const VkImg &src, double ahora, std::string *err, const std::vector<float> *times, frame_trace::Capture capture) {
  const VkDevice d = dev_->device();
  /* the video's pace: the average of the intervals between real ones (between 1/60 and 1/12 s). (2.7.5) Weft's, over the
     distinct frames only: a picture that stood still does not stretch the batches */
  /* (2.7.21) Weft's, the mean over the distinct frames, and the beat each batch starts on (fgpacing::Cadence): over a video,
     where a frame comes on the capture's beat and not on its own; not over a game (a turn later is felt) nor with
     ShaderBeam's moments */
  if (engine_ == Engine::Weft) {
    /* (3.0.22) and in Mailbox locked to the refresh: its points stand for moments counted from the batch's start, so a start
       that wanders with the turn the frame was taken in is uneven motion (SIMULATED: judder 0.24 instead of 0.05 at 60 x6) */
    // Every accepted source pair has its own complete batch. A
    // repeated capture is not an extra source interval to interpolate.
    cadence_.inferMissed = manualMultiplier_ != 6;
    cadence_.smooth = (watchRepeats_ || (lockOn_ && lockClasses_ > 0)) && !times && !fill_;
    batchStart_ = cadence_.taken(ahora), intervalo_ = cadence_.interval(intervalo_);
  } else if (ultimoReal_ > 0.0) {
    const double dt = ahora - ultimoReal_;
    if (dt > 1.0 / 90.0 && dt < 0.2) intervalo_ = intervalo_ * 0.8 + dt * 0.2;
  }
  realBeforeAt_ = ultimoReal_, ultimoReal_ = ahora;
  reales_++;
  /* (3.0.12) adaptive: this distinct real frame's count, once (fg_pacing.h, Adaptive) */
  adaptiveCount_ = engine_ == Engine::Weft && adaptiveOn_ && !fill_ && !times ? adaptive_.taken(ahora) : -1;
  if (manualMultiplier_ && owed_.any && !bringWeft(err)) return false;
  if (engine_ == Engine::Weft) return fill_ ? newRealFill(src, ahora, err, capture) : newRealWeft(src, ahora, err, times, capture, depthMap_);
  /* 1) the real one to input b%2, once the host has finished reading it (the end of the previous batch) */
  const size_t k = cbSig_;
  cbSig_ = (cbSig_ + 1) % cbs_.size();
  VkCommandBuffer &cb = cbs_[k];
  /* with a deadline: a hung host turns the generation off instead of hanging the viewer */
  if (vkWaitForFences(d, 1, &vallas_[k], VK_TRUE, 1000000000ull) != VK_SUCCESS) {
    if (err) *err = "mako-fg-host no acabo a tiempo";
    return false;
  }
  vkResetFences(d, 1, &vallas_[k]);
  vkResetCommandBuffer(cb, 0);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cb, &bi);
  const Img &ent = fuente_[(size_t)(lote_ % 2)];
  const uint32_t fam = dev_->queueFamily();
  VkImageMemoryBarrier pre[2] = {barrera(ent.img, VK_QUEUE_FAMILY_EXTERNAL, fam, 0, VK_ACCESS_TRANSFER_WRITE_BIT),
                                 barrera(src.img, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, VK_ACCESS_SHADER_READ_BIT,
                                         VK_ACCESS_TRANSFER_READ_BIT)};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, pre);
  VkImageCopy c{};
  c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  c.extent = {(uint32_t)w_, (uint32_t)h_, 1};
  vkCmdCopyImage(cb, src.img, VK_IMAGE_LAYOUT_GENERAL, ent.img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
  VkImageMemoryBarrier post[2] = {barrera(ent.img, fam, VK_QUEUE_FAMILY_EXTERNAL, VK_ACCESS_TRANSFER_WRITE_BIT, 0),
                                  barrera(src.img, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, VK_ACCESS_TRANSFER_READ_BIT,
                                          VK_ACCESS_SHADER_READ_BIT)};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 2, post);
  vkEndCommandBuffer(cb);
  const uint64_t v = valor_;
  if (!enviar(k, ultimoFin_, v, err)) return false;
  /* 2) Schedule: the first one only starts the history; the others request the N between the previous real one and this */
  Peticion s{};
  s.op = Schedule, s.interval = (float)intervalo_;
  const uint32_t count = std::min(n_, times ? (uint32_t)times->size() : (uint32_t)std::max(0, mult_ - 1));
  const bool genera = lote_ > 0 && count > 0;
  if (genera) {
    s.count = count;
    for (uint32_t i = 0; i < count; i++) s.times[i] = times ? (*times)[i] : (float)(i + 1) / (float)(count + 1);
  }
  Respuesta r{};
  if (!pedir(ctx_, s, r) || r.failed) {
    if (err) *err = r.failed ? std::string("mako-fg-host: ") + r.text : "mako-fg-host dejo de contestar";
    return false;
  }
  lote_++;
  ultimoFin_ = genera ? v + count : v;
  valor_ = ultimoFin_ + 1;
  plan_.clear(), pending_.clear(), batch_.clear();
  const auto previous = traceInput_;
  traceInput_ = capture;
  if (!genera) return true;
  const uint64_t batch = capture.sequence ? ++traceBatch_ : 0;
  if (times) {   /* (v1.78) */
    for (uint32_t i = 0; i < count; i++) {
      const size_t a = anilloSig_;
      anilloSig_ = (anilloSig_ + 1) % anillo_.size();
      pending_.push_back({i, a, v + 1 + i, false, {batch, i, previous, capture}});
      batch_.push_back(anillo_[a].view);
    }
    plan_ = fgpacing::plan(ahora, intervalo_, (int)count, times);
    return true;
  }
  /* 3) the generated ones to the ring, as soon as the host signals them; and the plan: one every interval/(N+1), then the
     real one */
  const size_t k2 = cbSig_;
  cbSig_ = (cbSig_ + 1) % cbs_.size();
  VkCommandBuffer &cb2 = cbs_[k2];
  if (vkWaitForFences(d, 1, &vallas_[k2], VK_TRUE, 1000000000ull) != VK_SUCCESS) {
    if (err) *err = "mako-fg-host no acabo a tiempo";
    return false;
  }
  vkResetFences(d, 1, &vallas_[k2]);
  vkResetCommandBuffer(cb2, 0);
  vkBeginCommandBuffer(cb2, &bi);
  std::vector<VkImageMemoryBarrier> adq, sue;
  std::vector<size_t> destinos;
  for (uint32_t i = 0; i < count; i++) {
    const size_t a = anilloSig_;
    anilloSig_ = (anilloSig_ + 1) % anillo_.size();
    destinos.push_back(a);
    adq.push_back(barrera(destino_[i].img, VK_QUEUE_FAMILY_EXTERNAL, fam, 0, VK_ACCESS_TRANSFER_READ_BIT));
    adq.push_back(barrera(anillo_[a].img, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, VK_ACCESS_SHADER_READ_BIT,
                          VK_ACCESS_TRANSFER_WRITE_BIT));
    sue.push_back(barrera(destino_[i].img, fam, VK_QUEUE_FAMILY_EXTERNAL, VK_ACCESS_TRANSFER_READ_BIT, 0));
    sue.push_back(barrera(anillo_[a].img, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, VK_ACCESS_TRANSFER_WRITE_BIT,
                          VK_ACCESS_SHADER_READ_BIT));
  }
  vkCmdPipelineBarrier(cb2, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                       (uint32_t)adq.size(), adq.data());
  for (uint32_t i = 0; i < count; i++)
    vkCmdCopyImage(cb2, destino_[i].img, VK_IMAGE_LAYOUT_GENERAL, anillo_[destinos[i]].img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
  /* whatever is drawn later on this queue (the weave) waits for the copy */
  vkCmdPipelineBarrier(cb2, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr,
                       (uint32_t)sue.size(), sue.data());
  vkEndCommandBuffer(cb2);
  /* it waits for the last generated one of the batch and signals nothing: the semaphore's count is kept by the host (the
     next real one has to be v+N+1). The next real one goes later on this same queue, so its signal arrives when this copy
     is done and the host can already write over its outputs */
  if (!enviar(k2, ultimoFin_, 0, err)) return false;
  for (uint32_t i = 0; i < count; i++) {
    auto &image = anillo_[destinos[i]];
    image.identity = {batch, i, previous, capture};
    batch_.push_back(image.view);
  }
  plan_ = fgpacing::plan(ahora, intervalo_, (int)count);   /* one every interval / (N + 1), then the real one */
  return true;
}

/* (3.0.22) what the view given stands for: called with the slot chosen (null: the held real frame), before ultimaVista_ moves */
void FgVideo::note(const fgpacing::Slot *slot, VkImageView v) {
  if (v == ultimaVista_) return;
  freshView_ = true, shownPoint_ = slot ? slot->point : -1, shownDue_ = slot ? slot->due : -1.0;
  if (!slot) {
    shownMoment_ = planFrom_;
    return;
  }
  const double from = slot->before ? beforeFrom_ : planFrom_, to = slot->before ? beforeTo_ : planTo_;
  const int count = slot->before ? beforeCount_ : planCount_;
  if (from < 0.0 || to < 0.0) {
    shownMoment_ = to;
    return;
  }
  const double t = slot->at >= 0.0f ? (double)slot->at : slot->frame < 0 ? 1.0 : (double)(slot->frame + 1) / (double)(count + 1);
  shownMoment_ = from + t * (to - from);
}

void FgVideo::presented(uint64_t id) {
  if (id == 0) return;
  /* a redraw of the same view (the head moved, the menu) is not a point of the grid: it shows what the point showed */
  lockWatch_.presented(id, freshView_ && lockClasses_ > 0 ? shownPoint_ : -1);
  shownIds_[id % kShownIds] = {id, shownMoment_};
  freshView_ = false;
}

void FgVideo::adaptive(bool on, double targetHz, double refreshHz, fgpacing::Present present) {
  adaptive_.configure(targetHz, mult_, present, refreshHz);
  if (on && !adaptiveOn_) adaptive_.reset();
  adaptiveOn_ = on;
}

double FgVideo::generatedShare() const {
  if (adaptiveOn_) return adaptive_.share();
  return mult_ > 1 ? (double)(mult_ - 1) / (double)mult_ : 0.0;
}

bool FgVideo::bring(size_t i, std::string *err) {
  if (engine_ == Engine::Weft) return bringWeft(err);   /* (2.6.20) the whole batch, once its flow is in */
  if (i >= pending_.size() || pending_[i].here) return true;
  Pending &p = pending_[i];
  const VkDevice d = dev_->device();
  const size_t k = cbSig_;
  cbSig_ = (cbSig_ + 1) % cbs_.size();
  VkCommandBuffer &cb = cbs_[k];
  if (vkWaitForFences(d, 1, &vallas_[k], VK_TRUE, 1000000000ull) != VK_SUCCESS) {
    if (err) *err = "mako-fg-host no acabo a tiempo";
    return false;
  }
  vkResetFences(d, 1, &vallas_[k]);
  vkResetCommandBuffer(cb, 0);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cb, &bi);
  const uint32_t fam = dev_->queueFamily();
  const VkImageMemoryBarrier in[2] = {barrera(destino_[p.output].img, VK_QUEUE_FAMILY_EXTERNAL, fam, 0, VK_ACCESS_TRANSFER_READ_BIT),
                                      barrera(anillo_[p.ring].img, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, VK_ACCESS_SHADER_READ_BIT,
                                              VK_ACCESS_TRANSFER_WRITE_BIT)};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, in);
  VkImageCopy c{};
  c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  c.extent = {(uint32_t)w_, (uint32_t)h_, 1};
  vkCmdCopyImage(cb, destino_[p.output].img, VK_IMAGE_LAYOUT_GENERAL, anillo_[p.ring].img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
  const VkImageMemoryBarrier out[2] = {barrera(destino_[p.output].img, fam, VK_QUEUE_FAMILY_EXTERNAL, VK_ACCESS_TRANSFER_READ_BIT, 0),
                                       barrera(anillo_[p.ring].img, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, VK_ACCESS_TRANSFER_WRITE_BIT,
                                               VK_ACCESS_SHADER_READ_BIT)};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 2, out);
  vkEndCommandBuffer(cb);
  p.here = true;
  if (!enviar(k, p.value, 0, err)) return false;
  anillo_[p.ring].identity = p.identity;
  return true;
}

VkImageView FgVideo::vistaEn(size_t place, bool *cambio) {
  if (std::string e; engine_ == Engine::Weft) settle(ultimoReal_, false, &e);   /* (2.7.5) not watched with ShaderBeam: only if one was left */
  VkImageView v = plan_.empty() ? VK_NULL_HANDLE : viewOf(plan_[fgpacing::slotOfPlace(plan_, place)]);
  if (std::string e; v != VK_NULL_HANDLE && !bring(fgpacing::slotOfPlace(plan_, place), &e)) v = VK_NULL_HANDLE;   /* (v1.78) */
  if (cambio) *cambio = v != ultimaVista_;
  if (v != ultimaVista_ && v != VK_NULL_HANDLE) generadosVistos_++;
  ultimaVista_ = v;
  return v;
}

VkImageView FgVideo::vista(double ahora, bool *cambio, double panel, bool mailbox, bool variable) {
  if (compose_.opened()) compose_.pump();   /* (3.0.28) the pictures back from the other card start up at once */
  VkImageView v = ultimaVista_;
  const bool paced = pacedSix() && panel > 1.0 && plan_.size() >= 6;
  const size_t choice = paced ? six_.choose(plan_, long(lote_)-1, ahora, panel, intervalo_, mailbox, variable) : 0;
  /* (2.7.21) the batch before, carried until this batch's beat: its frames are all made, and nothing of this one is wanted yet */
  if (!plan_.empty()) {
    if (const fgpacing::Slot &slot = plan_[paced ? choice : fgpacing::slotAt(plan_, ahora)]; slot.before) {
      v = viewOf(slot);
      if (v == VK_NULL_HANDLE) v = ultimaVista_;
      /* (3.0.28) Weft whole there: the batch before's picture, once it is up (until then what was shown stays) */
      if (composeBefore_ && slot.frame >= 0 && v != ultimaVista_) {
        if (!compose_.here(composeBefore_, (size_t)slot.frame)) {
          const uint64_t key = composeBefore_ * 64 + (uint64_t)slot.frame;
          if (key != composeLateKey_) composeLateKey_ = key, compose_.late();
          v = ultimaVista_;
        } else {
          compose_.shown();
          composeShownLast_ = std::max(composeShownLast_, composeBefore_);
        }
      }
      note(&slot, v);
      if (cambio) *cambio = v != ultimaVista_;
      if (v != ultimaVista_ && v != VK_NULL_HANDLE && v != beforeReal_.view) generadosVistos_++;
      ultimaVista_ = v;
      return v;
    }
  }
  /* (v1.70) the turn that has just brought the batch: its first one. The batch is dated a moment after that turn's `ahora`, so until here the
     view was the last batch's, which is «the real one»: the real one just taken was shown first, then the generated ones that go before
     it, then it again. Simulated with this code at 165 Hz: with 24 x2 the picture went back in 718 of 719 frames (fgpacing::slotAt) */
  /* (2.6.31) a batch whose flow is on its way from the other card: this turn does not wait for it. It shows the real frame
     from before, and the batch starts at the turn that finds the flow in (or its wait over), with its frames as far apart as
     they were planned */
  if (engine_ == Engine::Weft && owed_.any && !plan_.empty()) {
    if (heldFrom_ < 0.0) heldFrom_ = ahora, heldBatches_ += flowPending(ahora) ? 1 : 0;
    if (flowPending(ahora)) {
      note(nullptr, held_.view);
      if (cambio) *cambio = held_.view != ultimaVista_;
      ultimaVista_ = held_.view;
      return held_.view;
    }
    /* (3.0.22) a locked plan keeps its points on the grid: the ones that went by while the flow came are simply passed */
    if (const double late = ahora - heldFrom_; late > 0.0)
      for (fgpacing::Slot &slot : plan_)
        if (slot.at < 0.0f) slot.due += late;
    if (held_.view) bringWaitMs_ = 0.0;   /* in, lost or over its wait: nothing more to wait for */
  }
  const size_t at = paced ? choice : plan_.empty() ? 0 : fgpacing::slotAt(plan_, ahora);
  if (!plan_.empty()) v = viewOf(plan_[at]);
  /* (2.7.5) a frame in trial is already the weave's own source: the batch's real frame (VK_NULL_HANDLE) would show it before the
     frames generated towards it, and then go back to them. Until it is settled, the batch's real frame is its copy (lastReal_) */
  if (trialOn_ && !plan_.empty() && plan_[at].frame < 0 && lastRealBatch_ == lote_ && lastReal_.view) v = lastReal_.view;
  if (std::string e; v != VK_NULL_HANDLE && !plan_.empty() && !bring(at, &e)) v = VK_NULL_HANDLE;   /* (v1.78) */
  /* (3.0.28) Weft whole there: a generated frame is shown once its picture is up; until then what was shown stays */
  if (v != VK_NULL_HANDLE && !plan_.empty() && plan_[at].frame >= 0 && (composeTicket_ || composeBefore_) && v != ultimaVista_) {
    const uint64_t ticket = plan_[at].before ? composeBefore_ : composeTicket_;
    if (!compose_.here(ticket, (size_t)plan_[at].frame)) {
      const uint64_t key = ticket * 64 + (uint64_t)plan_[at].frame;
      if (key != composeLateKey_) composeLateKey_ = key, compose_.late();   /* once per picture */
      v = ultimaVista_;
    } else {
      compose_.shown();
      composeShownLast_ = std::max(composeShownLast_, ticket);
    }
  }
  if (!plan_.empty()) note(&plan_[at], v);
  if (cambio) *cambio = v != ultimaVista_;
  if (v != ultimaVista_ && v != VK_NULL_HANDLE && v != lastReal_.view) generadosVistos_++;
  ultimaVista_ = v;
  return v;
}
