/* vkweave.cpp — swapchain, weave and interface pipelines, and the frame cycle.
   It rests on VkDev (instance, queue, DMA-BUF import) and Hud (geometry on the CPU). */
#include "hdr_eyes.h"
#include "desk_reveal.h"
#include "desk_see_through.h"
#include "vkweave.h"
#include "bfi_auto.h"
#include "util.h"

#include "cursor_frag_sp.h"
#include "hud_frag_sp.h"
#include "hud_vert_sp.h"
#include "weave_frag_sp.h"
#include "weave_desktop_frag_sp.h"
#include "weave_refine_frag_sp.h"
#include "weave_full_source_frag_sp.h"
#include "weave_flat_frag_sp.h"
#include "weave_flat_plain_frag_sp.h"
#include "native_out_frag_sp.h"
#include "vista_colour_frag_sp.h"
#include "weave_vert_sp.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unistd.h>
#include <poll.h>
#include <cerrno>

#include "hoyos.h"

namespace {
constexpr size_t kMaxHudVerts = 65536;
/* std140: vec2 v2c[4] at 0, vec2 v3c[4] at 64, vec3 v4c[4] at 128 (stride 16, not 12), vec4 res at 192, tun1 at 208, tun2
   at 224, tun3 at 240. */
/* weave.frag's std140 block: each vec2 or vec3 array takes 64 bytes (an array's alignment is rounded to 16) and then come
   eight vec4: the fifth is the 2D/3D converter's, the sixth its fine settings (jitter and limits per eye), the seventh the
   weave's measurement and the eighth the layers by depth (how much the background and the front are stretched). */
constexpr size_t kOffV2 = 0, kOffV3 = 64, kOffV4 = 128, kOffRes = 192, kOffTun1 = 208, kOffTun2 = 224,
                 kOffTun3 = 240, kOffTun4 = 256, kOffTun5 = 272, kOffTun6 = 288, kOffTun7 = 304,
                 kOffTun8 = 320, kOffTun9 = 336, kOffTun10 = 352, kOffTun11 = 368, kOffTun12 = 384, kOffTun13 = 400,
                 kOffTun14 = 416, kOffTun15 = 432, kOffTun16 = 448, kOffTun17 = 464, kOffTun18 = 480, kOffTun19 = 496,
                 kOffRevealRect = 512, kOffRevealFront = 576, kOffRevealSample = 592,
                 kOffGazeFront = 656, kOffGazeTilt = 672, kOffSeeThrough = 688, kOffDrag = 704, kOffSlit = 736;
/* kUboBytes is declared in vkweave.h so that the CPU storage uses the same number. If another vec4 is added to the shader,
   kUboBytes has to be raised 16 at a time AND its kOff... added here: this check fires at compile time if the offsets leave
   the block. */
static_assert(kOffRevealSample + 16 * desk3d::kRevealStrips == kOffGazeFront && kOffSeeThrough + 16 == kOffDrag && kOffDrag + 32 == kOffSlit && kOffSlit + 16 == kUboBytes,
              "the last members must fit in the weave UBO");

constexpr size_t kSeeThroughBand = 4u << 20;   /* of the desktop's picture, in each draw */
constexpr double kSeeThroughEase = 0.25;
double steadyNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

constexpr float kBeamOutputGain = -1.0f;  // tun12.x in weave.frag: gain only at the output refresh rate.

/* corners of the field in the same order as the OpenGL path: TL, TR, BL, BR */
const double kNdc[4][2] = {{-1.0, -1.0}, {1.0, -1.0}, {-1.0, 1.0}, {1.0, 1.0}};

VkShaderModule makeModule(VkDevice dev, const unsigned char *spv, size_t n, std::string *err) {
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  ci.codeSize = n;
  ci.pCode = (const uint32_t *)spv;
  VkShaderModule m = VK_NULL_HANDLE;
  VkResult r = vkCreateShaderModule(dev, &ci, nullptr, &m);
  if (r != VK_SUCCESS && err) *err = std::string("vkCreateShaderModule: ") + vkResultName(r);
  return m;
}

// The renderer uses the same pipelines across sessions on the same driver and device.
class GraphicsPipelineCache {
public:
  explicit GraphicsPipelineCache(const VkDev &dev, bool scenes) : device_(dev.device()) {
    const char *base = std::getenv("XDG_CACHE_HOME");
    const char *home = std::getenv("HOME");
    if ((!base || !*base) && (!home || !*home)) return;
    VkPhysicalDeviceProperties gpu{};
    vkGetPhysicalDeviceProperties(dev.phys(), &gpu);
    const auto directory = (base && *base ? std::filesystem::path(base) : std::filesystem::path(home) / ".cache") / "odysseyvk";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) return;
    path_ = directory / ((scenes ? "full3d-pipelines-" : "media-pipelines-") + std::to_string(gpu.vendorID) + "-" + std::to_string(gpu.deviceID));

    std::vector<char> data;
    {
      std::ifstream file(path_, std::ios::binary | std::ios::ate);
      const auto length = file.tellg();
      if (length >= static_cast<std::streamoff>(sizeof(VkPipelineCacheHeaderVersionOne)) && length <= kMaxSize) {
        data.resize(static_cast<size_t>(length));
        VkPipelineCacheHeaderVersionOne header{};
        if (!file.seekg(0).read(data.data(), length)) data.clear();
        else {
          std::memcpy(&header, data.data(), sizeof(header));
          if (header.headerSize != sizeof(header) || header.headerVersion != VK_PIPELINE_CACHE_HEADER_VERSION_ONE ||
              header.vendorID != gpu.vendorID || header.deviceID != gpu.deviceID ||
              std::memcmp(header.pipelineCacheUUID, gpu.pipelineCacheUUID, VK_UUID_SIZE))
            data.clear();
        }
      }
    }
    VkPipelineCacheCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    info.initialDataSize = data.size();
    info.pInitialData = data.empty() ? nullptr : data.data();
    if (vkCreatePipelineCache(device_, &info, nullptr, &cache_) != VK_SUCCESS) {
      cache_ = VK_NULL_HANDLE;
      if (info.initialDataSize) {
        info.initialDataSize = 0;
        info.pInitialData = nullptr;
        if (vkCreatePipelineCache(device_, &info, nullptr, &cache_) != VK_SUCCESS) cache_ = VK_NULL_HANDLE;
      }
    }
  }

  ~GraphicsPipelineCache() {
    if (cache_) vkDestroyPipelineCache(device_, cache_, nullptr);
  }

  VkPipelineCache get() const { return cache_; }

  void save() const {
    if (!cache_) return;
    size_t size = 0;
    if (vkGetPipelineCacheData(device_, cache_, &size, nullptr) != VK_SUCCESS ||
        size <= sizeof(VkPipelineCacheHeaderVersionOne) || size > kMaxSize) return;
    std::vector<char> data(size);
    if (vkGetPipelineCacheData(device_, cache_, &size, data.data()) != VK_SUCCESS) return;
    std::string temporary = path_.string() + ".XXXXXX";
    const int fd = ::mkstemp(temporary.data());
    if (fd < 0) return;
    FILE *file = ::fdopen(fd, "wb");
    if (file) {
      const bool written = std::fwrite(data.data(), 1, size, file) == size;
      if (std::fclose(file) == 0 && written && std::rename(temporary.c_str(), path_.c_str()) == 0) return;
    } else {
      ::close(fd);
    }
    ::unlink(temporary.c_str());
  }

private:
  static constexpr std::streamoff kMaxSize = 16 * 1024 * 1024;
  VkDevice device_;
  VkPipelineCache cache_ = VK_NULL_HANDLE;
  std::filesystem::path path_;
};
}  // namespace

/* ------------------------------------------------------------------ start-up
   ------------------------------------------------------------------ */

bool VkWeave::init(VkDev &dev, VkSurfaceKHR surface, int w, int h, std::string *err) {
  dev_ = &dev;
  efectos_.iniciar(&dev);
  seeEffects_.iniciar(&dev);
  surface_ = surface;
  if (!createSwapchain(w, h, err)) return false;
  if (!prepareNativeOut(w, h, err)) return false;

  VkDescriptorSetLayoutBinding b[kWeaveImageBindings + 1]{};
  for (uint32_t i = 0; i < std::size(b); ++i) {
    if (i == 3) continue;
    b[i].binding = (uint32_t)i;
    b[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b[i].descriptorCount = 1;
    b[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  }
  b[3].binding = 3;
  b[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  b[3].descriptorCount = 1;
  b[3].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  VkDescriptorSetLayoutCreateInfo dli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dli.bindingCount = std::size(b);
  dli.pBindings = b;
  if (vkCreateDescriptorSetLayout(dev.device(), &dli, nullptr, &srcSetLay_) != VK_SUCCESS) {
    if (err) *err = "vkCreateDescriptorSetLayout de la trama falló";
    return false;
  }
  VkDescriptorSetLayoutBinding hb{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo hdli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  hdli.bindingCount = 1;
  hdli.pBindings = &hb;
  if (vkCreateDescriptorSetLayout(dev.device(), &hdli, nullptr, &hudSetLay_) != VK_SUCCESS) {
    if (err) *err = "vkCreateDescriptorSetLayout de la interfaz falló";
    return false;
  }

  /* three sets per swapchain slot (weave, refining and interface), plus the small copy's and the three an off-screen frame
     asks for */
  const uint32_t slotCount = (uint32_t)imgs_.size();
  VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                 (2 * kWeaveImageBindings + 1) * slotCount + 4 * kWeaveImageBindings},
                                {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3 * (uint32_t)imgs_.size() + 6}};
  VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
  pci.maxSets = 4 * (uint32_t)imgs_.size() + 10;
  pci.poolSizeCount = 2;
  pci.pPoolSizes = ps;
  if (vkCreateDescriptorPool(dev.device(), &pci, nullptr, &pool_) != VK_SUCCESS) {
    if (err) *err = "vkCreateDescriptorPool falló";
    return false;
  }

  if (!createPipelines(err)) return false;
  if (scenes_) marcaArranque("desktop pipelines");

  /* black spare and neutral correction (A = 0, B = mid grey) until the maps arrive */
  std::string e2;
  static const uint8_t negro[4] = {0, 0, 0, 255};
  static const uint8_t cero[1] = {0}, medio[1] = {128}, medio2[2] = {128, 128};
  uploadRgba8(negro, 1, 1, black_, &e2);
  static const uint8_t blanco[4] = {255, 255, 255, 255};
  uploadRgba8(blanco, 1, 1, blanco_, &e2);   /* (v1.18) the effects view's middle line */
  uploadR8(cero, 1, 1, corrA_, &e2);
  uploadR8(medio, 1, 1, corrB_, &e2);
  /* the shader always needs a valid texture, and its own carries one channel per eye */
  uploadR8(medio2, 1, 1, depth_, &e2, VK_FORMAT_R8G8_UNORM, 2);
  if (createFrames(err)) return true;
  destroy();
  return false;
}

/* the desktop puts the PQ reference white (203 nits) where its SDR white is: what is 1 here goes there (ODYSSEYVK_HDR10_NITS=N) */
static float hdrNits() {
  static const float nits = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_HDR10_NITS");
    const float v = e ? (float)std::atof(e) : 0.0f;
    return v >= 20.0f && v <= 1000.0f ? v : 203.0f;
  }();
  return nits;
}

bool VkWeave::createSwapchain(int w, int h, std::string *err) {
  VkSurfaceCapabilitiesKHR caps{};
  VkResult r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(dev_->phys(), surface_, &caps);
  if (r != VK_SUCCESS) {
    if (err) *err = std::string("capacidades de la superficie: ") + vkResultName(r);
    return false;
  }
  uint32_t nf = 0;
  vkGetPhysicalDeviceSurfaceFormatsKHR(dev_->phys(), surface_, &nf, nullptr);
  std::vector<VkSurfaceFormatKHR> fmts(nf);
  vkGetPhysicalDeviceSurfaceFormatsKHR(dev_->phys(), surface_, &nf, fmts.data());
  bool picked = false;
  for (const VkSurfaceFormatKHR &sf : fmts) {
    if ((sf.format == VK_FORMAT_B8G8R8A8_UNORM || sf.format == VK_FORMAT_R8G8B8A8_UNORM) &&
        sf.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
      fmt_ = sf.format, cs_ = sf.colorSpace;
      picked = true;
      break;
    }
  }
  if (!picked && nf) fmt_ = fmts[0].format, cs_ = fmts[0].colorSpace;
  swFmt_ = fmt_;
  nativeOut_ = false;
  /* workshop: the surface in HDR10 (BT.2020, PQ), if the desktop offers it. 2 = the pass over an ordinary surface (the colours come out
     wrong), to check it without a screen in HDR. 3 = 1 with each fifth of the width in three parts: the colours mixed after the weave,
     as the desktop does with an sRGB window; converted before it; and not converted. ODYSSEYVK_HDR10_COLOUR: how much, 0 to 1 */
  /* (v1.82) 4 = the test's two sides (hdr_eyes.h): as the desktop does it, and converted before; 42, the same over an ordinary surface */
  if (const char *e = entornoOdyssey("ODYSSEYVK_HDR10"); e && e[0] >= '1' && e[0] <= '4' && !nativeOff_ && (screenHdr_ || e[0] == '2' || e[1] == '2')) {
    nativeParts_ = e[0] == '3' ? 1.0f : e[0] == '4' ? 1.0f + (float)hdreyes::kSplit : 0.0f;
    nativeColour_ = 1.0f;
    if (const char *c = entornoOdyssey("ODYSSEYVK_HDR10_COLOUR")) nativeColour_ = std::max(0.0f, std::min(1.0f, (float)std::atof(c)));
    if (e[0] == '2' || (e[0] == '4' && e[1] == '2')) {
      nativeOut_ = true;
    } else {
      for (const VkSurfaceFormatKHR &sf : fmts)
        if (sf.colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT &&
            (sf.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 || sf.format == VK_FORMAT_A2R10G10B10_UNORM_PACK32)) {
          swFmt_ = sf.format, cs_ = sf.colorSpace, nativeOut_ = true;
          break;
        }
    }
    if (!nativeOut_) std::fprintf(stderr, "[hdr10] the desktop does not offer HDR10 for this window (is the screen in HDR?): drawing as always\n");
  }
  if (fmt_ == VK_FORMAT_UNDEFINED) {
    if (err) *err = "la superficie no ofrece formato de color";
    return false;
  }

  uint32_t np = 0;
  vkGetPhysicalDeviceSurfacePresentModesKHR(dev_->phys(), surface_, &np, nullptr);
  std::vector<VkPresentModeKHR> modes(np);
  vkGetPhysicalDeviceSurfacePresentModesKHR(dev_->phys(), surface_, &np, modes.data());
  presentId_ = waitedId_ = 0;   /* (2.6.17) the presents are numbered per swapchain */
  pm_ = VK_PRESENT_MODE_FIFO_KHR; /* at the panel's pace: it is what the weave needs */
  bool haveFifo = false;
  for (VkPresentModeKHR m : modes)
    if (m == VK_PRESENT_MODE_FIFO_KHR) haveFifo = true;
  if (!haveFifo && np) pm_ = modes[0];
  /* (2.6.17) Mailbox, asked for with Weft's frame generation (setMailbox): only if the surface has it; if not, FIFO stays */
  if (wantMailbox_) {
    for (VkPresentModeKHR m : modes)
      if (m == VK_PRESENT_MODE_MAILBOX_KHR) pm_ = m;
    std::printf("[weft] the viewer presents in %s\n", pm_ == VK_PRESENT_MODE_MAILBOX_KHR ? "Mailbox" : "FIFO (the surface offers no Mailbox)");
    std::fflush(stdout);
  }
  /* ODYSSEYVK_SIN_VSYNC=1 (workshop, v0.71): drawing without waiting for the refresh, ONLY to measure how many frames per
     second the program gives when the panel does not hold it back. It is no good for looking at: without the panel's pace
     the weave breaks. */
  if (entornoOdyssey("ODYSSEYVK_SIN_VSYNC")) {
    for (VkPresentModeKHR m : modes)
      if (m == VK_PRESENT_MODE_MAILBOX_KHR) pm_ = m;
    if (pm_ == VK_PRESENT_MODE_FIFO_KHR)
      for (VkPresentModeKHR m : modes)
        if (m == VK_PRESENT_MODE_IMMEDIATE_KHR) pm_ = m;
  }

  ext_ = caps.currentExtent;
  if (ext_.width == 0xFFFFFFFFu) {
    ext_.width = std::min<std::uint32_t>((uint32_t)w, caps.maxImageExtent.width);
    ext_.height = std::min<std::uint32_t>((uint32_t)h, caps.maxImageExtent.height);
    ext_.width = std::max(ext_.width, caps.minImageExtent.width);
    ext_.height = std::max(ext_.height, caps.minImageExtent.height);
  }
  uint32_t nImg = caps.minImageCount + 1;
  if (caps.maxImageCount > 0 && nImg > caps.maxImageCount) nImg = caps.maxImageCount;

  VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
  sci.surface = surface_;
  sci.minImageCount = nImg;
  sci.imageFormat = swFmt_;
  sci.imageColorSpace = cs_;
  sci.imageExtent = ext_;
  sci.imageArrayLayers = 1;
  sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  /* (v1.18) and copying to it, for the panel's effects view (if the surface allows it) */
  swapCopiable_ = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0;
  if (swapCopiable_) sci.imageUsage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
  sci.preTransform = caps.currentTransform;
  if (!(caps.supportedTransforms & caps.currentTransform)) sci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
  /* KWin does not accept INHERIT: we choose the first one the surface supports. */
  VkSurfaceCapabilitiesKHR cap{};
  vkGetPhysicalDeviceSurfaceCapabilitiesKHR(dev_->phys(), surface_, &cap);
  VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
  for (VkCompositeAlphaFlagBitsKHR bit : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                                          VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})
    if (cap.supportedCompositeAlpha & bit) { alpha = bit; break; }
  sci.compositeAlpha = alpha;
  sci.presentMode = pm_;
  sci.clipped = VK_TRUE;
  sci.oldSwapchain = VK_NULL_HANDLE;
  r = vkCreateSwapchainKHR(dev_->device(), &sci, nullptr, &sc_);
  if (r != VK_SUCCESS) {
    if (err) *err = std::string("vkCreateSwapchainKHR: ") + vkResultName(r);
    return false;
  }
  /* nothing in it goes above its white: without saying so, the desktop may take it for a picture of up to 10 000 nits and compress it,
     which is another mix of channels after the weave */
  if (nativeOut_ && cs_ == VK_COLOR_SPACE_HDR10_ST2084_EXT && dev_->hdrMetadata()) {
    VkHdrMetadataEXT md{VK_STRUCTURE_TYPE_HDR_METADATA_EXT};
    md.displayPrimaryRed = {0.708f, 0.292f}, md.displayPrimaryGreen = {0.170f, 0.797f}, md.displayPrimaryBlue = {0.131f, 0.046f};
    md.whitePoint = {0.3127f, 0.3290f};
    md.maxLuminance = md.maxContentLightLevel = md.maxFrameAverageLightLevel = hdrNits();
    md.minLuminance = 0.0f;
    if (auto set = (PFN_vkSetHdrMetadataEXT)vkGetDeviceProcAddr(dev_->device(), "vkSetHdrMetadataEXT")) set(dev_->device(), 1, &sc_, &md);
  }
  uint32_t n = 0;
  vkGetSwapchainImagesKHR(dev_->device(), sc_, &n, nullptr);
  imgs_.assign(n, VK_NULL_HANDLE);
  vkGetSwapchainImagesKHR(dev_->device(), sc_, &n, imgs_.data());
  views_.assign(n, VK_NULL_HANDLE);
  readyToPresent_.assign(n, VK_NULL_HANDLE);
  for (uint32_t i = 0; i < n; i++) {
    VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    if (vkCreateSemaphore(dev_->device(), &sem, nullptr, &readyToPresent_[i]) != VK_SUCCESS) {
      if (err) *err = "vkCreateSemaphore for presentation failed";
      destroySwapchain();
      return false;
    }
    iv.image = imgs_[i];
    iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    iv.format = swFmt_;
    iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(dev_->device(), &iv, nullptr, &views_[i]) != VK_SUCCESS) {
      if (err) *err = "vkCreateImageView del intercambio falló";
      destroySwapchain();
      return false;
    }
  }
  std::printf("[vulkan] intercambio %ux%u · %u imágenes · %s · %s\n", ext_.width, ext_.height, n,
              VkDev::vkFormatName(fmt_), pm_ == VK_PRESENT_MODE_FIFO_KHR ? "fifo" : pm_ == VK_PRESENT_MODE_MAILBOX_KHR ? "mailbox" : "otro modo");
  return true;
}

/* after the swapchain: if HDR10 was asked for and its pass cannot be made, the swapchain is made again as always */
bool VkWeave::prepareNativeOut(int w, int h, std::string *err) {
  if (!nativeOut_) return true;
  std::string e;
  if (createNativeOut(&e)) return true;
  std::fprintf(stderr, "[hdr10] %s: drawing as always\n", e.c_str());
  destroyNativeOut();
  destroySwapchain();
  nativeOff_ = true;
  return createSwapchain(w, h, err);
}

bool VkWeave::createNativeOut(std::string *err) {
  std::string e;
  if (!dev_->createImage((int)ext_.width, (int)ext_.height, fmt_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, present_, &e)) {
    if (err) *err = "the image to convert: " + e;
    return false;
  }
  if (!outSetLay_) {
    VkDescriptorSetLayoutBinding b{};
    b.binding = 0, b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, b.descriptorCount = 1, b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 1, li.pBindings = &b;
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 1, pi.poolSizeCount = 1, pi.pPoolSizes = &ps;
    VkPushConstantRange pc{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 12};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    if (vkCreateDescriptorSetLayout(dev_->device(), &li, nullptr, &outSetLay_) != VK_SUCCESS ||
        vkCreateDescriptorPool(dev_->device(), &pi, nullptr, &outPool_) != VK_SUCCESS) {
      if (err) *err = "the conversion's descriptors";
      return false;
    }
    pli.setLayoutCount = 1, pli.pSetLayouts = &outSetLay_, pli.pushConstantRangeCount = 1, pli.pPushConstantRanges = &pc;
    ai.descriptorPool = outPool_, ai.descriptorSetCount = 1, ai.pSetLayouts = &outSetLay_;
    if (vkCreatePipelineLayout(dev_->device(), &pli, nullptr, &outLay_) != VK_SUCCESS || vkAllocateDescriptorSets(dev_->device(), &ai, &outSet_) != VK_SUCCESS) {
      if (err) *err = "the conversion's layout";
      return false;
    }
    VkShaderModule vs = makeModule(dev_->device(), weaveVertSpv, weaveVertSpv_len, err);
    VkShaderModule fs = makeModule(dev_->device(), nativeOutFragSpv, nativeOutFragSpv_len, err);
    VkPipelineShaderStageCreateInfo st[2]{};
    st[0].sType = st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = vs, st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = fs, st[1].pName = "main";
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1, ri.pColorAttachmentFormats = &swFmt_;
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
    VkPipelineColorBlendAttachmentState cba{};
    cba.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1, cb.pAttachments = &cba;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dsi{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dsi.dynamicStateCount = 2, dsi.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo gpi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gpi.pNext = &ri, gpi.stageCount = 2, gpi.pStages = st, gpi.pVertexInputState = &vin, gpi.pInputAssemblyState = &ia, gpi.pViewportState = &vp;
    gpi.pRasterizationState = &rs, gpi.pMultisampleState = &ms, gpi.pDepthStencilState = &ds, gpi.pColorBlendState = &cb, gpi.pDynamicState = &dsi, gpi.layout = outLay_;
    const VkResult r = vs && fs ? vkCreateGraphicsPipelines(dev_->device(), VK_NULL_HANDLE, 1, &gpi, nullptr, &outPipe_) : VK_ERROR_UNKNOWN;
    if (vs) vkDestroyShaderModule(dev_->device(), vs, nullptr);
    if (fs) vkDestroyShaderModule(dev_->device(), fs, nullptr);
    if (r != VK_SUCCESS) {
      if (err) *err = std::string("the conversion's pipeline: ") + vkResultName(r);
      return false;
    }
  }
  VkDescriptorImageInfo ii{dev_->sampler(), present_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w.dstSet = outSet_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w.pImageInfo = &ii;
  vkUpdateDescriptorSets(dev_->device(), 1, &w, 0, nullptr);
  std::printf("[hdr10] the window in HDR10, each eye's colour converted before the weave (%s)\n", VkDev::vkFormatName(swFmt_));
  return true;
}

void VkWeave::destroyNativeOut() {
  composition_.valid = false;
  if (!dev_) return;
  dev_->destroyImg(present_);
  present_ = VkImg{};
  if (outPipe_) vkDestroyPipeline(dev_->device(), outPipe_, nullptr);
  if (outLay_) vkDestroyPipelineLayout(dev_->device(), outLay_, nullptr);
  if (outPool_) vkDestroyDescriptorPool(dev_->device(), outPool_, nullptr);
  if (outSetLay_) vkDestroyDescriptorSetLayout(dev_->device(), outSetLay_, nullptr);
  outPipe_ = VK_NULL_HANDLE, outLay_ = VK_NULL_HANDLE, outPool_ = VK_NULL_HANDLE, outSetLay_ = VK_NULL_HANDLE, outSet_ = VK_NULL_HANDLE;
}

/* the last pass: what was drawn (in SHADER_READ_ONLY) -> the swapchain's image `idx`, in HDR10 */
void VkWeave::drawNativeOut(VkCommandBuffer cb, uint32_t idx, bool reused) {
  barrier(cb, imgs_[idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
  // Leave the single intermediate in read-only layout. Consecutive reads
  // on this queue require no transition. A fresh draw discards it only
  // after the preceding reads (the ALL_COMMANDS barrier in frame()).
  if (!reused)
    barrier(cb, present_.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
  VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  att.imageView = views_[idx];
  att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, ext_};
  ri.layerCount = 1, ri.colorAttachmentCount = 1, ri.pColorAttachments = &att;
  vkCmdBeginRendering(cb, &ri);
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, outPipe_);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, outLay_, 0, 1, &outSet_, 0, nullptr);
  const float pc[3] = {hdrNits() / 10000.0f, haz::kExactGamma, nativeParts_};
  vkCmdPushConstants(cb, outLay_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, pc);
  vkCmdDraw(cb, 3, 1, 0, 0);
  vkCmdEndRendering(cb);
}

void VkWeave::destroySwapchain() {
  if (!dev_) return;
  destroyNativeOut();
  destroyVistaColour();
  for (VkImageView v : views_)
    if (v) vkDestroyImageView(dev_->device(), v, nullptr);
  views_.clear();
  for (VkSemaphore sem : readyToPresent_)
    if (sem) vkDestroySemaphore(dev_->device(), sem, nullptr);
  readyToPresent_.clear();
  imgs_.clear();
  if (sc_) vkDestroySwapchainKHR(dev_->device(), sc_, nullptr);
  sc_ = VK_NULL_HANDLE;
}

VkPipeline VkWeave::stereoPipeline() const {
  const bool preview = verProfundidad_ || compactDepth_ || (vista_[2] > 0.0f && vista_[3] > 0.0f);
  const bool wholeImage = !mediaFuente_ && filasArriba_ == 0.0f && filasAbajo_ == 0.0f && recuadro_[2] <= recuadro_[0];
  const bool desktop = scenes_ && drawsDesktop_;
  if (!tune_.weave && !desktop) {
    if (flatPlainPipe_ && wholeImage && !preview) return flatPlainPipe_;
    if (flatPipe_) return flatPipe_;
  }
  // finoEnUso_ guarantees that the converter has a usable map and a matching refinement attachment.
  if (fullSourcePipe_ && !desktop && tune_.weave && finoEnUso_ && wholeImage && !preview) return fullSourcePipe_;
  if (desktopPipe_ && desktop && tune_.weave && finoEnUso_ && wholeImage && !preview &&
      exactDepth_ == 5.0f && scene_[0] == 0.0f) return desktopPipe_;
  return generalPipeline();
}

bool VkWeave::createPipelines(std::string *err) {
  VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(HudPush)};
  VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pli.setLayoutCount = 1;
  pli.pSetLayouts = &srcSetLay_;
  if (!weaveLay_ && vkCreatePipelineLayout(dev_->device(), &pli, nullptr, &weaveLay_) != VK_SUCCESS) {
    if (err) *err = "vkCreatePipelineLayout de la trama falló";
    return false;
  }
  pli.pPushConstantRanges = &pc;
  pli.pushConstantRangeCount = 1;
  pli.pSetLayouts = &hudSetLay_;
  if (!hudLay_ && vkCreatePipelineLayout(dev_->device(), &pli, nullptr, &hudLay_) != VK_SUCCESS) {
    if (err) *err = "vkCreatePipelineLayout de la interfaz falló";
    return false;
  }

  VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  ri.colorAttachmentCount = 1;
  ri.pColorAttachmentFormats = &fmt_;

  if (!cursorLay_) {
    VkPushConstantRange pcc{VK_SHADER_STAGE_FRAGMENT_BIT, 0, (uint32_t)sizeof(CursorPush)};
    pli.pPushConstantRanges = &pcc;
    pli.pSetLayouts = &srcSetLay_;
    if (vkCreatePipelineLayout(dev_->device(), &pli, nullptr, &cursorLay_) != VK_SUCCESS) {
      if (err) *err = "vkCreatePipelineLayout of the cursor failed";
      return false;
    }
  }

  struct Spec {
    const unsigned char *vert, *frag;
    size_t vlen, flen;
    VkPipelineLayout lay;
    VkPipeline *out;
    bool attribs, blend;
    VkColorComponentFlags mask = 0xF;   /* (v1.58) the cursor: a channel each, premultiplied */
  };
  const Spec specs[] = {{weaveVertSpv, weaveFragSpv, weaveVertSpv_len, weaveFragSpv_len, weaveLay_, &weavePipe_, false,
                          false},
                         {weaveVertSpv, weaveFragSpv, weaveVertSpv_len, weaveFragSpv_len, weaveLay_, &mediaWeavePipe_, false, false},
                         {weaveVertSpv, weaveDesktopFragSpv, weaveVertSpv_len, weaveDesktopFragSpv_len, weaveLay_, &desktopPipe_, false, false},
                         {weaveVertSpv, weaveRefineFragSpv, weaveVertSpv_len, weaveRefineFragSpv_len, weaveLay_, &refinePipe_, false, false},
                         {weaveVertSpv, weaveFlatPlainFragSpv, weaveVertSpv_len, weaveFlatPlainFragSpv_len, weaveLay_, &flatPlainPipe_, false, false},
                         {weaveVertSpv, weaveFlatFragSpv, weaveVertSpv_len, weaveFlatFragSpv_len, weaveLay_, &flatPipe_, false, false},
                         {weaveVertSpv, weaveFullSourceFragSpv, weaveVertSpv_len, weaveFullSourceFragSpv_len, weaveLay_,
                          &fullSourcePipe_, false, false},
                         {hudVertSpv, hudFragSpv, hudVertSpv_len, hudFragSpv_len, hudLay_, &hudPipe_, true, true},
                         {weaveVertSpv, cursorFragSpv, weaveVertSpv_len, cursorFragSpv_len, cursorLay_, &cursorPipe_[0], false, true, VK_COLOR_COMPONENT_R_BIT},
                         {weaveVertSpv, cursorFragSpv, weaveVertSpv_len, cursorFragSpv_len, cursorLay_, &cursorPipe_[1], false, true, VK_COLOR_COMPONENT_G_BIT},
                         {weaveVertSpv, cursorFragSpv, weaveVertSpv_len, cursorFragSpv_len, cursorLay_, &cursorPipe_[2], false, true, VK_COLOR_COMPONENT_B_BIT}};
  GraphicsPipelineCache cache(*dev_, scenes_);
  for (const Spec &sp : specs) {
    const bool fullSource = sp.out == &fullSourcePipe_;
    const bool flat = sp.out == &flatPipe_ || sp.out == &flatPlainPipe_;
    const bool media = sp.out == &mediaWeavePipe_;
    /* A video that can return to Full 3D in place needs both sets. The desktop's own viewer never draws the media one, and
       everyone else's general pipeline is already the media one. */
    if ((flat || fullSource) && scenes_ && !mediaFirst_) continue;
    if (media && !(scenes_ && mediaFirst_)) continue;
    const bool desktop = sp.out == &desktopPipe_;
    static const bool fastDesktop = [] {
      const char *s = std::getenv("SPATIALHUB_DESKTOP_FAST");
      return !s || s[0] != '0';
    }();
    if (desktop && (!scenes_ || !fastDesktop)) continue;
    const bool optional = desktop || flat || fullSource || media || sp.out == &refinePipe_;
    const char *passName = desktop ? "desktop stereo" : flat ? "flat output" : fullSource ? "full-source stereo" : media ? "media stereo" : "refinement";
    std::string optionalError;
    VkShaderModule vs = makeModule(dev_->device(), sp.vert, sp.vlen, optional ? &optionalError : err);
    VkShaderModule fs = makeModule(dev_->device(), sp.frag, sp.flen, optional ? &optionalError : err);
    if (!vs || !fs) {
      if (vs) vkDestroyShaderModule(dev_->device(), vs, nullptr);
      if (fs) vkDestroyShaderModule(dev_->device(), fs, nullptr);
      if (!optional) return false;
      std::fprintf(stderr, "[weave] using the general pipeline for %s: %s\n", passName, optionalError.c_str());
      continue;
    }
    VkGraphicsPipelineCreateInfo gpi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gpi.pNext = &ri;
    VkPipelineShaderStageCreateInfo st[2]{};
    st[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    st[0].module = vs;
    st[0].pName = "main";
    st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    st[1].module = fs;
    st[1].pName = "main";
    const VkBool32 withScenes = scenes_ && !media ? VK_TRUE : VK_FALSE;   /* (2.0) the weave's only constant */
    const VkSpecializationMapEntry entry{0, 0, sizeof(VkBool32)};
    const VkSpecializationInfo special{1, &entry, sizeof(VkBool32), &withScenes};
    if (sp.out == &weavePipe_ || media || desktop) st[1].pSpecializationInfo = &special;
    gpi.stageCount = 2;
    gpi.pStages = st;

    /* the weave has no vertices in memory; the interface uses position, uv and colour */
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkVertexInputBindingDescription bind{0, (uint32_t)sizeof(HudVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attr[3] = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
                                                 {1, 0, VK_FORMAT_R32G32_SFLOAT, 8},
                                                 {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16}};
    if (sp.attribs) {
      vin.vertexBindingDescriptionCount = 1;
      vin.pVertexBindingDescriptions = &bind;
      vin.vertexAttributeDescriptionCount = 3;
      vin.pVertexAttributeDescriptions = attr;
    }
    gpi.pVertexInputState = &vin;

    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    gpi.pInputAssemblyState = &ia;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    gpi.pViewportState = &vp;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rs.lineWidth = 1.0f;
    gpi.pRasterizationState = &rs;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    gpi.pMultisampleState = &ms;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    gpi.pDepthStencilState = &ds;
    VkPipelineColorBlendAttachmentState cba{};
    cba.blendEnable = sp.blend ? VK_TRUE : VK_FALSE;
    cba.srcColorBlendFactor = sp.mask == 0xF ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
    cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cba.colorBlendOp = VK_BLEND_OP_ADD;
    cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    cba.colorWriteMask = sp.mask;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &cba;
    gpi.pColorBlendState = &cb;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dsi{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dsi.dynamicStateCount = 2;
    dsi.pDynamicStates = dyn;
    gpi.pDynamicState = &dsi;
    gpi.layout = sp.lay;
    VkResult r2 = vkCreateGraphicsPipelines(dev_->device(), cache.get(), 1, &gpi, nullptr, sp.out);
    vkDestroyShaderModule(dev_->device(), vs, nullptr);
    vkDestroyShaderModule(dev_->device(), fs, nullptr);
    if (r2 != VK_SUCCESS) {
      if (optional) {
        std::fprintf(stderr, "[weave] using the general pipeline for %s: %s\n", passName, vkResultName(r2));
        continue;
      }
      if (err) *err = std::string("vkCreateGraphicsPipelines: ") + vkResultName(r2);
      return false;
    }
  }
  cache.save();
  return true;
}

void VkWeave::destroyPipelines() {
  const VkDevice device = dev_->device();
  if (desktopPipe_) vkDestroyPipeline(device, desktopPipe_, nullptr), desktopPipe_ = VK_NULL_HANDLE;
  if (weavePipe_) vkDestroyPipeline(device, weavePipe_, nullptr), weavePipe_ = VK_NULL_HANDLE;
  if (mediaWeavePipe_) vkDestroyPipeline(device, mediaWeavePipe_, nullptr), mediaWeavePipe_ = VK_NULL_HANDLE;
  if (flatPlainPipe_) vkDestroyPipeline(device, flatPlainPipe_, nullptr), flatPlainPipe_ = VK_NULL_HANDLE;
  if (flatPipe_) vkDestroyPipeline(device, flatPipe_, nullptr), flatPipe_ = VK_NULL_HANDLE;
  if (fullSourcePipe_) vkDestroyPipeline(device, fullSourcePipe_, nullptr), fullSourcePipe_ = VK_NULL_HANDLE;
  if (refinePipe_) vkDestroyPipeline(device, refinePipe_, nullptr), refinePipe_ = VK_NULL_HANDLE;
  if (hudPipe_) vkDestroyPipeline(device, hudPipe_, nullptr), hudPipe_ = VK_NULL_HANDLE;
  for (VkPipeline &pipe : cursorPipe_) {
    if (pipe) vkDestroyPipeline(device, pipe, nullptr), pipe = VK_NULL_HANDLE;
  }
}

VkWeave::HudPush VkWeave::hudPush(VkExtent2D ext) const {
  HudPush p;
  p.w = (float)ext.width, p.h = (float)ext.height, p.hdr = nativeOut_ ? nativeColour_ : 0.0f;
  for (int i = 0; i < 9; i++) p.m[i / 3][i % 3] = colourM_[i];
  return p;
}

/* (v1.66) weave.frag's toPanel, for a colour that is given from here */
static void toPanel(float *c, const float m[9], float k) {
  float l[3];
  for (int i = 0; i < 3; i++) l[i] = std::pow(std::max(c[i], 0.0f), 2.2f);
  for (int i = 0; i < 3; i++) c[i] = std::pow(std::max(0.0f, l[i] + k * (m[i * 3] * l[0] + m[i * 3 + 1] * l[1] + m[i * 3 + 2] * l[2] - l[i])), 1.0f / 2.2f);
}

// All rectangles are clipped to the same output. Empty rectangles carry no damage.
static VkRect2D mergeDamage(VkRect2D a, VkRect2D b) {
  if (!a.extent.width) return b;
  if (!b.extent.width) return a;
  const int x0 = std::min(a.offset.x,b.offset.x), y0 = std::min(a.offset.y,b.offset.y);
  const int x1 = std::max(a.offset.x+int(a.extent.width), b.offset.x+int(b.extent.width));
  const int y1 = std::max(a.offset.y+int(a.extent.height), b.offset.y+int(b.extent.height));
  return {{x0,y0},{uint32_t(x1-x0),uint32_t(y1-y0)}};
}

static VkRect2D intersectArea(VkRect2D a, VkRect2D b) {
  const int x0 = std::max(a.offset.x,b.offset.x), y0 = std::max(a.offset.y,b.offset.y);
  const int x1 = std::min(a.offset.x+int(a.extent.width), b.offset.x+int(b.extent.width));
  const int y1 = std::min(a.offset.y+int(a.extent.height), b.offset.y+int(b.extent.height));
  if (x1 <= x0 || y1 <= y0) return {};
  return {{x0,y0},{uint32_t(x1-x0),uint32_t(y1-y0)}};
}

VkRect2D VkWeave::CursorPush::bounds(VkExtent2D ext) const {
  const float s = at[2];
  if (!(s > 0.0f)) return {};
  const float before = s * (at[3] >= 0.0f ? 1.25f : 0.30f) + colour[3] * 1.3f, after = s * 1.35f + colour[3] * 1.3f;
  const int x0 = std::max(0, (int)(at[0] - before)), y0 = std::max(0, (int)(at[1] - before));
  const int x1 = std::min((int)ext.width, (int)(at[0] + after) + 1), y1 = std::min((int)ext.height, (int)(at[1] + after) + 1);
  if (x1 <= x0 || y1 <= y0) return {};
  return {{x0,y0},{uint32_t(x1-x0),uint32_t(y1-y0)}};
}

/* (v1.58) the woven cursor, on top of what is painted: a small box, once per channel */
void VkWeave::drawCursor(VkCommandBuffer cb, VkRenderingInfo &ri, VkRenderingAttachmentInfo &att, VkDescriptorSet set, VkExtent2D ext) {
  if (!cursorPipe_[0] || !(cursor_.at[2] > 0.0f)) return;
  const VkRect2D box = intersectArea(cursor_.bounds(ext),ri.renderArea);
  if (!box.extent.width) return;
  VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  mb.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  mb.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                       VK_DEPENDENCY_BY_REGION_BIT, 1, &mb, 0, nullptr, 0, nullptr);
  att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  vkCmdBeginRendering(cb, &ri);
  const VkRect2D whole{{0, 0}, ext};
  vkCmdSetScissor(cb, 0, 1, &box);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, cursorLay_, 0, 1, &set, 0, nullptr);
  for (int c = 0; c < 3; c++) {
    CursorPush p = cursor_;
    p.channel = c;
    if (nativeOut_) toPanel(p.colour, colourM_, nativeColour_);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, cursorPipe_[c]);
    vkCmdPushConstants(cb, cursorLay_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof p, &p);
    vkCmdDraw(cb, 3, 1, 0, 0);
  }
  vkCmdSetScissor(cb, 0, 1, &whole);
  vkCmdEndRendering(cb);
}

void VkWeave::writeWeaveSet(VkDescriptorSet set, VkBuffer ubo, const WeaveImages &images, WeaveBindings *bindings) {
  const VkSampler sampler = dev_->sampler();
  const bool sameSampler = bindings && bindings->sampler == sampler;
  const std::array<VkImageView, kWeaveImageBindings> views = {
      images.source, corrA_.view, corrB_.view, depth_.view,
      images.refinement ? images.refinement : black_.view,
      wall_.valid() ? wall_.view : sal_.valid() ? sal_.view : black_.view,
      images.videoDesktop ? images.videoDesktop : saverC_.valid() ? saverC_.view : black_.view,
      images.glassDesktop ? images.glassDesktop : saverD_.valid() ? saverD_.view : black_.view,
      images.reveal ? images.reveal : black_.view,
      images.comparisonSource ? images.comparisonSource : black_.view,
      images.backdrop ? images.backdrop : black_.view,
      images.seeThrough ? images.seeThrough : black_.view,
      images.backdropAverage ? images.backdropAverage : black_.view};
  const VkDescriptorBufferInfo bufferInfo{ubo, 0, kUboBytes};
  std::array<VkDescriptorImageInfo, kWeaveImageBindings> imageInfos;
  std::array<VkWriteDescriptorSet, kWeaveImageBindings + 1> writes;
  uint32_t count = 0;
  for (uint32_t i = 0; i < views.size(); ++i) {
    // The frame generator and effect chain can recycle source views outside this class.
    const bool external = (i == 0 && images.externalSource) ||
                          (i == kComparisonBinding && images.externalComparisonSource) ||
                          ((i == kBackdropBinding || i == kAverageBinding) && images.externalBackdrop);
    if (sameSampler && !external && views[i] && bindings->views[i] == views[i]) continue;
    imageInfos[i] = {sampler, views[i], VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet &write = writes[count++];
    write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = set;
    write.dstBinding = i < 3 ? i : i + 1;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &imageInfos[i];
    if (bindings) bindings->views[i] = external ? VK_NULL_HANDLE : views[i];
  }
  if (!bindings || bindings->ubo != ubo) {
    VkWriteDescriptorSet &write = writes[count++];
    write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = set;
    write.dstBinding = 3;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.pBufferInfo = &bufferInfo;
  }
  if (count) vkUpdateDescriptorSets(dev_->device(), count, writes.data(), 0, nullptr);
  if (bindings) {
    bindings->sampler = sampler;
    bindings->ubo = ubo;
  }
}

void VkWeave::destroyDescriptorImage(VkImg &image) {
  // Clear references before Vulkan can recycle the handle for a different view.
  if (image.view) {
    for (FrameSlot &slot : slots_) {
      for (WeaveBindings *bindings : {&slot.weaveBindings, &slot.refineBindings})
        std::replace(bindings->views.begin(), bindings->views.end(), image.view, VkImageView{});
      if (slot.hudAtlas == image.view) slot.hudAtlas = VK_NULL_HANDLE;
    }
  }
  dev_->destroyImg(image);
}

void VkWeave::writeHudSet(VkDescriptorSet set, VkImageView atlasView) {
  VkDescriptorImageInfo ai{dev_->sampler(), atlasView, VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet hw{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  hw.dstSet = set;
  hw.dstBinding = 0;
  hw.descriptorCount = 1;
  hw.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  hw.pImageInfo = &ai;
  vkUpdateDescriptorSets(dev_->device(), 1, &hw, 0, nullptr);
}

VkDescriptorSet VkWeave::newSet(VkDescriptorSetLayout lay) {
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = pool_;
  ai.descriptorSetCount = 1;
  ai.pSetLayouts = &lay;
  VkDescriptorSet s = VK_NULL_HANDLE;
  if (vkAllocateDescriptorSets(dev_->device(), &ai, &s) != VK_SUCCESS) return VK_NULL_HANDLE;
  return s;
}

bool VkWeave::createFrames(std::string *err) {
  if (cmdPool_ == VK_NULL_HANDLE) {
    VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpi.queueFamilyIndex = dev_->queueFamily();
    cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if (vkCreateCommandPool(dev_->device(), &cpi, nullptr, &cmdPool_) != VK_SUCCESS) {
      if (err) *err = "vkCreateCommandPool falló";
      return false;
    }
  }
  slots_.assign(imgs_.size(), FrameSlot{});
  /* the card's timestamps (experimental branch): two per slot */
  {
    VkPhysicalDeviceProperties pp{};
    vkGetPhysicalDeviceProperties(dev_->phys(), &pp);
    uint32_t qn = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(dev_->phys(), &qn, nullptr);
    std::vector<VkQueueFamilyProperties> qp(qn);
    vkGetPhysicalDeviceQueueFamilyProperties(dev_->phys(), &qn, qp.data());
    const bool validas = dev_->queueFamily() < qn && qp[dev_->queueFamily()].timestampValidBits > 0;
    timestampMask_ = validas ? UINT64_MAX >> (64 - qp[dev_->queueFamily()].timestampValidBits) : 0;
    periodoMarcaNs_ = validas ? (double)pp.limits.timestampPeriod : 0.0;
    if (marcas_ == VK_NULL_HANDLE && validas) {
      VkQueryPoolCreateInfo qpi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
      qpi.queryType = VK_QUERY_TYPE_TIMESTAMP;
      qpi.queryCount = kStampQueries + 2;   /* the last two time one budgeted neural pass */
      if (vkCreateQueryPool(dev_->device(), &qpi, nullptr, &marcas_) != VK_SUCCESS) {
        marcas_ = VK_NULL_HANDLE;
        periodoMarcaNs_ = 0.0;
      }
    }
    marcasPuestas_.assign(slots_.size(), false);
  }
  // Queue submission makes these coherent host writes visible to the device.
  auto createMappedBuffer = [&](VkDeviceSize bytes, VkBufferUsageFlags usage, VkBuffer &buffer, VkDeviceMemory &memory,
                                void *&mapped, const char *name) {
    std::string detail;
    if (!dev_->createBuffer(bytes, usage, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            buffer, memory, &detail)) {
      if (err) *err = std::string(name) + ": " + detail;
      return false;
    }
    void *data = nullptr;
    const VkResult result = vkMapMemory(dev_->device(), memory, 0, bytes, 0, &data);
    if (result != VK_SUCCESS) {
      if (err) *err = std::string("vkMapMemory for ") + name + ": " + vkResultName(result);
      return false;
    }
    mapped = data;
    return true;
  };
  for (FrameSlot &s : slots_) {
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = cmdPool_;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(dev_->device(), &cai, &s.cmd) != VK_SUCCESS) {
      if (err) *err = "vkAllocateCommandBuffers falló";
      return false;
    }
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    if (vkCreateFence(dev_->device(), &fci, nullptr, &s.fence) != VK_SUCCESS) {
      if (err) *err = "vkCreateFence falló";
      return false;
    }
    VkSemaphoreCreateInfo smi{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    if (vkCreateSemaphore(dev_->device(), &smi, nullptr, &s.sem) != VK_SUCCESS) {
      if (err) *err = "vkCreateSemaphore falló";
      return false;
    }
    s.weave = newSet(srcSetLay_);
    s.weavePre = newSet(srcSetLay_);
    s.hud = newSet(hudSetLay_);
    if (!s.weave || !s.weavePre || !s.hud) {
      if (err) *err = "el charco de descriptores se quedó vacío";
      return false;
    }
    if (!createMappedBuffer(kUboBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, s.ubo, s.uboMem, s.uboMapped,
                            "weave uniform buffer") ||
        !createMappedBuffer(kUboBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, s.uboPre, s.uboPreMem, s.uboPreMapped,
                            "refinement uniform buffer") ||
        !createMappedBuffer(kMaxHudVerts * sizeof(HudVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, s.vbo, s.vboMem,
                            s.vboMapped, "HUD vertex buffer"))
      return false;
  }
  return true;
}

void VkWeave::destroyFrames() {
  if (!dev_) return;
  desktopImage_ = UINT32_MAX;
  if (desktopAcquireFence_) {
    vkDestroyFence(dev_->device(), desktopAcquireFence_, nullptr);
    desktopAcquireFence_ = VK_NULL_HANDLE;
  }
  pollCaptureCopies();
  for (auto &slot : directHosts_) {
    if (slot.fence) {
      directupload::retire(slot.buffer.region->head);
      slot.fence = VK_NULL_HANDLE;
    }
    slot.buffer.reset();
    slot.tried.reset();
  }
  for (auto &upload : memoryUploads_) {
    dev_->destroyImg(upload.dmaSource);
    upload.dmaLease.reset();
    if (upload.fence) vkDestroyFence(dev_->device(), upload.fence, nullptr);
    if (upload.pixels) vkUnmapMemory(dev_->device(), upload.memory);
    if (upload.stage) vkDestroyBuffer(dev_->device(), upload.stage, nullptr);
    if (upload.memory) vkFreeMemory(dev_->device(), upload.memory, nullptr);
    upload = {};
  }
  dev_->destroyImg(spareMemorySource_);
  spareMemoryFormat_ = VK_FORMAT_UNDEFINED;
  for (FrameSlot &s : slots_) {
    if (s.cmd && cmdPool_) vkFreeCommandBuffers(dev_->device(), cmdPool_, 1, &s.cmd);
    if (s.fence) vkDestroyFence(dev_->device(), s.fence, nullptr);
    if (s.sem) vkDestroySemaphore(dev_->device(), s.sem, nullptr);
    if (s.weave && pool_) vkFreeDescriptorSets(dev_->device(), pool_, 1, &s.weave);
    if (s.weavePre && pool_) vkFreeDescriptorSets(dev_->device(), pool_, 1, &s.weavePre);
    if (s.uboPreMapped) vkUnmapMemory(dev_->device(), s.uboPreMem);
    if (s.uboPre) vkDestroyBuffer(dev_->device(), s.uboPre, nullptr);
    if (s.uboPreMem) vkFreeMemory(dev_->device(), s.uboPreMem, nullptr);
    if (s.hud && pool_) vkFreeDescriptorSets(dev_->device(), pool_, 1, &s.hud);
    if (s.uboMapped) vkUnmapMemory(dev_->device(), s.uboMem);
    if (s.ubo) vkDestroyBuffer(dev_->device(), s.ubo, nullptr);
    if (s.uboMem) vkFreeMemory(dev_->device(), s.uboMem, nullptr);
    if (s.vboMapped) vkUnmapMemory(dev_->device(), s.vboMem);
    if (s.vbo) vkDestroyBuffer(dev_->device(), s.vbo, nullptr);
    if (s.vboMem) vkFreeMemory(dev_->device(), s.vboMem, nullptr);
    if (s.revealPixels) vkUnmapMemory(dev_->device(), s.revealMemory);
    if (s.revealStage) vkDestroyBuffer(dev_->device(), s.revealStage, nullptr);
    if (s.revealMemory) vkFreeMemory(dev_->device(), s.revealMemory, nullptr);
    if (s.seePixels) vkUnmapMemory(dev_->device(), s.seeMemory);
    if (s.seeStage) vkDestroyBuffer(dev_->device(), s.seeStage, nullptr);
    if (s.seeMemory) vkFreeMemory(dev_->device(), s.seeMemory, nullptr);
    s = FrameSlot{};
  }
  slots_.clear();
  marcasPuestas_.clear();
  if (marcas_) {
    vkDestroyQueryPool(dev_->device(), marcas_, nullptr);
    marcas_ = VK_NULL_HANDLE;
  }
  if (cmdPool_) {
    vkDestroyCommandPool(dev_->device(), cmdPool_, nullptr);
    cmdPool_ = VK_NULL_HANDLE;
  }
}

/* A buffer the CPU is going to READ (what comes down from the card). It has to be requested with HOST_CACHED: without that
   NVIDIA gives the first memory type that meets "visible and coherent", which is the write-combined one, without cache, and
   reading it point by point is extremely slow. MEASURED on 25 Nov (v0.69): bringing down the 518 x 518 copy (1 MB) for the
   network took 75 ms per estimation in the drawing thread, nine panel refreshes stopped each time, and that is why the
   viewer ran at ~80 frames per second with the converter and only ~8 maps per second came out. If the card has no cached
   memory, it falls to the earlier type. */
static bool crearBufferDeLectura(VkDev *dev, VkDeviceSize bytes, VkBuffer &buf, VkDeviceMemory &mem,
                                 std::string *err) {
  const VkMemoryPropertyFlags base = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  std::string e1;
  if (dev->createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, base | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, buf,
                        mem, &e1))
    return true;
  return dev->createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, base, buf, mem, err);
}

void VkWeave::waitIdle() {
  if (dev_ && dev_->device()) vkDeviceWaitIdle(dev_->device());
}

void VkWeave::destroy() {
  if (!dev_) return;
  waitIdle();
  efectos_.destruir();   /* (v1.18) */
  seeEffects_.destruir();
  seeSplit_.destroy(*dev_);
  dev_->destroyImg(blanco_);
  destroyFrames();
  for (Keep &k : keep_)
    if (!k.pooled) dev_->destroyImg(k.img);
  keep_.clear();
  if (!nextPooled_) dev_->destroyImg(next_);
  next_ = {};
  nextMemoryFormat_ = VK_FORMAT_UNDEFINED;
  nextCapture_ = {};
  neuralDropAll();   /* (2.7.5) the neural pass's pictures and the frames it kept */
  dev_->destroyImg(black_);
  dev_->destroyImg(corrA_);
  dev_->destroyImg(corrB_);
  dev_->destroyImg(atlas_);
  dev_->destroyImg(small_);
  dev_->destroyImg(depth_);
  dev_->destroyImg(revealImage_);
  revealFrame_.reset(), revealUploaded_.reset(), revealFailed_ = false;
  revealInitialized_ = revealContainsPixels_ = false;
  dev_->destroyImg(seeBackdrop_);
  dev_->destroyImg(seeMap_);
  dev_->destroyImg(seeVideo_);
  dev_->destroyImg(seeGlass_);
  videoLaidOut_ = false;
  videoPicture_.reset(), videoUploaded_.reset();
  maskUploaded_=0;
  seeFrame_.reset(), seeUploaded_.reset(), seeSerial_ = seeEffectsSerial_ = seeEffectsSettings_ = 0, seeRow_ = seeRowEnd_ = 0, seeSince_ = seeAsked_ = -1.0, effectsSplit_ = false, seeView_ = VK_NULL_HANDLE;
  seeWhole_ = seeFailed_ = seeBackdropLaidOut_ = seeMapLaidOut_ = false;
  dev_->destroyImg(fino_);
  fino_ = VkImg{};
  finoW_ = finoH_ = 0;
  finoFirma_.clear();
  finoPintado_ = false;
  dev_->destroyImg(sal_);
  dev_->destroyImg(wall_);
  saverPass_.destroy(), saverInit_ = false;
  dev_->destroyImg(saverC_), dev_->destroyImg(saverD_);
  saverC_ = saverD_ = VkImg{};
  if (wallStage_) vkDestroyBuffer(dev_->device(), wallStage_, nullptr);
  if (wallStageMem_) vkFreeMemory(dev_->device(), wallStageMem_, nullptr);
  wallStage_ = VK_NULL_HANDLE, wallStageMem_ = VK_NULL_HANDLE;
  dev_->destroyImg(saverDepth_);
  saverDepth_ = VkImg{};
  if (saverDepthStage_) vkDestroyBuffer(dev_->device(), saverDepthStage_, nullptr);
  if (saverDepthStageMem_) vkFreeMemory(dev_->device(), saverDepthStageMem_, nullptr);
  saverDepthStage_ = VK_NULL_HANDLE, saverDepthStageMem_ = VK_NULL_HANDLE;
  saverDepthSide_ = 0, saverDepthToCopy_ = saverDepthOn_ = false;
  sal_ = VkImg{};
  salLado_ = 0;
  if (salStage_) vkDestroyBuffer(dev_->device(), salStage_, nullptr);
  if (salStageMem_) vkFreeMemory(dev_->device(), salStageMem_, nullptr);
  salStage_ = VK_NULL_HANDLE;
  salStageMem_ = VK_NULL_HANDLE;
  if (smallStage_) vkDestroyBuffer(dev_->device(), smallStage_, nullptr);
  if (smallStageMem_) vkFreeMemory(dev_->device(), smallStageMem_, nullptr);
  if (recorte_.valid()) dev_->destroyImg(recorte_);   /* (v1.18) */
  recEstado_ = 0;
  if (recorteStage_) vkDestroyBuffer(dev_->device(), recorteStage_, nullptr);
  if (recorteStageMem_) vkFreeMemory(dev_->device(), recorteStageMem_, nullptr);
  recorteStage_ = VK_NULL_HANDLE, recorteStageMem_ = VK_NULL_HANDLE;
  if (mapStage_) vkDestroyBuffer(dev_->device(), mapStage_, nullptr);
  if (mapStageMem_) vkFreeMemory(dev_->device(), mapStageMem_, nullptr);
  mapStage_ = VK_NULL_HANDLE;
  mapStageMem_ = VK_NULL_HANDLE;
  depthW_ = depthH_ = 0;
  if (smallUbo_) vkDestroyBuffer(dev_->device(), smallUbo_, nullptr);
  if (smallUboMem_) vkFreeMemory(dev_->device(), smallUboMem_, nullptr);
  smallStage_ = smallUbo_ = VK_NULL_HANDLE;
  smallStageMem_ = smallUboMem_ = VK_NULL_HANDLE;
  smallSet_ = VK_NULL_HANDLE;
  smallW_ = smallH_ = 0;
  depthUsable_ = false;
  destroyPipelines();
  if (cursorLay_) vkDestroyPipelineLayout(dev_->device(), cursorLay_, nullptr), cursorLay_ = VK_NULL_HANDLE;
  if (weaveLay_) vkDestroyPipelineLayout(dev_->device(), weaveLay_, nullptr), weaveLay_ = VK_NULL_HANDLE;
  if (hudLay_) vkDestroyPipelineLayout(dev_->device(), hudLay_, nullptr), hudLay_ = VK_NULL_HANDLE;
  if (srcSetLay_) vkDestroyDescriptorSetLayout(dev_->device(), srcSetLay_, nullptr);
  if (hudSetLay_) vkDestroyDescriptorSetLayout(dev_->device(), hudSetLay_, nullptr);
  if (pool_) vkDestroyDescriptorPool(dev_->device(), pool_, nullptr);
  pool_ = VK_NULL_HANDLE;
  destroySwapchain();
  dev_ = nullptr;
}

bool VkWeave::resize(int w, int h) {
  if (!dev_) return false;
  waitIdle();
  destroyFrames();
  for (Keep &k : keep_)
    if (!k.pooled) dev_->destroyImg(k.img);
  keep_.clear();
  if (!nextPooled_) dev_->destroyImg(next_);
  next_ = {};
  nextMemoryFormat_ = VK_FORMAT_UNDEFINED;
  nextCapture_ = {};
  neuralDropAll();   /* (2.7.5) the neural pass's pictures and the frames it kept */
  /* the refining's image goes with the swapchain's format: it is remade when needed */
  dev_->destroyImg(fino_);
  fino_ = VkImg{};
  finoW_ = finoH_ = 0;
  finoFirma_.clear();
  finoPintado_ = false;
  const VkFormat previousFormat = fmt_;
  destroySwapchain();
  std::string err;
  const bool swapchainReady = createSwapchain(w, h, &err) && prepareNativeOut(w, h, &err);
  // Viewport and scissor are dynamic. A resize with the same colour format can keep the graphics pipelines.
  if (fmt_ != previousFormat) destroyPipelines();
  if (!swapchainReady || (!weavePipe_ && !createPipelines(&err)) || !createFrames(&err)) {
    destroyFrames();
    destroyPipelines();
    lost_ = true;
    std::fprintf(stderr, "[vulkan] no se pudo rehacer el dibujado: %s\n", err.c_str());
    return false;
  }
  lost_ = false;
  return true;
}

/* ------------------------------------------------------------------ images
   ------------------------------------------------------------------ */

void VkWeave::barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to, VkAccessFlags srcA,
                      VkAccessFlags dstA) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = srcA;
  b.dstAccessMask = dstA;
  b.oldLayout = from;
  b.newLayout = to;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &b);
}

bool VkWeave::setDesktopReveal(std::shared_ptr<const desk3d::RevealFrame> frame) {
  if (!scenes_ || revealFailed_) frame.reset();
  if (frame == revealFrame_) return false;
  revealFrame_ = std::move(frame);
  return true;
}

bool VkWeave::needsRevealCopy(int side) const {
  static_assert(std::tuple_size<decltype(revealVersions_)>::value == desk3d::kRevealStrips);
  const auto &s = revealFrame_->strips[side];
  return s.width > 0 && s.height > 0 && (!revealContainsPixels_ || !s.version || s.version != revealVersions_[side]);
}

bool VkWeave::prepareReveal(FrameSlot &slot) {
  if (!revealFrame_ || revealFrame_ == revealUploaded_.lock() || revealFailed_) return false;
  constexpr int w = desk3d::kRevealWidth, h = desk3d::kRevealHeight;
  const size_t bytes = revealFrame_->rgba.size();
  std::string err;
  const bool imageReady = revealImage_.valid() ||
      dev_->createImage(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, revealImage_, &err);
  if (imageReady && bytes > slot.revealCapacity) {
    if (slot.revealPixels) vkUnmapMemory(dev_->device(), slot.revealMemory);
    if (slot.revealStage) vkDestroyBuffer(dev_->device(), slot.revealStage, nullptr);
    if (slot.revealMemory) vkFreeMemory(dev_->device(), slot.revealMemory, nullptr);
    slot.revealStage = VK_NULL_HANDLE, slot.revealMemory = VK_NULL_HANDLE, slot.revealPixels = nullptr;
    slot.revealCapacity = 0;
    if (dev_->createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           slot.revealStage, slot.revealMemory, &err) &&
        vkMapMemory(dev_->device(), slot.revealMemory, 0, bytes, 0, &slot.revealPixels) == VK_SUCCESS)
      slot.revealCapacity = bytes;
  }
  if (!imageReady || !slot.revealPixels) {
    revealFailed_ = true;
    std::fprintf(stderr, "[full3d] auxiliary texture unavailable: %s\n", err.c_str());
    return false;
  }
  for (int i = 0; i < desk3d::kRevealStrips; ++i) {
    if (!needsRevealCopy(i)) continue;
    const auto &s = revealFrame_->strips[i];
    std::memcpy(static_cast<uint8_t *>(slot.revealPixels)+s.offset, revealFrame_->rgba.data()+s.offset, s.bytes());
  }
  return true;
}

void VkWeave::recordReveal(VkCommandBuffer cb, const FrameSlot &slot, bool upload) {
  VkImageMemoryBarrier update{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  update.oldLayout = revealInitialized_ ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED;
  update.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  update.srcAccessMask = revealInitialized_ ? VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT : 0;
  update.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  update.srcQueueFamilyIndex = update.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  update.image = revealImage_.img;
  update.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(cb, revealInitialized_ ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &update);
  if (upload) {
    VkBufferImageCopy copies[desk3d::kRevealStrips]{};
    uint32_t count = 0;
    for (int i = 0; i < desk3d::kRevealStrips; ++i) {
      const auto &strip = revealFrame_->strips[i];
      if (!needsRevealCopy(i)) continue;
      auto &copy = copies[count++];
      copy.bufferOffset = strip.offset;
      copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      copy.imageOffset = {0, i * desk3d::kRevealStripHeight, 0};
      copy.imageExtent = {(uint32_t)strip.width, (uint32_t)strip.height, 1};
    }
    if (count) vkCmdCopyBufferToImage(cb, slot.revealStage, revealImage_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, count, copies);
  } else {
    const VkClearColorValue zero{};
    vkCmdClearColorImage(cb, revealImage_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &update.subresourceRange);
  }
  update.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  update.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  update.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  update.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &update);
}

void VkWeave::revealParams(uint8_t *ubo) const {
  memcpy(ubo + kOffRevealFront, revealFrame_->front.data(), 16);
  for (int i = 0; i < desk3d::kRevealStrips; ++i) {
    const auto &s = revealFrame_->strips[i];
    const float sample[4] = {(float)s.width / desk3d::kRevealWidth, (float)s.height / desk3d::kRevealHeight,
                             (float)i / desk3d::kRevealStrips, revealFrame_->depth};
    memcpy(ubo + kOffRevealRect + 16 * i, s.rect.data(), 16);
    memcpy(ubo + kOffRevealSample + 16 * i, sample, 16);
  }
}

bool VkWeave::setDesktopSeeThrough(std::shared_ptr<const desk3d::SeeThroughFrame> frame, const std::array<float, 8> &rects) {
  if (!scenes_ || seeFailed_) frame.reset();
  // The fast feed changes independently of the desktop mask. Let a stalled stream
  // expire rather than repeating a frozen frame underneath a moving window.
  auto live = frame && frame->video ? std::atomic_load(&frame->video->latest) : nullptr;
  if (live && steadyNow() - live->at > 0.25) live.reset();
  const auto placement = frame ? rects : std::array<float, 8>{};
  if (frame == seeFrame_ && live == videoPicture_ && placement == seeRects_) return false;
  seeRects_ = placement;
  glassPicture_ = frame && frame->soft ? (live && live->soft ? live->soft : frame->soft) : nullptr;
  videoPicture_ = std::move(live);
  if (!frame) seeSince_ = seeAsked_ = -1.0, maskUploaded_=0;
  else if (seeAsked_ < 0.0) seeAsked_ = steadyNow();
  seeFrame_ = std::move(frame);
  return true;
}

bool VkWeave::seeThroughBusy() const {
  if (!seeFrame_ || seeFailed_ || !finoEnUso_) return false;
  const double now = steadyNow();
  if (seeSince_ < 0.0) return now - seeAsked_ < 10.0;   /* the effects' chain may still be compiling; or never come */
  return seeRow_ < seeRowEnd_ || now - seeSince_ < kSeeThroughEase;
}

/* How much of the correction there is: all of it at once was a jump of the icons behind the window */
float VkWeave::seeThroughAmount() {
  if (seeSince_ < 0.0) seeSince_ = steadyNow();
  const double t = std::clamp((steadyNow() - seeSince_) / kSeeThroughEase, 0.02, 1.0);
  return (float)(t * t * (3.0 - 2.0 * t));
}

/* a draw that uploads nothing can show it */
bool VkWeave::seeReady() const {
  return finoEnUso_ && seeFrame_ && !seeFailed_ && seeWhole_ && seeView_ && seeFrame_ == seeUploaded_.lock();
}

/* What this draw uploads: the map whole, with the windows' places, and a band of the desktop's picture (33 MB at 4K: whole, it
   took more than a refresh). Only the rows that changed, if the one before got here */
VkWeave::SeeUpload VkWeave::prepareSeeThrough(FrameSlot &slot) {
  SeeUpload up;
  if (!seeFrame_ || seeFailed_) return up;
  const desk3d::SeeThroughFrame &f = *seeFrame_;
  const desk3d::SeeBackdrop &b = *f.backdrop;
  std::string err;
  const auto fail = [&] {
    seeFailed_ = true;
    std::fprintf(stderr, "[full3d] what is seen through the windows stays with them: %s\n", err.c_str());
    return SeeUpload{};
  };
  const auto image = [&](VkImg &img, int w, int h, VkFormat format, bool &laidOut, VkImageUsageFlags more = 0) {
    if (img.valid() && img.w == w && img.h == h) return true;
    if (img.valid()) waitIdle(), destroyDescriptorImage(img);
    laidOut = false;
    return dev_->createImage(w, h, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | more, img, &err);
  };
  if (!image(seeBackdrop_, b.picture.w, b.picture.h, VK_FORMAT_B8G8R8A8_UNORM, seeBackdropLaidOut_, VK_IMAGE_USAGE_TRANSFER_SRC_BIT) ||
      !image(seeMap_, f.w, f.uploadRows(), VK_FORMAT_R8G8_UNORM, seeMapLaidOut_)) return fail();
  if (!seeBackdropLaidOut_) seeSerial_ = 0, seeWhole_ = false;
  if (b.serial != seeSerial_) {
    const bool follows = seeWhole_ && seeRow_ >= seeRowEnd_ && b.previous == seeSerial_;
    seeWhole_ = follows;
    seeRow_ = follows ? b.from : 0, seeRowEnd_ = follows ? b.to : b.picture.h;
    seeSerial_ = b.serial;
  }
  const size_t row = (size_t)b.picture.w * 4, mapBytes = f.rg.size();
  up.map = !seeMapLaidOut_ || !f.mapSerial || maskUploaded_!=f.mapSerial;
  up.from = seeRow_, up.to = std::min(seeRowEnd_, seeRow_ + std::max(1, (int)(kSeeThroughBand / row)));
  const bool newVideo = videoPicture_ && videoPicture_ != videoUploaded_.lock();
  const bool hasUnder=f.under && glassPicture_ && f.under->valid() && f.under->w==glassPicture_->w && f.under->h==glassPicture_->h;
  const bool newGlass = glassPicture_ && (glassPicture_ != glassUploaded_.lock() || (hasUnder && f.under!=underUploaded_.lock()));
  if (!up.map && up.from >= up.to && !newVideo && !newGlass) return up;
  // Keep all three offsets independent and four-byte aligned, even for odd-sized displays.
  const size_t videoAt = (mapBytes + 3) / 4 * 4 + kSeeThroughBand;
  if (newVideo) {
    const auto &picture = videoPicture_->image;
    if (!image(seeVideo_, picture.w, picture.h, VK_FORMAT_B8G8R8A8_UNORM, videoLaidOut_)) return fail();
    up.videoOffset = videoAt;
  }
  const size_t glassAt = videoAt + (videoPicture_ ? videoPicture_->image.px.size() : 0);
  if (newGlass) {
    const auto &p = *glassPicture_;
    if (!image(seeGlass_, p.w, 2*p.h, VK_FORMAT_B8G8R8A8_UNORM, glassLaidOut_)) return fail();
    up.glassOffset = glassAt;
  }
  const size_t bytes = glassAt + (glassPicture_ ? glassPicture_->px.size()*(hasUnder ? 2 : 1) : 0);
  if (bytes > slot.seeCapacity) {
    if (slot.seePixels) vkUnmapMemory(dev_->device(), slot.seeMemory);
    if (slot.seeStage) vkDestroyBuffer(dev_->device(), slot.seeStage, nullptr);
    if (slot.seeMemory) vkFreeMemory(dev_->device(), slot.seeMemory, nullptr);
    slot.seeStage = VK_NULL_HANDLE, slot.seeMemory = VK_NULL_HANDLE, slot.seePixels = nullptr, slot.seeCapacity = 0;
    if (!dev_->createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            slot.seeStage, slot.seeMemory, &err) ||
        vkMapMemory(dev_->device(), slot.seeMemory, 0, bytes, 0, &slot.seePixels) != VK_SUCCESS) return fail();
    slot.seeCapacity = bytes;
  }
  if (up.map) std::memcpy(slot.seePixels, f.rg.data(), mapBytes);
  if (newGlass) std::memcpy((uint8_t *)slot.seePixels + glassAt, glassPicture_->px.data(), glassPicture_->px.size());
  if (newGlass && hasUnder) std::memcpy((uint8_t *)slot.seePixels+glassAt+glassPicture_->px.size(),f.under->px.data(),f.under->px.size());
  if (newVideo) std::memcpy((uint8_t *)slot.seePixels + videoAt, videoPicture_->image.px.data(), videoPicture_->image.px.size());
  if (up.to > up.from) std::memcpy((uint8_t *)slot.seePixels + (mapBytes + 3) / 4 * 4, &b.picture.px[(size_t)up.from * row], (size_t)(up.to - up.from) * row);
  return up;
}

/* The desktop's effects (a colour table, sharpening) run over the source before the weave, so the desktop's picture goes through
   the same chain, and its detail comes off the source before (see_split.h). `w` x `h`: the source. The chain runs when that picture changes, not on every frame. An effect that moves or reads the depth gives something else each
   time: with one of those the correction is off. Says whether the correction can be shown in this draw */
bool VkWeave::prepareSeeEffects(bool effectsShown, bool whole, bool settled, int w, int h) {
  seeEffectsRun_ = false, seeView_ = VK_NULL_HANDLE;
  if (!effectsShown) {
    if (seeEffectsSettings_) {
      VkImageView none = VK_NULL_HANDLE;
      seeEffects_.ajustar({}), seeEffects_.preparar(seeBackdrop_.w, seeBackdrop_.h, &none);
      seeEffectsSettings_ = 0;
    }
    if (whole) seeView_ = seeBackdrop_.view;
    return whole;
  }
  /* nor with the effects' preview, which shows their output as it is */
  if (efectos_.changesWithTime() || efectos_.readsDepth() || vista_[2] > 0.0f) return false;
  if (seeEffectsSettings_ != efectos_.settingsSerial()) {
    seeEffects_.ajustar(efectos_.settings());
    seeEffectsSettings_ = efectos_.settingsSerial();
  }
  VkImageView out = VK_NULL_HANDLE;
  if (!seeEffects_.preparar(seeBackdrop_.w, seeBackdrop_.h, &out) || !whole || !seeSplit_.prepare(*dev_, w, h)) return false;
  /* with the rows that changed all here: before, the chain would keep a picture of two moments */
  seeEffectsRun_ = settled && (seeEffects_.sucia() || seeSplit_.fresh() || seeEffectsSerial_ != seeSerial_);
  if (seeEffectsRun_) seeEffectsSerial_ = seeSerial_;
  seeView_ = out;
  return true;
}

void VkWeave::recordSeeThrough(VkCommandBuffer cb, const FrameSlot &slot, const SeeUpload &upload) {
  const auto copy = [&](const VkImg &img, bool &laidOut, VkDeviceSize at, int from, int rows) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = laidOut ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcAccessMask = laidOut ? VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT : 0;
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img.img;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, laidOut ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                    VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkBufferImageCopy c{};
    c.bufferOffset = at;
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageOffset = {0, from, 0};
    c.imageExtent = {(uint32_t)img.w, (uint32_t)rows, 1};
    vkCmdCopyBufferToImage(cb, slot.seeStage, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    laidOut = true;
  };
  if (upload.glassOffset) {
    const auto &p=seeFrame_->under;
    const bool both=p && p->valid() && p->w==seeGlass_.w && p->h==seeGlass_.h/2;
    copy(seeGlass_, glassLaidOut_, upload.glassOffset, 0, both ? seeGlass_.h : seeGlass_.h/2);
  }
  if (upload.videoOffset) copy(seeVideo_, videoLaidOut_, upload.videoOffset, 0, seeVideo_.h);
  if (upload.map) copy(seeMap_, seeMapLaidOut_, 0, 0, seeMap_.h);
  if (upload.to > upload.from) copy(seeBackdrop_, seeBackdropLaidOut_, (seeFrame_->rg.size() + 3) / 4 * 4, upload.from, upload.to - upload.from);
}

bool VkWeave::uploadR8(const uint8_t *px, int w, int h, VkImg &out, std::string *err, VkFormat fmt, int canales) {
  if (!px || w <= 0 || h <= 0 || canales < 1) {
    if (err) *err = "imagen de 8 bits sin datos";
    return false;
  }
  std::string e2;
  destroyDescriptorImage(out);
  const VkDeviceSize n = (VkDeviceSize)w * (VkDeviceSize)h * (VkDeviceSize)canales;
  if (!dev_->createImage(w, h, fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, out,
                         &e2)) {
    if (err) *err = "imagen R8: " + e2;
    return false;
  }
  /* (3.5.14) uploadBytes makes the staging buffer itself: one made here before it was overwritten and never freed (the
     validation layer at exit: VUID-vkDestroyDevice-device-05137, 8 VkBuffer and 8 VkDeviceMemory, one for each upload) */
  VkBuffer stage = VK_NULL_HANDLE;
  VkDeviceMemory stageMem = VK_NULL_HANDLE;
  if (!dev_->uploadBytes(px, n, stage, stageMem, &e2)) {
    if (err) *err = "buffer de paso: " + e2;
    if (stage) vkDestroyBuffer(dev_->device(), stage, nullptr);
    if (stageMem) vkFreeMemory(dev_->device(), stageMem, nullptr);
    return false;
  }
  VkCommandBuffer cb = dev_->beginOneTime(&e2);
  if (!cb) {
    if (err) *err = "buffer de mando: " + e2;
    vkDestroyBuffer(dev_->device(), stage, nullptr);
    vkFreeMemory(dev_->device(), stageMem, nullptr);
    return false;
  }
  barrier(cb, out.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
          VK_ACCESS_TRANSFER_WRITE_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  reg.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
  vkCmdCopyBufferToImage(cb, stage, out.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
  barrier(cb, out.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_SHADER_READ_BIT);
  const bool ok = dev_->endOneTime(cb, &e2);
  vkDestroyBuffer(dev_->device(), stage, nullptr);
  vkFreeMemory(dev_->device(), stageMem, nullptr);
  if (!ok && err) *err = e2;
  return ok;
}

bool VkWeave::uploadRgba8(const uint8_t *px, int w, int h, VkImg &out, std::string *err) {
  if (!px || w <= 0 || h <= 0) {
    if (err) *err = "imagen RGBA sin datos";
    return false;
  }
  std::string e2;
  destroyDescriptorImage(out);
  VkDeviceSize n = (VkDeviceSize)w * (VkDeviceSize)h * 4u;
  if (!dev_->createImage(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         out, &e2)) {
    if (err) *err = "imagen RGBA: " + e2;
    return false;
  }
  VkBuffer stage = VK_NULL_HANDLE;   /* (3.5.14) made by uploadBytes alone, as in uploadR8 */
  VkDeviceMemory stageMem = VK_NULL_HANDLE;
  if (!dev_->uploadBytes(px, n, stage, stageMem, &e2)) {
    if (err) *err = "buffer de paso: " + e2;
    if (stage) vkDestroyBuffer(dev_->device(), stage, nullptr);
    if (stageMem) vkFreeMemory(dev_->device(), stageMem, nullptr);
    return false;
  }
  VkCommandBuffer cb = dev_->beginOneTime(&e2);
  if (!cb) {
    if (err) *err = "buffer de mando: " + e2;
    vkDestroyBuffer(dev_->device(), stage, nullptr);
    vkFreeMemory(dev_->device(), stageMem, nullptr);
    return false;
  }
  barrier(cb, out.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  reg.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
  vkCmdCopyBufferToImage(cb, stage, out.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
  barrier(cb, out.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_SHADER_READ_BIT);
  const bool ok = dev_->endOneTime(cb, &e2);
  vkDestroyBuffer(dev_->device(), stage, nullptr);
  vkFreeMemory(dev_->device(), stageMem, nullptr);
  if (!ok && err) *err = e2;
  return ok;
}

bool VkWeave::prepareMemoryUpload(MemoryUploadSlot &slot, VkDeviceSize size, std::string *err) {
  const VkDevice device = dev_->device();
  if (!slot.cmd) {
    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc.commandPool = cmdPool_;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(device, &alloc, &slot.cmd) != VK_SUCCESS) {
      if (err) *err = "Could not allocate a capture upload command buffer";
      return false;
    }
  }
  if (!slot.fence) {
    VkFenceCreateInfo info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    if (vkCreateFence(device, &info, nullptr, &slot.fence) != VK_SUCCESS) {
      if (err) *err = "Could not create a capture upload fence";
      return false;
    }
  }
  if (size <= slot.capacity) return true;
  if (slot.pixels) vkUnmapMemory(device, slot.memory);
  if (slot.stage) vkDestroyBuffer(device, slot.stage, nullptr);
  if (slot.memory) vkFreeMemory(device, slot.memory, nullptr);
  slot.pixels = nullptr;
  slot.capacity = 0;
  slot.stage = VK_NULL_HANDLE;
  slot.memory = VK_NULL_HANDLE;
  if (!dev_->createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          slot.stage, slot.memory, err)) return false;
  if (vkMapMemory(device, slot.memory, 0, size, 0, &slot.pixels) != VK_SUCCESS) {
    if (err) *err = "Could not map a capture upload buffer";
    return false;
  }
  slot.capacity = size;
  return true;
}

void VkWeave::replaceSource(VkImg img, VkFormat memoryFormat) {
  /* (2.7.5) a picture of the neural pass that never came in goes back to its pool by itself: nothing to destroy */
  if (next_.img != img.img && !nextPooled_) {
    // A source replaced before presentation can already be queued for upload or frame generation.
    if (nextMemoryFormat_ != VK_FORMAT_UNDEFINED) waitIdle();
    destroyDescriptorImage(next_);
  }
  next_ = img;
  nextMemoryFormat_ = memoryFormat;
  nextCapture_ = {};
  nextPooled_ = false, neuralShown_ = false;   /* a frame as it came, until the pass has made its picture of it */
}

/* ---------------- (2.7.5) the neural plugin's pass (vkweave.h, neuralSource) ---------------- */
/* where the preview's line cuts the source, in parts of its width: the arithmetic of pintarVista. Below 0: no line in sight */
float VkWeave::neuralLine(int w, int h) const {
  if (!(vista_[2] > 0.0f && vista_[3] > 0.0f && vista_[4] > 0.0f) || vistaSoloIzq_ || w <= 0 || h <= 0) return -1.0f;
  const float W = (float)ext_.width, H = (float)ext_.height;
  int rx = (int)std::lround(vista_[0] * W), ry = (int)std::lround(vista_[1] * H);
  int rw = (int)std::lround(vista_[2] * W), rh = (int)std::lround(vista_[3] * H);
  rx = std::max(0, std::min(rx, (int)W - 2)), ry = std::max(0, std::min(ry, (int)H - 2));
  rw = std::max(2, std::min(rw, (int)W - rx)), rh = std::max(2, std::min(rh, (int)H - ry));
  const float prop = (float)w / (float)h;
  int iw = rw, ih = (int)std::lround(rw / prop);
  if (ih > rh) ih = rh, iw = (int)std::lround(rh * prop);
  iw &= ~1;
  const int ix = rx + (rw - iw) / 2;
  const int md = std::max(ix + 2, std::min(ix + iw - 2, (int)std::lround(vista_[4] * W)));
  return std::max(0.0f, std::min(1.0f, (float)(md - ix) / (float)std::max(1, iw)));
}

/* the depth map the weave holds (how near in its first channel; the left eye's, so off by that eye's parallax at an edge) */
NeuralStage::Depth VkWeave::neuralDepth() const {
  NeuralStage::Depth d;
  if (depthUsable_ && depth_.valid() && depthW_ > 1 && depthH_ > 1)
    d.image = depth_.img, d.format = depthCanales_ == 4 ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8_UNORM, d.w = depthW_, d.h = depthH_;
  return d;
}

/* a picture to write to: one of the pool that no slot shows and that is not waiting to come in, or a new one */
VkWeave::NeuralOut *VkWeave::neuralTarget(int w, int h, VkFormat format) {
  if (format != neuralPoolFormat_ || w != neuralPoolW_ || h != neuralPoolH_) {
    for (NeuralOut &o : neuralPool_) o.retired = true;   /* another size: they go as they stop being shown (neuralRelease) */
    neuralPoolFormat_ = format, neuralPoolW_ = w, neuralPoolH_ = h;
  }
  const auto inUse = [&](const VkImg &img) {
    if (next_.img == img.img) return true;
    for (const Keep &k : keep_)
      if (k.img.img == img.img) return true;
    return false;
  };
  size_t live = 0;
  for (NeuralOut &o : neuralPool_) {
    if (o.retired) continue;
    live++;
    if (!inUse(o.img) && neural_->finished(o.writer)) return &o;
  }
  if (live >= 8) return nullptr;
  NeuralOut made;
  std::string err;
  if (!dev_->createImage(w, h, format, VK_IMAGE_USAGE_SAMPLED_BIT, made.img, &err)) {
    dev_->destroyImg(made.img);
    return nullptr;
  }
  neuralPool_.push_back(made);
  return &neuralPool_.back();
}

/* the frames kept whose run the card has finished go (a memory frame back to the spare, to be uploaded into again); the last
   one stays while its picture may have to be made again. And the pool's pictures of another size, once nothing shows them */
void VkWeave::neuralRelease(bool keepLast) {
  for (size_t i = 0; i < neuralRaws_.size();) {
    const bool last = i + 1 == neuralRaws_.size();
    /* one that came in before the pass could take it is still what some slot shows: not while it is */
    bool shown = next_.img == neuralRaws_[i].img.img;
    for (const Keep &k : keep_) shown = shown || k.img.img == neuralRaws_[i].img.img;
    if ((last && keepLast) || shown || (neural_ && !neural_->finished(neuralRaws_[i].run))) {
      i++;
      continue;
    }
    NeuralRaw &raw = neuralRaws_[i];
    if (raw.memoryFormat != VK_FORMAT_UNDEFINED) {
      destroyDescriptorImage(spareMemorySource_);
      spareMemorySource_ = raw.img, spareMemoryFormat_ = raw.memoryFormat;
    } else {
      destroyDescriptorImage(raw.img);
    }
    neuralRaws_.erase(neuralRaws_.begin() + (long)i);
  }
  for (size_t i = 0; i < neuralPool_.size();) {
    NeuralOut &o = neuralPool_[i];
    bool shown = next_.img == o.img.img;
    for (const Keep &k : keep_) shown = shown || k.img.img == o.img.img;
    /* the card may still be writing it: only once every run is over */
    if (o.retired && !shown && (!neural_ || neural_->finished(neural_->lastRun()))) {
      destroyDescriptorImage(o.img);
      neuralPool_.erase(neuralPool_.begin() + (long)i);
    } else {
      i++;
    }
  }
}

/* everything of the pass's, with the device idle (destroy, resize) */
void VkWeave::neuralDropAll() {
  for (NeuralRaw &raw : neuralRaws_) dev_->destroyImg(raw.img);
  neuralRaws_.clear();
  for (NeuralOut &o : neuralPool_) dev_->destroyImg(o.img);
  neuralPool_.clear();
  nextPooled_ = neuralShown_ = false;
  directTimingPending_ = false;
  directPass_ = {};
  timedKey_ = {};
  passAction_ = neuralviewer::PassAction::Off;
  lastWeaveMs_ = 0.0;
}

bool VkWeave::gameNeuralPreview() const {
  return effectsPanelPreview_ && neuralContent_ == neuralviewer::Game && neural_ && neural_->wants(neuralContent_);
}

bool VkWeave::sourcePacedNeural() const {
  return neuralContent_ == neuralviewer::Game && neural_ && neural_->wants(neuralContent_);
}

void VkWeave::setNeuralContent(int content, double directHz) {
  neuralContent_ = content, directHz_ = directHz;
}

bool VkWeave::neuralAcceptCapture() const {
  // Keep showing the edited picture. The transport retains the latest original while the network is busy.
  return !sourcePacedNeural() || neural_->finished(neural_->lastRun());
}

bool VkWeave::directPassAllowed(const neuralviewer::DirectPassKey &key, double now) {
  using neuralviewer::PassAction;
  const bool selected = sourcePacedNeural();
  passAction_ = PassAction::Timing;
  if (!marcas_ || !(lastWeaveMs_ > 0.0 && directHz_ > 0.0)) return selected;
  passAction_ = PassAction::Busy;
  if (!neural_->finished(neural_->lastRun())) return false;
  const bool measured = directTimingPending_;
  if (measured) {
    uint64_t ticks[2]{};
    const VkResult result = vkGetQueryPoolResults(dev_->device(), marcas_, kStampQueries, 2, sizeof ticks, ticks, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
    if (result == VK_NOT_READY) return selected;
    const double ms = result == VK_SUCCESS ? double((ticks[1] - ticks[0]) & timestampMask_) * periodoMarcaNs_ / 1e6 : 0.0;
    directPass_.measured(timedKey_, ms, now);
    directTimingPending_ = false;
  }
  if (selected) {
    passAction_ = PassAction::Edit;
    return true;
  }
  const bool fits = directPass_.fits(key, directHz_, lastWeaveMs_);
  passAction_ = fits ? PassAction::Edit : PassAction::Budget;
  if (measured && !fits && directPass_.key == key)
    std::printf("[neural-viewer] game frames: passing originals (neural %.2f ms, weave %.2f ms, refresh %.2f ms)\n",
                directPass_.ms, lastWeaveMs_, 1000.0 / directHz_);
  return fits;
}

bool VkWeave::neuralSource(int content, VkFormat format, bool cut) {
  if (!neural_ || !neural_->running()) return false;
  neuralContent_ = content;
  if (!next_.valid() || nextPooled_) return false;
  /* this frame as it came, in case the pass cannot take it now (the network still loading, the pass switched on later) and
     nothing else arrives: a desktop that stands still. neuralRefresh takes it then */
  neuralCame_ = next_.img, neuralCameFormat_ = format;
  if (!neural_->wants(content)) {
    passAction_ = neuralviewer::PassAction::Off;
    neuralRelease(false);   /* this frame goes as it came: no picture of the pass is the one shown any more */
    return false;
  }
  const bool direct = directHz_ >= 0.0;
  const float split = neuralLine(next_.w, next_.h);
  const neuralviewer::DirectPassKey key{neural_->settingsSerial(), next_.w, next_.h, split >= 0.0f, static_cast<int>(format)};
  const auto at = frame_trace::Clock::now();
  const double now = std::chrono::duration<double>(at.time_since_epoch()).count();
  if (direct && !directPassAllowed(key, now)) return false;
  neuralRelease(true);
  NeuralOut *target = neuralTarget(next_.w, next_.h, format);
  const NeuralStage::Timer timer{direct ? marcas_ : VK_NULL_HANDLE, kStampQueries};
  if (!target || !neural_->run(next_, format, target->img, target->fresh, content, split, cut, neuralDepth(), timer)) {
    passAction_ = neuralviewer::PassAction::Loading;
    return false;
  }
  if (direct && marcas_) {
    timedKey_ = key;
    directTimingPending_ = true;
    ++budgetedSubmits_;
  }
  target->fresh = false, target->writer = neural_->lastRun();
  neuralRaws_.push_back({next_, nextMemoryFormat_, format, neural_->lastRun(), nextCapture_});
  // The raw list now owns this capture until both its readers and its display slots finish.
  nextMemoryFormat_ = VK_FORMAT_UNDEFINED, nextPooled_ = true;
  next_ = target->img, nextCapture_.neuralEdited = true, neuralShown_ = true;
  if (sourcePacedNeural()) passAction_ = neuralviewer::PassAction::Edit;
  neuralSplit_ = split, neuralSerial_ = neural_->settingsSerial(), neuralRuns_++;
  return true;
}

std::string VkWeave::neuralGameStatus() const {
  if (neuralContent_ != neuralviewer::Game) return {};
  using Handoff = neuraloffload::ViewerHandoff;
  const char *policy = !neural_ ? "off" : neural_->gameHandoff() == Handoff::Waiting ? "waiting-display" :
      gameNeuralPreview() ? "effects-preview" : sourcePacedNeural() ? (neural_->gameHandoff() == Handoff::Explicit ? "explicit-source" : "game-source") : directHz_ >= 0.0 ? "refresh" : "viewer";
  const auto budget = neural_ && directHz_ > 0.0 ? neuralviewer::originalBudget(neural_->gameSourceFps(), directHz_, lastWeaveMs_) : neuralviewer::OriginalBudget{};
  char line[640];
  std::snprintf(line, sizeof line,
                "neural_game_policy = %s\nneural_game_stream = %s\nneural_game_action = %s\n"
                "neural_game_source_ms = %.3f\nneural_game_budget_ms = %.3f\nneural_game_pass_ms = %.3f\nneural_game_hold_limit_ms = %.3f\n"
                "neural_game_submits = %llu\nneural_game_probes = %llu\nneural_game_edited_originals = %llu\nneural_game_raw_originals = %llu\n",
                policy, lastGamePictureEdited_ ? "edited" : "raw", neuralviewer::word(passAction_),
                budget.sourceMs, budget.maxPassMs, directPass_.ms, 0.0,
                (unsigned long long)budgetedSubmits_, 0ULL,
                (unsigned long long)originalPresents_.edited, (unsigned long long)originalPresents_.raw);
  return line;
}

/* at every frame drawn: the picture the pass made of the last frame, made again if the preview's line moved or the settings
   changed while the source stood still (a paused game, a still desktop); or the frame as it came back in its place when the
   pass went off or stands aside. One run at a time */
void VkWeave::neuralRefresh() {
  if (!neural_ || !neural_->running() || neuralContent_ < 0) return;
  /* Direct games spend spare time only on a new original. Still allow restoring the original when switched off. */
  if (sourcePacedNeural() && !neural_->finished(neural_->lastRun())) return;
  // A paused game must also redraw when its comparison line moves or closes.
  const bool removeSplit = neuralShown_ && neuralSplit_ >= 0.0f && !effectsPanelPreview_;
  if (directHz_ >= 0.0 && !sourcePacedNeural() && !removeSplit && (!neuralShown_ || neural_->wants(neuralContent_))) return;
  if (!neuralShown_) {
    /* THE FRAME SHOWN CAME IN AS IT ARRIVED (the network was not ready, or the pass was off) and it is still the newest one:
       the pass on it now, if it may. Asked ten times a second at most */
    if (!neural_->wants(neuralContent_) || neuralCame_ == VK_NULL_HANDLE) return;
    const bool waiting = next_.valid();
    if (!waiting && keep_.empty()) return;
    const VkImg current = waiting ? next_ : keep_.back().img;
    if (current.img != neuralCame_ || (waiting ? nextPooled_ : keep_.back().pooled)) return;
    const auto t = std::chrono::steady_clock::now();
    if (t - neuralTried_ < std::chrono::milliseconds(100)) return;
    neuralTried_ = t;
    NeuralOut *target = neuralTarget(current.w, current.h, neuralCameFormat_);
    const float split = neuralLine(current.w, current.h);
    if (!target || !neural_->run(current, neuralCameFormat_, target->img, target->fresh, neuralContent_, split, true, neuralDepth())) return;
    target->fresh = false, target->writer = neural_->lastRun();
    /* the frame as it came is the pass's to keep from now on: a slot may still show it, and its run reads it */
    if (waiting) {
      neuralRaws_.push_back({next_, nextMemoryFormat_, neuralCameFormat_, neural_->lastRun(), nextCapture_});
    } else {
      neuralRaws_.push_back({keep_.back().img, keep_.back().memoryFormat, neuralCameFormat_, neural_->lastRun(), keep_.back().capture});
      keep_.back().pooled = true;
      nextCapture_ = keep_.back().capture;
    }
    next_ = target->img, nextMemoryFormat_ = VK_FORMAT_UNDEFINED, nextPooled_ = true, neuralShown_ = true;
    nextCapture_.neuralEdited = true;
    neuralSplit_ = split, neuralSerial_ = neural_->settingsSerial(), neuralRuns_++;
    return;
  }
  if (neuralRaws_.empty()) return;
  static const bool kEvery = std::getenv("SPATIALHUB_NEURAL_VIEWER_EVERY_FRAME") != nullptr;   /* to measure: a run with every frame drawn */
  const NeuralRaw last = neuralRaws_.back();
  const float split = neuralLine(last.img.w, last.img.h);
  const bool wants = neural_->wants(neuralContent_);
  if (wants && !kEvery && std::fabs(split - neuralSplit_) < 0.0015f && neuralSerial_ == neural_->settingsSerial()) return;
  if (!neural_->finished(last.run)) return;
  if (!wants) {
    neuralRaws_.pop_back();
    replaceSource(last.img, last.memoryFormat);
    nextCapture_ = last.capture;
    neuralCame_ = last.img.img, neuralCameFormat_ = last.format;   /* and it is taken again if the pass comes back while it stands */
    return;
  }
  NeuralOut *target = neuralTarget(last.img.w, last.img.h, last.format);
  if (!target || !neural_->run(last.img, last.format, target->img, target->fresh, neuralContent_, split, false, neuralDepth())) return;
  target->fresh = false, target->writer = neural_->lastRun();
  neuralSerial_ = neural_->settingsSerial(), neuralSplit_ = split;
  neuralRaws_.back().run = neural_->lastRun();
  next_ = target->img, nextMemoryFormat_ = VK_FORMAT_UNDEFINED, nextCapture_ = last.capture, nextPooled_ = true;
  nextCapture_.neuralEdited = true;
  neuralRuns_++;
}

// Only the upload submission refers to these pages. Rendering and presentation use the local texture.
void VkWeave::pollCaptureCopies() {
  if (!dev_) return;
  for (auto &slot : directHosts_) slot.poll(dev_->device(), vkWaitForFences);
  for (auto &upload : memoryUploads_) {
    if (upload.dmaSource.valid() && vkGetFenceStatus(dev_->device(), upload.fence) == VK_SUCCESS) {
      dev_->destroyImg(upload.dmaSource);
      upload.dmaLease.reset();
    }
    /* (3.5.6) an external copy only names its pool: the pool's images are never ours to destroy */
    if (upload.externalOwner && vkGetFenceStatus(dev_->device(), upload.fence) == VK_SUCCESS) upload.externalOwner = 0;
  }
}

bool VkWeave::finishExternalCopies(uint64_t owner, uint64_t timeoutNs) {
  if (!dev_ || !owner) return true;
  std::vector<VkFence> fences;
  for (const auto &slot : memoryUploads_)
    if (slot.externalOwner == owner && slot.fence) fences.push_back(slot.fence);
  if (fences.empty()) return true;
  const VkResult r = vkWaitForFences(dev_->device(), (uint32_t)fences.size(), fences.data(), VK_TRUE, timeoutNs);
  if (r != VK_SUCCESS) return false;
  for (auto &slot : memoryUploads_)
    if (slot.externalOwner == owner) slot.externalOwner = 0;
  return true;
}

// A reconnect may release the producer's entire pool. Finish only submissions that still read its images.
void VkWeave::finishCaptureCopies() {
  if (!dev_) return;
  for (auto &slot : memoryUploads_)
    if (slot.dmaSource.valid())
      vkWaitForFences(dev_->device(), 1, &slot.fence, VK_TRUE, UINT64_MAX);
  pollCaptureCopies();
}

bool VkWeave::prepareDirectHost(unsigned index, const std::shared_ptr<directupload::Region> &r) {
  auto &slot = directHosts_[index];
  if (slot.fence) return false;
  if (r == slot.buffer.region) return r && !directupload::retired(r->head);
  slot.buffer.reset();
  if (!r || r == slot.tried.lock()) return false;
  slot.tried = r;
  const auto &ext = dev_->deviceExtensions();
  std::string why = "VK_EXT_queue_family_foreign is disabled";
  if (std::find(ext.begin(), ext.end(), VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME) == ext.end() ||
      !slot.buffer.import(r, dev_->hostPointerAlign(), dev_->instance(), dev_->phys(), dev_->device(),
                         vkGetInstanceProcAddr, vkGetDeviceProcAddr, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, why)) {
    directupload::retire(r->head);
    std::fprintf(stderr, "[direct] host buffer import unavailable in slot %u (%s); using available slots or CPU staging\n",
                 index + 1, why.c_str());
    return false;
  }
  directupload::transition(r->head, directupload::Empty, directupload::Wanted);
  return !directupload::retired(r->head);
}

VkWeave::MemoryUpload VkWeave::sourceFromMemoria(const uint8_t *px, int w, int h, int stride, bool rgb, std::string *err,
                                                 const std::function<bool()> &validCopy, const directupload::Region *host) {
  return uploadCapture(px, w, h, stride, rgb ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_B8G8R8A8_UNORM,
                       err, validCopy, host, nullptr, {});
}

/* `other`: VK_QUEUE_FAMILY_FOREIGN_EXT for a compositor's DMA-BUF, VK_QUEUE_FAMILY_EXTERNAL for another Vulkan process's image
   (Neural Forge's pool). Both stay in GENERAL: their contents are what is read */
static void captureOwnership(VkCommandBuffer cb, VkImage image, uint32_t family, bool acquire,
                             uint32_t other = VK_QUEUE_FAMILY_FOREIGN_EXT) {
  VkImageMemoryBarrier ownership{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  ownership.image = image;
  ownership.oldLayout = ownership.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  ownership.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  ownership.srcAccessMask = acquire ? 0 : VK_ACCESS_TRANSFER_READ_BIT;
  ownership.dstAccessMask = acquire ? VK_ACCESS_TRANSFER_READ_BIT : 0;
  ownership.srcQueueFamilyIndex = acquire ? other : family;
  ownership.dstQueueFamilyIndex = acquire ? family : other;
  vkCmdPipelineBarrier(cb, acquire ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT,
                       acquire ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                       0, 0, nullptr, 0, nullptr, 1, &ownership);
}
VkWeave::MemoryUpload VkWeave::sourceFromExternal(const ExternalFrame &f, std::string *err) {
  if (!f.image || !f.ready || !f.released || !f.owner || f.w <= 0 || f.h <= 0) {
    if (err) *err = "Invalid external frame";
    return MemoryUpload::Failed;
  }
  if (f.format != VK_FORMAT_B8G8R8A8_UNORM && f.format != VK_FORMAT_R8G8B8A8_UNORM) {
    if (err) *err = "External frame format is not B8G8R8A8_UNORM or R8G8B8A8_UNORM";
    return MemoryUpload::Failed;
  }
  return uploadCapture(nullptr, f.w, f.h, f.w * 4, f.format, err, {}, nullptr, nullptr, {}, &f);
}

VkWeave::MemoryUpload VkWeave::uploadCapture(const uint8_t *px, int w, int h, int stride, VkFormat format, std::string *err,
                                            const std::function<bool()> &validCopy, const directupload::Region *host,
                                            VkImg *dma, std::shared_ptr<const void> dmaLease, const ExternalFrame *external) {
  pollCaptureCopies();
  directupload::ReadSlot *lease = nullptr;
  if (host) for (auto &slot : directHosts_) if (slot.buffer.region.get() == host) lease = &slot;
  if (host && (!lease || lease->fence || directupload::retired(host->head) ||
               __atomic_load_n(&host->head->phase, __ATOMIC_ACQUIRE) != directupload::Held ||
               px != host->pages || uint32_t(w) != host->width || uint32_t(h) != host->height || stride != w * 4))
    return MemoryUpload::Torn;
  if ((!dma && !external && (!px || w > stride / 4)) || w <= 0 || h <= 0 || !cmdPool_) {
    if (err) *err = "Invalid capture frame in memory";
    return MemoryUpload::Failed;
  }
  const VkDevice device = dev_->device();
  MemoryUploadSlot *upload = nullptr;
  for (auto &slot : memoryUploads_) {
    if (slot.dmaSource.valid()) continue;
    if (slot.fence && std::any_of(directHosts_.begin(), directHosts_.end(),
                                 [&](const auto &read) { return read.fence == slot.fence; })) continue;
    const VkResult status = slot.fence ? vkGetFenceStatus(device, slot.fence) : VK_SUCCESS;
    if (status == VK_NOT_READY) continue;
    if (status != VK_SUCCESS) {
      if (err) *err = std::string("Capture upload fence: ") + vkResultName(status);
      return MemoryUpload::Failed;
    }
    upload = &slot;
    break;
  }
  if (!upload) return MemoryUpload::Busy;
  const VkDeviceSize n = (VkDeviceSize)w * (VkDeviceSize)h * 4u;
  if (!prepareMemoryUpload(*upload, host || dma || external ? 0 : n, err)) return MemoryUpload::Failed;
  if (!host && !dma && !external) {
    if (stride == w * 4) {
      std::memcpy(upload->pixels, px, (size_t)n);
    } else {
      for (int y = 0; y < h; y++)
        std::memcpy((uint8_t *)upload->pixels + (size_t)y * (size_t)w * 4u, px + (size_t)y * (size_t)stride, (size_t)w * 4u);
    }

    if (validCopy && !validCopy()) return MemoryUpload::Torn;
  }
  /* an image made for a Guesthouse frame reads its fourth byte as 1 (sourceFromBuffer): only that path takes it again */
  const bool reuseNext = nextMemoryFormat_ == format && !next_.opaque && next_.w == w && next_.h == h;
  const bool reuseSpare = !reuseNext && spareMemoryFormat_ == format && !spareMemorySource_.opaque &&
                          spareMemorySource_.w == w && spareMemorySource_.h == h;
  VkImg img{};
  if (reuseNext) img = next_;
  else if (reuseSpare) img = spareMemorySource_;
  else if (!dev_->createImage(w, h, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, img, err)) {
    dev_->destroyImg(img);
    return MemoryUpload::Failed;
  }
  const auto fail = [&](const char *step, VkResult result) {
    if (!reuseNext && !reuseSpare) dev_->destroyImg(img);
    if (err) *err = std::string(step) + ": " + vkResultName(result);
    return MemoryUpload::Failed;
  };
  VkCommandBuffer cb = upload->cmd;
  VkResult result = vkResetCommandBuffer(cb, 0);
  if (result != VK_SUCCESS) return fail("Resetting capture upload", result);
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  result = vkBeginCommandBuffer(cb, &begin);
  if (result != VK_SUCCESS) return fail("Beginning capture upload", result);
  if (reuseNext || reuseSpare) {
    barrier(cb, img.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  } else {
    barrier(cb, img.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
  }
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  reg.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
  if (dma || external) {
    /* (3.5.6) Neural Forge's image is acquired from and given back to VK_QUEUE_FAMILY_EXTERNAL, in GENERAL both ways */
    const VkImage from = dma ? dma->img : external->image;
    const uint32_t other = dma ? VK_QUEUE_FAMILY_FOREIGN_EXT : VK_QUEUE_FAMILY_EXTERNAL;
    captureOwnership(cb, from, dev_->queueFamily(), true, other);
    VkImageCopy copy{};
    copy.srcSubresource = copy.dstSubresource = reg.imageSubresource;
    copy.extent = reg.imageExtent;
    vkCmdCopyImage(cb, from, VK_IMAGE_LAYOUT_GENERAL, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    captureOwnership(cb, from, dev_->queueFamily(), false, other);
  } else {
    if (lease) lease->buffer.ownership(vkCmdPipelineBarrier, cb, dev_->queueFamily(), true, VK_ACCESS_TRANSFER_READ_BIT);
    vkCmdCopyBufferToImage(cb, lease ? lease->buffer.handle : upload->stage, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
    if (lease) lease->buffer.ownership(vkCmdPipelineBarrier, cb, dev_->queueFamily(), false, VK_ACCESS_TRANSFER_READ_BIT);
  }
  barrier(cb, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
          VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT);
  result = vkEndCommandBuffer(cb);
  if (result != VK_SUCCESS) return fail("Recording capture upload", result);
  result = vkResetFences(device, 1, &upload->fence);
  if (result != VK_SUCCESS) return fail("Resetting capture upload fence", result);
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &cb;
  /* (3.5.6) an external frame: wait its ready value and signal its release value in the same submit */
  VkTimelineSemaphoreSubmitInfo timeline{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
  const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  if (external) {
    timeline.waitSemaphoreValueCount = 1, timeline.pWaitSemaphoreValues = &external->readyValue;
    timeline.signalSemaphoreValueCount = 1, timeline.pSignalSemaphoreValues = &external->releaseValue;
    submit.pNext = &timeline;
    submit.waitSemaphoreCount = 1, submit.pWaitSemaphores = &external->ready, submit.pWaitDstStageMask = &waitStage;
    submit.signalSemaphoreCount = 1, submit.pSignalSemaphores = &external->released;
  }
  // Rendering and frame generation use this same queue, so their reads follow the copy without a CPU wait.
  result = vkQueueSubmit(dev_->queue(), 1, &submit, upload->fence);
  if (result != VK_SUCCESS) {
    vkDestroyFence(device, upload->fence, nullptr);
    upload->fence = VK_NULL_HANDLE;
    return fail("Submitting capture upload", result);
  }
  if (lease) lease->fence = upload->fence;
  if (external) upload->externalOwner = external->owner;
  if (dma) {
    upload->dmaSource = *dma;
    *dma = {};
    upload->dmaLease = std::move(dmaLease);
  }
  if (reuseSpare) {
    spareMemorySource_ = {};
    spareMemoryFormat_ = VK_FORMAT_UNDEFINED;
  }
  replaceSource(img, format);
  return MemoryUpload::Queued;
}

const VkImg *VkWeave::fuenteReal() const {
  if (next_.valid()) return &next_;
  return keep_.empty() ? nullptr : &keep_.back().img;
}

VkWeave::MemoryUpload VkWeave::sourceFromDma(const GpuFrame &f, std::shared_ptr<const void> lease, std::string *err) {
  if (!lease) {
    if (err) *err = "Missing capture buffer lease";
    return MemoryUpload::Failed;
  }
  const auto &extensions = dev_->deviceExtensions();
  if (std::find(extensions.begin(), extensions.end(), VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME) == extensions.end()) {
    if (err) *err = "Foreign queue ownership for DMA-BUF is unavailable";
    return MemoryUpload::Failed;
  }
  VkFormat format = VkDev::vkFormatFor(f.fourcc);
  if (format == VK_FORMAT_UNDEFINED) format = VK_FORMAT_B8G8R8A8_UNORM;
  /* (3.5.14) A frame the compositor drew on another card, in a layout this card's Vulkan does not list (KWin on the RTX 4090
     gives 0x0300000000e08014, which the RTX 5080 does not have): the image made for it is invalid usage (the validation layer:
     VUID-VkImageDrmFormatModifierExplicitCreateInfoEXT-drmFormatModifier-02264 and VUID-VkImageCreateInfo-pNext-00990) and
     its memory never imports across cards, with the modifier or without it (MEASURED on 5 and 14 Dec: «sin memoria de
     dispositivo» both ways). It is not tried: the viewer counts the failure and goes to frames in memory, as before. On the
     card that drew it NVIDIA imports its own layouts although its Vulkan does not list them, so that path stays */
  if (f.foreign) {
    std::string why;
    if (!dev_->modifierImportable(format, f.modifier, &why)) {
      if (err) *err = "The compositor's frame is on another card, in a layout this card cannot import (" + why + ")";
      return MemoryUpload::Failed;
    }
  }
  // A readable DMA-BUF has no pending implicit writer. Holding the PipeWire slot prevents a subsequent write.
  struct pollfd ready{f.fd, POLLIN, 0};
  const int result = poll(&ready, 1, 0);
  if (!result || (result < 0 && errno == EINTR)) return MemoryUpload::Busy;
  if (result < 0 || !(ready.revents & POLLIN) || (ready.revents & (POLLERR | POLLNVAL))) {
    if (err) *err = "Cannot acquire the compositor's DMA-BUF for reading";
    return MemoryUpload::Failed;
  }
  pollCaptureCopies();
  if (std::all_of(memoryUploads_.begin(), memoryUploads_.end(), [](const auto &slot) { return slot.dmaSource.valid(); }))
    return MemoryUpload::Busy;
  VkImg img{};
  /* (v1.18) First with its modifier (the memory's order, stated); only if the card does not accept it, without. Without the
     modifier the image is read in the order the card would choose for that size, which only matches sometimes: MEASURED on
     28 Nov, a 3840x2160 window looked fine and one of 2048x1536 (Rodolfo's second screen: «se ve hortruible en la seguna
     pantalla») or of 750x792 came out scrambled in blocks. What the first attempt says is left in the log, once */
  std::string e1;
  if (!dev_->importImage(f, img, &e1, false)) {
    dev_->destroyImg(img);
    static bool dicho = false;
    if (!dicho) {
      dicho = true;
      std::printf("[captura] el cuadro no se importo con su modificador (%s): se intenta sin el\n", e1.c_str());
      std::fflush(stdout);
    }
    if (!dev_->importImageImplicit(f, img, err, err)) {
      dev_->destroyImg(img);
      return MemoryUpload::Failed;
    }
  }
  MemoryUpload uploaded = uploadCapture(nullptr, f.w, f.h, f.stride, format, err, {}, nullptr, &img, std::move(lease));
  dev_->destroyImg(img);
  return uploaded;
}

bool VkWeave::sourceFromRgba(const uint8_t *rgba, int w, int h, bool topFirst, std::string *err) {
  std::vector<uint8_t> buf;
  const uint8_t *src = rgba;
  if (!topFirst) {
    buf.assign((size_t)w * (size_t)h * 4u, 0);
    for (int y = 0; y < h; y++)
      memcpy(&buf[(size_t)y * (size_t)w * 4u], rgba + (size_t)(h - 1 - y) * (size_t)w * 4u, (size_t)w * 4u);
    src = buf.data();
  }
  VkImg img{};
  if (!uploadRgba8(src, w, h, img, err)) return false;
  replaceSource(img);
  return true;
}

void VkWeave::setCorrections(const uint8_t *a, int aw, int ah, const uint8_t *b, int bw, int bh) {
  if (!dev_ || (!a && !b)) return;
  composition_.valid = false;
  waitIdle();
  std::string err;
  if (a && !uploadR8(a, aw, ah, corrA_, &err)) std::fprintf(stderr, "[trama vk] mapa A: %s\n", err.c_str());
  if (b && !uploadR8(b, bw, bh, corrB_, &err)) std::fprintf(stderr, "[trama vk] mapa B: %s\n", err.c_str());
}

void VkWeave::setAtlas(const std::vector<uint8_t> &px, int w, int h) {
  composition_.valid = false;
  atlasPx_ = px;
  atlasW_ = w;
  atlasH_ = h;
  atlasDirty_ = true;
}

// The HUD is a triangle list in screen pixels. Restore both the old and new
// footprints. Unchanged triangles that overlap the damage will blend again
// only within the restored area, in their original drawing order.
static VkRect2D changedHud(const std::vector<HudVertex> &old, const std::vector<HudVertex> &now, VkExtent2D ext) {
  const VkRect2D full{{0,0},ext};
  if (old.size() > kMaxHudVerts || now.size() > kMaxHudVerts || old.size()%3 || now.size()%3) return full;
  float left = float(ext.width), top = float(ext.height), right = 0, bottom = 0;
  for (size_t i=0; i<std::max(old.size(),now.size()); i+=3) {
    if (i<old.size() && i<now.size() && !std::memcmp(&old[i],&now[i],3*sizeof(HudVertex))) continue;
    for (const auto *list : {&old,&now}) {
      if (i>=list->size()) continue;
      for (int j=0; j<3; ++j) {
        const auto &v = (*list)[i+j];
        if (!std::isfinite(v.x) || !std::isfinite(v.y)) return full;
        left=std::min(left,v.x); top=std::min(top,v.y);
        right=std::max(right,v.x); bottom=std::max(bottom,v.y);
      }
    }
  }
  // Include a one-pixel guard against rasterizer rounding at subpixel edges.
  const int x0 = int(std::max(0.f,std::floor(left)-1)), y0 = int(std::max(0.f,std::floor(top)-1));
  const int x1 = int(std::min(float(ext.width),std::ceil(right)+1)), y1 = int(std::min(float(ext.height),std::ceil(bottom)+1));
  if (x1<=x0 || y1<=y0) return {};
  return {{x0,y0},{uint32_t(x1-x0),uint32_t(y1-y0)}};
}

void VkWeave::setHud(const std::vector<HudVertex> &v) {
  static_assert(sizeof(HudVertex) == 8 * sizeof(float), "HUD vertices must not contain padding");
  // Compare the CPU copies since mapped vertex memory may be write-combined.
  if (v.size() == hud_.size() &&
      (v.empty() || std::memcmp(v.data(), hud_.data(), v.size() * sizeof(HudVertex)) == 0))
    return;
  if (composition_.valid)
    composition_.hudDamage = mergeDamage(composition_.hudDamage,changedHud(hud_,v,ext_));
  hud_ = v;
  for (FrameSlot &s : slots_) s.hudUploaded = false;
}

/* ------------------------------------------------------------------ frame
   ------------------------------------------------------------------ */

void VkWeave::fillUbo(uint8_t *dst) {
  memset(dst, 0, kUboBytes);
  CornerAttrs fa[4];
  float mn = 1e30f;
  for (int i = 0; i < 4; i++) {
    fa[i] = lensCorner(field_, eye_, pw_, ph_, kNdc[i][0], kNdc[i][1]);
    for (int c = 0; c < 3; c++) mn = mn < fa[i].v4[c] ? mn : fa[i].v4[c];
  }
  int v4min = (int)std::floor((double)mn);
  float *v2 = (float *)(dst + kOffV2), *v3 = (float *)(dst + kOffV3), *v4 = (float *)(dst + kOffV4);
  float *res = (float *)(dst + kOffRes), *t1 = (float *)(dst + kOffTun1), *t2 = (float *)(dst + kOffTun2),
        *t3 = (float *)(dst + kOffTun3);
  for (int i = 0; i < 4; i++) {
    /* (v1.63) std140 gives each vec2 of an array 16 bytes too. Packed every 8 (since v0.7), the shader read TL, BL and two zeros: the part of the phase
       that follows the eye was lost towards the bottom of the screen and had another slope (it read -0.000102 and -0.001021 cycles per
       pixel, for -0.001250 and -0.000361) */
    v2[i * 4 + 0] = fa[i].v2[0];
    v2[i * 4 + 1] = fa[i].v2[1];
    v3[i * 4 + 0] = fa[i].v3[0];
    v3[i * 4 + 1] = fa[i].v3[1];
    /* a vec3 in std140 takes 16 bytes: the fourth slot is unused */
    for (int c = 0; c < 3; c++) v4[i * 4 + c] = fa[i].v4[c] - (float)v4min;
  }
  res[0] = (float)ext_.width;
  res[1] = (float)ext_.height;
  res[2] = tune_.filterSlope;
  res[3] = tune_.xtalkFac;
  t1[0] = tune_.xtalkDyn;
  t1[1] = tune_.contrast;
  t1[2] = tune_.corrAScale;
  t1[3] = tune_.conv;
  t2[0] = tune_.align;
  t2[1] = tune_.pitch;
  t2[2] = tune_.weave ? 1.0f : 0.0f;
  t2[3] = tune_.swapLR ? 1.0f : 0.0f;
  t3[0] = filasAbajo_;   /* it was the state of the corner indicator, which is no longer painted (v0.78) */
  t3[1] = tune_.topBottom ? 1.0f : 0.0f;
  t3[2] = srcFlipY_ ? 1.0f : 0.0f;
  t3[3] = depthShift_;
  float *t4 = (float *)(dst + kOffTun4);
  t4[0] = (convOn_ && depthUsable_) ? 1.0f : 0.0f;   /* converter really active */
  t4[1] = convGain_;                                 /* how much each eye shifts */
  t4[2] = convRef_;                                  /* plane that stays still */
  /* converter on but without a map yet (the first frame, or if the network fails): the shader has to paint the image WHOLE
     and flat. If it falls in the side by side branch, two halves of the screen are seen next to each other, which was the
     first thing noticed on turning the converter on. */
  t4[3] = (convOn_ && !depthUsable_) ? 2.0f : 0.0f;
  /* fine converter: what Samsung's program does after the map and was missing here.
     ODYSSEYVK_DITHER  jitter of the shift in pixels (0.35 by default; 0 turns it off). Theirs is 0.25 px (dither_strength
     0.01 over 25 px of
                       travel).
     ODYSSEYVK_TOPE    by default it limits each eye to what theirs limits: +12.67 px outwards and -9.98 px inwards (fraction of the width, read
                       from the official config: virt.max_disparity 0.0033 / min_disparity -0.0026). With ODYSSEYVK_TOPE=0
                       the limit is removed. */
  float *t5 = (float *)(dst + kOffTun5);
  /* Since v0.51 these two numbers are members of the viewer, not constants read once: the development window
     (`spatialhub-workshop`, or `ctl tuning`) moves them with the weave running. */
  /* ODYSSEYVK_CANTO  width of the edge's bridge (0.004 by default). The smaller it is, the less shift is taken from an edge
     where the map changes a lot: with the hole filling the map sets more edge, so this number is the one that decides how
     much relief an object's border keeps. 0 in the shader means "the default", that is why it is always sent positive. */
  t5[0] = temblorPx_;
  /* (the workshop) ODYSSEYVK_TOPE_ESCALA=<x>: the limits by that factor, with --fixed-map too (which does not go through
     the presets); the gain, with ODYSSEYVK_RELIEVE */
  static const float topeTaller = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_TOPE_ESCALA");
    return e ? (float)std::atof(e) : 0.0f;
  }();
  const float topeX = topeTaller > 0.0f ? topeTaller : topeEscala_;
  t5[1] = conTope_ ? 12.67f * topeX : 0.0f;
  t5[2] = conTope_ ? 9.98f * topeX : 0.0f;
  t5[3] = cantoS_;
  /* ODYSSEYVK_FASE_TEMBLOR  jitter of the weave's own phase, in lens cycles. 0 by default (as it came). With 0.1 the
     weave's 4.3 px band goes down some five times (measured in tools/mide_franjas.py on the shader's very formula) and the
     3D hardly moves, because the fundamental loses only 7 %. It serves to see whether the fine bands left with the relief
     off come from the filter's sharp cut. */
  float *t6 = (float *)(dst + kOffTun6);
  t6[0] = faseTemblor_;
  /* ODYSSEYVK_RAMPA_X and ODYSSEYVK_RAMPA_Y  clean phase ramp in cycles per panel pixel, the same for the three channels.
     It moves the pitch of the written grid without touching anything else. Measured on the written frame
     (tools/paso_rejilla.py, `weave --solid`, solid 3840x2160 frame; the target is what the Windows converter writes, kx
     0.4501 = 2.2217 px = 0.34530 mm):
       ramp 0         kx 0.4473  ky -0.1598  2.2358 px = 0.34744 mm  beat every 353 px = 54.9 mm
       ramp -0.00283  kx 0.4501  ky -0.1598  2.2219 px = 0.34529 mm  beat every 3492 mm
     "--pitch" (paso) also matches the pitch (0.995 -> kx 0.4500) but scales the whole lens ramp, and the offsets between
     the red/green/blue channels go in there: it loosens the slant (ky -0.1589 instead of -0.1598). The ramp leaves the
     slant exact, so that is the key. Limit +/-0.05 cycles per pixel: beyond that it is no longer fine tuning, it is another
     grid. */
  /* The keys `[` `]` (x) and `;` `'` (y) add rampaDX/rampaDY on top of what the configuration says, to be able to tune the
     pitch looking at the screen without restarting anything. The total is still limited to +/-0.05. */
  const auto topaRampa = [](float v) { return (v > -0.05f && v < 0.05f) ? v : (v >= 0.05f ? 0.05f : -0.05f); };
  const float rrX = topaRampa(rampaBaseX_ + tune_.rampaDX);
  const float rrY = topaRampa(rampaBaseY_ + tune_.rampaDY);
  t6[1] = rrX;
  t6[2] = rrY;
  /* Workshop probe (ODYSSEYVK_PRUEBA): a free slot of the block, 0 = normal. With 1 the shader outputs the left eye's
     sample, with 3 the same texture but with the 2D pass's coordinate, with 4 the filter's weight and with 6 the base
     phase. It serves to see at which point of the computation an image with content becomes a sheet of a single colour. */
  static const float kPruebaSombra = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_PRUEBA");
    return e ? (float)std::atof(e) : 0.0f;
  }();
  /* The single-eye pattern (key `b`, v0.59) goes through the same slot with codes 12 and 13; the workshop probe, if
     requested through the environment, rules over it. */
  t6[3] = kPruebaSombra != 0.0f ? kPruebaSombra
        : (tune_.unOjo == 1 ? 12.0f : (tune_.unOjo == 2 ? 13.0f : 0.0f));
  /* Layers by depth. `tun7.x` how much what lies BEHIND the rest plane is stretched and `tun7.y` what comes out IN FRONT; 0
     in the slot = without scaling (as always). The viewer starts these values from ODYSSEYVK_GAN_FONDO /
     ODYSSEYVK_GAN_FRENTE (which come from `fondo` and `frente` in serve.conf) and the keys `j`/`k` and `u`/`i` move them on
     the go, 0.05 at a time. The scaling goes before the limits per eye (+12.67 out / 9.98 in), so however much the
     background is raised it never leaves Samsung's budget. */
  static const float ganBaseFondo = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_GAN_FONDO");
    const float v = e ? (float)std::atof(e) : 0.0f;
    return (v >= 0.2f && v <= 2.0f) ? v : 0.0f;
  }();
  static const float ganBaseFrente = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_GAN_FRENTE");
    const float v = e ? (float)std::atof(e) : 0.0f;
    return (v >= 0.2f && v <= 2.0f) ? v : 0.0f;
  }();
  static const float empBaseFondo = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_EMP_FONDO");
    const float v = e ? (float)std::atof(e) : 0.0f;
    return (v >= -15.0f && v <= 15.0f) ? v : 0.0f;
  }();
  static const float empBaseFrente = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_EMP_FRENTE");
    const float v = e ? (float)std::atof(e) : 0.0f;
    return (v >= -15.0f && v <= 15.0f) ? v : 0.0f;
  }();
  float *t7 = (float *)(dst + kOffTun7);
  /* As soon as a layer key is pressed the viewer's values rule; while none has been touched, serve.conf's rule.
     `capaTocada` avoids the trap of going back to 0 with the key: without it, a push lowered to 0 would fall back on the
     starting value. */
  const bool capa = tune_.capaTocada;
  t7[0] = (capa || tune_.ganFondo > 0.0f) ? tune_.ganFondo : ganBaseFondo;
  t7[1] = (capa || tune_.ganFrente > 0.0f) ? tune_.ganFrente : ganBaseFrente;
  t7[2] = capa ? tune_.empFondo : empBaseFondo;
  t7[3] = capa ? tune_.empFrente : empBaseFrente;
  /* The map's guided upscaling (v0.62, see mapaGuiado in weave.frag). ODYSSEYVK_JBU=0 turns it off and the cubic with the
     usual edge trimming comes back; ODYSSEYVK_JBU_COLOR changes how much the colour of a map point has to resemble the
     pixel's to count (0.06 in RGB 0..1). */
  static const bool kJbu = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_JBU");
    return !e || e[0] != '0';
  }();
  static const float kJbuColor = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_JBU_COLOR");
    const float v = e ? (float)std::atof(e) : 0.06f;
    return (v > 0.005f && v < 1.0f) ? v : 0.06f;
  }();
  float *t8 = (float *)(dst + kOffTun8);
  t8[0] = kJbu ? 1.0f : 0.0f;
  t8[1] = kJbuColor;
  t8[2] = 0.8f;   /* width of the distance weight, in map points */
  /* Smooth compression at the limits (v0.64, compSuave in weave.frag). ODYSSEYVK_COMPRESION=0 goes back to the usual clamp. */
  static const bool kCompresion = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_COMPRESION");
    return !e || e[0] != '0';
  }();
  t8[3] = kCompresion ? 1.0f : 0.0f;
  /* Motion parallax (v0.67): set by the viewer on each frame with setParalaje. For the workshop, ODYSSEYVK_PARALAJE_FIJO
     forces a value (-1..1) without tracking: with +1 the left view is the unshifted image and the right one carries double,
     which is how it is checked with --dump. */
  static const float kParalajeFijo = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_PARALAJE_FIJO");
    const float v = e ? (float)std::atof(e) : 99.0f;
    return (v >= -1.0f && v <= 1.0f) ? v : 99.0f;
  }();
  float *t9 = (float *)(dst + kOffTun9);
  t9[0] = kParalajeFijo < 50.0f ? kParalajeFijo : paralaje_;
  /* (2.4.1) up and down (tun18.w, weave.frag's vistaV). ODYSSEYVK_PARALAJE_V_FIJO forces it for the workshop, as the one above */
  static const float kParalajeVFijo = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_PARALAJE_V_FIJO");
    const float v = e ? (float)std::atof(e) : 99.0f;
    return (v >= -1.0f && v <= 1.0f) ? v : 99.0f;
  }();
  ((float *)(dst + kOffTun18))[3] = kParalajeVFijo < 50.0f ? kParalajeVFijo : paralajeV_;
  /* Detail enhancement on the subject (v0.68, realceSujeto in weave.frag). Strength 0.4, the Hub's default
     (inpaint.detail.de_strength, which comes on there). ODYSSEYVK_DETALLE / `detalle` in serve.conf change it; 0 turns it
     off. Limit 3, like the Hub's. */
  static const float kDetalle = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_DETALLE");
    std::string s = e ? e : "";
    for (char &c : s)
      if (c == ',') c = '.';
    const float v = s.empty() ? 0.4f : (float)std::atof(s.c_str());
    return (v >= 0.0f && v <= 3.0f) ? v : 0.4f;
  }();
  t9[1] = sujeto_;
  t9[2] = kDetalle;
  t9[3] = filasArriba_;
  ((float *)(dst + kOffTun10))[0] = mediaFuente_ ? 1.0f : 0.0f;
  ((float *)(dst + kOffTun10))[1] = cantosFinos_ ? 1.0f : 0.0f;
  ((float *)(dst + kOffTun10))[2] = finoEnUso_ ? 1.0f : 0.0f;                 /* the refined depth is in uFino */
  ((float *)(dst + kOffTun10))[3] = !cantosFinos_ ? 0.0f : exactDepth_ == 5.0f || depthCanales_ == 4 ? exactDepth_ : 0.0f;   /* the map brings its image's colour */
  float *t11 = (float *)(dst + kOffTun11);
  t11[0] = franjaEntera_ ? 1.0f : 0.0f;
  t11[1] = verProfundidad_ ? 1.0f : compactDepth_ ? 2.0f : 0.0f;
  // The Effects column draws its own source and divider over the full map.
  t11[2] = verProfundidad_ ? (vistaSoloIzq_ ? 0.0f : verMezcla_) : compactDepthMix_;
  t11[3] = proporcion_;                     /* (v1.18) the full split one, at its proportion */
  hazAlUbo(dst);   /* (v1.18) ShaderBeam: tun12 and tun13 */
  memcpy(dst + kOffTun14, recuadro_, sizeof recuadro_);   /* (v1.18) the player's box */
  if (nativeOut_) {
    memcpy(dst + kOffTun16, colourM_, 12), memcpy(dst + kOffTun17, colourM_ + 3, 12), memcpy(dst + kOffTun18, colourM_ + 6, 12);
    ((float *)(dst + kOffTun16))[3] = nativeColour_;
    ((float *)(dst + kOffTun17))[3] = nativeParts_;
  }
  {   /* (2.0) */
    float *t19 = (float *)(dst + kOffTun19);
    t19[0] = scene_[1] > 0.0f && (scene_[0] != 13.0f || saverOn()) ? scene_[0] : 0.0f, t19[3] = scene_[1];
    t19[1] = ordinaryVideoWallpaper_ ? 1.0f : 0.0f;
    // The Effects column compares against its own copy of the source: its map stays whole.
    t19[2] = verProfundidad_ && !vistaSoloIzq_ ? depthBlend_ : 0.0f;
  }
  memcpy(dst + kOffGazeFront, gazeFront_.data(), sizeof gazeFront_);
  memcpy(dst + kOffGazeTilt, gazeTilt_.data(), sizeof gazeTilt_);
  if (scenes_ && drawsDesktop_ && scene_[0]==0 && glassPicture_ && seeFrame_) {
    const auto &u=seeFrame_->under;
    const bool valid=u && u->valid() && u->w==glassPicture_->w && u->h==glassPicture_->h;
    ((float *)(dst+kOffGazeTilt))[3]=valid && seeRects_[2]<=seeRects_[0] ? 2.0f : 1.0f;
  }
  /* Safety net against NaN and infinity. A single number that is not a number inside the parameters drives the shader
     crazy: `clamp`, `mix` and even a texture's coordinate with NaN are undefined, and in practice the result is an even
     GREY screen (the sampler's neutral) instead of an image, which is exactly the "I see the viewer grey, no image". None
     should come out here (the lens's field, the keys and the network deliver finite numbers), but if one ever slips in, we
     change it for the neutral and give notice: without this net the failure is silent and afterwards there is no way to
     know where it came from. */
  {
    static const char *kMiembro[] = {"campo v2", "campo v3", "rampa v4", "res",      "tun1",
                                     "tun2",      "tun3",       "tun4",       "tun5", "tun6",
                                     "tun7",      "tun8",       "tun9", "tun10", "tun11", "tun12", "tun13", "tun14", "tun15", "tun16", "tun17", "tun18", "tun19",
                                     "rearRect", "rearRect", "rearRect", "rearRect", "rearFront", "rearSample", "rearSample", "rearSample", "rearSample",
                                     "gazeFront", "gazeTilt", "seeThrough", "dragFrom", "dragTo", "slit"};   /* one per vec4: if it is missing, a NaN there read out of bounds */
    const float *fl = (float *)dst;
    int malos = 0, primero = -1;
    for (int i = 0; i < (int)(kUboBytes / 4); i++)
      if (!std::isfinite((double)fl[i])) {
        if (primero < 0) primero = i;
        *(float *)(dst + i * 4) = 0.0f;
        malos++;
      }
    static int avisos = 0;
    if (malos && avisos < 4) {
      avisos++;
      const int off = primero * 4;
      const char *cual = kMiembro[off < 192 ? off / 64 : (off < 208 ? 3 : 4 + (off - 208) / 16)];
      std::fprintf(stderr,
                   "[trama vk] %d parametros de la trama no eran un numero (el primero en %s, "
                   "offset %d): se pusieron en 0 · cuadro %dx%d · conversor %.1f %.1f\n",
                   malos, cual, off, pw_, ph_, t4[0], t4[3]);
    }
  }
  if (std::getenv("ODYSSEY_UBO")) {
    std::fprintf(stderr, "[ubo %p] res %.0fx%.0f slope %.6f xt %.6f xtD %.6f cons %.4f · paso %.6f tramado %.1f · ind %.1f · rampa %.5f %.5f · capas %.2f %.2f · empuje %+.1f %+.1f · v4 TL %.2f %.2f %.2f · conv %.4f plano %.4f dep %.4f · v2 %.4f %.4f corrA %.4f\n",
                 this, res[0], res[1], res[2], res[3], t1[0], t1[1], t2[1], t2[2], t3[0], rrX, rrY, t7[0], t7[1], t7[2], t7[3], v4[0], v4[1], v4[2],
                 t1[3], t4[2], t3[3], v2[0], v2[1], t1[2]);
  }
}

/* (v1.18) the effects view: in the hole (in pixels of the swapchain image) the whole game at its proportion, black in what
   is left over, the left half from the source and the right one from the effects' output (or from the source, without
   them), and a white line in the middle. All copies on the card */
/* (2.7.5) the weave's colour terms on the flat preview (shaders/vista_colour.frag), under the same conditions the weave puts them on what it
   draws: toPanel whenever the window is in HDR10 (the weave converts every picture, woven or flat, the same way), and the contrast only
   where it weaves (tun2.z: in 2D, with the CRT or with 3D off it does not, and then neither does the preview). Nothing to do: the copy
   goes straight to the screen, as before */
bool VkWeave::vistaColourWanted() const {
  const bool panel = nativeOut_ && nativeColour_ > 0.0f;
  const bool contrast = tune_.weave && !vistaSoloIzq_ && tune_.contrast != 1.0f;
  /* ODYSSEYVK_VISTA_COLOR=1 (tests): the pass even with nothing to change, to see that it leaves the picture as it was */
  static const bool forced = entornoOdyssey("ODYSSEYVK_VISTA_COLOR") != nullptr;
  return !vistaColourFailed_ && (panel || contrast || vistaBeam() != 1.0f || forced);
}

/* (3.1.2) ShaderBeam's light on the flat preview: the weave puts the beam on everything it draws (weave.frag, haz()) and the preview is
   copied over it afterwards, so a beam that dims the picture was in the game and in neither side of the preview. Its average over a
   CRT cycle (haz.h, factorPlano); 1 without it, or with its debug view, which has its own line */
float VkWeave::vistaBeam() const {
  if (!hazPuesto() || haz_.depura) return 1.0f;
  haz::Ajustes a = haz_;
  if (a.automaticBfi()) return haz::aPanel(1.0f - 0.5f * bfiDepth_, a.gamma);
  if (a.porSiSolo()) a.ganancia = hazLuz_, a.gamma = haz::kExactGamma;
  return haz::factorPlano(a, hazRefrescos());
}

void VkWeave::destroyVistaColour() {
  if (!dev_) return;
  if (vistaTmp_.valid()) dev_->destroyImg(vistaTmp_);
  vistaTmp_ = VkImg{};
  if (vistaPipe_) vkDestroyPipeline(dev_->device(), vistaPipe_, nullptr);
  if (vistaLay_) vkDestroyPipelineLayout(dev_->device(), vistaLay_, nullptr);
  if (vistaPool_) vkDestroyDescriptorPool(dev_->device(), vistaPool_, nullptr);
  if (vistaSetLay_) vkDestroyDescriptorSetLayout(dev_->device(), vistaSetLay_, nullptr);
  vistaPipe_ = VK_NULL_HANDLE, vistaLay_ = VK_NULL_HANDLE, vistaPool_ = VK_NULL_HANDLE, vistaSetLay_ = VK_NULL_HANDLE, vistaSet_ = VK_NULL_HANDLE;
}

bool VkWeave::prepareVistaColour(VkExtent2D size) {
  if (vistaTmp_.valid() && vistaPipe_ && vistaTmp_.w == (int)size.width && vistaTmp_.h == (int)size.height) return true;
  const VkDevice device = dev_->device();
  std::string e;
  const auto fail = [&](const std::string &what) {
    std::fprintf(stderr, "[efectos] the preview's colour as the weave's cannot be made (%s): the preview goes as it came\n", what.c_str());
    destroyVistaColour();
    vistaColourFailed_ = true;
    return false;
  };
  if (vistaTmp_.valid()) dev_->destroyImg(vistaTmp_), vistaTmp_ = VkImg{};
  if (!dev_->createImage((int)size.width, (int)size.height, fmt_, VK_IMAGE_USAGE_SAMPLED_BIT, vistaTmp_, &e)) return fail("its image: " + e);
  if (!vistaPipe_) {
    VkDescriptorSetLayoutBinding b{};
    b.binding = 0, b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, b.descriptorCount = 1, b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 1, li.pBindings = &b;
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 1, pi.poolSizeCount = 1, pi.pPoolSizes = &ps;
    VkPushConstantRange pc{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 64};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    if (vkCreateDescriptorSetLayout(device, &li, nullptr, &vistaSetLay_) != VK_SUCCESS || vkCreateDescriptorPool(device, &pi, nullptr, &vistaPool_) != VK_SUCCESS)
      return fail("descriptors");
    pli.setLayoutCount = 1, pli.pSetLayouts = &vistaSetLay_, pli.pushConstantRangeCount = 1, pli.pPushConstantRanges = &pc;
    ai.descriptorPool = vistaPool_, ai.descriptorSetCount = 1, ai.pSetLayouts = &vistaSetLay_;
    if (vkCreatePipelineLayout(device, &pli, nullptr, &vistaLay_) != VK_SUCCESS || vkAllocateDescriptorSets(device, &ai, &vistaSet_) != VK_SUCCESS) return fail("layout");
    VkShaderModule vs = makeModule(device, weaveVertSpv, weaveVertSpv_len, &e);
    VkShaderModule fs = makeModule(device, vistaColourFragSpv, vistaColourFragSpv_len, &e);
    VkPipelineShaderStageCreateInfo st[2]{};
    st[0].sType = st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = vs, st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = fs, st[1].pName = "main";
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1, ri.pColorAttachmentFormats = &fmt_;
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
    VkPipelineColorBlendAttachmentState cba{};
    cba.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = 1, cbs.pAttachments = &cba;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dsi{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dsi.dynamicStateCount = 2, dsi.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo gpi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gpi.pNext = &ri, gpi.stageCount = 2, gpi.pStages = st, gpi.pVertexInputState = &vin, gpi.pInputAssemblyState = &ia, gpi.pViewportState = &vp;
    gpi.pRasterizationState = &rs, gpi.pMultisampleState = &ms, gpi.pDepthStencilState = &ds, gpi.pColorBlendState = &cbs, gpi.pDynamicState = &dsi,
    gpi.layout = vistaLay_;
    const VkResult r = vs && fs ? vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpi, nullptr, &vistaPipe_) : VK_ERROR_UNKNOWN;
    if (vs) vkDestroyShaderModule(device, vs, nullptr);
    if (fs) vkDestroyShaderModule(device, fs, nullptr);
    if (r != VK_SUCCESS) return fail(std::string("pipeline: ") + vkResultName(r));
  }
  VkDescriptorImageInfo ii{dev_->sampler(), vistaTmp_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w.dstSet = vistaSet_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w.pImageInfo = &ii;
  vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
  std::printf("[efectos] the preview gets the weave's colour (%s%s%s)\n", nativeOut_ && nativeColour_ > 0.0f ? "the panel's in HDR10" : "",
              tune_.weave && tune_.contrast != 1.0f ? ", the contrast" : "", vistaBeam() != 1.0f ? ", ShaderBeam's light" : "");
  return true;
}

void VkWeave::pintarVista(VkCommandBuffer cb, VkImage destinoFinal, VkImageView destinoView, VkExtent2D lienzo, const VkImg &fuente, VkImage conEfectos) {
  /* (2.7.5) with the weave's colour terms on, the copies go to vistaTmp_ and from it to the screen through vista_colour.frag */
  const bool colour = destinoView != VK_NULL_HANDLE && vistaColourWanted() && prepareVistaColour(lienzo);
  const VkImage destino = colour ? vistaTmp_.img : destinoFinal;
  const float W = (float)lienzo.width, H = (float)lienzo.height;
  int rx = (int)std::lround(vista_[0] * W), ry = (int)std::lround(vista_[1] * H);
  int rw = (int)std::lround(vista_[2] * W), rh = (int)std::lround(vista_[3] * H);
  rx = std::max(0, std::min(rx, (int)W - 2)), ry = std::max(0, std::min(ry, (int)H - 2));
  rw = std::max(2, std::min(rw, (int)W - rx)), rh = std::max(2, std::min(rh, (int)H - ry));
  /* the game at its proportion, in the middle of the hole */
  const float prop = (float)fuente.w / (float)std::max(1, fuente.h);
  int iw = rw, ih = (int)std::lround(rw / prop);
  if (ih > rh) ih = rh, iw = (int)std::lround(rh * prop);
  iw &= ~1;
  const int ix = rx + (rw - iw) / 2, iy = ry + (rh - ih) / 2;
  /* the line (if there is one, `corte` > 0): to its left the source, to its right the effects' output, each one in its
     place */
  const int md = std::max(ix + 2, std::min(ix + iw - 2, (int)std::lround(vista_[4] * W)));
  const int mf = std::max(1, std::min(fuente.w - 1, (int)std::lround((double)(md - ix) * fuente.w / std::max(1, iw))));
  if (colour) barrier(cb, destino, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
  else barrier(cb, destino, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
               VK_ACCESS_TRANSFER_WRITE_BIT);
  /* from the copies in vistaTmp_ to the screen, in the rectangle they cover, with the weave's colour terms */
  auto colourPass = [&](int x0, int y0, int x1, int y1) {
    barrier(cb, destino, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    att.imageView = destinoView, att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, lienzo}, ri.layerCount = 1, ri.colorAttachmentCount = 1, ri.pColorAttachments = &att;
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, mb.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    vkCmdBeginRendering(cb, &ri);
    const VkViewport vpc{0.0f, 0.0f, (float)lienzo.width, (float)lienzo.height, 0.0f, 1.0f};
    const VkRect2D box{{x0, y0}, {(uint32_t)std::max(0, x1 - x0), (uint32_t)std::max(0, y1 - y0)}}, whole{{0, 0}, lienzo};
    vkCmdSetViewport(cb, 0, 1, &vpc);
    vkCmdSetScissor(cb, 0, 1, &box);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, vistaPipe_);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, vistaLay_, 0, 1, &vistaSet_, 0, nullptr);
    float push[16];
    const float k = nativeOut_ ? nativeColour_ : 0.0f;
    for (int r = 0; r < 3; r++) push[r * 4] = colourM_[r * 3], push[r * 4 + 1] = colourM_[r * 3 + 1], push[r * 4 + 2] = colourM_[r * 3 + 2];
    push[3] = k, push[7] = nativeOut_ ? nativeParts_ : 0.0f, push[11] = tune_.weave && !vistaSoloIzq_ ? tune_.contrast : 1.0f;
    /* (3.1.2) the beam: its factor on the panel's values, and its clamp to a white (0: no beam) */
    const float beam = vistaBeam();
    push[12] = beam, push[13] = hazPuesto() && !haz_.depura ? 1.0f : 0.0f, push[14] = push[15] = 0.0f;
    vkCmdPushConstants(cb, vistaLay_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, push);
    vkCmdDraw(cb, 3, 1, 0, 0);
    vkCmdSetScissor(cb, 0, 1, &whole);
    vkCmdEndRendering(cb);
  };
  auto copia = [&](VkImage desde, int sx0, int sy0, int sx1, int sy1, int dx0, int dy0, int dx1, int dy1, VkFilter filtro) {
    VkImageBlit bl{};
    bl.srcSubresource = bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    bl.srcOffsets[0] = {sx0, sy0, 0}, bl.srcOffsets[1] = {sx1, sy1, 1};
    bl.dstOffsets[0] = {dx0, dy0, 0}, bl.dstOffsets[1] = {dx1, dy1, 1};
    vkCmdBlitImage(cb, desde, VK_IMAGE_LAYOUT_GENERAL, destino, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, filtro);
  };
  if (vistaSoloIzq_) {
    /* (v1.23) the depth view with its line: on the left the source, on the right what the weave already painted */
    copia(fuente.img, 0, 0, mf, fuente.h, ix, iy, md, iy + ih, VK_FILTER_LINEAR);
    if (blanco_.valid()) copia(blanco_.img, 0, 0, 1, 1, md - 1, iy, md + 1, iy + ih, VK_FILTER_NEAREST);
    if (colour) return colourPass(ix, iy, md + 1, iy + ih);
    barrier(cb, destino, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    return;
  }
  if (iw != rw || ih != rh) copia(black_.img, 0, 0, 1, 1, rx, ry, rx + rw, ry + rh, VK_FILTER_NEAREST);
  /* (v1.23) the effects' output may measure more than the source (upscaling to 6K or 8K): its coordinates, in its own */
  const int ew = conEfectos ? std::max(1, efectos_.anchoSalida()) : fuente.w, eh = conEfectos ? std::max(1, efectos_.altoSalida()) : fuente.h;
  const int me = std::max(1, std::min(ew - 1, (int)std::lround((double)mf * ew / std::max(1, fuente.w))));
  if (vista_[4] <= 0.0f || vistaEfectosEnteros_) {
    /* without a line (the panel's since the view is full screen): the whole game, with its effects if there are any. (3.0.32) And
       with two neural models on the line: the effects on both sides, the line only where the models meet */
    copia(conEfectos ? conEfectos : fuente.img, 0, 0, ew, eh, ix, iy, ix + iw, iy + ih, VK_FILTER_LINEAR);
    if (vista_[4] > 0.0f && blanco_.valid()) copia(blanco_.img, 0, 0, 1, 1, md - 1, iy, md + 1, iy + ih, VK_FILTER_NEAREST);
  } else {
    copia(fuente.img, 0, 0, mf, fuente.h, ix, iy, md, iy + ih, VK_FILTER_LINEAR);
    copia(conEfectos ? conEfectos : fuente.img, me, 0, ew, eh, md, iy, ix + iw, iy + ih, VK_FILTER_LINEAR);
    if (blanco_.valid()) copia(blanco_.img, 0, 0, 1, 1, md - 1, iy, md + 1, iy + ih, VK_FILTER_NEAREST);
  }
  if (colour) return colourPass(rx, ry, rx + rw, ry + rh);
  barrier(cb, destino, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
}

int VkWeave::waitPresented(int behind) {
  const uint64_t id = presentId_ > (uint64_t)std::max(0, behind) ? presentId_ - (uint64_t)std::max(0, behind) : 0;
  if (!presentIds_ || !sc_ || lost_ || id == 0 || id <= waitedId_) return 0;
  waitedId_ = id;
  /* by its address: the loader here does not export it */
  if (!waitForPresent_) waitForPresent_ = (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(dev_->device(), "vkWaitForPresentKHR");
  return waitForPresent_ && waitForPresent_(dev_->device(), sc_, id, 40000000ull) == VK_SUCCESS ? 1 : -1;
}

bool VkWeave::presentDone(uint64_t id) {
  if (!presentIds_ || !sc_ || lost_ || id == 0 || id > presentId_) return false;
  if (!waitForPresent_) waitForPresent_ = (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(dev_->device(), "vkWaitForPresentKHR");
  return waitForPresent_ && waitForPresent_(dev_->device(), sc_, id, 0) == VK_SUCCESS;
}

// When FIFO is holding the desktop back, wait before sampling its windows and pose.
// Keep the normal semaphore path for games, video and healthy desktop cadence.
void VkWeave::acquireDesktopImage() {
  if (!sc_ || lost_ || desktopImage_ != UINT32_MAX) return;
  if (!desktopAcquireFence_) {
    VkFenceCreateInfo info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if (vkCreateFence(dev_->device(), &info, nullptr, &desktopAcquireFence_) != VK_SUCCESS) return;
  }
  const auto start = std::chrono::steady_clock::now();
  uint32_t index;
  const VkResult result = vkAcquireNextImageKHR(dev_->device(), sc_, 40000000, VK_NULL_HANDLE, desktopAcquireFence_, &index);
  if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) {
    // The host fence replaces the submit semaphore for this particular image.
    if (vkWaitForFences(dev_->device(), 1, &desktopAcquireFence_, VK_TRUE, UINT64_MAX) != VK_SUCCESS ||
        vkResetFences(dev_->device(), 1, &desktopAcquireFence_) != VK_SUCCESS) {
      lost_ = true;
      return;
    }
    desktopImage_ = index;
  }
  if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_ERROR_SURFACE_LOST_KHR || result == VK_SUBOPTIMAL_KHR) lost_ = true;
  tiempos_.recordAcquire(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}

static bool desktopReuseEnabled() {
  static const bool enabled = [] {
    const char *v = std::getenv("SPATIALHUB_DESKTOP_REUSE");
    return !v || v[0] != '0';
  }();
  return enabled;
}

bool VkWeave::canKeepComposition(VkPipeline pipe, bool game) const {
  if (!nativeOut_ || !present_.valid() || !pipe || fuenteGenerada_ || atlasDirty_ || !atlas_.valid() ||
      (hazPuesto() && haz_.modo == haz::BfiSimple)) return false;
  if (game) {
    static const bool enabled = [] {
      const char *v = std::getenv("SPATIALHUB_GAME_REUSE");
      return !v || v[0] != '0';
    }();
    // Only whole-image passes have no player overlays, previews or debug layers.
    if (!enabled || (pipe != fullSourcePipe_ && pipe != flatPlainPipe_)) return false;
  } else if (!desktopReuseEnabled() || pipe != desktopPipe_) return false;
  float beam, debug;
  std::memcpy(&beam, uboData_ + kOffTun12, sizeof beam);
  std::memcpy(&debug, uboData_ + kOffTun13 + 12, sizeof debug);
  // CRT scans, black intervals and calibration bars are time-dependent.
  return (beam == 0.0f || beam == kBeamOutputGain) && debug == 0.0f;
}

VkWeave::CompositionStamp VkWeave::compositionStamp(const WeaveBindings &bindings, VkImageView source,
                                            VkImageView backdrop) const {
  CompositionStamp stamp;
  std::memcpy(stamp.uniforms.data(), uboData_, kUboBytes);
  // The gain-only branch of haz() ignores the raster phase. Its
  // actual gain, the lens, eyes, tilt, pose and window geometry remain exact.
  std::memset(stamp.uniforms.data() + kOffTun12 + 8, 0, sizeof(float));
  stamp.generation = gen_;
  stamp.depth = mapaGen_;
  stamp.views = bindings.views;
  stamp.sampler = bindings.sampler;
  stamp.source = source;
  stamp.backdrop = backdrop;
  if (cursor_.at[2] > 0.0f) stamp.cursor = cursor_;
  stamp.valid = true;
  return stamp;
}

bool VkWeave::CompositionStamp::sameScene(const CompositionStamp &o) const {
  return valid && o.valid && generation == o.generation && depth == o.depth &&
         source == o.source && backdrop == o.backdrop && views == o.views && sampler == o.sampler &&
         uniforms == o.uniforms;
}

bool VkWeave::CompositionStamp::sameCursor(const CompositionStamp &o) const {
  return !std::memcmp(cursor.at, o.cursor.at, sizeof cursor.at) &&
         !std::memcmp(cursor.colour, o.cursor.colour, sizeof cursor.colour);
}

bool VkWeave::frame(std::string *err, bool onlyIfReady, frame_trace::Presented *presented, const BeforePresent &beforePresent) {
  if (presented) *presented = {};
  if (!dev_ || !sc_ || lost_ || slots_.empty()) return false;
  if (onlyIfReady && (atlasDirty_ || !atlas_.valid())) return false;
  if (atlasDirty_ || !atlas_.valid()) composition_.valid = false;
  if (atlasDirty_ && atlasW_ > 0) {
    waitIdle();
    std::string e2;
    if (uploadR8(atlasPx_.data(), atlasW_, atlasH_, atlas_, &e2))
      atlasDirty_ = false;
    else
      std::fprintf(stderr, "[interfaz] no se pudo subir el atlas: %s\n", e2.c_str());
  }
  if (!atlas_.valid()) { /* the HUD always needs a valid texture, even if there is no text */
    static const uint8_t blanco[1] = {255};
    std::string e3;
    uploadR8(blanco, 1, 1, atlas_, &e3);
  }
  finoEnUso_ = cantosFinos_ && convOn_ && depthUsable_ && asegurarFino((int)ext_.width, (int)ext_.height);
  if (scene_[0] == 13.0f) ensureSaver((int)ext_.width, (int)ext_.height);
  fillUbo(uboData_);
  cornersDirty_ = false;
  if (hud_.size() > kMaxHudVerts) hud_.resize(kMaxHudVerts);

  /* the slot due: the acquire semaphore and the command buffer go with the slot, not with the image */
  size_t slotIdx = frameNo_ % slots_.size();
  FrameSlot &s = slots_[slotIdx];
  /* first we wait for this slot's previous frame: that way the semaphore we pass to vkAcquireNextImageKHR is free
     (VUID-vkAcquireNextImageKHR-semaphore-01779) */
  auto msDesde = [](std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  };
  const auto tValla0 = std::chrono::steady_clock::now();
  const uint64_t wait = onlyIfReady ? 0 : UINT64_MAX;
  if (vkWaitForFences(dev_->device(), 1, &s.fence, VK_TRUE, wait) != VK_SUCCESS) return false;
  tiempos_.vallaMax = std::max(tiempos_.vallaMax, msDesde(tValla0));

  /* this slot's previous frame has finished: its two timestamps are ready */
  const uint32_t marca0 = (uint32_t)(slotIdx * kStamps);
  if (marcas_ && marca0 + kStamps <= kStampQueries && slotIdx < marcasPuestas_.size() && marcasPuestas_[slotIdx]) {
    uint64_t m[kStamps] = {};
    if (vkGetQueryPoolResults(dev_->device(), marcas_, marca0, kStamps, sizeof m, m, sizeof(uint64_t),
                              VK_QUERY_RESULT_64_BIT) == VK_SUCCESS &&
        m[kStamps - 1] >= m[0]) {
      const double ms = (double)(m[kStamps - 1] - m[0]) * periodoMarcaNs_ / 1e6;
      lastWeaveMs_ = ms;
      if (ms < 1000.0) {
        tiempos_.gpuMax = std::max(tiempos_.gpuMax, ms);
        gpuSuma_ += ms;
        tiempos_.gpuN++;
        for (uint32_t k = 0; k + 1 < kStamps; k++)   /* (3.2.36) by stage */
          if (m[k + 1] >= m[k]) stageSum_[k] += (double)(m[k + 1] - m[k]) * periodoMarcaNs_ / 1e6;
      }
    }
  }

  uint32_t idx = 0;
  const auto tAdq0 = std::chrono::steady_clock::now();
  const bool acquiredEarly = desktopImage_ != UINT32_MAX;
  VkResult r = VK_SUCCESS;
  if (acquiredEarly) {
    idx = desktopImage_;
    desktopImage_ = UINT32_MAX;
  } else {
    r = vkAcquireNextImageKHR(dev_->device(), sc_, wait, s.sem, VK_NULL_HANDLE, &idx);
  }
  tiempos_.recordAcquire(msDesde(tAdq0));
  if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) {
    lost_ = true;
    return false;
  }
  if (r != VK_SUCCESS) {
    if (err) *err = std::string("vkAcquireNextImageKHR: ") + vkResultName(r);
    if (r == VK_ERROR_SURFACE_LOST_KHR) lost_ = true;
    return false;
  }
  if (idx >= imgs_.size()) return false;
  vkResetFences(dev_->device(), 1, &s.fence);

  /* the new source comes in; the previous one is released only if no other slot is using it */
  neuralRefresh();   /* (2.7.5) the neural pass's picture of a source that stands still, when it has to be made again */
  if (next_.valid()) {
    keep_.push_back({next_, (int)(gen_++), nextMemoryFormat_, nextCapture_, nextPooled_});
    next_ = {};
    nextMemoryFormat_ = VK_FORMAT_UNDEFINED;
    nextCapture_ = {};
    nextPooled_ = false;
  }
  int prevGen = s.gen;
  int useGen = keep_.empty() ? -1 : keep_.back().gen;
  s.gen = useGen;
  if (prevGen >= 0 && prevGen != useGen) {
    bool otros = false;
    for (size_t i = 0; i < slots_.size(); i++)
      if ((int)i != (int)slotIdx && slots_[i].gen == prevGen) otros = true;
    if (!otros) {
      for (size_t i = 0; i < keep_.size(); i++)
        if (keep_[i].gen == prevGen) {
          if (keep_[i].pooled) {
            /* (2.7.5) the neural pass's: its pool has it, free for another frame from now on */
          } else if (keep_[i].memoryFormat != VK_FORMAT_UNDEFINED) {
            destroyDescriptorImage(spareMemorySource_);
            spareMemorySource_ = keep_[i].img;
            spareMemoryFormat_ = keep_[i].memoryFormat;
          } else {
            destroyDescriptorImage(keep_[i].img);
          }
          keep_.erase(keep_.begin() + (long)i);
          break;
        }
    }
  }
  VkImageView srcView = black_.view;
  const VkImg *fuenteImg = nullptr;
  frame_trace::Capture selectedCapture{};
  for (const Keep &k : keep_) {
    if (k.gen != useGen) continue;
    srcView = k.img.view;
    fuenteImg = &k.img;
    selectedCapture = k.capture;
    break;
  }
  bool externalSource = fuenteGenerada_ != VK_NULL_HANDLE;
  if (fuenteGenerada_) srcView = fuenteGenerada_;   /* (v1.18) a generated frame of the video */
  frame_trace::Presented selected{};
  if (presented || beforePresent || neuralContent_ == neuralviewer::Game) {
    selected.usesGenerated = externalSource;
    if (externalSource && !generatedIdentity_.batch && generatedIdentity_.current.sequence) {
      selected.usesGenerated = false;
      selected.capture = generatedIdentity_.current;
    } else if (externalSource) selected.generated = generatedIdentity_;
    else if (fuenteImg) selected.capture = selectedCapture;
  }
  /* (v1.18) the ReShade effects: the weave reads their output. They are run with each new frame of the source, or if a
     setting changed or an effect carries time. And over the video's generated frames too (not before: «son solo de juegos»,
     and with effects on videos the real one came out with them and the generated ones without: it flickered) */
  bool correrEfectos = false;
  /* (2.6.19) the frame as it arrived, before the effects' output takes its place below: what the refining reads when the
     effects are to get this frame's depth (see depthNow) */
  const VkImageView rawView = srcView;
  const bool rawExternal = externalSource;
  bool effectsShown = false;
  const bool genConImg = fuenteGenerada_ && fuenteGeneradaImg_ && fuenteGeneradaW_ > 0 && fuenteGeneradaH_ > 0;
  const int efW = genConImg ? fuenteGeneradaW_ : (fuenteImg ? fuenteImg->w : 0), efH = genConImg ? fuenteGeneradaH_ : (fuenteImg ? fuenteImg->h : 0);
  if (genConImg || (!fuenteGenerada_ && fuenteImg && fuenteImg->valid())) {
    VkImageView salidaEf = VK_NULL_HANDLE;
    if (efectos_.preparar(efW, efH, &salidaEf)) {
      /* (v1.18) and with a new map if some effect reads the depth: MEASURED on 28 Nov with a photo as the source, the chain
         ran once, before the first map, and DisplayDepth stayed «sin profundidad del 3D» for ever (the same with a paused
         game) */
      /* (the last thing that went through the chain has to be what is going to be shown: this generated one, or the real
         one and not a generated one) */
      correrEfectos = (genConImg ? fuenteGenerada_ != efectosDeGenerada_ : (useGen != efectosGen_ || efectosDeGenerada_ != VK_NULL_HANDLE)) ||
                      efectos_.sucia() || (efectos_.conProfundidad() && depthUsable_ && mapaGen_ != efectosMapaGen_);
      if (efectosEnPantalla_) {
        srcView = salidaEf;
        externalSource = true;
        effectsShown = true;
      }
    } else {
      efectosGen_ = -1;
    }
  }
  /* (2.6.19) THE EFFECTS' DEPTH, OF THIS FRAME. The effects read the refined depth (fino_), and the refining ran after them:
     an effect that reads the depth (MXAO, a depth of field) got the previous draw's, with the map's edges placed on the
     edges of the PREVIOUS image. That is one frame of the source late: 6 ms with 165 arriving, 17 to 42 ms with a game at 60
     to 24. Rodolfo, with Neural Forge: «sus efectos tienen un delay (sombras arrastradas)». With an effect that reads the
     depth on screen, the refining goes first and reads the frame as it arrived, not the effects' output (it cannot: they
     are not made yet), which is also the image the map's own colours come from. Without such an effect nothing changes.
     ODYSSEYVK_EFX_DEPTH_LATE=1 leaves the order as it was, to compare. RUN on 5 Dec on the RTX 4090 in the separate
     compositor (tools/prueba-aparte.sh, a moving post, DisplayDepth): the effects get the refined depth on the first frame
     that has a map, where the old order gave them the bare map for one frame more; the validation layer with its
     synchronisation checks reports the same three things in both orders (none about this image). NOT MEASURED in a game */
  static const bool kDepthLate = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_EFX_DEPTH_LATE");
    return e && e[0] == '1';
  }();
  const bool depthNow = !kDepthLate && effectsShown && finoEnUso_ && efectos_.conProfundidad();

  /* the slot's descriptors */
  // The comparison samples the same live input as Effects without changing the refining pass.
  const bool comparison = verProfundidad_ && !vistaSoloIzq_;
  const VkImageView comparisonSource = comparison ? (fuenteGenerada_ ? fuenteGenerada_ : fuenteImg ? fuenteImg->view : black_.view)
                                                 : VK_NULL_HANDLE;
  const bool uploadReveal = finoEnUso_ && prepareReveal(s);
  const bool showReveal = finoEnUso_ && revealFrame_ && (uploadReveal || revealFrame_ == revealUploaded_.lock());
  const bool clearReveal = !showReveal && revealContainsPixels_;
  if (showReveal) revealParams(uboData_);
  const SeeUpload seeUpload = finoEnUso_ ? prepareSeeThrough(s) : SeeUpload{};
  const bool uploadSee = seeUpload.map || seeUpload.videoOffset || seeUpload.glassOffset || seeUpload.to > seeUpload.from;
  /* shown once the desktop's picture is whole: a later one replaces the rows that changed in place */
  const bool wholeSee = finoEnUso_ && seeFrame_ && !seeFailed_ && (seeWhole_ || (uploadSee && seeUpload.to >= seeRowEnd_));
  const bool showSee = finoEnUso_ && seeFrame_ && !seeFailed_ && prepareSeeEffects(effectsShown, wholeSee, std::max(seeRow_, seeUpload.to) >= seeRowEnd_, genConImg ? 0 : efW, efH);
  const bool split = showSee && effectsShown;
  const bool liveDesktop = showSee && scene_[0] == 0.0f && videoPicture_ && (seeUpload.videoOffset || videoPicture_ == videoUploaded_.lock());
  if (effectsShown && (split != effectsSplit_ || (split && (seeUpload.map || seeEffectsRun_ || splitRects_ != seeRects_)))) correrEfectos = true;
  const float seeParams[4] = {showSee ? seeThroughAmount() : 0.0f, split ? 1.0f : 0.0f, liveDesktop ? 1.0f : 0.0f, showSee ? (float)seeFrame_->h : 0.0f};
  memcpy(uboData_ + kOffSeeThrough, seeParams, sizeof seeParams);
  if (showSee) {
    memcpy(uboData_ + kOffDrag, seeRects_.data(), sizeof seeRects_);
    memcpy(uboData_ + kOffSlit, seeFrame_->slit.data(), 16);
    ((float *)(uboData_+kOffGazeTilt))[2] = scene_[0]==0 && glassPicture_ && seeFrame_->tintCount ? 1.0f : 0.0f;
  }
  writeWeaveSet(s.weave, s.ubo,
                {srcView, finoEnUso_ ? fino_.view : VK_NULL_HANDLE, showReveal ? revealImage_.view : VK_NULL_HANDLE,
                 externalSource, comparisonSource, comparison && fuenteGenerada_,
                 showSee ? seeView_ : VK_NULL_HANDLE, showSee ? seeMap_.view : VK_NULL_HANDLE,
                 split ? seeSplit_.average() : VK_NULL_HANDLE, split, liveDesktop ? seeVideo_.view : VK_NULL_HANDLE,
                 showSee && scene_[0] == 0.0f && glassPicture_ ? seeGlass_.view : VK_NULL_HANDLE},
                &s.weaveBindings);
  if (!hud_.empty() && atlas_.valid() && s.hudAtlas != atlas_.view) {
    writeHudSet(s.hud, atlas_.view);
    s.hudAtlas = atlas_.view;
  }
  /* The refining pass is only repeated if something it depends on changed (the image, the map or the relief's numbers):
     with a 30 fps video on a 120 Hz panel it is three out of four frames saved, and with the image still, all of them. */
  bool pintarFino = false;
  if (finoEnUso_) {
    uint8_t pre[kUboBytes];
    uboDelAfinado(pre);
    // Retain both key buffers across frames, including generated video frames.
    auto &firma = refineScratch_;
    firma.clear();
    firma.reserve(kUboBytes);
    firma.insert(firma.end(), pre + kOffRes, pre + kOffRes + 8);
    firma.insert(firma.end(), pre + kOffTun3, pre + kOffTun9);
    firma.insert(firma.end(), pre + kOffTun10, pre + kOffTun10 + 16);
    firma.insert(firma.end(), pre + kOffTun11 + 12, pre + kOffTun11 + 16);   /* (v1.18) the split one's proportion */
    firma.insert(firma.end(), pre + kOffTun14, pre + kOffTun14 + 16);        /* (v1.18) and the player's box */
    // With exact window depth, afinar() returns before its first source
    // colour lookup. A new KWin image still redraws stereo, but changes to
    // RGB alone cannot alter this pass. Video and game maps stay image-keyed.
    const bool windows = scenes_ && drawsDesktop_ && scene_[0] == 0.0f && !fuenteGenerada_ &&
                         cantosFinos_ && exactDepth_ == 5.0f;
    const bool mapOnly = windows && desktopReuseEnabled();
    const uint64_t marcas[3] = {mapOnly ? 0u : (uint64_t)(int64_t)useGen, mapaGen_, (uint64_t)(uintptr_t)fuenteGenerada_};
    firma.insert(firma.end(), (const uint8_t *)marcas, (const uint8_t *)marcas + sizeof marcas);
    static const bool kSiempre = entornoOdyssey("ODYSSEYVK_AFINAR_SIEMPRE") != nullptr;
    // The desktop mask clips the coarse depth cells, including when it appears or goes away.
    firma.push_back(mapOnly);
    firma.push_back(exactDepth_ == 5.0f && gazeFront_[2] > 0.0f);
    firma.push_back(showSee);
    if (showSee) {
      // deskCell reads the native mask height and the dragged rectangles.
      // The wallpaper type controls when a coarse map cell is discarded.
      firma.push_back(ordinaryVideoWallpaper_);
      firma.insert(firma.end(), pre + kOffSeeThrough + 12, pre + kUboBytes);
    }
    pintarFino = kSiempre || (showSee && seeUpload.map) || firma != finoFirma_;
    if (pintarFino) {
      finoFirma_.swap(firma);
      writeWeaveSet(s.weavePre, s.uboPre,
                    {depthNow ? rawView : srcView, VK_NULL_HANDLE, VK_NULL_HANDLE, depthNow ? rawExternal : externalSource,
                     VK_NULL_HANDLE, false, VK_NULL_HANDLE, showSee ? seeMap_.view : VK_NULL_HANDLE},
                    &s.refineBindings);
      memcpy(s.uboPreMapped, pre, kUboBytes);
      finoHechos_++;
    } else {
      finoAhorrados_++;
    }
  }

  /* (v1.18) the effects preview: on top of the weave and under the interface; if it covers the whole screen, the weave is
     not painted (it is not rendered twice) */
  /* (v1.18) with a generated frame of the video in front too (not before: with frame generation the view only came out on
     the real frame, one in four) */
  const bool conVista = swapCopiable_ && vista_[2] > 0.0f && vista_[3] > 0.0f && (genConImg || (!fuenteGenerada_ && fuenteImg && fuenteImg->valid()));
  const bool vistaTapa = conVista && !vistaSoloIzq_ && vista_[0] <= 0.001f && vista_[1] <= 0.001f && vista_[0] + vista_[2] >= 0.999f && vista_[1] + vista_[3] >= 0.999f;

  const VkPipeline stereo = vistaTapa ? VK_NULL_HANDLE : stereoPipeline();
  // Decide only after the final UBO, uploads, effect dependencies and
  // refinement signature are known. A changed frame seeds the next hit.
  const bool desktop = scenes_ && drawsDesktop_ && scene_[0] == 0.0f;
  const bool game = originalGame_ && !(scenes_ && drawsDesktop_) && scene_[0] == 0.0f;
  const bool keep = (desktop || game) && fuenteImg && fuenteImg->valid() && !conVista && canKeepComposition(stereo, game) &&
                    !(effectsShown && efectos_.changesWithTime());
  const bool stable = keep && !pintarFino && !mapaPorCopiar_ && !wallToCopy_ && !saverDepthToCopy_ &&
                      !uploadReveal && !clearReveal && !uploadSee && !(split && seeEffectsRun_) && !correrEfectos;
  const auto stamp = keep ? compositionStamp(s.weaveBindings, srcView, showSee ? seeView_ : VK_NULL_HANDLE) : CompositionStamp{};
  // Only a stable stereo image can be repaired in place. A changed source,
  // depth, pose, parallax or timed effect always takes the full path.
  const bool sameScene = stable && stamp.sameScene(composition_);
  VkRect2D damage{};
  if (sameScene) {
    damage = composition_.hudDamage;
    if (!stamp.sameCursor(composition_)) {
      damage = mergeDamage(damage, composition_.cursor.bounds(ext_));
      damage = mergeDamage(damage, stamp.cursor.bounds(ext_));
    }
  }
  const uint64_t patchPixels = uint64_t(damage.extent.width) * damage.extent.height;
  const bool reuse = sameScene && !patchPixels;
  const bool patch = patchPixels && patchPixels <= uint64_t(ext_.width) * ext_.height / 4;
  composition_.valid = false;  // a failed recording or submission cannot make the next draw a hit

  // The slot's fence has completed, so the previous draw has finished reading these buffers.
  memcpy(s.uboMapped, uboData_, kUboBytes);
  if (!s.hudUploaded && !hud_.empty()) {
    memcpy(s.vboMapped, hud_.data(), hud_.size() * sizeof(HudVertex));
    s.hudUploaded = true;
  }

  VkCommandBuffer cb = s.cmd;
  vkResetCommandBuffer(cb, 0);
  VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  if (vkBeginCommandBuffer(cb, &cbi) != VK_SUCCESS) {
    if (err) *err = "vkBeginCommandBuffer falló";
    return false;
  }
  if (uploadReveal || clearReveal) recordReveal(cb, s, uploadReveal);
  if (uploadSee) recordSeeThrough(cb, s, seeUpload);
  if (seeEffectsRun_ && split) {
    seeSplit_.recordAverage(cb, slotIdx, seeBackdrop_.view, false);
    seeEffects_.grabar(cb, seeBackdrop_.img, seeBackdrop_.w, seeBackdrop_.h, VK_NULL_HANDLE, 0, 0);
    seeSplit_.recordAverage(cb, slotIdx, seeView_, true);
  }
  const bool conMarcas = marcas_ && marca0 + kStamps <= kStampQueries && slotIdx < marcasPuestas_.size();
  if (conMarcas) {
    vkCmdResetQueryPool(cb, marcas_, marca0, kStamps);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, marcas_, marca0);
  }
  if (patch)
    barrier(cb, present_.img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
  else if (!reuse)
    barrier(cb, nativeOut_ ? present_.img : imgs_[idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);

  /* (v1.24) the source's crops that were requested (the upscaling measures with them): their copy, in this same command
     list */
  cuadro_++;
  if (recEstado_ == 1 && fuenteImg && fuenteImg->valid() && recorte_.valid()) grabarRecortes(cb, *fuenteImg);
  /* (v1.26) the network's new map, before anything reads it; and the small copy requested for the next pass */
  if (mapaPorCopiar_ && depth_.valid() && mapStage_) grabarMapa(cb), mapaPorCopiar_ = false;
  if (wallToCopy_ && wall_.valid() && wallStage_) recordWall(cb), wallToCopy_ = false;   /* (2.0) */
  if (saverDepthToCopy_ && saverDepth_.valid() && saverDepthStage_) recordSaverDepth(cb), saverDepthToCopy_ = false;   /* (2.6.17) */
  if (chicoEstado_ == 1) {
    std::string e;
    if (prepararChico(fuenteImg && fuenteImg->valid() ? fuenteImg->view : black_.view, smallWhole_, 0.0f, &e, smallPart_[2] > 0.0f ? smallPart_ : nullptr)) {
      grabarPaseChico(cb);
      if (smallGuide_.size.valid()) {
        const bool full = fuenteImg && fuenteImg->valid() && !mediaFuente_ && smallPart_[2] <= 0.0f;
        if (full)
          smallGuide_.record({int(fuenteImg->w), int(fuenteImg->h)}, selectedCapture.received, true);
        else smallGuide_ = {};
      }
      chicoEstado_ = 2, chicoCuadro_ = cuadro_, chicoHueco_ = slotIdx;
    } else {
      chicoEstado_ = 0;
    }
  }

  if (conMarcas) vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, marcas_, marca0 + 1);   /* (3.2.36) the copies end */
  /* (2.6.19) with an effect that reads the depth, this frame's refining first: the effects below read it (depthNow) */
  if (depthNow && pintarFino) pasoFino(cb, s.weavePre), finoPintado_ = true;
  /* (v1.18) the effects, before anything that reads the source */
  if (correrEfectos) {
    /* (v1.18) the effects' depth: the refined one if there is one (with the map's edge on the image's edge and in two
       bytes; this frame's with depthNow, the previous frame's otherwise, painted later, below) and the source fills the
       screen (the refining goes at screen size); otherwise, the map. MEASURED on 28 Nov with the map alone: around Cyberpunk's weapon the occlusion
       (qUINT_mxao) left stains on the street, because the map's edge does not fall on the weapon's */
    if (split) {
      seeSplit_.recordSource(cb, slotIdx, rawView, seeMap_.view, seeBackdrop_.view, seeRects_, seeFrame_->h);
      splitRects_ = seeRects_;
    }
    effectsSplit_ = split;
    const VkImage efEntrada = split ? seeSplit_.image() : genConImg ? fuenteGeneradaImg_ : fuenteImg->img;   /* (v1.18) the generated one, or the real one */
    const bool conFino = finoEnUso_ && finoPintado_ && fino_.valid() && depthUsable_ && efW == finoW_ && efH == finoH_;
    if (conFino)
      efectos_.grabar(cb, efEntrada, efW, efH, fino_.img, finoW_, finoH_, true);
    else
      efectos_.grabar(cb, efEntrada, efW, efH, depthUsable_ && depth_.valid() ? depth_.img : VK_NULL_HANDLE, depthW_, depthH_);
    if (genConImg) efectosDeGenerada_ = fuenteGenerada_, efectosEnGenerados_++;
    else efectosGen_ = useGen, efectosDeGenerada_ = VK_NULL_HANDLE;
    efectosMapaGen_ = mapaGen_;
  }

  /* pass 0: the source's depth with the edge in its place (only with the fine edges) */
  if (pintarFino && !depthNow) pasoFino(cb, s.weavePre), finoPintado_ = true;
  if (conMarcas) vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, marcas_, marca0 + 2);   /* (3.2.36) the fine edges and the effects end */
  if (saverOn()) drawSaver(cb, 2 * (int)(slotIdx % 8), srcView);   /* (2.0) */

  VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  att.imageView = nativeOut_ ? present_.view : views_[idx];
  att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, ext_};
  ri.layerCount = 1;
  ri.colorAttachmentCount = 1;
  ri.pColorAttachments = &att;

  VkViewport vpc{0.0f, 0.0f, (float)ext_.width, (float)ext_.height, 0.0f, 1.0f};
  const VkRect2D whole{{0, 0}, ext_};
  const VkRect2D scis = patch ? damage : whole;
  if (patch) {
    ri.renderArea = damage;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  }
  vkCmdSetViewport(cb, 0, 1, &vpc);
  vkCmdSetScissor(cb, 0, 1, &scis);

  // present_ already includes both eyes, text, controls and the cursor.
  // Never blend those a second time on a repeated frame.
  if (!reuse) {
    vkCmdBeginRendering(cb, &ri);
    if (stereo) {
      vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, weaveLay_, 0, 1, &s.weave, 0, nullptr);
      // Only a few rows can see the detached title. Keep the same full-size
      // viewport and use disjoint scissor rectangles, including vertical head travel.
      const bool fast = stereo == desktopPipe_;
      auto band = fast && showSee ? desk3d::slitBand(seeFrame_->slit, seeRects_, ext_.height,
          ((const float *)(uboData_+kOffTun18))[3], ((const float *)(uboData_+kOffTun5))[1],
          ((const float *)(uboData_+kOffTun5))[2]) : std::array<int,2>{};
      if (fast && showSee && seeFrame_->h != int(ext_.height) && seeFrame_->slit[2] > seeFrame_->slit[0])
        band = {0, int(ext_.height)};
      if (band[0] < band[1]) {
        const auto drawRows = [&](int first, int end, VkPipeline pipe) {
          if (end <= first) return;
          VkRect2D sub = intersectArea(scis, {{0, first}, {ext_.width, uint32_t(end-first)}});
          if (!sub.extent.width) return;
          vkCmdSetScissor(cb, 0, 1, &sub);
          vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
          vkCmdDraw(cb, 3, 1, 0, 0);
        };
        drawRows(0, band[0], stereo);
        drawRows(band[1], int(ext_.height), stereo);
        drawRows(band[0], band[1], generalPipeline());
        vkCmdSetScissor(cb, 0, 1, &scis);
      } else {
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, stereo);
        vkCmdDraw(cb, 3, 1, 0, 0);
      }
      if (fast && !desktopTraced_) {
        std::fprintf(stderr, "[full3d] desktop stereo: fast, native UI, selective glass\n");
        desktopTraced_ = true;
      }
    }
    vkCmdEndRendering(cb);

    if (conVista) {
      VkImg generado;   /* the generated frame, as the view's source: its image and its size */
      generado.img = fuenteGeneradaImg_, generado.w = fuenteGeneradaW_, generado.h = fuenteGeneradaH_;
      pintarVista(cb, nativeOut_ ? present_.img : imgs_[idx], nativeOut_ ? present_.view : views_[idx], ext_, genConImg ? generado : *fuenteImg, efectos_.vistaSalida() ? efectos_.imagenSalida() : VK_NULL_HANDLE);
    }

    /* pass 2: the interface on top, keeping what was drawn */
    if (!hud_.empty() && atlas_.valid()) {
      VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
      mb.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
      mb.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                           VK_DEPENDENCY_BY_REGION_BIT, 1, &mb, 0, nullptr, 0, nullptr);
      att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      vkCmdBeginRendering(cb, &ri);
      vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, hudPipe_);
      vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, hudLay_, 0, 1, &s.hud, 0, nullptr);
      const HudPush pc = hudPush(ext_);
      vkCmdPushConstants(cb, hudLay_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof pc, &pc);
      VkDeviceSize off = 0;
      vkCmdBindVertexBuffers(cb, 0, 1, &s.vbo, &off);
      vkCmdDraw(cb, (uint32_t)hud_.size(), 1, 0, 0);
      vkCmdEndRendering(cb);
    }
    drawCursor(cb, ri, att, s.weave, ext_);   /* (v1.58) */
    if (patch) vkCmdSetScissor(cb, 0, 1, &whole);
  }
  if (conMarcas) vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, marcas_, marca0 + 3);   /* (3.2.36) the weave and the interface end */
  if (nativeOut_) drawNativeOut(cb, idx, reuse);   /* (v1.66) */

  barrier(cb, imgs_[idx], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0);
  if (conMarcas) {
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, marcas_, marca0 + kStamps - 1);
    marcasPuestas_[slotIdx] = true;
  }
  if (vkEndCommandBuffer(cb) != VK_SUCCESS) {
    if (err) *err = "vkEndCommandBuffer falló";
    return false;
  }

  VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  sub.waitSemaphoreCount = acquiredEarly ? 0 : 1;
  sub.pWaitSemaphores = &s.sem;
  sub.signalSemaphoreCount = 1;
  sub.pSignalSemaphores = &readyToPresent_[idx];
  sub.pWaitDstStageMask = &waitStage;
  sub.commandBufferCount = 1;
  sub.pCommandBuffers = &cb;
  r = vkQueueSubmit(dev_->queue(), 1, &sub, s.fence);
  if (r != VK_SUCCESS) {
    if (err) *err = std::string("vkQueueSubmit: ") + vkResultName(r);
    return false;
  }
  if (keep) composition_ = stamp;
  if (uploadReveal || clearReveal) {
    revealInitialized_ = true;
    revealContainsPixels_ = uploadReveal;
    for (int i = 0; i < desk3d::kRevealStrips; ++i)
      revealVersions_[i] = uploadReveal ? revealFrame_->strips[i].version : 0;
    if (uploadReveal) revealUploaded_ = revealFrame_;
    else revealUploaded_.reset();
  }
  if (seeFrame_ && !seeFailed_ && finoEnUso_) seeUploaded_=seeFrame_;
  if (uploadSee) {
    if (seeUpload.map) maskUploaded_=seeFrame_->mapSerial;
    if (seeUpload.videoOffset) videoUploaded_ = videoPicture_;
    if (seeUpload.glassOffset) glassUploaded_ = glassPicture_, underUploaded_=seeFrame_->under;
    seeRow_ = std::max(seeRow_, seeUpload.to);
    if (seeRow_ >= seeRowEnd_) seeWhole_ = true;
  }
  VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
  pi.waitSemaphoreCount = 1;
  pi.pWaitSemaphores = &readyToPresent_[idx];
  pi.swapchainCount = 1;
  pi.pSwapchains = &sc_;
  pi.pImageIndices = &idx;
  /* (2.6.17) its number, for whoever waits until it is on screen (waitPresented) */
  VkPresentIdKHR numbered{VK_STRUCTURE_TYPE_PRESENT_ID_KHR};
  const uint64_t number = presentId_ + 1;
  if (presentIds_) numbered.swapchainCount = 1, numbered.pPresentIds = &number, pi.pNext = &numbered, presentId_ = number;
  const auto tPre0 = std::chrono::steady_clock::now();
  if (beforePresent) beforePresent(selected);
  r = vkQueuePresentKHR(dev_->queue(), &pi);
  const auto presentReturned = std::chrono::steady_clock::now();
  tiempos_.presentarMax = std::max(tiempos_.presentarMax, std::chrono::duration<double, std::milli>(presentReturned - tPre0).count());
  tiempos_.n++;
  if (r != VK_SUCCESS) composition_.valid = false;
  else if (desktop) {
    ++tiempos_.desktopFrames;
    if (stable) ++tiempos_.desktopStable;
    if (reuse) ++tiempos_.desktopReused;
    if (patch) ++tiempos_.desktopPatched, tiempos_.desktopPatchPixels += patchPixels;
  } else if (game) {
    ++tiempos_.gameFrames;
    if (reuse) ++tiempos_.gameReused;
    if (patch) ++tiempos_.gamePatched, tiempos_.gamePatchPixels += patchPixels;
  }
  if (hazPuesto()) {   /* (v1.18) ShaderBeam: the next refresh, the next strip */
    hazCuenta_++;
    if (haz_.porSiSolo()) hazBeam_.tick();
  }
  if (hazEncendido() && haz_.porSiSolo()) {   /* (v1.70) the brightness: the gain with the beam, or while its pace is looked for; the usual one aside */
    const auto t = std::chrono::steady_clock::now();
    const float dt = std::min(0.1f, std::chrono::duration<float>(t - hazLuzAt_).count()), to = hazDrive_.aside ? 1.0f : haz_.ganancia;
    hazLuzAt_ = t;
    const float step = 0.5f * dt;   /* from half to whole, in a second */
    hazLuz_ = hazLuz_ < to ? std::min(to, hazLuz_ + step) : std::max(to, hazLuz_ - step);
  } else {   /* by hand: what is being painted, so that going to automatic starts from there */
    hazLuz_ = !hazEncendido() ? 1.0f : haz_.modo == haz::BfiSimple ? 1.0f / std::max(1.0f, hazN_) : haz_.ganancia;
    hazLuzAt_ = std::chrono::steady_clock::now();
  }
  if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) {
    lost_ = true;
    return false;
  }
  if (r != VK_SUCCESS) {
    if (err) *err = std::string("vkQueuePresentKHR: ") + vkResultName(r);
    return false;
  }
  // The capture staying alive says nothing about whether the viewer used
  // its local coverage. Count successful Vulkan submissions for each drag.
  if (scenes_) {
    struct DragStats { unsigned frames = 0, projected = 0, video = 0, gap = 0; };
    static thread_local DragStats drag;
    if (seeRects_[2] > seeRects_[0]) {
      ++drag.frames;
      drag.projected += showSee && seeFrame_->localCount != 0;
      drag.video += liveDesktop;
      drag.gap += showSee && seeFrame_->gapRows > 0;
    } else if (drag.frames) {
      std::printf("[full3d] drag submitted: %u frames, %u with focused alpha, %u live, %u with title gap\n",
                  drag.frames, drag.projected, drag.video, drag.gap);
      std::fflush(stdout);
      drag = {};
    }
  }
  frameNo_++;
  selected.at = presentReturned;
  if (neuralContent_ == neuralviewer::Game) {
    originalPresents_.observe(selected);
    lastGamePictureEdited_ = selected.usesGenerated ? selected.generated.previous.neuralEdited && selected.generated.current.neuralEdited
                                                   : selected.capture.neuralEdited;
  }
  if (mediaFirst_ && !roleTraced_ && stereo && (drawsDesktop_ || tune_.weave)) {
    const char *route = stereo == fullSourcePipe_ ? "full-source" : stereo == mediaWeavePipe_ ? "media" : "desktop";
    std::fprintf(stderr, "[weave] returning viewer: %s, first stereo pipeline %s\n", drawsDesktop_ ? "desktop" : "video", route);
    roleTraced_ = true;
  }
  if (presented) {
    *presented = selected;
    if (!fullSourceTraced_ && stereo && stereo == fullSourcePipe_) {
      fullSourceTraced_ = true;
      std::fputs("[frame trace] full-source stereo weave presented\n", stderr);
    }
  }
  return true;
}

VkWeave::TiemposCuadro VkWeave::tomaTiempos() {
  TiemposCuadro t = tiempos_;
  t.gpuMedia = t.gpuN ? gpuSuma_ / (double)t.gpuN : 0.0;
  for (int k = 0; k < 4; k++) t.stage[k] = t.gpuN ? stageSum_[k] / (double)t.gpuN : 0.0, stageSum_[k] = 0.0;
  tiempos_ = TiemposCuadro{};
  gpuSuma_ = 0.0;
  return t;
}

/* ---------------- the map's refining pass (v0.89) ---------------- The image where the refined depth is drawn: of the size
   of what is going to be painted and with the swapchain's format (that way the same weave pipeline is valid). It always
   lives in the GENERAL layout: it is written in one pass and read in the next one of the same frame, with a barrier in
   between, without changing its layout. */
bool VkWeave::asegurarFino(int w, int h) {
  if (fino_.valid() && finoW_ == w && finoH_ == h) return true;
  if (!dev_ || w <= 0 || h <= 0) return false;
  waitIdle();
  destroyDescriptorImage(fino_);
  fino_ = VkImg{};
  finoW_ = finoH_ = 0;
  finoFirma_.clear();
  finoPintado_ = false;
  std::string e;
  bool ok = dev_->createImage(w, h, fmt_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, fino_, &e);
  if (ok) {
    VkCommandBuffer cb = dev_->beginOneTime(&e);
    ok = cb != VK_NULL_HANDLE;
    if (ok) {
      barrier(cb, fino_.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_SHADER_READ_BIT);
      ok = dev_->endOneTime(cb, &e);
    }
  }
  if (!ok) {
    destroyDescriptorImage(fino_);
    fino_ = VkImg{};
    if (!finoAvisado_) {
      std::fprintf(stderr, "[conversor] no hay imagen para afinar el mapa (%s): los cantos se afinan dentro de la "
                           "propia trama, que cuesta bastante mas\n", e.c_str());
      finoAvisado_ = true;
    }
    return false;
  }
  finoW_ = w, finoH_ = h;
  return true;
}

/* The refining pass's parameters: the frame's, with the «refining pass» flag (tun4.w = 3), the window of its image's size
   and without the flag that the refined depth is already done. */
void VkWeave::uboDelAfinado(uint8_t *dst) const {
  memcpy(dst, uboData_, kUboBytes);
  float *res = (float *)(dst + kOffRes);
  res[0] = (float)finoW_, res[1] = (float)finoH_;
  ((float *)(dst + kOffTun4))[3] = 3.0f;
  ((float *)(dst + kOffTun10))[2] = 0.0f;
  ((float *)(dst + kOffTun12))[0] = 0.0f;   /* (v1.18) the beam only on the output: the refining writes the depth */
}

/* (v1.18) ShaderBeam (haz.h) */
bool VkWeave::ponerHaz(const haz::Ajustes &settings, double hzPanel, int autoScans) {
  haz::Ajustes a = settings;
  // native_out.frag decodes the woven RGB with this exponent before
  // encoding HDR10. A different beam gamma produces moving light bands.
  if (nativeOut_ && (a.modo == haz::Crt || a.automaticBfi())) a.gamma = haz::kExactGamma;
  const double manual = a.modo == haz::Crt ? haz::manualCrt(hzPanel, a.hz) : a.hz;
  const int scans = a.puesto && a.followsOutput() && hzPanel >= 30.0 && hzPanel <= 1000.0 ?
      std::clamp(autoScans, 1, std::max(1, haz::ownRefreshes(hzPanel))) : 1;
  if (a.followsOutput() && std::isfinite(hzPanel) && hzPanel > 0.0) a.hz = (float)(hzPanel / scans);
  /* (v1.25) the BFI, in whole refreshes. (v1.70) By itself, the Hz are the drive's */
  // Simple manual BFI always rounds up to at least two refreshes. Automatic
  // BFI must also represent waiting (n=1), including the capture gate.
  const float n = a.automaticBfi() ? (a.puesto && autoScans == 2 && hzPanel >= haz::AutoBfi::minPanel && hzPanel <= 1000.0
                                        ? haz::refrescosDe(haz::BfiSimple, hzPanel, hzPanel / 2) : 1.0f)
                  : a.followsOutput() ? (scans == 1 ? 1.0f : haz::refrescosPorCrt(hzPanel, hzPanel / scans))
                                    : haz::refrescosDe(a.modo, hzPanel, manual);
  const bool antes = hazEncendido();
  if (a == haz_ && n == hazN_ && hzPanel == hazHzPanel_) return false;
  /* the slider is followed at once; only going aside and coming back is little by little */
  if (a.porSiSolo() && haz_.porSiSolo() && a.ganancia != haz_.ganancia && !hazDrive_.aside) hazLuz_ = a.ganancia;
  if (a.automaticBfi() && (n != hazN_ || !haz_.automaticBfi())) hazCuenta_ = 0;
  haz_ = a;
  hazN_ = n;
  hazHzPanel_ = hzPanel;
  if (hazEncendido() && !antes) hazCuenta_ = 0, hazBeam_ = haz::Beam{};   /* it starts from the top */
  if (hazEncendido() && haz_.porSiSolo())
    std::printf("[shaderbeam] CRT beam by itself: it goes with the frames that come out, on the panel at %.0f Hz · gain %.2f · scan %d\n", hzPanel,
                (double)haz_.ganancia, haz_.barrido);
  else if (hazEncendido() && haz_.automaticBfi())
    std::printf("[shaderbeam] Automatic BFI · %s · %.3f Hz BFI on a %.3f Hz panel\n",
                n > 1.0f ? "activo" : "en espera", n > 1.0f ? haz::hzReales(hzPanel, n) : 0.0, hzPanel);
  else if (hazEncendido())
    std::printf("[shaderbeam] %s: CRT a %.1f Hz sobre el panel a %.0f Hz = %.3f refrescos por cuadro%s · ganancia %.2f · "
                "gamma %.2f · barrido %d\n",
                haz_.modo == haz::BfiSimple ? "BFI simple" : "haz del CRT", haz::hzReales(hzPanel, hazN_), hzPanel, (double)hazN_,
                std::fabs(hazN_ - std::floor(hazN_ + 0.5f)) > 1e-4f && std::fabs(hazN_ - std::floor(hazN_ + 0.5f)) < 0.002f
                    ? " (con el desliz contra la retencion del LCD)" : "",
                (double)haz_.ganancia, (double)haz_.gamma, haz_.barrido);
  else if (antes)
    std::printf("[shaderbeam] apagado\n");
  std::fflush(stdout);
  return true;
}

/* (v1.70) */
void VkWeave::hazPulso(const haz::Drive &d, int lost) {
  if (!haz_.porSiSolo()) return;
  hazDrive_ = d;
  if (!d.ready) return;
  hazN_ = (float)d.n;
  hazBeam_.setGroup(d.group);
  if (lost > 0) hazBeam_.skip(d.n, lost);
  hazBeam_.follow(d.counted, d.frame);
  hazBeam_.onSide(d.side, d.takeOn);
  hazBeam_.plan(d.n, d.off);
  hazN_ = (float)hazBeam_.refreshes();   /* (v1.71) the stretch it paints is what it advances, nudge and all */
}

void VkWeave::hazAlUbo(uint8_t *dst) const {
  float *t12 = (float *)(dst + kOffTun12), *t13 = (float *)(dst + kOffTun13), *t15 = (float *)(dst + kOffTun15);
  t12[0] = t12[1] = t12[2] = t12[3] = 0.0f;
  t13[0] = t13[1] = t13[2] = t13[3] = 0.0f;
  t15[0] = t15[1] = t15[2] = t15[3] = 0.0f;
  if (!hazPuesto()) {
    /* (v1.70) by itself and waiting, or aside: without the beam, and with the brightness on its way (hazLuz_): nothing jumps. At 1 there is
       nothing to do and nothing is spent */
    if (hazEncendido() && haz_.porSiSolo() && hazLuz_ < 1.0f) t12[0] = (float)haz::Crt, t12[1] = 1.0f, t12[3] = hazLuz_, t13[0] = -haz::kExactGamma;
    return;
  }
  const uint64_t k = hazFijo_ >= 0 ? (uint64_t)hazFijo_ : hazCuenta_;
  const float n = hazFijo_ >= 0 ? hazRefrescos() : hazN_;   /* (v1.71) the measurement goes with the nominal one, without nudges */
  haz::Fase f = haz::fase(k, n);
  if (haz_.porSiSolo() && hazFijo_ < 0) f.raster = (float)hazBeam_.phase, f.ciclo = (double)hazBeam_.cycle, f.cicloNuevo = hazBeam_.fresh;   /* (v1.70) */
  const float modulation = hazFijo_ < 0 && haz_.modo == haz::Crt && n > 1.0f ? beamModulation_ : 1.0f;
  const bool flat = (haz_.followsOutput() && n == 1.0f) || modulation <= 0.0f;
  t12[0] = flat ? kBeamOutputGain : (float)haz_.modo;
  t12[1] = n;
  t12[2] = f.raster;
  t12[3] = haz_.porSiSolo() && hazFijo_ < 0 ? hazLuz_ : haz_.ganancia;
  /* (v1.70) negative: a plain power, the light adds up exactly. (3.1.2) For every gamma: ShaderBeam's sRGB pair crushed the shadows (haz.h) */
  t13[0] = haz_.porSiSolo() ? -haz::kExactGamma : haz::gammaDelShader(haz_.gamma);
  t13[1] = (float)haz_.barrido;
  // At one refresh per scan the gamma-adjusted gain is a uniform. BFI
  // still uses this slot for the first (lit) refresh in each group.
  t13[2] = flat ? haz::factorPlano(haz_, n) : haz_.modo == haz::Crt ? modulation - 1.0f : f.cicloNuevo ? 1.0f : 0.0f;
  if (haz_.automaticBfi() && hazFijo_ < 0) {
    const float light = haz::automaticBfiLight(k, n, bfiDepth_);
    // Partial intensity goes through the existing output-gain shader.
    // Keep the normal BFI early-out for genuinely black refreshes.
    if (light > 0.0f) t12[0] = kBeamOutputGain;
    t13[2] = light == 1.0f ? 1.0f : haz::aPanel(light, haz_.gamma);
  }
  /* the debug view: 1 + where the test bars are at (one step per CRT refresh) */
  t13[3] = haz_.depura ? 1.0f + haz::corrimientoBarras(f.ciclo) : 0.0f;
  /* (v1.25) and where it goes: the line, the band of the bars and from where they are painted (the panel's hole) */
  t15[0] = hazZona_.raya, t15[1] = hazZona_.bandaY0(), t15[2] = hazZona_.bandaY1(), t15[3] = hazZona_.x;
}

void VkWeave::pasoFino(VkCommandBuffer cb, VkDescriptorSet set) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout = b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = fino_.img;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  /* what the previous frame's weave read is no longer needed: now it is written over */
  b.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
  b.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0,
                       nullptr, 0, nullptr, 1, &b);
  VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  att.imageView = fino_.view;
  att.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
  att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  const VkExtent2D ext{(uint32_t)finoW_, (uint32_t)finoH_};
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, ext};
  ri.layerCount = 1;
  ri.colorAttachmentCount = 1;
  ri.pColorAttachments = &att;
  VkViewport vp{0.0f, 0.0f, (float)finoW_, (float)finoH_, 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, ext};
  vkCmdSetViewport(cb, 0, 1, &vp);
  vkCmdSetScissor(cb, 0, 1, &sc);
  vkCmdBeginRendering(cb, &ri);
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, refinePipe_ ? refinePipe_ : generalPipeline());
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, weaveLay_, 0, 1, &set, 0, nullptr);
  vkCmdDraw(cb, 3, 1, 0, 0);
  vkCmdEndRendering(cb);
  /* and what was just written is read by the weave in the next pass */
  b.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                       nullptr, 0, nullptr, 1, &b);
}

/* Off-screen frame. Draws the weave and the interface in an image of the panel's size and copies it to the CPU. It presents
   nothing: it serves for --dump and to compare Vulkan's drawing with OpenGL's frame by frame. */
bool VkWeave::grab(std::vector<uint8_t> &out, std::string *err, bool copiaPura) {
  if (!dev_ || pw_ <= 0 || ph_ <= 0) {
    if (err) *err = "el trazador no está listo";
    return false;
  }
  waitIdle();
  if (!atlas_.valid()) {
    static const uint8_t blanco[1] = {255};
    uploadR8(blanco, 1, 1, atlas_, nullptr);
  }
  finoEnUso_ = !copiaPura && cantosFinos_ && convOn_ && depthUsable_ && asegurarFino(pw_, ph_);
  if (scene_[0] == 13.0f) ensureSaver(pw_, ph_);
  fillUbo(uboData_);
  const bool withEffects = efectosEnPantalla_ && !keep_.empty() && keep_.back().gen == efectosGen_ && efectos_.vistaSalida();
  const bool liveDesktop = seeReady() && scene_[0] == 0.0f && videoPicture_ && videoPicture_ == videoUploaded_.lock() &&
                           steadyNow() - videoPicture_->at <= 0.25;
  if (seeReady()) {
    memcpy(uboData_ + kOffDrag, seeRects_.data(), sizeof seeRects_);
    memcpy(uboData_ + kOffSlit, seeFrame_->slit.data(), 16);
    ((float *)(uboData_+kOffGazeTilt))[2] = scene_[0]==0 && glassPicture_ && seeFrame_->tintCount &&
        glassPicture_==glassUploaded_.lock() ? 1.0f : 0.0f;
    float *params = (float *)(uboData_ + kOffSeeThrough);
    params[0] = seeThroughAmount(), params[1] = withEffects && effectsSplit_ ? 1.0f : 0.0f, params[2] = liveDesktop ? 1.0f : 0.0f;
    params[3] = (float)seeFrame_->h;
  }
  if (copiaPura) {
    /* the shader's copy pass outputs the source as it is, without the lens's field or weave: that way one sees whether a
       flat frame comes from the incoming image or from the weave's computations */
    ((float *)(uboData_ + kOffTun4))[3] = 1.0f;
    ((float *)(uboData_ + kOffTun12))[0] = 0.0f;   /* (v1.18) and without ShaderBeam's beam */
  }
  cornersDirty_ = false;

  VkExtent2D ext{(uint32_t)pw_, (uint32_t)ph_};
  VkImg tgt{};
  if (!dev_->createImage(pw_, ph_, fmt_,
                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         tgt, err))
    return false;

  const VkDeviceSize pxBytes = (VkDeviceSize)pw_ * (VkDeviceSize)ph_ * 4u;
  VkBuffer stage = VK_NULL_HANDLE, ubo = VK_NULL_HANDLE, vbo = VK_NULL_HANDLE;
  VkDeviceMemory stageMem = VK_NULL_HANDLE, uboMem = VK_NULL_HANDLE, vboMem = VK_NULL_HANDLE;
  bool ok = crearBufferDeLectura(dev_, pxBytes, stage, stageMem, err);
  ok = ok && dev_->uploadBytes(uboData_, kUboBytes, ubo, uboMem, err);
  HudVertex vacio{};
  const void *hv = hud_.empty() ? (const void *)&vacio : (const void *)hud_.data();
  VkDeviceSize hbytes = hud_.empty() ? sizeof(HudVertex) : (VkDeviceSize)hud_.size() * sizeof(HudVertex);
  ok = ok && dev_->uploadBytes(hv, hbytes, vbo, vboMem, err);

  VkImageView srcView = keep_.empty() ? black_.view : keep_.back().img.view;
  /* (v1.18) with the effects already run on this source, the capture comes out like the screen: with them */
  if (withEffects) srcView = efectos_.vistaSalida();
  VkDescriptorSet wset = ok ? newSet(srcSetLay_) : VK_NULL_HANDLE;
  VkDescriptorSet hset = ok ? newSet(hudSetLay_) : VK_NULL_HANDLE;
  if (ok && (!wset || !hset)) {
    if (err) *err = "el charco de descriptores no da para un cuadro fuera de pantalla";
    ok = false;
  }
  /* this loose frame's refining pass, with its own bindings and parameters */
  VkDescriptorSet wsetPre = VK_NULL_HANDLE;
  VkBuffer uboPre = VK_NULL_HANDLE;
  VkDeviceMemory uboPreMem = VK_NULL_HANDLE;
  if (ok && finoEnUso_) {
    uint8_t pre[kUboBytes];
    uboDelAfinado(pre);
    wsetPre = newSet(srcSetLay_);
    if (!wsetPre || !dev_->uploadBytes(pre, kUboBytes, uboPre, uboPreMem, err)) {
      if (err && err->empty()) *err = "el charco de descriptores no da para el pase de afinado";
      ok = false;
    } else {
      writeWeaveSet(wsetPre, uboPre, {srcView, VK_NULL_HANDLE, VK_NULL_HANDLE, false, VK_NULL_HANDLE, false,
                                      VK_NULL_HANDLE, seeReady() ? seeMap_.view : VK_NULL_HANDLE});
    }
    finoFirma_.clear();   /* what is left in the image belongs to this loose frame: the next real one repaints it */
  }
  if (ok) {
    writeWeaveSet(wset, ubo, {srcView, finoEnUso_ ? fino_.view : VK_NULL_HANDLE, VK_NULL_HANDLE, false, srcView, false,
                               seeReady() ? seeView_ : VK_NULL_HANDLE, seeReady() ? seeMap_.view : VK_NULL_HANDLE,
                               seeReady() && withEffects && effectsSplit_ ? seeSplit_.average() : VK_NULL_HANDLE, false,
                               liveDesktop ? seeVideo_.view : VK_NULL_HANDLE,
                               seeReady() && scene_[0] == 0.0f && glassPicture_ && glassPicture_ == glassUploaded_.lock()
                                   ? seeGlass_.view : VK_NULL_HANDLE});
    writeHudSet(hset, atlas_.view);
  }

  VkCommandBuffer cb = ok ? dev_->beginOneTime(err) : VK_NULL_HANDLE;
  if (!cb) ok = false;
  if (ok) {
    /* (v1.26) the map not copied yet (each frame's command list does it): the dump wants it now */
    if (mapaPorCopiar_ && depth_.valid() && mapStage_) grabarMapa(cb), mapaPorCopiar_ = false;
  if (wallToCopy_ && wall_.valid() && wallStage_) recordWall(cb), wallToCopy_ = false;   /* (2.0) */
  if (saverDepthToCopy_ && saverDepth_.valid() && saverDepthStage_) recordSaverDepth(cb), saverDepthToCopy_ = false;   /* (2.6.17) */
    barrier(cb, tgt.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    if (finoEnUso_) pasoFino(cb, wsetPre);
    if (!copiaPura && saverOn()) drawSaver(cb, 16, srcView);

    VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    att.imageView = tgt.view;
    att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, ext};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &att;

    VkViewport vpc{0.0f, 0.0f, (float)ext.width, (float)ext.height, 0.0f, 1.0f};
    VkRect2D scis{{0, 0}, ext};
    vkCmdSetViewport(cb, 0, 1, &vpc);
    vkCmdSetScissor(cb, 0, 1, &scis);

    vkCmdBeginRendering(cb, &ri);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, copiaPura || (drawsDesktop_ && seeReady() && seeFrame_->slit[2] > seeFrame_->slit[0])
                        ? generalPipeline() : stereoPipeline());
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, weaveLay_, 0, 1, &wset, 0, nullptr);
    vkCmdDraw(cb, 3, 1, 0, 0);
    vkCmdEndRendering(cb);

    /* (v1.18) the effects view comes out in the capture too, as on the screen */
    if (!copiaPura && vista_[2] > 0.0f && vista_[3] > 0.0f && !fuenteGenerada_ && !keep_.empty() && keep_.back().img.valid())
      pintarVista(cb, tgt.img, tgt.view, ext, keep_.back().img,
                  keep_.back().gen == efectosGen_ && efectos_.vistaSalida() ? efectos_.imagenSalida() : VK_NULL_HANDLE);

    if (!hud_.empty() && atlas_.valid()) {
      VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
      mb.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
      mb.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                           VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_DEPENDENCY_BY_REGION_BIT, 1, &mb, 0,
                           nullptr, 0, nullptr);
      att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      vkCmdBeginRendering(cb, &ri);
      vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, hudPipe_);
      vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, hudLay_, 0, 1, &hset, 0, nullptr);
      const HudPush pc = hudPush(ext);
      vkCmdPushConstants(cb, hudLay_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof pc, &pc);
      VkDeviceSize off = 0;
      vkCmdBindVertexBuffers(cb, 0, 1, &vbo, &off);
      vkCmdDraw(cb, (uint32_t)hud_.size(), 1, 0, 0);
      vkCmdEndRendering(cb);
    }
    drawCursor(cb, ri, att, wset, ext);   /* (v1.58) */

    barrier(cb, tgt.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    cp.imageExtent = {ext.width, ext.height, 1};
    vkCmdCopyImageToBuffer(cb, tgt.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stage, 1, &cp);
    if (!dev_->endOneTime(cb, err)) ok = false;
  }

  if (ok) {
    void *p = nullptr;
    if (vkMapMemory(dev_->device(), stageMem, 0, pxBytes, 0, &p) != VK_SUCCESS) {
      if (err) *err = "no se pudo leer el cuadro";
      ok = false;
    } else {
      out.assign((size_t)pxBytes, 0);
      const uint8_t *src = (const uint8_t *)p;
      /* the panel's swapchain is B8G8R8A8: we convert it to RGBA for the PNG */
      const bool bgra = (fmt_ == VK_FORMAT_B8G8R8A8_UNORM || fmt_ == VK_FORMAT_B8G8R8A8_SRGB);
      for (size_t i = 0; i < (size_t)pxBytes; i += 4) {
        if (bgra) {
          out[i] = src[i + 2];
          out[i + 1] = src[i + 1];
          out[i + 2] = src[i];
        } else {
          out[i] = src[i];
          out[i + 1] = src[i + 1];
          out[i + 2] = src[i + 2];
        }
        out[i + 3] = 255;
      }
      vkUnmapMemory(dev_->device(), stageMem);
    }
  }

  /* release what was borrowed */
  if (dev_) {
    VkDescriptorSet par[2] = {wset, hset};
    if (wset && hset) vkFreeDescriptorSets(dev_->device(), pool_, 2, par);
    if (wsetPre) vkFreeDescriptorSets(dev_->device(), pool_, 1, &wsetPre);
    if (uboPre) vkDestroyBuffer(dev_->device(), uboPre, nullptr);
    if (uboPreMem) vkFreeMemory(dev_->device(), uboPreMem, nullptr);
    if (stage) vkDestroyBuffer(dev_->device(), stage, nullptr);
    if (stageMem) vkFreeMemory(dev_->device(), stageMem, nullptr);
    if (ubo) vkDestroyBuffer(dev_->device(), ubo, nullptr);
    if (uboMem) vkFreeMemory(dev_->device(), uboMem, nullptr);
    if (vbo) vkDestroyBuffer(dev_->device(), vbo, nullptr);
    if (vboMem) vkFreeMemory(dev_->device(), vboMem, nullptr);
    dev_->destroyImg(tgt);
  }
  return ok;
}

/* ---------------- converter of normal video to 3D ---------------- The depth model works with a small copy of the image.
   Reducing it here, on the GPU itself, costs almost nothing and avoids bringing down the whole frame's 33 MB: it brings
   down one MB. */

bool VkWeave::prepareConverter(int sz, std::string *err) {
  if (!dev_) {
    if (err) *err = "el trazador no está listo";
    return false;
  }
  if (sz < 16) sz = 16;
  if (small_.valid() && smallW_ == sz) return true;
  waitIdle();
  chicoEstado_ = 0;   /* (v1.26) */
  std::string e2;
  if (!dev_->createImage(sz, sz, fmt_,
                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, small_, &e2)) {
    if (err) *err = "imagen pequena del conversor: " + e2;
    return false;
  }
  const VkDeviceSize pxBytes = (VkDeviceSize)sz * (VkDeviceSize)sz * 4u;
  if (!crearBufferDeLectura(dev_, pxBytes, smallStage_, smallStageMem_, &e2)) {
    if (err) *err = "buffer de paso del conversor: " + e2;
    return false;
  }
  /* this fixed pass's parameters are always the same: window of the copy's size and weave off (in that mode the program
     passes the whole image, without halves) */
  uint8_t ub[kUboBytes];
  memset(ub, 0, sizeof ub);
  float *res = (float *)(ub + kOffRes);
  res[0] = (float)sz, res[1] = (float)sz;
  ((float *)(ub + kOffTun4))[3] = 1.0f;   /* pure copy from the beginning */
  (void)0;   /* the fine parameters are set in readSmall, frame by frame */
  if (!dev_->uploadBytes(ub, sizeof ub, smallUbo_, smallUboMem_, &e2)) {
    if (err) *err = "buffer uniforme del conversor: " + e2;
    return false;
  }
  smallSet_ = newSet(srcSetLay_);
  if (!smallSet_) {
    if (err) *err = "no hay sitio en el charco de descriptores para el conversor";
    return false;
  }
  writeWeaveSet(smallSet_, smallUbo_, {black_.view});   /* leave them written from the beginning */
  smallW_ = sz, smallH_ = sz;
  return true;
}

int VkWeave::fuenteAncho() const {
  const VkImg *f = next_.valid() ? &next_ : (!keep_.empty() ? &keep_.back().img : nullptr);
  return f && f->valid() ? f->w : 0;
}
int VkWeave::fuenteAlto() const {
  const VkImg *f = next_.valid() ? &next_ : (!keep_.empty() ? &keep_.back().img : nullptr);
  return f && f->valid() ? f->h : 0;
}

/* (v1.18) each crop is copied from the source (which is in GENERAL) to its place in an RGBA8 image of our own, without a
   filter and at its size (the copy converts the format: from BGRA or 10 bits RGBA8 comes out), and from there it comes down
   to the CPU.
   (v1.24) In three steps and without waiting for the card: pedirRecortes notes which ones; frame() records the copy in that
   frame's command list (grabarRecortes); tomarRecortes reads them when that list has finished (the frame slots are few and
   before using one again its fence is waited for: once as many frames as slots plus one have gone by, it is done) */
bool VkWeave::pedirRecortes(const int *x0, const int *y0, int n, int lado, std::string *err) {
  if (!dev_ || n <= 0 || lado <= 0 || recEstado_ != 0) return false;
  const int aw = lado * n, ah = lado;
  if (!recorte_.valid() || recorte_.w != aw || recorte_.h != ah) {
    waitIdle();   /* only the first time (or if the size changes): the image and the buffer are created */
    if (recorte_.valid()) dev_->destroyImg(recorte_);
    if (recorteStage_) vkDestroyBuffer(dev_->device(), recorteStage_, nullptr);
    if (recorteStageMem_) vkFreeMemory(dev_->device(), recorteStageMem_, nullptr);
    recorteStage_ = VK_NULL_HANDLE, recorteStageMem_ = VK_NULL_HANDLE;
    if (!dev_->createImage(aw, ah, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT, recorte_, err)) return false;
    if (!crearBufferDeLectura(dev_, (VkDeviceSize)aw * (VkDeviceSize)ah * 4u, recorteStage_, recorteStageMem_, err)) return false;
  }
  recX_.assign(x0, x0 + n), recY_.assign(y0, y0 + n);
  recN_ = n, recLado_ = lado, recEstado_ = 1;
  return true;
}

void VkWeave::grabarRecortes(VkCommandBuffer cb, const VkImg &fuente) {
  const int lado = recLado_, aw = lado * recN_;
  if (fuente.w < lado || fuente.h < lado) return;
  barrier(cb, recorte_.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
  for (int k = 0; k < recN_; k++) {
    const int x = std::max(0, std::min(fuente.w - lado, recX_[(size_t)k])), y = std::max(0, std::min(fuente.h - lado, recY_[(size_t)k]));
    VkImageBlit bl{};
    bl.srcSubresource = bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    bl.srcOffsets[0] = {x, y, 0}, bl.srcOffsets[1] = {x + lado, y + lado, 1};
    bl.dstOffsets[0] = {k * lado, 0, 0}, bl.dstOffsets[1] = {(k + 1) * lado, lado, 1};
    vkCmdBlitImage(cb, fuente.img, VK_IMAGE_LAYOUT_GENERAL, recorte_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_NEAREST);
  }
  barrier(cb, recorte_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_TRANSFER_READ_BIT);
  VkBufferImageCopy cp{};
  cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  cp.imageExtent = {(uint32_t)aw, (uint32_t)lado, 1};
  vkCmdCopyImageToBuffer(cb, recorte_.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, recorteStage_, 1, &cp);
  recEstado_ = 2, recCuadro_ = cuadro_;
}

bool VkWeave::tomarRecortes(std::vector<uint8_t> &rgba) {
  if (recEstado_ != 2 || cuadro_ < recCuadro_ + (uint64_t)slots_.size() + 1) return false;
  const int lado = recLado_, n = recN_, aw = lado * n;
  const VkDeviceSize bytes = (VkDeviceSize)aw * (VkDeviceSize)lado * 4u;
  recEstado_ = 0;
  void *p = nullptr;
  if (vkMapMemory(dev_->device(), recorteStageMem_, 0, bytes, 0, &p) != VK_SUCCESS) return false;
  /* from the row of crops to one after another */
  rgba.resize((size_t)bytes);
  const uint8_t *src = (const uint8_t *)p;
  const size_t fila = (size_t)lado * 4;
  for (int k = 0; k < n; k++)
    for (int y = 0; y < lado; y++)
      memcpy(&rgba[((size_t)k * (size_t)lado + (size_t)y) * fila], src + ((size_t)y * (size_t)aw + (size_t)k * (size_t)lado) * 4, fila);
  vkUnmapMemory(dev_->device(), recorteStageMem_);
  return true;
}

/* (v1.26) THE SMALL COPY AND THE MAP, WITHOUT STOPPING THE DRAWING. Rodolfo: «el framegen da stutters si esta junto al
   upscaling en videos» (and before, «noto pequeños stutters en el video»). The log of 29 Nov, in stretches of 5 s at 165 Hz
   (a refresh every 6.06 ms): without frame generation, the viewer's loop did not go past one refresh in 91 to 100 % of the
   stretches («leer» 1.6 to 2.4 ms); with it, only in 0 to 40 % («leer» 2.8 to 4.0 ms, «subir» 3), with upscaling or without
   it, and worse at 6K. The two things that get longer are these two, six times per second each: reading the small copy for
   the network and uploading the map it returns. Both waited for the whole card (`vkDeviceWaitIdle`) and then sent their
   command list and waited for it, in the drawing thread; with the card also generating frames and upscaling, the wait
   grows. Now they go like the upscaling's crops (v1.24): the small copy is painted and copied INSIDE the next frame's
   command list and picked up a few frames later (`pedirChico`, `tomarChico`), and the map is left in its buffer and that
   same list copies it before anything reads it. The network gets the frame some 4 refreshes later (24 ms at 165 Hz). The
   usual reading (`readSmall`) is left for whoever asks for it on its own (the kind of video), and cancels the requested one
   if there was one */
bool VkWeave::prepararChico(VkImageView srcView, bool entera, float anchoEntero, std::string *err, const float *part) {
  /* the same parameters as the large pass, but with the copy's window, the weave off and the converter off: that way the
     copy comes out clean and with the same orientation as the source */
  {
    uint8_t ub[kUboBytes];
    memcpy(ub, uboData_, sizeof ub);
    float *res = (float *)(ub + kOffRes);
    res[0] = (float)smallW_, res[1] = (float)smallH_;
    float *t2 = (float *)(ub + kOffTun2);
    t2[2] = 0.0f;
    float *t4 = (float *)(ub + kOffTun4);
    t4[0] = 0.0f;
    t4[3] = 1.0f;   /* pure copy: without the lens's field or weave */
    if (part) t4[3] = 4.0f, memcpy(ub + kOffTun7, part, 4 * sizeof(float));   /* (2.0) */
    /* (v1.70) nor the beam: until here the network and the detectors saw what ShaderBeam lit on that refresh, a strip over black */
    memset(ub + kOffTun12, 0, 16), memset(ub + kOffTun13, 0, 16);
    if (entera) ((float *)(ub + kOffTun10))[0] = 0.0f;   /* the whole frame, even if the converter uses half the source */
    if (anchoEntero > 0.0f) {
      /* (v1.18) without deforming: the shader takes its place from gl_FragCoord / res, so it is enough to tell it another
         width */
      res[0] = anchoEntero;
      ((float *)(ub + kOffTun11))[3] = 0.0f;
      memset(ub + kOffTun14, 0, 16);
    }
    void *q = nullptr;
    if (vkMapMemory(dev_->device(), smallUboMem_, 0, kUboBytes, 0, &q) != VK_SUCCESS) {
      if (err) *err = "no se pudo actualizar los parametros de la copia pequena";
      return false;
    }
    memcpy(q, ub, kUboBytes);
    vkUnmapMemory(dev_->device(), smallUboMem_);
  }
  /* we write the complete set of bindings, not only the image: the corrections and the depth map change over time and an
     unwritten binding lets garbage be read in the parameters */
  writeWeaveSet(smallSet_, smallUbo_, {srcView});
  return true;
}
void VkWeave::grabarPaseChico(VkCommandBuffer cb) {
  barrier(cb, small_.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
  VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  att.imageView = small_.view;
  att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {(uint32_t)smallW_, (uint32_t)smallH_}};
  ri.layerCount = 1;
  ri.colorAttachmentCount = 1;
  ri.pColorAttachments = &att;
  VkViewport vpc{0.0f, 0.0f, (float)smallW_, (float)smallH_, 0.0f, 1.0f};
  VkRect2D scis{{0, 0}, {(uint32_t)smallW_, (uint32_t)smallH_}};
  vkCmdSetViewport(cb, 0, 1, &vpc);
  vkCmdSetScissor(cb, 0, 1, &scis);
  vkCmdBeginRendering(cb, &ri);
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, generalPipeline());
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, weaveLay_, 0, 1, &smallSet_, 0, nullptr);
  vkCmdDraw(cb, 3, 1, 0, 0);
  vkCmdEndRendering(cb);
  barrier(cb, small_.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
  VkBufferImageCopy cp{};
  cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  cp.imageExtent = {(uint32_t)smallW_, (uint32_t)smallH_, 1};
  vkCmdCopyImageToBuffer(cb, small_.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, smallStage_, 1, &cp);
}
bool VkWeave::leerChico(std::vector<uint8_t> &rgba, std::string *err) {
  const VkDeviceSize pxBytes = (VkDeviceSize)smallW_ * (VkDeviceSize)smallH_ * 4u;
  void *p = nullptr;
  if (vkMapMemory(dev_->device(), smallStageMem_, 0, pxBytes, 0, &p) != VK_SUCCESS) {
    if (err) *err = "no se pudo leer la copia pequena";
    return false;
  }
  rgba.resize((size_t)pxBytes);
  const uint8_t *src = (const uint8_t *)p;
  const bool bgra = (fmt_ == VK_FORMAT_B8G8R8A8_UNORM || fmt_ == VK_FORMAT_B8G8R8A8_SRGB);
  for (size_t i = 0; i < (size_t)pxBytes; i += 4) {
    if (bgra) {
      rgba[i] = src[i + 2];
      rgba[i + 1] = src[i + 1];
      rgba[i + 2] = src[i];
    } else {
      rgba[i] = src[i];
      rgba[i + 1] = src[i + 1];
      rgba[i + 2] = src[i + 2];
    }
    rgba[i + 3] = 255;
  }
  vkUnmapMemory(dev_->device(), smallStageMem_);
  return true;
}
bool VkWeave::pedirChico(std::string *err, const float *part, bool whole, game_depth::GuideCapture guide) {
  if (!dev_ || !small_.valid() || !smallSet_) {
    if (err) *err = "el conversor no está preparado";
    return false;
  }
  if (chicoEstado_ == 0) {
    chicoEstado_ = 1;
    smallGuide_ = guide;
    smallWhole_ = whole;
    for (int i = 0; i < 4; i++) smallPart_[i] = part ? part[i] : 0.0f;
  }
  return true;
}
bool VkWeave::tomarChico(std::vector<uint8_t> &rgba, game_depth::GuideCapture *guide) {
  /* recorded in frame chicoCuadro_: its command list has finished when its slot has been used again (frame() waits for its
     fence) */
  if (chicoEstado_ != 2) return false;
  bool lista = cuadro_ >= chicoCuadro_ + slots_.size() + 1;
  /* (v1.30) or before, as soon as the card finished that list: while its slot has not been used again, its fence is that
     frame's, and it is looked at without waiting. Waiting for the slot's whole turn was 4 or 5 refreshes (24 to 30 ms at
     165 Hz, 67 to 83 at 60) between requesting the copy and having it: MEASURED in the separate compositor at 60 Hz, with
     24 maps per second requested 7.6 came out. The copy is the image the map is made with: what it takes to arrive is how
     far the map is behind what is seen */
  if (!lista && cuadro_ > chicoCuadro_ && cuadro_ < chicoCuadro_ + slots_.size() && chicoHueco_ < slots_.size() &&
      slots_[chicoHueco_].fence && vkGetFenceStatus(dev_->device(), slots_[chicoHueco_].fence) == VK_SUCCESS)
    lista = true;
  if (!lista) return false;
  chicoEstado_ = 0;
  std::string e;
  if (!leerChico(rgba, &e)) return false;
  if (guide) *guide = smallGuide_;
  return true;
}
void VkWeave::grabarMapa(VkCommandBuffer cb) {
  barrier(cb, depth_.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
          VK_ACCESS_TRANSFER_WRITE_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  reg.imageExtent = {(uint32_t)depthW_, (uint32_t)depthH_, 1};
  vkCmdCopyBufferToImage(cb, mapStage_, depth_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
  barrier(cb, depth_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_SHADER_READ_BIT);
}

bool VkWeave::readSmall(std::vector<uint8_t> &rgba, std::string *err, bool entera, float anchoEntero) {
  if (!dev_ || !small_.valid() || !smallSet_) {
    if (err) *err = "el conversor no está preparado";
    return false;
  }
  chicoEstado_ = 0;   /* (v1.26) the one requested without waiting, if there was one, is cancelled: this one uses its same image and its same buffer */
  /* we read on the CPU: first we make sure the card is not using any of this */
  waitIdle();
  /* the picture the network is due is the same one that is going to be drawn: it may be a frame that has not yet gone
     through frame() (next_) or the last one that did (keep_) */
  const VkImg *fuente = next_.valid() ? &next_ : (!keep_.empty() ? &keep_.back().img : &black_);
  if (!prepararChico(fuente->view, entera, anchoEntero, err)) return false;
  VkCommandBuffer cb = dev_->beginOneTime(err);
  if (!cb) return false;
  grabarPaseChico(cb);
  if (!dev_->endOneTime(cb, err)) return false;
  return leerChico(rgba, err);
}

bool VkWeave::setDepthMap(const uint8_t *g, int w, int h, std::string *err) {
  if (!dev_ || !g || w <= 0 || h <= 0) {
    if (err) *err = "mapa de profundidad vacio";
    return false;
  }
  const VkDeviceSize n = (VkDeviceSize)w * (VkDeviceSize)h;
  const VkDeviceSize nrg = n * 2;

  /* Before uploading anything, each eye gets its own map: the parallax shift leaves behind an object's edge a hole without
     colour (in Samsung's program it is covered by warp.least_hole, warp.hole_edge and inpaint.push/pull). Here the MAP is
     filled in the destination place and with the guard that the nearest surface wins, which is what removes the smeared
     edge. See src/hoyos.cpp and tools/prueba_hoyos.cpp, which measures it without looking at the panel. ODYSSEYVK_HOYOS=0
     turns it off: the two channels then carry the raw map, which is exactly what v0.35 did. */
  static const bool conHoyos = hoyosActivo();
  mapRG_.resize((size_t)nrg);
  int huecos = 0;
  const auto tHoyos0 = std::chrono::steady_clock::now();
  if (conHoyos && !cantosFinos_) {
    /* convGain_ is in screen units; multiplied by the map's width it becomes points of the map itself, which is the measure
       we spread in */
    rellenarVistas(g, w, convGain_ * (float)w, convRef_, mapRG_.data(), &huecos);
  } else {
    for (VkDeviceSize i = 0; i < n; i++) { mapRG_[2 * i] = g[i]; mapRG_[2 * i + 1] = g[i]; }
  }
  msHoyos_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tHoyos0).count();
  if (entornoOdyssey("ODYSSEYVK_MEDIR") && (++mapasContados_ % 30 == 1))
    std::fprintf(stderr, "[medir] huecos rellenados %d de %lld puntos (%.2f%%) en %.1f ms\n", huecos,
                 (long long)(2 * n), 100.0 * (double)huecos / (double)(2 * n), msHoyos_);
  return subirMapaRG(mapRG_.data(), w, h, err);
}

/* The map already spread in its two channels (one per eye, with the holes filled). Since v0.69 the viewer brings it done
   from the network's thread: filling the holes here, in the drawing thread, took from 0.5 to 17 ms depending on whether it
   fought the network for the CPU, and each time it went past 8 a refresh was lost. */
bool VkWeave::setDepthMapRG(const uint8_t *rg, int w, int h, std::string *err) {
  if (!dev_ || !rg || w <= 0 || h <= 0) {
    if (err) *err = "mapa de profundidad vacio";
    return false;
  }
  return subirMapaRG(rg, w, h, err);
}

bool VkWeave::setDepthMapGuia(const uint8_t *rgba, int w, int h, std::string *err) {
  if (!dev_ || !rgba || w <= 0 || h <= 0) {
    if (err) *err = "mapa de profundidad vacio";
    return false;
  }
  return subirMapaRG(rgba, w, h, err, 4);
}

/* (2.0) like the depth map: the image and its buffer stay, and only bytes are moved; the copy goes in the next frame's list */
/* ---- (2.0) the screen saver: what each eye sees of it, before the weave ---- */
bool VkWeave::setSaver(const std::vector<uint32_t> &spirv, std::string *err, const meshes::File *solids) {
  if (!dev_) return false;
  waitIdle();
  if (!saverInit_) {
    if (!saverPass_.init(*dev_, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, 18, err)) return false;
    saverInit_ = true;
  }
  solids_.clear(), cards_.clear();
  return saverPass_.setShader(spirv.data(), spirv.size(), err, solids);
}
bool VkWeave::ensureSaver(int w, int h) {
  if (saverC_.valid() && saverC_.w == 2 * w && saverC_.h == h) return saverPass_.ensureDepth(2 * w, h, nullptr);
  waitIdle();
  destroyDescriptorImage(saverC_);
  destroyDescriptorImage(saverD_);
  saverC_ = saverD_ = VkImg{};
  std::string e;
  const VkImageUsageFlags use = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  bool ok = dev_->createImage(2 * w, h, VK_FORMAT_R8G8B8A8_UNORM, use, saverC_, &e) && dev_->createImage(2 * w, h, VK_FORMAT_R8G8B8A8_UNORM, use, saverD_, &e);
  if (ok) {
    VkCommandBuffer cb = dev_->beginOneTime(&e);
    ok = cb != VK_NULL_HANDLE;
    if (ok) {
      for (const VkImg *i : {&saverC_, &saverD_}) barrier(cb, i->img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_SHADER_READ_BIT);
      ok = dev_->endOneTime(cb, &e);
    }
  }
  if (!ok) {
    destroyDescriptorImage(saverC_);
    destroyDescriptorImage(saverD_);
    saverC_ = saverD_ = VkImg{};
    std::fprintf(stderr, "[screensaver] no image to draw it: %s\n", e.c_str());
  }
  return ok && saverPass_.ensureDepth(2 * w, h, nullptr);
}
void VkWeave::drawSaver(VkCommandBuffer cb, int use, VkImageView src) {
  const float *t4 = (const float *)(uboData_ + kOffTun4), *t5 = (const float *)(uboData_ + kOffTun5), *t7 = (const float *)(uboData_ + kOffTun7),
              *t8 = (const float *)(uboData_ + kOffTun8), *t9 = (const float *)(uboData_ + kOffTun9);
  SceneBlock b = saver_;
  const float w = (float)(saverC_.w / 2), h = (float)saverC_.h;
  b.res[0] = w, b.res[1] = h, b.res[2] = h / w;
  b.how[1] = scene_[1];
  b.shift[0] = t4[1], b.shift[1] = t4[2], b.shift[2] = t7[0] > 0.0f ? t7[0] : 1.0f, b.shift[3] = t7[1] > 0.0f ? t7[1] : 1.0f;
  b.limits[0] = t5[1], b.limits[1] = t5[2], b.limits[2] = t7[2], b.limits[3] = t7[3];
  b.mode[2] = 1.0f, b.mode[3] = t8[3];
  for (int eye = 0; eye < 2; eye++) {
    b.how[3] = (eye == 0 ? -1.0f : 1.0f) + t9[0], b.mode[0] = eye == 0 ? -1.0f : -2.0f;
    /* (2.6.17) a mono video with its depth: `how.x` 3, and the map where the desktop goes, which a covering video does not show. The head's
       parallax (t9[0], tun18.w in the weave) moves it as the windows. (2.6.27) Only the video alone, which has black behind it (`mode.y` 3):
       a scene's `how.x` is how many there are of it */
    const bool mapped = saverDepthOn_ && saverDepth_.valid();
    const bool deep = mapped && b.mode[1] > 2.5f && b.how[0] > 0.5f && b.how[0] < 1.5f;
    if (deep) b.how[0] = 3.0f;
    /* (2.6.27) a scene with a video's relief behind it (`mode.y` 2.25, screensavers/head.glsl): the video's map goes there too. Until the
       first map comes the video is on the farthest plane, and the scene's figures are already where they stay */
    const bool behind = b.mode[1] > 2.1f && b.mode[1] < 2.5f;
    saverPass_.set(use + eye, b, deep || (behind && mapped) ? saverDepth_.view : behind ? black_.view : src, wall_.valid() ? wall_.view : black_.view);
  }
  VkRenderingAttachmentInfo att[2]{};
  for (int i = 0; i < 2; i++) {
    const VkImg &img = i == 0 ? saverC_ : saverD_;
    barrier(cb, img.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    att[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    att[i].imageView = img.view, att[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    att[i].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, att[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  }
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {(uint32_t)saverC_.w, (uint32_t)saverC_.h}};
  ri.layerCount = 1, ri.colorAttachmentCount = 2, ri.pColorAttachments = att;
  VkRenderingAttachmentInfo z{};
  if (saverPass_.solid()) saverPass_.beforeSolids(cb, att[0], z), ri.pDepthAttachment = &z;
  vkCmdBeginRendering(cb, &ri);
  for (int eye = 0; eye < 2; eye++) {
    const VkViewport vp{eye * w, 0.0f, w, h, 0.0f, 1.0f};
    const VkRect2D sc{{eye * (saverC_.w / 2), 0}, {(uint32_t)(saverC_.w / 2), (uint32_t)saverC_.h}};
    vkCmdSetViewport(cb, 0, 1, &vp);
    vkCmdSetScissor(cb, 0, 1, &sc);
    saverPass_.draw(cb, use + eye, &solids_, &cards_);
  }
  vkCmdEndRendering(cb);
  for (const VkImg *i : {&saverC_, &saverD_})
    barrier(cb, i->img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
}
void VkWeave::recordWall(VkCommandBuffer cb) {
  barrier(cb, wall_.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  reg.imageExtent = {(uint32_t)wallW_, (uint32_t)wallH_, 1};
  vkCmdCopyBufferToImage(cb, wallStage_, wall_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
  barrier(cb, wall_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
}
void VkWeave::recordSaverDepth(VkCommandBuffer cb) {
  barrier(cb, saverDepth_.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  reg.imageExtent = {(uint32_t)saverDepthSide_, (uint32_t)saverDepthSide_, 1};
  vkCmdCopyBufferToImage(cb, saverDepthStage_, saverDepth_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
  barrier(cb, saverDepth_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
}
bool VkWeave::setSaverDepth(const uint8_t *map, int side, std::string *err) {
  saverDepthOn_ = false;
  if (!dev_ || !map || side < 2) return true;
  const size_t points = (size_t)side * (size_t)side;
  saverDepthRgba_.resize(points * 4);
  for (size_t k = 0; k < points; ++k) std::memset(&saverDepthRgba_[k * 4], map[k], 4);
  if (!saverDepth_.valid() || side != saverDepthSide_) {
    waitIdle();
    saverDepthToCopy_ = false;
    if (saverDepthStage_) {
      vkDestroyBuffer(dev_->device(), saverDepthStage_, nullptr);
      vkFreeMemory(dev_->device(), saverDepthStageMem_, nullptr);
      saverDepthStage_ = VK_NULL_HANDLE, saverDepthStageMem_ = VK_NULL_HANDLE;
    }
    dev_->destroyImg(saverDepth_);
    saverDepth_ = VkImg{};
    if (!uploadRgba8(saverDepthRgba_.data(), side, side, saverDepth_, err)) return false;
    if (!dev_->createBuffer(points * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            saverDepthStage_, saverDepthStageMem_, err))
      return false;
    saverDepthSide_ = side, saverDepthOn_ = true;
    return true;
  }
  void *p = nullptr;
  if (vkMapMemory(dev_->device(), saverDepthStageMem_, 0, points * 4, 0, &p) != VK_SUCCESS) return false;
  memcpy(p, saverDepthRgba_.data(), points * 4);
  vkUnmapMemory(dev_->device(), saverDepthStageMem_);
  saverDepthToCopy_ = saverDepthOn_ = true;
  return true;
}
bool VkWeave::setWall(const uint8_t *rgba, int w, int h, std::string *err) {
  if (!dev_ || !rgba || w <= 0 || h <= 0) return false;
  const VkDeviceSize n = (VkDeviceSize)w * (VkDeviceSize)h * 4u;
  if (!wall_.valid() || w != wallW_ || h != wallH_) {
    waitIdle();
    wallToCopy_ = false;
    if (wallStage_) {
      vkDestroyBuffer(dev_->device(), wallStage_, nullptr);
      vkFreeMemory(dev_->device(), wallStageMem_, nullptr);
      wallStage_ = VK_NULL_HANDLE, wallStageMem_ = VK_NULL_HANDLE;
    }
    if (!uploadRgba8(rgba, w, h, wall_, err)) return false;
    if (!dev_->createBuffer(n, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, wallStage_, wallStageMem_, err)) return false;
    wallW_ = w, wallH_ = h;
    return true;
  }
  void *p = nullptr;
  if (vkMapMemory(dev_->device(), wallStageMem_, 0, n, 0, &p) != VK_SUCCESS) return false;
  memcpy(p, rgba, (size_t)n);
  vkUnmapMemory(dev_->device(), wallStageMem_);
  wallToCopy_ = true;
  return true;
}

bool VkWeave::subirMapaRG(const uint8_t *rg, int w, int h, std::string *err, int canales) {
  const VkDeviceSize nrg = (VkDeviceSize)w * (VkDeviceSize)h * (VkDeviceSize)canales;
  mapaGen_++;
  if (!depth_.valid() || depthW_ != w || depthH_ != h || depthCanales_ != canales) {
    /* the first time, or if the model's size changes: new image and staging buffer to its measure */
    waitIdle();   /* (v1.26) only here: the previous image may be in the hands of a frame in flight */
    mapaPorCopiar_ = false;
    if (mapStage_) {
      vkDestroyBuffer(dev_->device(), mapStage_, nullptr);
      vkFreeMemory(dev_->device(), mapStageMem_, nullptr);
      mapStage_ = VK_NULL_HANDLE;
      mapStageMem_ = VK_NULL_HANDLE;
    }
    if (!uploadR8(rg, w, h, depth_, err, canales == 4 ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8_UNORM, canales))
      return false;
    depthCanales_ = canales;
    if (!dev_->createBuffer(nrg, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, mapStage_,
                            mapStageMem_, err))
      return false;
    depthW_ = w, depthH_ = h;
  } else {
    /* and now we only move bytes inside the same image: creating and deleting an image on each frame ended up leaving the
       card without device memory */
    void *p = nullptr;
    if (vkMapMemory(dev_->device(), mapStageMem_, 0, nrg, 0, &p) != VK_SUCCESS) {
      if (err) *err = "no se pudo preparar el mapa de profundidad";
      return false;
    }
    memcpy(p, rg, (size_t)nrg);
    vkUnmapMemory(dev_->device(), mapStageMem_);
    /* (v1.26) and its copy to the image goes in the next frame's command list (grabarMapa), without waiting for the card
       here */
    mapaPorCopiar_ = true;
  }
  depthUsable_ = true;
  return true;
}

/* The saliency grid for the debug view (v1.12). Like the map: the image is created the first time (or if the side changes)
   and then only bytes are copied through a fixed staging buffer. */
bool VkWeave::setSaliencia(const uint8_t *s, int lado, std::string *err) {
  if (!dev_ || !s || lado <= 0) {
    if (err) *err = "rejilla de saliencia vacia";
    return false;
  }
  waitIdle();   /* the previous one may be in the hands of a frame in flight */
  const VkDeviceSize n = (VkDeviceSize)lado * (VkDeviceSize)lado;
  if (!sal_.valid() || salLado_ != lado) {
    if (salStage_) vkDestroyBuffer(dev_->device(), salStage_, nullptr);
    if (salStageMem_) vkFreeMemory(dev_->device(), salStageMem_, nullptr);
    salStage_ = VK_NULL_HANDLE;
    salStageMem_ = VK_NULL_HANDLE;
    if (!uploadR8(s, lado, lado, sal_, err)) return false;
    if (!dev_->createBuffer(n, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, salStage_,
                            salStageMem_, err))
      return false;
    salLado_ = lado;
    return true;
  }
  void *p = nullptr;
  if (vkMapMemory(dev_->device(), salStageMem_, 0, n, 0, &p) != VK_SUCCESS) {
    if (err) *err = "no se pudo preparar la rejilla de saliencia";
    return false;
  }
  memcpy(p, s, (size_t)n);
  vkUnmapMemory(dev_->device(), salStageMem_);
  VkCommandBuffer cb = dev_->beginOneTime(err);
  if (!cb) return false;
  barrier(cb, sal_.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
          VK_ACCESS_TRANSFER_WRITE_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  reg.imageExtent = {(uint32_t)lado, (uint32_t)lado, 1};
  vkCmdCopyBufferToImage(cb, salStage_, sal_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
  barrier(cb, sal_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_ACCESS_SHADER_READ_BIT);
  return dev_->endOneTime(cb, err);
}

/* A Guesthouse VM's frame (guesthouse_mirror_vk.h): its slot imported as a udmabuf or from host memory, a staging copy of it,
   or on the VM's own card the slot's buffer as an image (copied as sourceFromDma copies a compositor's). A picture of another
   shape than the output is copied into a canvas of the output's shape, centred, with black bars (src/guesthouse_link.h
   fitCanvas), so the weave, which samples the source over the whole output, shows it whole and unstretched. The images follow
   sourceFromMemoria's (the next source used again when its size matches, then the spare one), but only images whose view says
   the same of the fourth byte are taken: an XR24 frame leaves it undefined, and its view reads it as 1 */
VkWeave::MemoryUpload VkWeave::sourceFromBuffer(const BufferFrame &f, std::string *err) {
  const auto refuse = [&](const char *why) {
    if (err) *err = why;
    return MemoryUpload::Failed;
  };
  /* the image is the canvas: the picture, or larger with the picture at (atX, atY) and black around it (the output's shape) */
  const int cw = f.canvasW ? (int)std::min<uint32_t>(f.canvasW, 32768) : f.w, ch = f.canvasH ? (int)std::min<uint32_t>(f.canvasH, 32768) : f.h;
  if (!dev_ || (!f.buffer == !f.image) || !f.cmd || !f.done || f.w <= 0 || f.h <= 0 || f.offset % 4 != 0 ||
      (f.rowPixels != 0 && f.rowPixels < (uint32_t)f.w) || (int64_t)f.atX + f.w > cw || (int64_t)f.atY + f.h > ch)
    return refuse("Invalid frame in a buffer");
  const bool padded = cw != f.w || ch != f.h;
  if (f.format != VK_FORMAT_B8G8R8A8_UNORM && f.format != VK_FORMAT_R8G8B8A8_UNORM)
    return refuse("A frame in a buffer is not B8G8R8A8_UNORM or R8G8B8A8_UNORM");
  const auto &extensions = dev_->deviceExtensions();
  if (f.foreign && std::find(extensions.begin(), extensions.end(), VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME) == extensions.end())
    return refuse("VK_EXT_queue_family_foreign is disabled");
  const VkDevice device = dev_->device();
  const auto same = [&](const VkImg &img, VkFormat tag) { return tag == f.format && img.opaque == f.opaque && img.w == cw && img.h == ch; };
  const bool reuseNext = same(next_, nextMemoryFormat_);
  const bool reuseSpare = !reuseNext && same(spareMemorySource_, spareMemoryFormat_);
  VkImg img{};
  if (reuseNext) {
    img = next_;
  } else if (reuseSpare) {
    img = spareMemorySource_;
  } else {
    if (!dev_->createImage(cw, ch, f.format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, img, err)) {
      dev_->destroyImg(img);
      return MemoryUpload::Failed;
    }
    if (f.opaque) {
      VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      vi.image = img.img;
      vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
      vi.format = f.format;
      vi.components = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_ONE};
      vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      VkImageView opaque = VK_NULL_HANDLE;
      const VkResult made = vkCreateImageView(device, &vi, nullptr, &opaque);
      if (made != VK_SUCCESS) {
        dev_->destroyImg(img);
        if (err) *err = std::string("The opaque view of a frame in a buffer: ") + vkResultName(made);
        return MemoryUpload::Failed;
      }
      vkDestroyImageView(device, img.view, nullptr);
      img.view = opaque, img.opaque = true;
    }
  }
  const auto fail = [&](const char *step, VkResult result) {
    if (!reuseNext && !reuseSpare) dev_->destroyImg(img);
    if (err) *err = std::string(step) + ": " + vkResultName(result);
    return MemoryUpload::Failed;
  };
  VkCommandBuffer cb = f.cmd;
  VkResult result = vkResetCommandBuffer(cb, 0);
  if (result != VK_SUCCESS) return fail("Resetting a buffer frame's copy", result);
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  result = vkBeginCommandBuffer(cb, &begin);
  if (result != VK_SUCCESS) return fail("Beginning a buffer frame's copy", result);
  if (reuseNext || reuseSpare)
    barrier(cb, img.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  else
    barrier(cb, img.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
  if (padded) {   /* the bars: black and opaque, then the picture over them */
    const VkClearColorValue black{{0.0f, 0.0f, 0.0f, 1.0f}};
    const VkImageSubresourceRange whole{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cb, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &whole);
    barrier(cb, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT);
  }
  /* what another card or the VM's own work wrote is taken from outside this device for the copy and given back after it */
  VkBufferMemoryBarrier own{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  own.buffer = f.buffer, own.offset = 0, own.size = VK_WHOLE_SIZE;
  VkImageMemoryBarrier ownImage{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  ownImage.image = f.image, ownImage.oldLayout = ownImage.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  ownImage.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  const auto ownership = [&](bool acquire) {
    const uint32_t from = acquire ? VK_QUEUE_FAMILY_FOREIGN_EXT : dev_->queueFamily();
    const uint32_t to = acquire ? dev_->queueFamily() : VK_QUEUE_FAMILY_FOREIGN_EXT;
    const VkAccessFlags srcAccess = acquire ? 0 : VK_ACCESS_TRANSFER_READ_BIT, dstAccess = acquire ? VK_ACCESS_TRANSFER_READ_BIT : 0;
    own.srcQueueFamilyIndex = ownImage.srcQueueFamilyIndex = from;
    own.dstQueueFamilyIndex = ownImage.dstQueueFamilyIndex = to;
    own.srcAccessMask = ownImage.srcAccessMask = srcAccess;
    own.dstAccessMask = ownImage.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cb, acquire ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT,
                         acquire ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr,
                         f.buffer ? 1 : 0, &own, f.image ? 1 : 0, &ownImage);
  };
  if (f.foreign) ownership(true);
  if (f.image) {
    VkImageCopy copy{};
    copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.dstOffset = {(int32_t)f.atX, (int32_t)f.atY, 0};
    copy.extent = {(uint32_t)f.w, (uint32_t)f.h, 1};
    vkCmdCopyImage(cb, f.image, VK_IMAGE_LAYOUT_GENERAL, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
  } else {
    VkBufferImageCopy reg{};
    reg.bufferOffset = f.offset;
    reg.bufferRowLength = f.rowPixels;
    reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    reg.imageOffset = {(int32_t)f.atX, (int32_t)f.atY, 0};
    reg.imageExtent = {(uint32_t)f.w, (uint32_t)f.h, 1};
    vkCmdCopyBufferToImage(cb, f.buffer, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
  }
  if (f.foreign) ownership(false);
  barrier(cb, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
          VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT);
  result = vkEndCommandBuffer(cb);
  if (result != VK_SUCCESS) return fail("Recording a buffer frame's copy", result);
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &cb;
  // Drawing and frame generation use this same queue, so their reads follow the copy without a CPU wait.
  result = vkQueueSubmit(dev_->queue(), 1, &submit, f.done);
  if (result != VK_SUCCESS) return fail("Submitting a buffer frame's copy", result);
  if (reuseSpare) {
    spareMemorySource_ = {};
    spareMemoryFormat_ = VK_FORMAT_UNDEFINED;
  }
  replaceSource(img, f.format);
  return MemoryUpload::Queued;
}
