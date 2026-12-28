/* vkdev.h — Vulkan instance, device and queues + DMA-BUF import.
   All the drawing of the project goes through Vulkan: the frame KWin delivers arrives as a DMA-BUF (with NVIDIA's modifier)
   and is imported straight into a VkImage, without going through the CPU. */
#ifndef ODYSSEY_VKDEV_H
#define ODYSSEY_VKDEV_H

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct GpuFrame; /* see glimport.h: fd, width, height, stride, offset, modifier, fourcc */

struct VkImg {
  VkImage img = VK_NULL_HANDLE;
  VkDeviceMemory mem = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  int w = 0, h = 0;
  bool imported = false;
  bool opaque = false;   /* its view reads the fourth byte as 1 (a Guesthouse VM's XR24 frames, VkWeave::sourceFromBuffer) */
  bool valid() const { return img != VK_NULL_HANDLE; }
};

class VkDev {
public:
  VkDev() = default;
  ~VkDev();
  VkDev(const VkDev &) = delete;
  VkDev &operator=(const VkDev &) = delete;

  /* Creates the instance. extraInstExts: surface extensions (GLFW asks for them). */
  bool init(const std::vector<const char *> &extraInstExts, std::string *err = nullptr);
  /* Chooses the GPU: discrete, with DMA-BUF import and (if given) able to present on that surface. Returns the name in
     deviceName(). */
  /* gpuIndex >= 0 forces that GPU (for tests); -1 = the best one. */
  /* (v1.18) pciPreferida («0000:01:00.0»): the card driving the 3D monitor's output. Otherwise, with the monitor on
     another card the viewer would draw on the first discrete one and every 3D frame (4K at 165 Hz) would cross PCIe to the
     monitor's. It rules over the rest except gpuIndex */
  bool createDevice(const std::vector<const char *> &extraDevExts, VkSurfaceKHR surface, std::string *err = nullptr,
                    int gpuIndex = -1, const std::string &pciPreferida = std::string());
  void destroy();
  bool ok() const { return device_ != VK_NULL_HANDLE; }
  /* (2.7.5) WHAT A PLUGIN'S MODULE NEEDS TURNED ON IN THE DEVICE (neural_viewer.h, ShvDeviceRequest). The card is chosen
     inside createDevice, so the module is asked there, through `ask`, with the card taken: it names extensions and a
     chain of feature structs. The extensions go in if the card has them all. Of the chain, the structs of the types this
     device passes itself (VkPhysicalDeviceFeatures2, and Vulkan 1.1, 1.2 and 1.3's) come first and are merged into ours,
     every feature they set turned on; the module's own structs after them are linked in as they are. Nothing is written
     into the chain. If the device cannot be made that way it is made as always, and wishGranted() says no */
  struct Wish {
    std::vector<const char *> extensions;
    const void *features = nullptr;
  };
  void askBeforeDevice(std::function<void(VkInstance, VkPhysicalDevice, Wish &)> ask) { ask_ = std::move(ask); }
  bool wishGranted() const { return wishGranted_; }
  /* the extensions the device was made with */
  const std::vector<std::string> &deviceExtensions() const { return enabledExtensions_; }
  /* (2.6.17) shaderStorageImageExtendedFormats is on: compute shaders can write R16F (weft.h) */
  bool storageExtendedFormats() const { return storageExtendedFormats_; }
  /* (2.6.17) VK_KHR_present_id and VK_KHR_present_wait are on: a present can be waited for until it is on screen */
  bool presentWait() const { return presentWait_; }
  /* (3.5.6) timeline semaphores are on (Vulkan 1.2's feature): Neural Forge's finished frames are fenced with two of them */
  bool timelineSemaphores() const { return timelineSemaphores_; }
  /* (3.5.6) the extension is among those the device was made with */
  bool hasExtension(const char *name) const {
    for (const std::string &e : enabledExtensions_)
      if (e == name) return true;
    return false;
  }
  /* (3.5.6) the card's deviceUUID and driverUUID (VkPhysicalDeviceIDProperties): Neural Forge hands its images only to the same
     card and driver, and both sides compare these */
  const uint8_t *deviceUuid() const { return deviceUuid_; }
  const uint8_t *driverUuid() const { return driverUuid_; }

  VkInstance instance() const { return inst_; }
  VkPhysicalDevice phys() const { return phys_; }
  VkDevice device() const { return device_; }
  bool hdrMetadata() const { return hdrMetadata_; }
  VkQueue queue() const { return queue_; }
  uint32_t queueFamily() const { return qFamily_; }
  /* (3.0.28) a queue that only copies (the card's copy engines), and its family: VK_NULL_HANDLE and UINT32_MAX without one */
  VkQueue copyQueue() const { return copyQueue_; }
  uint32_t copyFamily() const { return copyFamily_; }
  const std::string &deviceName() const { return devName_; }
  /* (2.6.20) VK_EXT_external_memory_host is on: the alignment an address and a size must have to be taken as this card's
     memory; 0 = the card does not take ordinary memory by its address */
  VkDeviceSize hostPointerAlign() const { return hostPointerAlign_; }
  /* (2.6.20) the PCI address of the card taken («0000:01:00.0»); empty where the driver does not say it */
  const std::string &pci() const { return pci_; }
  bool hasDmaBufImport() const { return dmaBufExt_; }
  /* the priority the driver gave our queue (experimental branch): "normal", "alta" or "tiempo real". Requested with
     ODYSSEYVK_PRIORIDAD=alta|tiempo_real (real time that is not granted is asked for as high); if not granted, normal. */
  const std::string &prioridad() const { return prioridad_; }
  const std::string &prioridadNota() const { return prioridadNota_; }

  /* DRM FourCC -> VkFormat (XR24 = B8G8R8A8, XB24 = R8G8B8A8, ...). */
  static VkFormat vkFormatFor(uint32_t fourcc);
  static const char *vkFormatName(VkFormat f);
  static std::string modifierName(uint64_t m);

  /* DRM modifiers this GPU supports for that format (for diagnostics). */
  std::string describeModifiers(VkFormat f) const;
  /* Which external handles it supports for that format (OPAQUE_FD / DMA-BUF). */
  std::string describeExternal(VkFormat f) const;
  /* Can this frame be imported as it is? Leaves the format to use in *fmt. */
  bool canImport(const GpuFrame &f, VkFormat *fmt, std::string *err = nullptr) const;
  /* (v1.18) the DRM modifiers with which this card imports an image of that format for sampling, its own before the
     linear one: what is offered to the compositor in the capture */
  std::vector<uint64_t> modificadoresDe(VkFormat fmt) const;
  /* (3.5.14) Whether this card's Vulkan says it imports a DMA-BUF of that format with that modifier as importImage asks for
     it (one plane in its list with the sampling and copy features, and DMA-BUF importable for that image). Remembered per
     format and modifier; *why says what is missing */
  bool modifierImportable(VkFormat fmt, uint64_t modifier, std::string *why = nullptr) const;

  /* DMA-BUF -> VkImage with tiling VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT.
     The fd is duplicated: the image owns its reference.
     exigirConsulta = false tries the import even if the formal query says no (NVIDIA does not report the external handles
     in the query but does accept the fd). */
  bool importImage(const GpuFrame &f, VkImg &out, std::string *err = nullptr, bool exigirConsulta = true);
  /* Second attempt: "implicit" DMA-BUF (OPTIMAL tiling, no modifier chain).
     It is the path NVIDIA's drivers use when they do not recognise the modifier. */
  bool importImageImplicit(const GpuFrame &f, VkImg &out, std::string *info, std::string *err = nullptr);
  void destroyImg(VkImg &i);

  /* Own linear image (for the drawing's result / CPU reads). */
  bool createImage(int w, int h, VkFormat f, VkImageUsageFlags usage, VkImg &out, std::string *err = nullptr);

  bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, VkBuffer &buf,
                    VkDeviceMemory &mem, std::string *err = nullptr);
  bool uploadBytes(const void *data, VkDeviceSize n, VkBuffer &buf, VkDeviceMemory &mem, std::string *err = nullptr);

  VkSampler sampler() const { return sampler_; }
  VkDescriptorPool descPool() const { return descPool_; }
  bool ensurePool(uint32_t sets, std::string *err = nullptr);

  VkCommandBuffer beginOneTime(std::string *err = nullptr);
  bool endOneTime(VkCommandBuffer cb, std::string *err = nullptr);

private:
  /* Leaves the reason of the failure in the pointer the caller passed. */
  static void setErr(const std::string &s, std::string *e) {
    if (e) *e = s;
  }

  VkInstance inst_ = VK_NULL_HANDLE;
  VkPhysicalDevice phys_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  bool storageExtendedFormats_ = false, presentWait_ = false, timelineSemaphores_ = false;
  uint8_t deviceUuid_[16] = {}, driverUuid_[16] = {};
  std::function<void(VkInstance, VkPhysicalDevice, Wish &)> ask_;
  bool wishGranted_ = false;
  std::vector<std::string> enabledExtensions_;
  VkDeviceSize hostPointerAlign_ = 0;
  VkQueue queue_ = VK_NULL_HANDLE;
  uint32_t qFamily_ = 0;
  VkQueue copyQueue_ = VK_NULL_HANDLE;
  uint32_t copyFamily_ = UINT32_MAX;
  std::string prioridad_ = "normal", prioridadNota_;
  VkCommandPool cmdPool_ = VK_NULL_HANDLE;
  VkSampler sampler_ = VK_NULL_HANDLE;
  VkDescriptorPool descPool_ = VK_NULL_HANDLE;
  VkPhysicalDeviceMemoryProperties memProps_{};
  std::string devName_, pci_;
  mutable std::string err_;
  bool hdrMetadata_ = false;   /* (v1.66) VK_EXT_hdr_metadata is on */
  bool dmaBufExt_ = false;
  struct Importable {   /* (3.5.14) modifierImportable's answers */
    VkFormat fmt;
    uint64_t modifier;
    bool ok;
    std::string why;
  };
  mutable std::vector<Importable> importable_;
};

/* Readable name of a VkResult. */
const char *vkResultName(VkResult r);

#endif
