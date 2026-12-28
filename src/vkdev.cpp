/* vkdev.cpp — implementation of VkDev (see vkdev.h). */
#include "vkdev.h"

#include <linux/capability.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "frame.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>

const char *vkResultName(VkResult r) {
  switch (r) {
    case VK_SUCCESS: return "VK_SUCCESS";
    case VK_NOT_READY: return "VK_NOT_READY";
    case VK_TIMEOUT: return "VK_TIMEOUT";
    case VK_EVENT_SET: return "VK_EVENT_SET";
    case VK_EVENT_RESET: return "VK_EVENT_RESET";
    case VK_INCOMPLETE: return "VK_INCOMPLETE";
    case VK_ERROR_OUT_OF_HOST_MEMORY: return "sin memoria de host";
    case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "sin memoria de dispositivo";
    case VK_ERROR_INITIALIZATION_FAILED: return "fallo de inicialización";
    case VK_ERROR_DEVICE_LOST: return "GPU perdida (VK_ERROR_DEVICE_LOST)";
    case VK_ERROR_MEMORY_MAP_FAILED: return "fallo al mapear memoria";
    case VK_ERROR_LAYER_NOT_PRESENT: return "capa no presente";
    case VK_ERROR_EXTENSION_NOT_PRESENT: return "extensión no presente";
    case VK_ERROR_FEATURE_NOT_PRESENT: return "función no soportada";
    case VK_ERROR_TOO_MANY_OBJECTS: return "demasiados objetos";
    case VK_ERROR_FORMAT_NOT_SUPPORTED: return "formato no soportado";
    case VK_ERROR_UNKNOWN: return "error desconocido";
    case VK_ERROR_INVALID_EXTERNAL_HANDLE: return "manejo externo inválido (DMA-BUF)";
    case VK_ERROR_INVALID_DRM_FORMAT_MODIFIER_PLANE_LAYOUT_EXT: return "distribución de planos DRM inválida";
    default: break;
  }
  return "error de Vulkan";
}

VkDev::~VkDev() { destroy(); }

#define VKTRY(call)                                                    \
  do {                                                                 \
    VkResult r_ = (call);                                              \
    if (r_ != VK_SUCCESS) {                                            \
      setErr(std::string(#call) + ": " + vkResultName(r_), err);            \
      return false;                                                    \
    }                                                                  \
  } while (0)

bool VkDev::init(const std::vector<const char *> &extraInstExts, std::string *err) {
  (void)err;
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_3;
  app.applicationVersion = VK_MAKE_VERSION(0, 4, 0);
  app.engineVersion = app.applicationVersion;

  VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ci.pApplicationInfo = &app;
  ci.enabledExtensionCount = static_cast<uint32_t>(extraInstExts.size());
  ci.ppEnabledExtensionNames = extraInstExts.data();
  /* No layers: they are not needed (and if the environment forces a missing one, it is reported below). */
  VkResult r = vkCreateInstance(&ci, nullptr, &inst_);
  if (r == VK_ERROR_LAYER_NOT_PRESENT) {
    setErr("hay una capa Vulkan forzada en el entorno (por ejemplo VK_LAYER_*) que no está instalada", err);
    return false;
  }
  if (r != VK_SUCCESS) {
    setErr(std::string("vkCreateInstance: ") + vkResultName(r), err);
    return false;
  }
  return true;
}

VkFormat VkDev::vkFormatFor(uint32_t fourcc) {
  switch (fourcc) {
    case fourccOf('X', 'R', '2', '4'): return VK_FORMAT_B8G8R8A8_UNORM; /* memory B,G,R,X */
    case fourccOf('X', 'B', '2', '4'): return VK_FORMAT_R8G8B8A8_UNORM; /* memory R,G,B,X */
    case fourccOf('A', 'B', '2', '4'): return VK_FORMAT_B8G8R8A8_UNORM;
    case fourccOf('A', 'R', '2', '4'): return VK_FORMAT_R8G8B8A8_UNORM;
    default: return VK_FORMAT_UNDEFINED; /* NV12 and the other 2-plane formats are not used here */
  }
}

const char *VkDev::vkFormatName(VkFormat f) {
  switch (f) {
    case VK_FORMAT_B8G8R8A8_UNORM: return "B8G8R8A8_UNORM";
    case VK_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8_UNORM";
    case VK_FORMAT_B8G8R8A8_SRGB: return "B8G8R8A8_SRGB";
    case VK_FORMAT_UNDEFINED: return "UNDEFINED";
    default: return "otro";
  }
}

std::string VkDev::modifierName(uint64_t m) {
  if (m == 0) return "lineal";
  unsigned vendor = (unsigned)((m >> 56) & 0x3f);
  const char *v = "desconocido";
  switch (vendor) {
    case 0: v = "GENERIC"; break;
    case 1: v = "INTEL"; break;
    case 2: v = "AMD"; break;
    case 3: v = "NVIDIA"; break;
    case 4: v = "VC4"; break;
    case 5: v = "VIV"; break;
    case 6: v = "ETVNAV"; break;
    case 7: v = "BRCM"; break;
    case 8: v = "EXYNOS"; break;
    case 9: v = "AMLOGIC"; break;
    case 10: v = "MESAX"; break;
    case 11: v = "ALLWINNER"; break;
    case 12: v = "ARM"; break;
    case 13: v = "QCOM"; break;
    default: break;
  }
  char buf[96];
  std::snprintf(buf, sizeof buf, "0x%016llx (%s)", (unsigned long long)m, v);
  return buf;
}

bool VkDev::createDevice(const std::vector<const char *> &extraDevExts, VkSurfaceKHR surface, std::string *err,
                           int gpuIndex, const std::string &pciPreferida) {
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(inst_, &n, nullptr);
  if (!n) {
    setErr("no hay ninguna GPU con controlador Vulkan", err);
    return false;
  }
  std::vector<VkPhysicalDevice> devs(n);
  vkEnumeratePhysicalDevices(inst_, &n, devs.data());

  int best = -1;
  int bestScore = -1;
  std::string why;
  std::vector<std::string> addresses(n);   /* (2.6.20) each one's PCI address, to say which was taken (pci()) */
  for (uint32_t i = 0; i < n; i++) {
    VkPhysicalDeviceProperties p{};
    vkGetPhysicalDeviceProperties(devs[i], &p);

    uint32_t en = 0;
    vkEnumerateDeviceExtensionProperties(devs[i], nullptr, &en, nullptr);
    std::vector<VkExtensionProperties> ex(en);
    vkEnumerateDeviceExtensionProperties(devs[i], nullptr, &en, ex.data());
    auto has = [&](const char *name) {
      for (auto &e : ex)
        if (std::strcmp(e.extensionName, name) == 0) return true;
      return false;
    };
    bool db = has("VK_EXT_external_memory_dma_buf") && has("VK_EXT_image_drm_format_modifier") &&
              has("VK_KHR_external_memory_fd");
    bool canPresent = true;
    if (surface != VK_NULL_HANDLE) {
      uint32_t qn = 0;
      vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, nullptr);
      std::vector<VkQueueFamilyProperties> qp(qn);
      vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, qp.data());
      canPresent = false;
      for (uint32_t q = 0; q < qn; q++) {
        VkBool32 ok = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], q, surface, &ok);
        if (ok) canPresent = true;
      }
    }
    int score = 0;
    /* (v1.18) the 3D monitor's one, by its PCI address (VK_EXT_pci_bus_info) */
    std::string pci;
    if (has(VK_EXT_PCI_BUS_INFO_EXTENSION_NAME)) {
      VkPhysicalDevicePCIBusInfoPropertiesEXT bus{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PCI_BUS_INFO_PROPERTIES_EXT};
      VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
      p2.pNext = &bus;
      vkGetPhysicalDeviceProperties2(devs[i], &p2);
      char b[32];
      std::snprintf(b, sizeof b, "%04x:%02x:%02x.%x", bus.pciDomain, bus.pciBus, bus.pciDevice, bus.pciFunction);
      pci = b;
    }
    addresses[i] = pci;
    const bool delMonitor = !pciPreferida.empty() && pci == pciPreferida;
    if (delMonitor) score += 16;
    if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score += 4;
    if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) score += 2;
    if (db) score += 3;
    if (canPresent) score += 2;
    std::printf("[vulkan] gpu %u: %s · %s · dma-buf %s · presentación %s%s%s\n", i, p.deviceName,
                p.apiVersion >= VK_API_VERSION_1_3 ? "API >= 1.3" : "API < 1.3", db ? "sí" : "no",
                canPresent ? "sí" : "no", pci.empty() ? "" : (" · " + pci).c_str(), delMonitor ? " · la del monitor 3D" : "");
    if (canPresent && score > bestScore) {
      bestScore = score;
      best = (int)i;
    }
    if (!canPresent) why = std::string(p.deviceName) + " no puede presentar en esa ventana";
  }
  if (gpuIndex >= 0 && gpuIndex < (int)n) best = gpuIndex;
  if (best < 0) {
    setErr(why.empty() ? "ninguna GPU sirve para esta ventana" : why, err);
    return false;
  }
  phys_ = devs[best];
  pci_ = addresses[(size_t)best];
  VkPhysicalDeviceProperties pp{};
  vkGetPhysicalDeviceProperties(phys_, &pp);
  devName_ = pp.deviceName;
  {
    /* (3.5.6) the card's and the driver's identity, for Neural Forge's finished frames (forge_sink_vk.h) */
    VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    p2.pNext = &id;
    vkGetPhysicalDeviceProperties2(phys_, &p2);
    std::memcpy(deviceUuid_, id.deviceUUID, sizeof deviceUuid_);
    std::memcpy(driverUuid_, id.driverUUID, sizeof driverUuid_);
  }

  uint32_t qn = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(phys_, &qn, nullptr);
  std::vector<VkQueueFamilyProperties> qp(qn);
  vkGetPhysicalDeviceQueueFamilyProperties(phys_, &qn, qp.data());
  bool found = false;
  for (uint32_t q = 0; q < qn; q++) {
    if (!(qp[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
    if (surface != VK_NULL_HANDLE) {
      VkBool32 ok = VK_FALSE;
      vkGetPhysicalDeviceSurfaceSupportKHR(phys_, q, surface, &ok);
      if (!ok) continue;
    }
    qFamily_ = q;
    found = true;
    break;
  }
  if (!found) {
    setErr("no hay cola gráfica que presente en esta ventana", err);
    return false;
  }

  uint32_t en = 0;
  vkEnumerateDeviceExtensionProperties(phys_, nullptr, &en, nullptr);
  std::vector<VkExtensionProperties> devExts(en);
  vkEnumerateDeviceExtensionProperties(phys_, nullptr, &en, devExts.data());
  auto has = [&](const char *name) {
    for (auto &e : devExts)
      if (std::strcmp(e.extensionName, name) == 0) return true;
    return false;
  };
  dmaBufExt_ = has("VK_EXT_external_memory_dma_buf") && has("VK_EXT_image_drm_format_modifier") &&
               has("VK_KHR_external_memory_fd");

  std::vector<const char *> names = extraDevExts;
  /* (v1.18) VK_KHR_external_semaphore_fd: the timeline shared with mako-fg-host (fgvideo.h) */
  const char *opt[] = {"VK_EXT_external_memory_dma_buf", "VK_EXT_image_drm_format_modifier",
                       "VK_KHR_external_memory_fd", "VK_EXT_queue_family_foreign", "VK_KHR_external_semaphore_fd"};
  for (const char *o : opt)
    if (has(o)) names.push_back(o);
  /* (2.6.20) VK_EXT_external_memory_host: ordinary memory taken by its address. Two cards share no image, but both can take
     the same pages, so what one reads back the other uploads with no copy in between (weft_remote.h) */
  if (has(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME)) {
    names.push_back(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME);
    VkPhysicalDeviceExternalMemoryHostPropertiesEXT host{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    p2.pNext = &host;
    vkGetPhysicalDeviceProperties2(phys_, &p2);
    hostPointerAlign_ = host.minImportedHostPointerAlignment;
  }
  // Offscreen FX jobs and helper GPUs have no swapchain. Presentation
  // timing and HDR metadata both require it, even if a driver lists them.
  const bool presents = std::any_of(names.begin(), names.end(), [](const char *name) {
    return std::strcmp(name, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0;
  });
  presentWait_ = presents && has(VK_KHR_PRESENT_ID_EXTENSION_NAME) && has(VK_KHR_PRESENT_WAIT_EXTENSION_NAME);
  if (presentWait_) {
    names.push_back(VK_KHR_PRESENT_ID_EXTENSION_NAME);
    names.push_back(VK_KHR_PRESENT_WAIT_EXTENSION_NAME);
  }
  hdrMetadata_ = presents && std::getenv("ODYSSEYVK_HDR10") && has("VK_EXT_hdr_metadata");
  if (hdrMetadata_) names.push_back("VK_EXT_hdr_metadata");

  float prio = 1.0f;
  VkDeviceQueueCreateInfo qcis[2] = {{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}, {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}};
  VkDeviceQueueCreateInfo &qci = qcis[0];
  qci.queueFamilyIndex = qFamily_;
  qci.queueCount = 1;
  qci.pQueuePriorities = &prio;
  /* (3.0.28) a queue of a family that only copies, where the card has one: its copy engines, which run beside the drawing.
     Frames crossing to another card go through it (weft_compose.h) so that their read-back and upload do not take turns with
     the drawing on the card's main engine. Without one, everything stays on the main queue */
  copyFamily_ = UINT32_MAX;
  {
    uint32_t nf = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys_, &nf, nullptr);
    std::vector<VkQueueFamilyProperties> fam(nf);
    vkGetPhysicalDeviceQueueFamilyProperties(phys_, &nf, fam.data());
    for (uint32_t i = 0; i < nf && copyFamily_ == UINT32_MAX; i++)
      if (i != qFamily_ && (fam[i].queueFlags & VK_QUEUE_TRANSFER_BIT) && !(fam[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) &&
          fam[i].queueCount > 0)
        copyFamily_ = i;
  }
  qcis[1].queueFamilyIndex = copyFamily_, qcis[1].queueCount = 1, qcis[1].pQueuePriorities = &prio;

  /* Dynamic rendering is needed (drawing without a render pass), which in Vulkan 1.3 is an optional feature that has to be
     requested explicitly. */
  VkPhysicalDeviceVulkan13Features f13{};
  f13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
  f13.dynamicRendering = VK_TRUE;
  f13.synchronization2 = VK_TRUE;
  /* (v1.18) timeline semaphores (Vulkan 1.2): those of the video frame generation */
  VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
  {
    VkPhysicalDeviceVulkan12Features hay{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    f2.pNext = &hay;
    vkGetPhysicalDeviceFeatures2(phys_, &f2);
    f12.timelineSemaphore = hay.timelineSemaphore;
  }
  f13.pNext = &f12;
  VkPhysicalDeviceVulkan11Features f11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};   /* (2.7.5) empty unless a module asks (below) */
  /* (2.6.17) R16F written from a compute shader: Weft's luminance pyramid (weft.h). Every desktop card has it */
  VkPhysicalDeviceFeatures2 core{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
  {
    VkPhysicalDeviceFeatures have{};
    vkGetPhysicalDeviceFeatures(phys_, &have);
    core.features.shaderStorageImageExtendedFormats = have.shaderStorageImageExtendedFormats;
    storageExtendedFormats_ = have.shaderStorageImageExtendedFormats == VK_TRUE;
  }
  f12.pNext = &f11;
  f11.pNext = &core;
  VkPhysicalDevicePresentIdFeaturesKHR presentIdFeature{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR};
  VkPhysicalDevicePresentWaitFeaturesKHR presentWaitFeature{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
  presentIdFeature.presentId = VK_TRUE, presentWaitFeature.presentWait = VK_TRUE;
  presentIdFeature.pNext = &presentWaitFeature;
  if (presentWait_) core.pNext = &presentIdFeature;

  /* (2.7.5) a plugin's module asks for what it needs in this device (vkdev.h, Wish): its extensions and its features, merged
     into the structs above. What these were before is kept, to make the device as always if it cannot be made with them */
  const std::vector<const char *> namesAsAlways = names;
  const VkPhysicalDeviceVulkan13Features f13AsAlways = f13;
  const VkPhysicalDeviceVulkan12Features f12AsAlways = f12;
  const VkPhysicalDeviceVulkan11Features f11AsAlways = f11;
  const VkPhysicalDeviceFeatures2 coreAsAlways = core;
  void **const chainEnd = presentWait_ ? &presentWaitFeature.pNext : &core.pNext;
  bool wished = false;
  if (ask_) {
    Wish wish;
    ask_(inst_, phys_, wish);
    bool all = !wish.extensions.empty();
    for (const char *e : wish.extensions) all = all && has(e);
    struct Any {
      VkStructureType sType;
      const void *pNext;
    };
    /* each of ours is an sType, a pNext and then nothing but VkBool32: every one the module set is turned on in ours */
    const auto merge = [](void *ours, const void *theirs, size_t size) {
      const size_t head = offsetof(VkPhysicalDeviceVulkan11Features, storageBuffer16BitAccess);
      VkBool32 *a = (VkBool32 *)((char *)ours + head);
      const VkBool32 *b = (const VkBool32 *)((const char *)theirs + head);
      for (size_t i = 0; i < (size - head) / sizeof(VkBool32); i++) a[i] = a[i] || b[i];
    };
    const Any *link = (const Any *)wish.features;
    if (all) {
      for (; link; link = (const Any *)link->pNext) {
        if (link->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) {
          const VkBool32 *b = (const VkBool32 *)&((const VkPhysicalDeviceFeatures2 *)link)->features;
          VkBool32 *a = (VkBool32 *)&core.features;
          for (size_t i = 0; i < sizeof(VkPhysicalDeviceFeatures) / sizeof(VkBool32); i++) a[i] = a[i] || b[i];
        } else if (link->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES) merge(&f11, link, sizeof f11);
        else if (link->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES) merge(&f12, link, sizeof f12);
        else if (link->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES) merge(&f13, link, sizeof f13);
        else break;
      }
      /* the module's own structs, as they are; one of ours among them would be in the chain twice: then nothing is taken */
      for (const Any *rest = link; rest; rest = (const Any *)rest->pNext)
        all = all && rest->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 && rest->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES &&
              rest->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES && rest->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES &&
              rest->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR && rest->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR;
    }
    if (all) {
      for (const char *e : wish.extensions) names.push_back(e);
      *chainEnd = (void *)link;
      wished = true;
    } else {
      f13 = f13AsAlways, f12 = f12AsAlways, f11 = f11AsAlways, core = coreAsAlways;
    }
  }
  const auto asAlways = [&] {
    names = namesAsAlways;
    f13 = f13AsAlways, f12 = f12AsAlways, f11 = f11AsAlways, core = coreAsAlways;
    presentWaitFeature.pNext = nullptr;   /* where the module's structs hung when the chain ends there */
    wished = false;
  };

  /* Queue priority (experimental branch, stutters in Cyberpunk 26 Nov): with the game filling the card, our frames waited
     in line behind its own for 15-23 ms when presenting. With high priority the card puts the viewer's frame first, as
     virtual reality compositors do; the game loses a little. If the driver does not grant it (VK_ERROR_NOT_PERMITTED), the
     device is created with the usual priority. */
  VkDeviceQueueGlobalPriorityCreateInfoKHR gp{VK_STRUCTURE_TYPE_DEVICE_QUEUE_GLOBAL_PRIORITY_CREATE_INFO_KHR};
  std::string pedida;
  if (const char *e = std::getenv("ODYSSEYVK_PRIORIDAD")) pedida = e;
  const bool quiereAlta = pedida == "alta" || pedida == "high" || pedida == "1";
  const bool quiereTR = pedida == "tiempo_real" || pedida == "realtime" || pedida == "2";
  const char *extPrio = has("VK_KHR_global_priority") ? "VK_KHR_global_priority"
                        : (has("VK_EXT_global_priority") ? "VK_EXT_global_priority" : nullptr);
  VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  di.pNext = &f13;
  di.queueCreateInfoCount = copyFamily_ == UINT32_MAX ? 1 : 2;
  di.pQueueCreateInfos = qcis;
  VkResult rDev = VK_ERROR_INITIALIZATION_FAILED;
  if ((quiereAlta || quiereTR) && extPrio) {
    std::vector<const char *> conPrio = names;
    conPrio.push_back(extPrio);
    for (int intento = 0; intento < 2; intento++) {
      const bool tr = quiereTR && intento == 0;
      if (intento == 1 && !quiereTR) break;
      gp.globalPriority = tr ? VK_QUEUE_GLOBAL_PRIORITY_REALTIME_KHR : VK_QUEUE_GLOBAL_PRIORITY_HIGH_KHR;
      qci.pNext = &gp;
      di.enabledExtensionCount = static_cast<uint32_t>(conPrio.size());
      di.ppEnabledExtensionNames = conPrio.data();
      rDev = vkCreateDevice(phys_, &di, nullptr, &device_);
      if (rDev == VK_SUCCESS) {
        prioridad_ = tr ? "tiempo real" : "alta";
        break;
      }
      prioridadNota_ += std::string(prioridadNota_.empty() ? "" : "; ") + (tr ? "tiempo real" : "alta") + " no: " +
                        (rDev == VK_ERROR_NOT_PERMITTED_KHR ? std::string("sin permiso (hace falta CAP_SYS_NICE)")
                                                            : std::string(vkResultName(rDev)) + " " + std::to_string((int)rDev));
    }
  } else if (quiereAlta || quiereTR) {
    prioridadNota_ = "la tarjeta no ofrece VK_KHR_global_priority";
  }
  {
    /* The queue already has its priority, or it is not going to have it: the permission (CAP_SYS_NICE, from odysseyvk-priority) is not
       needed for anything else. It is dropped, and the process becomes readable again (/proc, debugger) like any other.
       (v1.64) also when the card refused it: before, it stayed */
    __user_cap_header_struct cab{_LINUX_CAPABILITY_VERSION_3, 0};
    __user_cap_data_struct datos[2]{};
    const bool held = syscall(SYS_capget, &cab, datos) == 0 && datos[0].permitted != 0;
    std::memset(datos, 0, sizeof datos);
    if (held && ::geteuid() != 0 && syscall(SYS_capset, &cab, datos) == 0) prctl(PR_SET_DUMPABLE, 1, 0, 0, 0);
  }
  if (rDev != VK_SUCCESS) {
    qci.pNext = nullptr;
    di.enabledExtensionCount = static_cast<uint32_t>(names.size());
    di.ppEnabledExtensionNames = names.data();
    VkResult made = vkCreateDevice(phys_, &di, nullptr, &device_);
    if (made != VK_SUCCESS && wished) {
      /* (2.7.5) not with what the module asked for: as always, and the module is told */
      std::printf("[vulkan] the device could not be made with what a plugin asked for (%s): made as always\n", vkResultName(made));
      asAlways();
      di.enabledExtensionCount = static_cast<uint32_t>(names.size());
      di.ppEnabledExtensionNames = names.data();
      made = vkCreateDevice(phys_, &di, nullptr, &device_);
    }
    if (made != VK_SUCCESS) {
      setErr(std::string("vkCreateDevice: ") + vkResultName(made), err);
      return false;
    }
  }
  wishGranted_ = wished;
  timelineSemaphores_ = f12.timelineSemaphore == VK_TRUE;
  enabledExtensions_.clear();
  for (const char *e : names) enabledExtensions_.push_back(e);
  if (prioridad_ != "normal" && extPrio) enabledExtensions_.push_back(extPrio);
  if (!f13.dynamicRendering) {
    vkDestroyDevice(device_, nullptr);
    device_ = VK_NULL_HANDLE;
    setErr("esta GPU no ofrece VK_KHR_dynamic_rendering (hace falta Vulkan 1.3)", err);
    return false;
  }
  vkGetDeviceQueue(device_, qFamily_, 0, &queue_);
  if (copyFamily_ != UINT32_MAX) vkGetDeviceQueue(device_, copyFamily_, 0, &copyQueue_);

  VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  cpi.queueFamilyIndex = qFamily_;
  cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  VKTRY(vkCreateCommandPool(device_, &cpi, nullptr, &cmdPool_));

  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  si.magFilter = VK_FILTER_LINEAR;
  si.minFilter = VK_FILTER_LINEAR;
  si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  si.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  si.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  si.mipLodBias = 0.0f;
  si.minLod = 0.0f;
  si.maxLod = 0.0f;
  si.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
  VKTRY(vkCreateSampler(device_, &si, nullptr, &sampler_));
  return true;
}

void VkDev::destroyImg(VkImg &i) {
  if (device_ == VK_NULL_HANDLE) return;
  if (i.view != VK_NULL_HANDLE) vkDestroyImageView(device_, i.view, nullptr);
  if (i.img != VK_NULL_HANDLE) vkDestroyImage(device_, i.img, nullptr);
  if (i.mem != VK_NULL_HANDLE) vkFreeMemory(device_, i.mem, nullptr);
  i = VkImg{};
}

void VkDev::destroy() {
  if (device_ != VK_NULL_HANDLE) vkDeviceWaitIdle(device_);
  if (descPool_ != VK_NULL_HANDLE) vkDestroyDescriptorPool(device_, descPool_, nullptr);
  if (sampler_ != VK_NULL_HANDLE) vkDestroySampler(device_, sampler_, nullptr);
  if (cmdPool_ != VK_NULL_HANDLE) vkDestroyCommandPool(device_, cmdPool_, nullptr);
  if (device_ != VK_NULL_HANDLE) vkDestroyDevice(device_, nullptr);
  if (inst_ != VK_NULL_HANDLE) vkDestroyInstance(inst_, nullptr);
  device_ = VK_NULL_HANDLE;
  inst_ = VK_NULL_HANDLE;
  phys_ = VK_NULL_HANDLE;
  queue_ = VK_NULL_HANDLE, copyQueue_ = VK_NULL_HANDLE, copyFamily_ = UINT32_MAX;
  timelineSemaphores_ = false;
  sampler_ = VK_NULL_HANDLE;
  descPool_ = VK_NULL_HANDLE;
  cmdPool_ = VK_NULL_HANDLE;
  importable_.clear();
}

std::string VkDev::describeModifiers(VkFormat f) const {
  if (device_ == VK_NULL_HANDLE) return "sin dispositivo";
  VkDrmFormatModifierPropertiesListEXT list{};
  list.sType = VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_EXT;
  list.drmFormatModifierCount = 0;
  list.pDrmFormatModifierProperties = nullptr;
  VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
  info.format = f;
  info.type = VK_IMAGE_TYPE_2D;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  VkImageFormatProperties2 props{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
  props.pNext = &list;
  VkResult r = vkGetPhysicalDeviceImageFormatProperties2(phys_, &info, &props);
  if (r != VK_SUCCESS) return std::string("la consulta falló: ") + vkResultName(r);
  uint32_t cnt = list.drmFormatModifierCount;
  if (!cnt) return std::string(vkFormatName(f)) + ": sin modificadores DRM";
  std::vector<VkDrmFormatModifierPropertiesEXT> v(cnt);
  list.pDrmFormatModifierProperties = v.data();
  vkGetPhysicalDeviceImageFormatProperties2(phys_, &info, &props);
  std::string out = std::string(vkFormatName(f)) + ": " + std::to_string(cnt) + " modificadores";
  for (uint32_t i = 0; i < cnt && i < 40; i++) {
    out += "\n  ";
    out += modifierName(v[i].drmFormatModifier);
  }
  return out;
}

/* Which external handles this GPU supports for a normal format (without a DRM modifier). */
std::string VkDev::describeExternal(VkFormat f) const {
  if (device_ == VK_NULL_HANDLE) return "sin dispositivo";
  VkPhysicalDeviceExternalImageFormatInfo extInfo{};
  extInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
  extInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
  VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
  info.format = f;
  info.type = VK_IMAGE_TYPE_2D;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  info.pNext = &extInfo;
  VkExternalImageFormatProperties ext{};
  ext.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;
  VkImageFormatProperties2 props{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
  props.pNext = &ext;
  VkResult r = vkGetPhysicalDeviceImageFormatProperties2(phys_, &info, &props);
  if (r != VK_SUCCESS) return std::string(vkFormatName(f)) + ": " + vkResultName(r);
  char buf[128];
  std::snprintf(buf, sizeof buf, "handles 0x%x · rasgos 0x%x (importable %d, dedicada %d, exportable %d)",
                static_cast<unsigned>(ext.externalMemoryProperties.compatibleHandleTypes),
                static_cast<unsigned>(ext.externalMemoryProperties.externalMemoryFeatures),
                (ext.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) ? 1 : 0,
                (ext.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_DEDICATED_ONLY_BIT) ? 1 : 0,
                (ext.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT) ? 1 : 0);
  return std::string(vkFormatName(f)) + ": " + buf;
}

/* A DRM PRIME fd is imported with DMA_BUF_BIT_EXT. (3.5.14) Only that: OPAQUE_FD is for the fds Vulkan exports itself, and the
   images are now made for DMA-BUF alone (the validation layer: the card reports DMA-BUF as their only compatible handle) */
static VkResult allocImportFd(VkDevice dev, VkImg &out, VkDeviceSize size, uint32_t memType, int srcFd, bool dedicada,
                              std::string *probados) {
  const VkExternalMemoryHandleTypeFlagBits tipos[] = {VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
  VkResult r = VK_ERROR_INITIALIZATION_FAILED;
  for (VkExternalMemoryHandleTypeFlagBits ht : tipos) {
    VkImportMemoryFdInfoKHR imp{};
    imp.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR;
    imp.handleType = ht;
    imp.fd = ::dup(srcFd);
    if (imp.fd < 0) {
      if (probados) *probados += "dup() del fd falló ";
      return VK_ERROR_INITIALIZATION_FAILED;
    }
    VkMemoryDedicatedAllocateInfo dai{};
    dai.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    dai.image = out.img;
    imp.pNext = dedicada ? &dai : nullptr;
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.pNext = &imp;
    mai.allocationSize = size;
    mai.memoryTypeIndex = memType;
    r = vkAllocateMemory(dev, &mai, nullptr, &out.mem);
    if (probados)
      *probados += std::string(ht == VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT ? "DMA-BUF" : "OPAQUE_FD") + " -> " +
                   vkResultName(r) + " ";
    if (r == VK_SUCCESS) break;
  }
  return r;
}

std::vector<uint64_t> VkDev::modificadoresDe(VkFormat fmt) const {
  std::vector<uint64_t> v;
  if (!dmaBufExt_ || phys_ == VK_NULL_HANDLE) return v;
  VkDrmFormatModifierPropertiesListEXT ml{};
  ml.sType = VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_EXT;
  VkFormatProperties2 fp{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2};
  fp.pNext = &ml;
  vkGetPhysicalDeviceFormatProperties2(phys_, fmt, &fp);
  std::vector<VkDrmFormatModifierPropertiesEXT> ms(ml.drmFormatModifierCount);
  ml.pDrmFormatModifierProperties = ms.data();
  vkGetPhysicalDeviceFormatProperties2(phys_, fmt, &fp);
  for (int lineal = 0; lineal < 2; lineal++)   /* its own first; the linear one (0), last */
    for (const VkDrmFormatModifierPropertiesEXT &m : ms) {
      if ((m.drmFormatModifier == 0) != (lineal == 1)) continue;
      if (m.drmFormatModifierPlaneCount != 1 || !(m.drmFormatModifierTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) continue;
      v.push_back(m.drmFormatModifier);
    }
  return v;
}

bool VkDev::modifierImportable(VkFormat fmt, uint64_t modifier, std::string *why) const {
  for (const Importable &k : importable_)
    if (k.fmt == fmt && k.modifier == modifier) {
      if (why) *why = k.why;
      return k.ok;
    }
  Importable k{fmt, modifier, false, {}};
  if (!dmaBufExt_ || phys_ == VK_NULL_HANDLE) {
    k.why = "no VK_EXT_image_drm_format_modifier";
  } else {
    /* in the format's list, one plane, with what importImage's image is made for: sampled and copied from */
    VkDrmFormatModifierPropertiesListEXT ml{VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_EXT};
    VkFormatProperties2 fp{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2};
    fp.pNext = &ml;
    vkGetPhysicalDeviceFormatProperties2(phys_, fmt, &fp);
    std::vector<VkDrmFormatModifierPropertiesEXT> ms(ml.drmFormatModifierCount);
    ml.pDrmFormatModifierProperties = ms.data();
    vkGetPhysicalDeviceFormatProperties2(phys_, fmt, &fp);
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
    const bool listed = std::any_of(ms.begin(), ms.begin() + ml.drmFormatModifierCount, [&](const VkDrmFormatModifierPropertiesEXT &m) {
      return m.drmFormatModifier == modifier && m.drmFormatModifierPlaneCount == 1 && (m.drmFormatModifierTilingFeatures & need) == need;
    });
    if (!listed) {
      k.why = "modifier " + modifierName(modifier) + " is not among this card's " + std::to_string(ml.drmFormatModifierCount) +
              " for " + vkFormatName(fmt);
    } else {
      /* and the image as vkCreateImage is asked for it, with DMA-BUF memory */
      VkPhysicalDeviceImageDrmFormatModifierInfoEXT drm{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_DRM_FORMAT_MODIFIER_INFO_EXT};
      drm.drmFormatModifier = modifier;
      drm.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
      VkPhysicalDeviceExternalImageFormatInfo extInfo{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
      extInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
      extInfo.pNext = &drm;
      VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
      info.pNext = &extInfo;
      info.format = fmt;
      info.type = VK_IMAGE_TYPE_2D;
      info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
      info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
      VkExternalImageFormatProperties ext{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
      VkImageFormatProperties2 props{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
      props.pNext = &ext;
      const VkResult r = vkGetPhysicalDeviceImageFormatProperties2(phys_, &info, &props);
      const VkExternalMemoryProperties &em = ext.externalMemoryProperties;
      if (r != VK_SUCCESS) k.why = std::string("the image query says ") + vkResultName(r);
      else if (!(em.compatibleHandleTypes & VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT) ||
               !(em.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT))
        k.why = "DMA-BUF is not importable for that image";
      else k.ok = true;
    }
  }
  importable_.push_back(k);
  if (why) *why = k.why;
  return k.ok;
}

bool VkDev::canImport(const GpuFrame &f, VkFormat *fmt, std::string *err) const {
  if (!dmaBufExt_) {
    setErr("la GPU no tiene VK_EXT_external_memory_dma_buf / VK_EXT_image_drm_format_modifier", err);
    return false;
  }
  static const VkFormat tryFmt[] = {vkFormatFor(f.fourcc), VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
  std::string motivo;
  for (VkFormat cand : tryFmt) {
    if (cand == VK_FORMAT_UNDEFINED) continue;
    /* To ASK for capabilities other structures are used (the validation layer says so):
       VkPhysicalDeviceExternalImageFormatInfo and VkPhysicalDeviceImageDrmFormatModifierInfoEXT. The ones of
       VkExternalMemoryImageCreateInfo and the modifier list are only for creating the image. */
    VkPhysicalDeviceExternalImageFormatInfo extInfo{};
    extInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
    extInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
    VkPhysicalDeviceImageDrmFormatModifierInfoEXT drm{};
    drm.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_DRM_FORMAT_MODIFIER_INFO_EXT;
    drm.drmFormatModifier = f.modifier;
    drm.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    extInfo.pNext = &drm;
    VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
    info.format = cand;
    info.type = VK_IMAGE_TYPE_2D;
    info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    info.pNext = &extInfo;
    VkExternalImageFormatProperties ext{};
    ext.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;
    VkImageFormatProperties2 props{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
    props.pNext = &ext;
    VkResult r = vkGetPhysicalDeviceImageFormatProperties2(phys_, &info, &props);
    if (r != VK_SUCCESS) {
      if (motivo.empty())
        motivo = std::string(vkFormatName(cand)) + ": " + vkResultName(r);
      continue;
    }
    const VkExternalMemoryHandleTypeFlags okTipos = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;   /* (3.5.14) what is imported */
    if (!(ext.externalMemoryProperties.compatibleHandleTypes & okTipos)) {
      if (motivo.empty()) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "0x%x", static_cast<unsigned>(ext.externalMemoryProperties.compatibleHandleTypes));
        motivo = std::string(vkFormatName(cand)) + ": handles compatibles " + buf;
      }
      continue;
    }
    if (fmt) *fmt = cand;
    return true;
  }
  setErr("esta GPU no puede importar el fotograma (fourcc " + std::string(fourccText(f.fourcc)) + " modificador " +
         modifierName(f.modifier) + (motivo.empty() ? "" : ", " + motivo) + ")", err);
  return false;
}

bool VkDev::importImage(const GpuFrame &f, VkImg &out, std::string *err, bool exigirConsulta) {
  if (!ok()) return false;
  if (f.fd < 0) {
    setErr("el fotograma no trae DMA-BUF", err);
    return false;
  }
  VkFormat fmt = VK_FORMAT_UNDEFINED;
  if (exigirConsulta) {
    if (!canImport(f, &fmt, err)) return false;
  } else {
    fmt = vkFormatFor(f.fourcc);
    if (fmt == VK_FORMAT_UNDEFINED) fmt = VK_FORMAT_B8G8R8A8_UNORM;
  }

  /* (3.5.14) DMA-BUF alone, the handle the card reports for these images (VUID-VkImageCreateInfo-pNext-00990), and the
     plane's size left to the driver, as the spec asks (VUID-VkImageDrmFormatModifierExplicitCreateInfoEXT-size-02267) */
  VkExternalMemoryImageCreateInfo emi{};
  emi.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
  emi.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;

  VkSubresourceLayout lay{};
  lay.offset = (VkDeviceSize)f.offset;
  lay.rowPitch = (VkDeviceSize)f.stride;
  lay.size = 0;
  VkImageDrmFormatModifierExplicitCreateInfoEXT ex{};
  ex.sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT;
  ex.drmFormatModifier = f.modifier;
  ex.drmFormatModifierPlaneCount = 1;
  ex.pPlaneLayouts = &lay;

  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.pNext = &ex;
  ex.pNext = &emi;
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = fmt;
  ii.extent = {(uint32_t)f.w, (uint32_t)f.h, 1};
  ii.mipLevels = 1;
  ii.arrayLayers = 1;
  ii.samples = VK_SAMPLE_COUNT_1_BIT;
  ii.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
  ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkResult r = vkCreateImage(device_, &ii, nullptr, &out.img);
  if (r != VK_SUCCESS) {
    setErr(std::string("vkCreateImage (DMA-BUF): ") + vkResultName(r) + " · fourcc " + fourccText(f.fourcc) +
           " · " + modifierName(f.modifier), err);
    out.img = VK_NULL_HANDLE;
    return false;
  }
  out.w = f.w;
  out.h = f.h;
  out.imported = true;

  /* The real size of the DMA-BUF buffer comes from the fd itself (PRIME ones carry st_size). */
  VkDeviceSize size = (VkDeviceSize)f.stride * (VkDeviceSize)f.h + (VkDeviceSize)f.offset;
  struct stat st;
  if (::fstat(f.fd, &st) == 0 && st.st_size > 0) size = (VkDeviceSize)st.st_size;

  /* Image requirements: with modifier tiling the "2" variant has to be used, and a DMA-BUF's memory almost always has to be
     a dedicated allocation. */
  VkImageMemoryRequirementsInfo2 mri{VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2};
  mri.image = out.img;
  VkMemoryDedicatedRequirements ded{};
  ded.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS;
  VkMemoryRequirements2 memReq2{};
  memReq2.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2;
  memReq2.pNext = &ded;
  vkGetImageMemoryRequirements2(device_, &mri, &memReq2);
  const VkMemoryRequirements &req = memReq2.memoryRequirements;
  uint32_t memType = 0;
  if (req.memoryTypeBits) {
    uint32_t bits = req.memoryTypeBits;
    while (!(bits & 1u)) {
      bits >>= 1;
      memType++;
    }
  }

  std::string probados;
  r = allocImportFd(device_, out, size, memType, f.fd,
                    ded.prefersDedicatedAllocation || ded.requiresDedicatedAllocation, &probados);
  if (r != VK_SUCCESS) {
    setErr(std::string("vkAllocateMemory del DMA-BUF: ") + vkResultName(r) + " (tamaño " + std::to_string(size) +
               " · tipo de memoria " + std::to_string(memType) + " · dedicada " +
               std::to_string(ded.requiresDedicatedAllocation ? 1 : 0) + " · " + probados + ")", err);
    vkDestroyImage(device_, out.img, nullptr);
    out.img = VK_NULL_HANDLE;
    out.mem = VK_NULL_HANDLE;
    return false;
  }
  VKTRY(vkBindImageMemory(device_, out.img, out.mem, 0));

  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = out.img;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = fmt;
  vi.components = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                   VK_COMPONENT_SWIZZLE_IDENTITY};
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VKTRY(vkCreateImageView(device_, &vi, nullptr, &out.view));
  return true;
}

/* Second attempt: import the DMA-BUF without telling the driver the modifier (OPTIMAL tiling). NVIDIA's drivers do not
   recognise the modifier KWin publishes, but sometimes accept the fd this way. */
bool VkDev::importImageImplicit(const GpuFrame &f, VkImg &out, std::string *info, std::string *err) {
  if (!ok() || f.fd < 0) {
    setErr("no hay DMA-BUF que importar", err);
    return false;
  }
  VkFormat fmt = vkFormatFor(f.fourcc);
  if (fmt == VK_FORMAT_UNDEFINED) fmt = VK_FORMAT_B8G8R8A8_UNORM;

  VkExternalMemoryImageCreateInfo emi{};
  emi.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
  emi.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;   /* (3.5.14) as in importImage */
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.pNext = &emi;
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = fmt;
  ii.extent = {(uint32_t)f.w, (uint32_t)f.h, 1};
  ii.mipLevels = 1;
  ii.arrayLayers = 1;
  ii.samples = VK_SAMPLE_COUNT_1_BIT;
  ii.tiling = VK_IMAGE_TILING_OPTIMAL;
  ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkResult r = vkCreateImage(device_, &ii, nullptr, &out.img);
  if (r != VK_SUCCESS) {
    out.img = VK_NULL_HANDLE;
    setErr(std::string("vkCreateImage (DMA-BUF sin modificador): ") + vkResultName(r), err);
    return false;
  }
  out.w = f.w;
  out.h = f.h;
  out.imported = true;

  VkImageMemoryRequirementsInfo2 mri{VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2};
  mri.image = out.img;
  VkMemoryDedicatedRequirements ded{};
  ded.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS;
  VkMemoryRequirements2 memReq2{};
  memReq2.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2;
  memReq2.pNext = &ded;
  vkGetImageMemoryRequirements2(device_, &mri, &memReq2);
  const VkMemoryRequirements &req = memReq2.memoryRequirements;
  uint32_t memType = 0;
  if (req.memoryTypeBits) {
    uint32_t bits = req.memoryTypeBits;
    while (!(bits & 1u)) {
      bits >>= 1;
      memType++;
    }
  }
  VkDeviceSize size = (VkDeviceSize)f.stride * (VkDeviceSize)f.h + (VkDeviceSize)f.offset;
  struct stat st;
  if (::fstat(f.fd, &st) == 0 && st.st_size > 0) size = (VkDeviceSize)st.st_size;
  if (req.size > size) size = req.size;

  std::string probados2;
  r = allocImportFd(device_, out, size, memType, f.fd, true, &probados2);
  if (info)
    *info += "intento sin modificador: vkAllocateMemory -> " + std::string(vkResultName(r)) + " (tamaño " +
             std::to_string(size) + " · tipo " + std::to_string(memType) + " · bits de tipo 0x" +
             [&] { char b[16]; std::snprintf(b, sizeof b, "%x", req.memoryTypeBits); return std::string(b); }() +
             " · dedicada " + std::to_string(ded.requiresDedicatedAllocation ? 1 : 0) + " · " + probados2 + ")\n";
  if (r != VK_SUCCESS) {
    setErr(std::string("vkAllocateMemory (DMA-BUF sin modificador): ") + vkResultName(r), err);
    vkDestroyImage(device_, out.img, nullptr);
    out.img = VK_NULL_HANDLE;
    out.mem = VK_NULL_HANDLE;
    return false;
  }
  if (vkBindImageMemory(device_, out.img, out.mem, 0) != VK_SUCCESS) {
    setErr("vkBindImageMemory del DMA-BUF sin modificador falló", err);
    vkDestroyImage(device_, out.img, nullptr);
    vkFreeMemory(device_, out.mem, nullptr);
    out = VkImg{};
    return false;
  }
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = out.img;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = fmt;
  vi.components = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                   VK_COMPONENT_SWIZZLE_IDENTITY};
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (vkCreateImageView(device_, &vi, nullptr, &out.view) != VK_SUCCESS) {
    setErr("no se pudo crear la vista de la imagen importada", err);
    vkDestroyImage(device_, out.img, nullptr);
    vkFreeMemory(device_, out.mem, nullptr);
    out = VkImg{};
    return false;
  }
  return true;
}

bool VkDev::createImage(int w, int h, VkFormat f, VkImageUsageFlags usage, VkImg &out, std::string *err) {
  if (!ok()) return false;
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = f;
  ii.extent = {(uint32_t)w, (uint32_t)h, 1};
  ii.mipLevels = 1;
  ii.arrayLayers = 1;
  ii.samples = VK_SAMPLE_COUNT_1_BIT;
  ii.tiling = VK_IMAGE_TILING_OPTIMAL;
  ii.usage = usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VKTRY(vkCreateImage(device_, &ii, nullptr, &out.img));
  out.w = w;
  out.h = h;
  out.imported = false;

  VkMemoryRequirements req{};
  vkGetImageMemoryRequirements(device_, out.img, &req);
  VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  mai.allocationSize = req.size;
  bool done = false;
  vkGetPhysicalDeviceMemoryProperties(phys_, &memProps_);
  for (uint32_t i = 0; i < memProps_.memoryTypeCount; i++) {
    if (!(req.memoryTypeBits & (1u << i))) continue;
    if ((memProps_.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) == 0) continue;
    mai.memoryTypeIndex = i;
    done = true;
    break;
  }
  if (!done) {
    for (uint32_t i = 0; i < memProps_.memoryTypeCount; i++) {
      if (!(req.memoryTypeBits & (1u << i))) continue;
      mai.memoryTypeIndex = i;
      done = true;
      break;
    }
  }
  if (!done) {
    setErr("no hay tipo de memoria para la imagen", err);
    return false;
  }
  VKTRY(vkAllocateMemory(device_, &mai, nullptr, &out.mem));
  VKTRY(vkBindImageMemory(device_, out.img, out.mem, 0));
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = out.img;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = f;
  vi.components = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                   VK_COMPONENT_SWIZZLE_IDENTITY};
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VKTRY(vkCreateImageView(device_, &vi, nullptr, &out.view));
  return true;
}

bool VkDev::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, VkBuffer &buf,
                         VkDeviceMemory &mem, std::string *err) {
  if (!ok()) return false;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = size;
  bi.usage = usage;
  bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  VKTRY(vkCreateBuffer(device_, &bi, nullptr, &buf));
  VkMemoryRequirements req{};
  vkGetBufferMemoryRequirements(device_, buf, &req);
  VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  mai.allocationSize = req.size;
  vkGetPhysicalDeviceMemoryProperties(phys_, &memProps_);
  bool done = false;
  for (uint32_t i = 0; i < memProps_.memoryTypeCount; i++) {
    if (!(req.memoryTypeBits & (1u << i))) continue;
    if ((memProps_.memoryTypes[i].propertyFlags & props) != props) continue;
    mai.memoryTypeIndex = i;
    done = true;
    break;
  }
  if (!done) {
    setErr("no hay tipo de memoria para el búfer", err);
    vkDestroyBuffer(device_, buf, nullptr);
    buf = VK_NULL_HANDLE;
    return false;
  }
  VKTRY(vkAllocateMemory(device_, &mai, nullptr, &mem));
  VKTRY(vkBindBufferMemory(device_, buf, mem, 0));
  return true;
}

bool VkDev::uploadBytes(const void *data, VkDeviceSize n, VkBuffer &buf, VkDeviceMemory &mem, std::string *err) {
  if (!ok()) return false;
  if (!createBuffer(n, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, buf, mem, err))
    return false;
  void *p = nullptr;
  VKTRY(vkMapMemory(device_, mem, 0, n, 0, &p));
  std::memcpy(p, data, (size_t)n);
  vkUnmapMemory(device_, mem);
  return true;
}

bool VkDev::ensurePool(uint32_t sets, std::string *err) {
  if (descPool_ != VK_NULL_HANDLE) return true;
  VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16},
                                  {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pi.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
  pi.maxSets = sets;
  pi.poolSizeCount = 2;
  pi.pPoolSizes = sizes;
  VKTRY(vkCreateDescriptorPool(device_, &pi, nullptr, &descPool_));
  return true;
}

VkCommandBuffer VkDev::beginOneTime(std::string *err) {
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = cmdPool_;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1;
  VkCommandBuffer cb = VK_NULL_HANDLE;
  if (vkAllocateCommandBuffers(device_, &ai, &cb) != VK_SUCCESS) {
    setErr("no se pudo reservar el búfer de comandos", err);
    return VK_NULL_HANDLE;
  }
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  if (vkBeginCommandBuffer(cb, &bi) != VK_SUCCESS) {
    setErr("vkBeginCommandBuffer falló", err);
    return VK_NULL_HANDLE;
  }
  (void)err;
  return cb;
}

bool VkDev::endOneTime(VkCommandBuffer cb, std::string *err) {
  if (cb == VK_NULL_HANDLE) return false;
  if (vkEndCommandBuffer(cb) != VK_SUCCESS) {
    setErr("vkEndCommandBuffer falló", err);
    return false;
  }
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cb;
  if (vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS) {
    setErr("vkQueueSubmit falló", err);
    return false;
  }
  VkResult r = vkQueueWaitIdle(queue_);
  vkFreeCommandBuffers(device_, cmdPool_, 1, &cb);
  if (r != VK_SUCCESS) {
    setErr(std::string("vkQueueWaitIdle: ") + vkResultName(r), err);
    return false;
  }
  return true;
}
