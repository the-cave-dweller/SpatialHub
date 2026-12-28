/* spatialhub_layer.cpp — SpatialHub's Vulkan layer that finds the depth the game gives DLSS (v1.13: phase 1, finding it; phase
   2, sharing it live with the viewer).

   Rodolfo: «I actually want my users to be able to use this without neural forge, just with the game dlss itself». The
   depth network guesses; the game has it exact, and DLSS gets it on each frame. With Proton, DLSS runs as CUDA kernels
   launched through Vulkan (`vkCmdCuLaunchKernelNVX`, VK_NVX_binary_import), and for each image those kernels read it first
   asks the driver for a number (`vkGetImageViewHandleNVX`, VK_NVX_image_view_handle). This layer looks at both: among the
   images whose number appears in a launch's parameters, the one with a depth format (D16/D24/D32) is the game's. For DLSS
   it is its only input of that format.

   MEASURED in Cyberpunk (phase 1): DLSS asks for a number for a 1920x1080 D32_SFLOAT image, the render size; its launches'
   parameters do not name it as expected (they come in CUDA's «extras» list, with `extraCount` = 1), so the LAST depth image
   DLSS asked a number for is taken. Copied like that, it comes out bit by bit identical to the one in Neural Forge's dump
   of the same frame.

   Phase 1: a log and, on request, ONE frame in a file (to compare).
   Phase 2: each frame, the depth to the shared memory the viewer reads (capa/protocolo.h). The game's card writes it
   straight into that memory (VK_EXT_external_memory_host, which the layer turns on when the device is created), in DLSS's
   own command buffer; the game's CPU does not touch it. Only while the viewer says it reads it (its heartbeat, less than 2
   s old): without the 3D on, the game pays nothing.
   ODYSSEYVK_COMPARTIR=0 turns it off.

   Phase 3 (probe, ODYSSEYVK_CAPA_SONDA=1): when dumping, DLSS's colour images and the presented frame (with the HUD) too.
   Phase 3b, with the same probe: the render targets (vkCmdBeginRendering) of each vkCmdDraw*, to find the image where the
   game draws the HUD. On dumping a «window» opens until the next present: each drawing with a target is noted in the log
   ([destinos]) and those of the output resolution are copied (destino-<pid>-<n>.raw + .json with its order, draws and
   clear). ODYSSEYVK_CAPA_DESTINOS_TRAS=<n> (workshop, without DLSS) opens it at present n.

   Phase 3c, whenever it is shared (ODYSSEYVK_HUD=0 removes it): THE HUD MASK. At the end of the drawing whose target is the
   HUD's image (the only colour one at the output resolution, RGBA8, cleared to (0,0,0,0), whole and without depth: MEASURED
   in phase 3b), that image is reduced on the game's card to 960x540 (two vkCmdBlitImage to half) and copied to the shared
   memory's HUD slots (protocolo.h, version 2). The viewer puts on the screen plane what its alpha marks.
   ODYSSEYVK_CAPA_HUD_PRUEBA=1 (workshop) takes any large target as the HUD and creates the shared memory without DLSS.

   It is turned on per game, like MangoHud or Neural Forge: with `ODYSSEYVK=1` in the launch options (the manifest declares
   it an implicit layer with that variable; ODYSSEYVK_DISABLE=1 removes it). Without it, it is not loaded.
   (4.0) Except for the frames of a game drawn on another card than the desktop's (direct_present.h), which only this layer can
   take straight to the viewer: where the game's switch has the layer off, `spatialhub game` loads it with
   SPATIALHUB_LAYER_BRIDGE=1 and it does that and nothing else (see «bridge only»).
     - log:       /tmp/odysseyvk-capa-<uid>/capa-<pid>.log
     - dump:      touch /tmp/odysseyvk-capa-<uid>/volcar   (looked at once per second) or
       ODYSSEYVK_CAPA_VOLCAR_TRAS=<seconds> since DLSS's first launch
     - output:    /tmp/odysseyvk-capa-<uid>/profundidad-<n>.r32f + .json (device depth in float32, the top row first;
       D16/D24 divided by their maximum)

   Shortcuts of the trial (noted for phase 2): the copy is recorded right before the launch that reads the depth, with wide
   memory barriers and the GENERAL layout (NVIDIA's driver does not look at layouts; in phase 2 the real one is kept track
   of); TRANSFER_SRC is added to depth images when they are created (as Neural Forge does); and the dump waits for the queue
   once (vkQueueWaitIdle), a one-frame stutter when requested. */
#include "../src/neural_fovea_mode.h"
#include <vulkan/vk_layer.h>
#include <vulkan/vulkan.h>
/* (2.0) vkGetImageViewHandle64NVX came with VK_NVX_image_view_handle's version 3: older headers (Ubuntu 24.04's 1.3.275) do not declare it.
   It is asked of the driver by its name, so the type is enough to build it there too */
#if !defined(VK_NVX_IMAGE_VIEW_HANDLE_SPEC_VERSION) || VK_NVX_IMAGE_VIEW_HANDLE_SPEC_VERSION < 3
typedef uint64_t(VKAPI_PTR *PFN_vkGetImageViewHandle64NVX)(VkDevice device, const VkImageViewHandleInfoNVX *pInfo);
#endif

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <cstddef>

#include <algorithm>
#include <atomic>
#include <thread>
#include <condition_variable>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "anticheat.h"
#include "process_role.h"
#include "depth_timeline.h"
#include "feature_guard.h"
#include "depth_device.h"
#include "reflex_state.h"
#include "crash_timeline.h"   /* (3.0.56) Smoke's timeline of the game session, for when a game dies */
#include "neural_plugin.h"
#include "../src/neural_model.h"
#include "../src/neural_offload_choice.h"
#include "../src/offload.h"
#include "protocolo.h"
#include "present_map.h"   /* (3.5.6) Neural Forge's present numbers to the viewer */
#include "direct_upload_vk.h"

#define EXPORTA extern "C" __attribute__((visibility("default")))

namespace {
/* (v1.18) the count of MAKO's frame generation: see the counter, at the end */
extern std::atomic<uint32_t> g_modoPresenta;   /* (v1.27) how the game presents: see contarReal */
void contarReal(uint64_t reflexSignal, uint64_t frames, uint64_t renderWork);

std::mutex g_mx;

/* ---------- log ---------- */
std::string carpeta() {
  static const std::string c = "/tmp/odysseyvk-capa-" + std::to_string((long)getuid());
  return c;
}
/* the probe's dumps (phase 3) weigh hundreds of MB: they go to the disk, not to /tmp (which is RAM) */
std::string carpetaVolcados();
FILE *g_log = nullptr;
bool sonda();
bool inerte();   /* (v1.18) the game carries anticheat, or (3.1.2) this process is a launcher or helper: the layer does nothing (see «inert») */
bool bridgeOnly();   /* (4.0) loaded for the frames straight to the viewer alone: every other feature is off (see «bridge only») */
int modoUso();   /* (v1.18) ODYSSEYVK_PROF_USO: see «the depth by use» */
/* (v1.18) No game may write a line per frame (Rodolfo: «asegurate de que ningun juego pueda escribir una linea por
   cuadro»). MEASURED in Raji, 27 Nov: a line that came out on each frame gave 16,000 lines (3 MB) in 8 minutes and 10 MB
   after 20, in /tmp (which is memory) and with one write per frame in the game's thread. The limit goes here, at the log's
   only exit, and not in each call: that way it is valid for the lines added later too. Each line of the code (its format)
   has its quota: kRafaga in a row and then one every kCada seconds, with how many were silenced in between; the first time
   one is silenced, it is said. And the whole file, kTopeArchivo at most. With the probe (ODYSSEYVK_CAPA_SONDA=1, the
   workshop, which dumps hundreds of lines on purpose) only the file's limit counts */
constexpr double kRafaga = 60.0, kCada = 10.0;
constexpr long kTopeArchivo = 4L << 20;
struct Cupo {
  double fichas = kRafaga, t = -1.0;
  long calladas = 0;
  bool avisada = false;
};
void anota(const char *fmt, ...) {
  static std::mutex mx;   /* only for the log: nothing that takes another lock is called */
  static std::unordered_map<const char *, Cupo> cupos;
  static long escrito = 0;
  static bool lleno = false;
  std::lock_guard<std::mutex> g(mx);
  if (lleno) return;
  long calladas = 0;
  bool avisar = false;
  if (!sonda()) {
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    Cupo &c = cupos[fmt];
    if (c.t >= 0.0) c.fichas = std::min(kRafaga, c.fichas + (t - c.t) / kCada);
    c.t = t;
    if (c.fichas < 1.0) {
      if (c.calladas++ == 0 && !c.avisada) c.avisada = avisar = true;
      if (!avisar) return;
    } else {
      c.fichas -= 1.0;
      calladas = c.calladas;
      c.calladas = 0;
    }
  }
  if (!g_log) {
    mkdir(carpeta().c_str(), 0700);
    const std::string r = carpeta() + "/capa-" + std::to_string((long)getpid()) + ".log";
    g_log = std::fopen(r.c_str(), "a");
    if (!g_log) return;
    setvbuf(g_log, nullptr, _IOLBF, 0);
    const long ya = std::ftell(g_log);   /* in «a» mode a repeated pid's file already brings its own */
    escrito = ya > 0 ? ya : 0;
  }
  int n = 0;
  if (avisar) {
    /* the first one silenced: which one it is, to know which line repeats so much */
    std::string cual(fmt);
    if (cual.size() > 70) cual = cual.substr(0, 70) + "...";
    n = std::fprintf(g_log, "[registro] esta linea se repite demasiado: desde ahora una cada %.0f s, con cuantas se "
                            "callaron: %s\n", kCada, cual.c_str());
  } else {
    va_list ap;
    va_start(ap, fmt);
    n = std::vfprintf(g_log, fmt, ap);
    va_end(ap);
    if (calladas > 0) n += std::fprintf(g_log, " · (y %ld como esta calladas)", calladas);
    n += std::fputc('\n', g_log) == EOF ? 0 : 1;
  }
  escrito += n > 0 ? n : 0;
  if (escrito >= kTopeArchivo) {
    std::fprintf(g_log, "[registro] lleno (%ld MB): no se apunta nada mas en este juego\n", kTopeArchivo >> 20);
    lleno = true;
  }
}

double ahora() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/* ---------- dispatch tables ---------- */
inline void *llave(const void *h) { return *(void *const *)h; }

struct Instancia {
  VkInstance inst = VK_NULL_HANDLE;
  PFN_vkGetInstanceProcAddr gipa = nullptr;
  bool hostCore11 = true, hostInstanceCaps = false;
  PFN_vkDestroyInstance destroy = nullptr;
  PFN_vkGetPhysicalDeviceMemoryProperties memProps = nullptr;
  PFN_vkGetPhysicalDeviceProperties props = nullptr;
  PFN_vkGetPhysicalDeviceProperties2 props2 = nullptr;
  PFN_vkEnumerateDeviceExtensionProperties enumExt = nullptr;
};
std::unordered_map<void *, Instancia> g_inst;

/* The PCI address of the device the game actually opened, regardless of the launcher's filters. */
std::string physicalDevicePci(const Instancia *inst, VkPhysicalDevice device) {
  if (!inst->props2 || !inst->enumExt) return {};
  uint32_t count = 0;
  if (inst->enumExt(device, nullptr, &count, nullptr) != VK_SUCCESS || !count) return {};
  std::vector<VkExtensionProperties> extensions(count);
  if (inst->enumExt(device, nullptr, &count, extensions.data()) != VK_SUCCESS) return {};
  const auto hasPci = [](const VkExtensionProperties &ext) { return std::strcmp(ext.extensionName, VK_EXT_PCI_BUS_INFO_EXTENSION_NAME) == 0; };
  if (std::none_of(extensions.begin(), extensions.begin() + count, hasPci)) return {};
  VkPhysicalDevicePCIBusInfoPropertiesEXT pci{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PCI_BUS_INFO_PROPERTIES_EXT};
  VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
  props.pNext = &pci;
  inst->props2(device, &props);
  char address[32];
  std::snprintf(address, sizeof address, "%04x:%02x:%02x.%x", pci.pciDomain, pci.pciBus, pci.pciDevice, pci.pciFunction);
  return address;
}

struct Imagen {
  VkFormat formato;
  uint32_t w, h;
  VkSampleCountFlagBits muestras;
  VkImageUsageFlags uso = 0;
  VkImageCreateFlags flags = 0;   /* (v1.13) for the log: SPARSE, ALIAS... */
};
struct Vista {
  VkImage img;
  VkFormat formato;
};
struct Pendiente {
  VkCommandBuffer cb;
  VkBuffer buf;
  VkDeviceMemory mem;
  uint32_t w, h;
  VkFormat formato;
  bool color = false;          /* phase 3 (probe): a colour image of DLSS's, not the depth */
  uint32_t bpp = 4, uso = 0, descriptores = 0;
  const char *tipo = nullptr;  /* "destino": a render target (phase 3b); nullptr = DLSS's colour */
  std::string extra;           /* more fields for its .json (already with their comma in front) */
};

/* phase 3b (probe): each drawing with a target (from vkCmdBeginRendering to vkCmdEndRendering) */
struct Ambito {
  std::vector<VkImage> colores;
  std::vector<int> cargas;                /* each one's VkAttachmentLoadOp */
  std::vector<VkClearColorValue> limpia;
  bool conProf = false, reanuda = false, suspende = false;
  uint32_t w = 0, h = 0;
  long dibujos = 0;
};
struct CbSonda {
  bool trasDlss = false;   /* a DLSS launch has already been recorded in this command buffer */
  Ambito actual;
};

/* (2.6.31) the optional neural rendering plugin: see neural_hook.h. nullptr unless SPATIALHUB_NEURAL=1 and the plugin loads */
struct NeuralDevice;
struct MotionExport;   /* (3.1.4) the game's motion vectors to Weft: see motion_export.h */

struct Dispositivo {
  NeuralDevice *neural = nullptr;
  VkDevice dev = VK_NULL_HANDLE;
  VkPhysicalDevice fisico = VK_NULL_HANDLE;
  Instancia *inst = nullptr;
  PFN_vkGetDeviceProcAddr gdpa = nullptr;
  PFN_vkDestroyDevice destroy = nullptr;
  PFN_vkCreateImage createImage = nullptr;
  PFN_vkDestroyImage destroyImage = nullptr;
  PFN_vkCreateImageView createView = nullptr;
  PFN_vkDestroyImageView destroyView = nullptr;
  PFN_vkGetImageViewHandleNVX handle32 = nullptr;
  PFN_vkGetImageViewHandle64NVX handle64 = nullptr;
  PFN_vkCmdCuLaunchKernelNVX cuLaunch = nullptr;
  PFN_vkQueueSubmit submit = nullptr;
  PFN_vkQueueSubmit2 submit2 = nullptr;
  PFN_vkQueueSubmit2KHR submit2khr = nullptr;
  PFN_vkQueueWaitIdle waitIdle = nullptr;
  PFN_vkCreateBuffer createBuffer = nullptr;
  PFN_vkDestroyBuffer destroyBuffer = nullptr;
  PFN_vkGetBufferMemoryRequirements bufReqs = nullptr;
  PFN_vkAllocateMemory alloc = nullptr;
  PFN_vkFreeMemory free = nullptr;
  PFN_vkBindBufferMemory bind = nullptr;
  PFN_vkMapMemory map = nullptr;
  PFN_vkUnmapMemory unmap = nullptr;
  PFN_vkCmdPipelineBarrier barrier = nullptr;
  PFN_vkCmdCopyImageToBuffer copyImgBuf = nullptr;
  PFN_vkCmdCopyBuffer copyBuf = nullptr;
  PFN_vkCmdUpdateBuffer updateBuf = nullptr;
  PFN_vkCmdEndRenderPass endRenderPass = nullptr;
  VkImage ultimaCreada = VK_NULL_HANDLE;   /* only for ODYSSEYVK_CAPA_PRUEBA */
  PFN_vkDeviceWaitIdle devWaitIdle = nullptr;
  PFN_vkGetMemoryHostPointerPropertiesEXT hostPtrProps = nullptr;
  VkDeviceSize alineacionHost = 4096;
  bool hostUpload = false;

  /* phase 2: the memory shared with the viewer */
  int shmFd = -1;
  uint8_t *shm = nullptr;
  size_t shmTam = 0;
  VkBuffer shmBuf = VK_NULL_HANDLE;
  VkDeviceMemory shmMem = VK_NULL_HANDLE;
  uint32_t shmW = 0, shmH = 0;
  VkFormat shmFmt = VK_FORMAT_UNDEFINED;
  /* (v1.18) a new measure of the depth, while it holds (see medidaNueva) */
  uint32_t nuevaW = 0, nuevaH = 0;
  VkFormat nuevaFmt = VK_FORMAT_UNDEFINED;
  double nuevaDesde = -1.0;
  uint64_t seq = 0;
  double ultimaCopia = 0.0;
  long copias = 0;
  bool shmFallo = false, latidoVisto = false;

  std::unordered_map<VkImage, Imagen> imagenes;
  std::unordered_map<VkImageView, Vista> vistas;
  std::unordered_map<uint64_t, VkImageView> numeros;   /* NVX number -> view */
  std::unordered_set<uint32_t> numeros32;              /* to look at the parameters fast */
  long pedidos = 0, lanzamientos = 0, conProfundidad = 0, detallados = 0;
  double primerLanzamiento = 0.0, ultimaMirada = 0.0, ultimoResumen = 0.0;
  bool armado = false, autoHecho = false;
  int volcados = 0;
  std::vector<Pendiente> pendientes;
  std::unordered_set<VkImage> vistasDeProfundidad;     /* depth images DLSS has read */
  /* the last depth image DLSS asked a number for (MEASURED in Cyberpunk: 1920x1080 D32_SFLOAT, the render size, several
   times on changing scene) */
  VkImage ultimaPedida = VK_NULL_HANDLE;   /* only to know the render size: it is NOT copied (see elegirProfundidad) */
  /* (v1.13) the depth that is copied: of the depth images DLSS asked a number for, the one the game used most recently as a
   depth target (in
     `usoComoProfundidad`, the present number) */
  std::unordered_set<VkImage> profundidadesDlss;
  std::unordered_map<VkImage, long> usoComoProfundidad;
  /* (v1.44) the pair a game alternates, one depth image per frame (see copiaPorUso): the other one, when it last won a
   frame, how many times the game has gone from one to the other in each of the last 8 frames, the one being drawn into now
   and in how many passes, and the passes of each one's last turn. And whether the card is NVIDIA's */
  VkImage profPair = VK_NULL_HANDLE, runImage = VK_NULL_HANDLE;
  long depthFrames = 0, pairWonAt = -100;
  int runPasses = 0, runSwitches = 0, switchesBy[8] = {}, pairsTold = 0;
  std::unordered_map<VkImage, int> lastRunPasses;
  bool nvidia = false;
  VkImage profElegida = VK_NULL_HANDLE;
  bool profAvisada = false;
  /* (v1.18) the ones already announced in the log. MEASURED in Raji, 27 Nov: the game alternates two depths, one per frame,
   and each change was noted:
     16,000 lines (3 MB) in 8 minutes, one write per frame in the game's thread */
  std::unordered_set<VkImage> profAnunciadas;
  /* phase 3 (probe): the colour images DLSS asked a number for, with the descriptor types (bit 1 = to read with a sampler,
   bit 3 = storage, the one it
     writes) */
  std::unordered_map<VkImage, uint32_t> colorDlss;
  int volcadosColor = 0, volcadosPresente = 0, autos = 0;
  double ultimoAuto = 0.0;
  /* phase 3 (probe): the frame being presented (with the HUD), copied in vkQueuePresentKHR */
  PFN_vkCreateSwapchainKHR createSwapchain = nullptr;
  PFN_vkGetSwapchainImagesKHR getSwapImages = nullptr;
  PFN_vkQueuePresentKHR present = nullptr;
#ifdef VK_NV_low_latency2
  PFN_vkSetLatencySleepModeNV setLatencyMode = nullptr;
  PFN_vkSetLatencyMarkerNV setMarker = nullptr;
#endif
  PFN_vkGetDeviceQueue getQueue = nullptr;
  PFN_vkGetDeviceQueue2 getQueue2 = nullptr;
  PFN_vkCreateCommandPool createPool = nullptr;
  PFN_vkDestroyCommandPool destroyPool = nullptr;
  PFN_vkAllocateCommandBuffers allocCb = nullptr;
  PFN_vkBeginCommandBuffer beginCb = nullptr;
  PFN_vkEndCommandBuffer endCb = nullptr;
  PFN_vkCreateSemaphore createSem = nullptr;
  PFN_vkDestroySemaphore destroySem = nullptr;
  bool hasReflexMode = false, hasReflexFrames = false;
  struct Swap {
    VkFormat fmt = VK_FORMAT_UNDEFINED;
    VkExtent2D ext{};
    bool copiable = false;
    reflexstate::Mode reflex = reflexstate::Unknown;
    reflexstate::Frames frames;
    std::vector<VkImage> imgs;
    ShLineage line{};   /* (3.5.6) its present count, as Neural Forge counts it (present_map.h) */
    bool bridged = false;   /* (3.5.6) the bridge takes it (direct_present.h): its presents are answered here, never passed down */
  };
  std::unordered_map<VkSwapchainKHR, Swap> swaps;
  std::unordered_map<VkQueue, uint32_t> familias;
  bool capturarPresente = false;
  long presentes = 0;
  PFN_vkSetDeviceLoaderData setLoaderData = nullptr;
  /* (3.2.34) the frames straight to the viewer (direct_present.h): what goes down when a swapchain is not the layer's */
  PFN_vkDestroySwapchainKHR destroySwapchain = nullptr;
  PFN_vkAcquireNextImageKHR acquireImage = nullptr;
  PFN_vkAcquireNextImage2KHR acquireImage2 = nullptr;
  PFN_vkReleaseSwapchainImagesEXT releaseImages = nullptr;
  PFN_vkWaitForPresentKHR waitForPresent = nullptr;
#ifdef VK_KHR_present_wait2
  PFN_vkWaitForPresent2KHR waitForPresent2 = nullptr;
#endif
  struct DirectState *direct = nullptr;
  long extrasVistos = 0;
  /* phase 3b (probe): the render targets, to find the image where the game draws the HUD. MEASURED (phase 3): DLSS's 4K
   output, copied on dumping, already
     had pieces of the HUD: the game draws it in an image of its own that shares memory with it. Its alpha would be the
     exact mask. */
  PFN_vkCmdBeginRendering beginRendering = nullptr, beginRenderingKHR = nullptr;
  /* (v1.18) the depth by use, without DLSS: see elegirPorUso */
  std::unordered_map<VkImage, int> pasadasCuadro;   /* drawing passes of each depth buffer in this frame */
  VkImage profUso = VK_NULL_HANDLE, profCandidata = VK_NULL_HANDLE;
  int candidataVeces = 0;
  int usoPasadas = 0;            /* those of the chosen one in the last counted frame */
  int usoLimpiezas = 0;          /* times the game cleared it in this frame */
  int usoLimpiezasAntes = -1;    /* and in the previous one (for the log) */
  long usoCopiadaEn = -1;        /* at which present it was last copied */
  long usoCopias = 0;
  double tLanzamiento = -10.0;   /* the last time DLSS gave a depth (not that it launched: see CmdCuLaunchKernelNVX) */
  double tUso = -10.0;           /* (v1.18) the last time the depth by use (the native one) had its own ready to copy */
  /* (v1.18) the names probe (ODYSSEYVK_CAPA_NOMBRES=1) */
  PFN_vkSetDebugUtilsObjectNameEXT ponNombre = nullptr;
  PFN_vkCmdDispatch despacha = nullptr;
  PFN_vkCmdDispatchIndirect despachaIndirecto = nullptr;
  PFN_vkCmdEndRendering endRendering = nullptr, endRenderingKHR = nullptr;
  PFN_vkCmdBeginRenderPass beginRenderPass = nullptr;
  PFN_vkCmdBeginRenderPass2 beginRenderPass2 = nullptr, beginRenderPass2KHR = nullptr;
  PFN_vkCmdDraw draw = nullptr;
  PFN_vkCmdDrawIndexed drawIndexed = nullptr;
  PFN_vkCmdDrawIndirect drawIndirect = nullptr;
  PFN_vkCmdDrawIndexedIndirect drawIndexedIndirect = nullptr;
  PFN_vkCmdDrawIndirectCount drawIndirectCount = nullptr, drawIndirectCountKHR = nullptr;
  PFN_vkCmdDrawIndexedIndirectCount drawIndexedIndirectCount = nullptr, drawIndexedIndirectCountKHR = nullptr;
  std::unordered_map<VkCommandBuffer, CbSonda> cbs;   /* the nodes are not deleted: the pointers to them are valid */
  /* the window: from a dump's DLSS launch until the next present each render target is noted and those of the output
   resolution are copied */
  bool ventana = false, ventanaTaller = false;
  long ventanaPresente = 0;
  double ventanaDesde = 0.0;
  int ventanaAmbitos = 0, ventanaCopias = 0;
  std::unordered_map<VkImage, int> ventanaCopiadas;
  int volcadosDestino = 0;
  long pasadasClasicas = 0;
  /* phase 3c: the HUD mask to the viewer (see protocolo.h, version 2). The HUD's image is reduced on the game's card in two
   steps to half (3840 -> 1920 -> 960:
     each point, the average of 4 x 4, so that a letter's thin stroke is not lost between two samples) and copied to the
     shared memory */
  /* the old shared regions (the depth changed size): they live until the device is closed */
  struct Retirada {
    int fd;
    uint8_t *shm;
    size_t tam;
    VkBuffer buf;
    VkDeviceMemory mem;
  };
  /* (v1.18) THE MIRROR, for the drivers that do not let the shared memory be imported (MEASURED with RADV, AMD's, on 28 Nov
   on a Radeon 610M: «no se pudo
     importar la memoria compartida en Vulkan»; its import of host memory only admits anonymous memory, and this is a file
     of /dev/shm). The card then writes in a normal driver buffer, with the same layout as the region (what is recorded in
     the game does not change), and a thread of the layer passes each whole frame to the real shared memory, in the
     protocol's order. It costs one CPU copy per frame (a few MB), in that thread and not in the game's.
     ODYSSEYVK_CAPA_ESPEJO=1 forces it (to test it where the import does work) */
  struct Espejo {
    uint8_t *de = nullptr, *a = nullptr;   /* the card's buffer, mapped · the shared memory */
    uint64_t huecos = 0, tamHueco = 0, hudInicio = 0, hudTamHueco = 0;
    std::atomic<bool> parar{false};
    std::atomic<long> pasados{0};
    std::thread hilo;
  };
  Espejo *espejo = nullptr;
  /* (3.0.24) Smoke over this device's own features (feature_guard.h): the depth copy, the HUD mask, the neural hook */
  fguard::Guard guard;
  uint64_t gamePci = 0;   // The physical device that owns this depth region.
  bool timelineWorked[fguard::kCount] = {};   /* (3.0.56) the first frame each feature worked in, noted in the timeline */
  bool timelineLost = false;
  /* (3.0.24) the depth's stop in the card's own memory (see grabarCompartida): one slot per shared slot, the same size as
     its data. VK_NULL_HANDLE while not made; `stageFailed` = it could not be made, the copy goes straight to the shared
     memory as before */
  VkBuffer stageBuf = VK_NULL_HANDLE;
  VkDeviceMemory stageMem = VK_NULL_HANDLE;
  uint64_t stageSlot = 0;
  bool stageFailed = false;
  uint32_t profHuecos = ODVK_PROF_HUECOS;   /* (3.5.6) the depth ring's slots (depthSlots): more in Neural Forge's two-GPU route */
  std::vector<Retirada> retiradas;
  double shmCreada = 0.0;
  /* (v1.13) what the game's card reads for us (the depth, the HUD layer, the probe) is not released until kAplazar presents
   after recording the read: see
     aplazarSiLeida */
  PFN_vkBindImageMemory2 bindImg2 = nullptr, bindImg2KHR = nullptr;
  std::unordered_map<VkImage, VkDeviceMemory> memoriaDe;   /* each image's memory (vkBindImageMemory*) */
  std::unordered_map<VkImage, long> leidaEn;               /* present at which we recorded the last read */
  std::unordered_map<VkDeviceMemory, long> memLeidaEn;
  struct Aplazado {
    VkImage img;
    VkDeviceMemory mem;
    const VkAllocationCallbacks *a;
    long desde;
  };
  std::vector<Aplazado> aplazados;
  long aplazadosTotal = 0;
  PFN_vkGetImageMemoryRequirements imgReqs = nullptr;
  PFN_vkBindImageMemory bindImg = nullptr;
  PFN_vkCmdBlitImage blit = nullptr;
  VkImage hudA = VK_NULL_HANDLE, hudB[ODVK_HUD_CAPAS]{};   /* 1920x1080 and one of 960x540 per layer, ours */
  VkDeviceMemory hudAMem = VK_NULL_HANDLE, hudBMem[ODVK_HUD_CAPAS]{};
  int hudCapa = 0;                      /* this frame's layer written last */
  long hudMarca = -1;                   /* the frame (presents) of that layer */
  int hudCapasCuadro = 0, hudCapasMaxVistas = 0;
  std::unordered_set<VkImage> hudVistas;   /* the images already noted as HUD (one line each) */
  bool hudFallo = false;
  uint64_t hudSeq = 0;
  double hudUltima = 0.0;
  double siguienteCopia = 0.0, hudSiguiente = 0.0;   /* (protocol v6) the turn of the next limited copy (tocaPorTope) */
  uint32_t topeVisto = 0;        /* (protocol v6) the last FPS limit the viewer asked for, for the log */
  VkImage hudImagen = VK_NULL_HANDLE;   /* the last one recognised as HUD (for the log) */
  long hudCopias = 0;
  int hudQuerido = -1;   /* (protocol v5) the last thing the viewer said (-1 = nothing yet) */
  uint32_t salidaW = 0, salidaH = 0;    /* the swapchain: the HUD goes at that size */
  MotionExport *motion = nullptr;       /* (3.1.4) motion_export.h; nullptr until DLSS names some vectors */
};
/* goes up when a device is destroyed: the drawing hooks' per-thread cache is no longer valid */
std::atomic<uint64_t> g_generacion{1};
std::unordered_map<void *, Dispositivo *> g_dev;

Dispositivo *dispositivo(const void *h) {
  auto it = g_dev.find(llave(h));
  return it == g_dev.end() ? nullptr : it->second;
}

bool esProfundidad(VkFormat f) {
  switch (f) {
    case VK_FORMAT_D16_UNORM: case VK_FORMAT_D16_UNORM_S8_UINT: case VK_FORMAT_X8_D24_UNORM_PACK32:
    case VK_FORMAT_D24_UNORM_S8_UINT: case VK_FORMAT_D32_SFLOAT: case VK_FORMAT_D32_SFLOAT_S8_UINT:
      return true;
    default:
      return false;
  }
}
const char *nombreFormato(VkFormat f) {
  switch (f) {
    case VK_FORMAT_D16_UNORM: return "D16_UNORM";
    case VK_FORMAT_D16_UNORM_S8_UINT: return "D16_UNORM_S8_UINT";
    case VK_FORMAT_X8_D24_UNORM_PACK32: return "X8_D24_UNORM";
    case VK_FORMAT_D24_UNORM_S8_UINT: return "D24_UNORM_S8_UINT";
    case VK_FORMAT_D32_SFLOAT: return "D32_SFLOAT";
    case VK_FORMAT_D32_SFLOAT_S8_UINT: return "D32_SFLOAT_S8_UINT";
    case VK_FORMAT_R32_SFLOAT: return "R32_SFLOAT";
    case VK_FORMAT_R16G16_SFLOAT: return "R16G16_SFLOAT";
    case VK_FORMAT_R16G16B16A16_SFLOAT: return "R16G16B16A16_SFLOAT";
    case VK_FORMAT_B10G11R11_UFLOAT_PACK32: return "B10G11R11_UFLOAT";
    case VK_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8_UNORM";
    case VK_FORMAT_R8G8B8A8_SRGB: return "R8G8B8A8_SRGB";
    case VK_FORMAT_B8G8R8A8_UNORM: return "B8G8R8A8_UNORM";
    case VK_FORMAT_B8G8R8A8_SRGB: return "B8G8R8A8_SRGB";
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return "A2B10G10R10_UNORM";
    case VK_FORMAT_A2R10G10B10_UNORM_PACK32: return "A2R10G10B10_UNORM";
    case VK_FORMAT_R16G16B16A16_UNORM: return "R16G16B16A16_UNORM";
    case VK_FORMAT_R8_UNORM: return "R8_UNORM";
    default: return nullptr;
  }
}
std::string formato(VkFormat f) {
  const char *n = nombreFormato(f);
  return n ? n : ("formato " + std::to_string((int)f));
}

/* phase 3 (probe): the colour formats that are saved, with their bytes per point (0 = not saved) */
uint32_t bytesColor(VkFormat f) {
  switch (f) {
    case VK_FORMAT_R16G16B16A16_SFLOAT: case VK_FORMAT_R16G16B16A16_UNORM: return 8;
    case VK_FORMAT_B10G11R11_UFLOAT_PACK32: case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_B8G8R8A8_UNORM: case VK_FORMAT_B8G8R8A8_SRGB: case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
    case VK_FORMAT_A2R10G10B10_UNORM_PACK32:
      return 4;
    case VK_FORMAT_R8_UNORM: return 1;   /* phase 3b: a one-channel mask */
    default:
      return 0;
  }
}
/* ---- (v1.18) inert: in a game with anticheat the layer does nothing ---- Rodolfo: «los juegos con dlss que tienen
   anticheat deberían usar una alternativa para la profundidad y que no se detecte». Normally the layer is not even loaded:
   Integraciones removes ODYSSEYVK=1 from those games' Steam line (integ::efectivo). This is in case it is loaded anyway (a
   line written by hand, the variable set for the whole desktop, a launcher that is not Steam): it hooks none of the game's
   calls, requests no extensions from the device, opens no shared memory and starts no threads; it only passes each call to
   the layer below. The depth is set by the network in the viewer, from outside. It does not hide: it is still in the
   process's layer list, touching nothing. The game's folder: the one Steam gives (STEAM_COMPAT_INSTALL_PATH, with Proton
   too, where the executable is wine); without it, the executable's steamapps/common one, or its own and the working one,
   only on the surface. VAC, by the SteamAppId in Steam's cache (see anticheat.h) */
const std::string &anticheatDelJuego() {
  static const std::string cual = [] {
    std::string a;
    const char *steam = std::getenv("STEAM_COMPAT_INSTALL_PATH");
    if (steam && steam[0]) {
      a = anticheat::enCarpeta(steam);
    } else {
      char exe[1024];
      const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
      const std::string r(exe, n > 0 ? (size_t)n : 0);
      static const char kComun[] = "/steamapps/common/";
      const size_t p = r.find(kComun);
      if (p != std::string::npos) {
        a = anticheat::enCarpeta(r.substr(0, r.find('/', p + sizeof kComun - 1)));
      } else {
        const size_t b = r.rfind('/');
        if (b != std::string::npos && b > 0) a = anticheat::enCarpeta(r.substr(0, b), 2, 5000);
        char cwd[1024];
        const char *home = std::getenv("HOME");
        if (a.empty() && getcwd(cwd, sizeof cwd) && std::strcmp(cwd, "/") != 0 && !(home && !std::strcmp(cwd, home)))
          a = anticheat::enCarpeta(cwd, 2, 5000);
      }
    }
    if (!a.empty() && a != "anticheat") return a;
    const char *id = std::getenv("SteamAppId");
    if (!id || !id[0]) id = std::getenv("SteamGameId");
    const unsigned long appid = id ? std::strtoul(id, nullptr, 10) : 0;
    if (appid > 0 && appid <= 0xffffffffUL) {
      std::vector<std::string> donde;
      if (const char *c = std::getenv("STEAM_COMPAT_CLIENT_INSTALL_PATH")) donde.push_back(c);
      if (const char *h = std::getenv("HOME")) {
        donde.push_back(std::string(h) + "/.steam/steam");
        donde.push_back(std::string(h) + "/.local/share/Steam");
      }
      for (const std::string &d : donde) {
        bool leida = false;
        const std::set<uint32_t> con = anticheat::vacDeAppinfo(d + "/appcache/appinfo.vdf", &leida);
        if (!leida) continue;
        if (con.count((uint32_t)appid)) return std::string("VAC");
        break;
      }
    }
    return a;
  }();
  return cual;
}
/* (3.1.2) a launcher or helper the game's line also starts (process_role.h): the layer stands aside in it as with anticheat */
const procrole::Role &processRole() {
  static const procrole::Role role = [] {
    std::vector<std::string> names;
    {
      std::string args;
      if (FILE *f = std::fopen("/proc/self/cmdline", "rb")) {
        char buf[4096];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && args.size() < 65536) args.append(buf, n);
        std::fclose(f);
      }
      std::vector<std::string> argv;
      for (size_t i = 0; i < args.size() && argv.size() < 4;) {
        const size_t e = args.find('\0', i);
        argv.push_back(args.substr(i, e == std::string::npos ? std::string::npos : e - i));
        if (e == std::string::npos) break;
        i = e + 1;
      }
      const std::string program = procrole::programName(argv);
      if (!program.empty()) names.push_back(program);
    }
    if (FILE *f = std::fopen("/proc/self/comm", "rb")) {
      char comm[64] = {};
      if (std::fgets(comm, sizeof comm, f)) {
        std::string c(comm);
        while (!c.empty() && (c.back() == '\n' || c.back() == '\r')) c.pop_back();
        if (!c.empty()) names.push_back(c);
      }
      std::fclose(f);
    }
    const char *game = std::getenv("SPATIALHUB_GAME_EXE");
    return procrole::classify(names, game ? game : "");
  }();
  return role;
}
bool inerte() {
  static const bool i = processRole().helper || !anticheatDelJuego().empty();   /* the name first: no folder to look through */
  return i;
}
/* ---- (4.0) bridge only: the layer in a game whose own switch has it off ---- The frames of a game drawn on another card than
   the desktop's can only go straight to the viewer from inside the game (direct_present.h), and this layer is where that is
   done. MEASURED on 23 Dec 2026 (Clash: Artifacts of Chaos on the RTX 4090, the desktop on the RTX 5080, the layer off for the
   game): without it the game's window crossed cards on the CPU, 67 frames a second with the card at 26 % and the picture cut
   in bands. So `spatialhub game` loads the layer there with SPATIALHUB_LAYER_BRIDGE=1 beside ODYSSEYVK=1 (src/direct_arm.h), and
   in that mode the layer is the bridge and nothing else, as the game's switch asks:
     - it hooks the swapchain's calls and the present (the ones the direct path answers) and vkDestroyDevice; not the images,
       the views, the submits, the render passes, Reflex's markers or NVIDIA's kernel launches;
     - the device gets the queue of the layer's own and VK_EXT_external_memory_host only when the path goes on that device; a
       device on the desktop's own card is made exactly as the game asks;
     - no depth or HUD mask is shared, no neural plugin is opened, no frame limit or forced FIFO, no frame count, no present
       map, no Smoke and no timeline: every one of those switches reads as off (below, each where it is decided).
   With the variable and the direct frames not armed (a line written by hand) it hooks nothing but vkDestroyDevice. With an
   anticheat, or in a launcher or helper, it is inert as always */
bool bridgeOnly() {
  static const bool b = [] {
    const char *e = std::getenv(SH_DIRECT_BRIDGE_ENV);
    return e && e[0] == '1' && !e[1];
  }();
  return b;
}
bool sonda() {
  static const bool s = [] {
    const char *e = std::getenv("ODYSSEYVK_CAPA_SONDA");
    return e && e[0] == '1' && !bridgeOnly();
  }();
  return s;
}
/* phase 2: the depth to the viewer, unless ODYSSEYVK_COMPARTIR=0 */
/* (v1.27) FIFO PRESENTATION, FORCED: ODYSSEYVK_FIFO=1 (Integraciones → «Límite de FPS»: all but «Sin límite»). Rodolfo:
   «siempre considera el max de cada monitor», «es importante porque un limite bajo como el de 75 si no corre en fifo corre
   horrendo». In FIFO the game presents one frame per refresh of the screen it is on (inside gamescope, the refresh
   gamescope takes from that screen): at most THAT monitor's maximum, 165 on one and 75 on another, without anybody having
   to know the figure and even if the window changes screen. Without FIFO, a game that draws at its own pace on a 75 Hz
   screen leaves each refresh with whatever frame it catches: in jumps. It is done in two places: the swapchain that asks
   for another mode is created in FIFO, and the per-present mode changes (VK_EXT_swapchain_maintenance1) go to FIFO.
   The other modes are NOT hidden from the game: MEASURED on 29 Nov, vkcube asking for the immediate mode with only FIFO in
   the list exits («Present mode specified is not supported»); creating its swapchain in FIFO without telling it anything,
   exactly 75 frames at 75 Hz (it asked for the immediate one, which gives 21,500) */
int fifoForzado() {
  static const int f = [] {
    const char *e = std::getenv("ODYSSEYVK_FIFO");
    return e && (e[0] == '1' || e[0] == '2') && !inerte() && !bridgeOnly() ? 1 : 0;
  }();
  return f;
}
bool limiteActivo() {
  static const bool l = [] {
    const char *e = std::getenv("ODYSSEYVK_FPS");
    return e && std::atoi(e) >= 10 && !inerte() && !bridgeOnly();
  }();
  return l;
}

bool compartirActivo() {
  static const bool c = [] {
    const char *e = std::getenv("ODYSSEYVK_COMPARTIR");
    return !(e && e[0] == '0') && !bridgeOnly();
  }();
  return c;
}
/* phase 3c: the HUD mask goes with the depth unless ODYSSEYVK_HUD=0 (or without sharing anything) */
bool hudActivo() {
  static const bool h = [] {
    const char *e = std::getenv("ODYSSEYVK_HUD");
    const char *c = std::getenv("ODYSSEYVK_COMPARTIR");
    return !(e && e[0] == '0') && !(c && c[0] == '0') && !bridgeOnly();
  }();
  return h;
}
/* ODYSSEYVK_CAPA_HUD_PRUEBA=1 (workshop, without a game): any large colour target of a single colour is valid as HUD, and
   the shared memory is created without DLSS. It serves to test the card's path with the viewer */
bool hudPrueba() {
  static const bool p = [] {
    const char *e = std::getenv("ODYSSEYVK_CAPA_HUD_PRUEBA");
    return e && e[0] == '1';
  }();
  return p;
}
bool esRgba8(VkFormat f) {
  return f == VK_FORMAT_R8G8B8A8_UNORM || f == VK_FORMAT_R8G8B8A8_SRGB || f == VK_FORMAT_B8G8R8A8_UNORM ||
         f == VK_FORMAT_B8G8R8A8_SRGB;
}

std::string carpetaVolcados() {
  if (!sonda()) return carpeta();
  static const std::string c = [] {
    const char *h = std::getenv("HOME");
    std::string base = std::string(h ? h : "/tmp") + "/.cache";
    mkdir(base.c_str(), 0755);
    base += "/odysseyvk";
    mkdir(base.c_str(), 0755);
    base += "/sonda";
    mkdir(base.c_str(), 0700);
    return base;
  }();
  return c;
}

uint32_t tipoMemoria(Dispositivo *d, uint32_t bits, VkMemoryPropertyFlags quiero) {
  VkPhysicalDeviceMemoryProperties mp{};
  d->inst->memProps(d->fisico, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
    if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & quiero) == quiero) return i;
  return UINT32_MAX;
}

/* ---------- the dump ---------- */
void mirarPeticion(Dispositivo *d) {
  const double t = ahora();
  if (t - d->ultimaMirada < 1.0) return;
  d->ultimaMirada = t;
  const std::string f = carpeta() + "/volcar";
  struct stat st{};
  if (stat(f.c_str(), &st) == 0) {
    unlink(f.c_str());
    d->armado = true;
    anota("[volcar] pedido por archivo");
  }
  /* ODYSSEYVK_CAPA_VOLCAR_CADA=<s>: one every so many seconds, at most ODYSSEYVK_CAPA_VOLCAR_MAX (4) */
  if (const char *e = std::getenv("ODYSSEYVK_CAPA_VOLCAR_CADA")) {
    const char *m = std::getenv("ODYSSEYVK_CAPA_VOLCAR_MAX");
    const int maximo = m ? std::atoi(m) : 4;
    const double cada = std::atof(e);
    if (cada > 0.0 && d->primerLanzamiento > 0.0 && d->autos < maximo && t - std::max(d->ultimoAuto, d->primerLanzamiento) >= cada) {
      d->ultimoAuto = t;
      d->autos++;
      d->armado = true;
      anota("[volcar] automatico %d de %d (cada %.0f s)", d->autos, maximo, cada);
    }
  }
  if (!d->autoHecho) {
    if (const char *e = std::getenv("ODYSSEYVK_CAPA_VOLCAR_TRAS")) {
      if (d->primerLanzamiento > 0.0 && t - d->primerLanzamiento >= std::atof(e)) {
        d->autoHecho = true;
        d->armado = true;
        anota("[volcar] pedido por ODYSSEYVK_CAPA_VOLCAR_TRAS=%s", e);
      }
    }
  }
}

/* ---------- (v1.13) so that the game does not release what we read ---------- MEASURED in Cyberpunk (26 Nov, four times
   from 16:50 to 17:25, always with DLSS in Ultra Performance and on entering or leaving the menu): `NVRM: Xid 31 ... MMU
   Fault:
   ENGINE CE0 ... ACCESS_TYPE_VIRT_READ` (the copy engine reading memory that no longer existed) with the game in
   `TXAA_Blurs`, the list where DLSS runs and where we record the copy of the depth. Without the layer, with the same mode
   and the same menu, it does not crash. The copy is recorded when the list is recorded and the card makes it afterwards: if
   in between the game releases that image (because it no longer uses it: on remaking its images, DLSS asks for a number for
   several in a row and we do not know which one it reads in that frame), the card reads memory that no longer exists. That
   is why an image we read less than kAplazar presents ago is not destroyed when the game asks for it, nor the memory it is
   in: they are set aside and really released kAplazar presents later (in vkQueuePresentKHR), when the read ended long ago.
   Each time it comes out in the log ([aplazar]). */
constexpr long kAplazar = 10;
/* with g_mx taken: the card is going to read `img` (recorded right now in one of the game's command buffers) */
void marcarLectura(Dispositivo *d, VkImage img) {
  d->leidaEn[img] = d->presentes;
  auto m = d->memoriaDe.find(img);
  if (m != d->memoriaDe.end()) d->memLeidaEn[m->second] = d->presentes;
}
/* ODYSSEYVK_CAPA_APLAZAR_TODO=1 (workshop, without a game): everything destroyed or released goes through the deferring */
bool aplazarTodo() {
  static const bool t = [] {
    const char *e = std::getenv("ODYSSEYVK_CAPA_APLAZAR_TODO");
    return e && e[0] == '1';
  }();
  return t;
}

#include "neural_hook.h"
#include "motion_export.h"   /* (3.1.4) */
#include "direct_present.h"   /* (3.2.34) the frames straight to the viewer, for a game on another card than its monitor's */

bool grabarCopiaImagen(Dispositivo *d, VkCommandBuffer cb, VkImage img, const Imagen &im, bool color, uint32_t descriptores,
                       const char *tipo = nullptr, const std::string &extra = std::string()) {
  if (im.muestras != VK_SAMPLE_COUNT_1_BIT) {
    anota("[volcar] la imagen tiene %d muestras (MSAA): no se puede copiar asi", (int)im.muestras);
    return false;
  }
  const bool dos = im.formato == VK_FORMAT_D16_UNORM || im.formato == VK_FORMAT_D16_UNORM_S8_UINT;
  const uint32_t bpp = color ? bytesColor(im.formato) : (dos ? 2 : 4);
  if (!bpp) return false;
  const VkDeviceSize tam = (VkDeviceSize)im.w * im.h * bpp;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = tam;
  bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VkBuffer buf = VK_NULL_HANDLE;
  if (d->createBuffer(d->dev, &bi, nullptr, &buf) != VK_SUCCESS) { anota("[volcar] vkCreateBuffer fallo"); return false; }
  VkMemoryRequirements mr{};
  d->bufReqs(d->dev, buf, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size;
  ai.memoryTypeIndex = tipoMemoria(d, mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  VkDeviceMemory mem = VK_NULL_HANDLE;
  if (ai.memoryTypeIndex == UINT32_MAX || d->alloc(d->dev, &ai, nullptr, &mem) != VK_SUCCESS) {
    anota("[volcar] sin memoria visible para la copia");
    d->destroyBuffer(d->dev, buf, nullptr);
    return false;
  }
  d->bind(d->dev, buf, mem, 0);
  VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
  mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {(VkImageAspectFlags)(color ? VK_IMAGE_ASPECT_COLOR_BIT : VK_IMAGE_ASPECT_DEPTH_BIT), 0, 0, 1};
  reg.imageExtent = {im.w, im.h, 1};
  d->copyImgBuf(cb, img, VK_IMAGE_LAYOUT_GENERAL, buf, 1, &reg);
  mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT | VK_ACCESS_MEMORY_READ_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0,
             nullptr, 0, nullptr);
  marcarLectura(d, img);
  Pendiente p{cb, buf, mem, im.w, im.h, im.formato};
  p.color = color, p.bpp = bpp, p.uso = (uint32_t)im.uso, p.descriptores = descriptores;
  p.tipo = tipo, p.extra = extra;
  d->pendientes.push_back(p);
  anota("[volcar] copia grabada: %ux%u %s%s", im.w, im.h, formato(im.formato).c_str(),
        tipo ? " (destino de dibujo)" : color ? " (color de DLSS)" : "");
  return true;
}

/* ---------- phase 3b (probe): the render targets' window ---------- */
void abrirVentana(Dispositivo *d, bool taller) {
  d->ventana = true;
  d->ventanaTaller = taller;
  d->ventanaPresente = d->presentes;
  d->ventanaDesde = ahora();
  d->ventanaAmbitos = d->ventanaCopias = 0;
  d->ventanaCopiadas.clear();
  anota("[destinos] ventana abierta%s: cada dibujo con destino hasta la presentacion siguiente (pasadas clasicas "
        "hasta ahora: %ld)", taller ? " (ODYSSEYVK_CAPA_DESTINOS_TRAS)" : "", d->pasadasClasicas);
}
void cerrarVentana(Dispositivo *d, const char *por) {
  if (!d->ventana) return;
  d->ventana = false;
  anota("[destinos] ventana cerrada (%s): %d dibujos con destino, %d copiados", por, d->ventanaAmbitos, d->ventanaCopias);
}

/* the dump: the depth and, with the probe (phase 3), each colour image of DLSS's that can be copied */
void grabarCopia(Dispositivo *d, VkCommandBuffer cb, VkImage img, const Imagen &im) {
  grabarCopiaImagen(d, cb, img, im, false, 0);
  if (sonda()) {
    int n = 0;
    for (const auto &par : d->colorDlss) {
      auto it = d->imagenes.find(par.first);
      if (it == d->imagenes.end() || !(it->second.uso & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) || it->second.w < 1280) continue;
      if (n >= 8) break;
      if (grabarCopiaImagen(d, cb, par.first, it->second, true, par.second)) n++;
    }
    anota("[volcar] sonda: %d imagenes de color de DLSS de %zu conocidas", n, d->colorDlss.size());
    d->capturarPresente = true;   /* and the frame presented now, with the HUD */
    abrirVentana(d, false);       /* and the render targets from here to that present (phase 3b) */
  }
  d->armado = false;
}

/* with g_mx taken: takes out the copies recorded in these command buffers (already submitted) */
std::vector<Pendiente> sacarPendientes(Dispositivo *d, const std::vector<VkCommandBuffer> &enviados) {
  std::vector<Pendiente> listos, quedan;
  for (const Pendiente &p : d->pendientes) {
    bool este = false;
    for (VkCommandBuffer cb : enviados)
      if (cb == p.cb) este = true;
    (este ? listos : quedan).push_back(p);
  }
  d->pendientes.swap(quedan);
  return listos;
}
/* WITHOUT g_mx: waits for the queue and writes the files. Waiting with the lock taken may leave the game stopped for ever
   (see liberarCompartida) */
void leerPendientes(Dispositivo *d, VkQueue cola, const std::vector<Pendiente> &listos) {
  if (listos.empty()) return;
  d->waitIdle(cola);
  for (const Pendiente &p : listos) {
    void *ptr = nullptr;
    if (p.color && d->map(d->dev, p.mem, 0, VK_WHOLE_SIZE, 0, &ptr) == VK_SUCCESS) {
      int k;
      {
        std::lock_guard<std::mutex> g(g_mx);
        k = p.tipo ? ++d->volcadosDestino : ++d->volcadosColor;
      }
      const std::string base = carpetaVolcados() + "/" + (p.tipo ? p.tipo : "color") + "-" + std::to_string((long)getpid()) +
                               "-" + std::to_string(k);
      if (FILE *o = std::fopen((base + ".raw").c_str(), "wb")) {
        std::fwrite(ptr, 1, (size_t)p.w * p.h * p.bpp, o);
        std::fclose(o);
      }
      if (FILE *o = std::fopen((base + ".json").c_str(), "w")) {
        std::fprintf(o, "{\"width\": %u, \"height\": %u, \"format\": \"%s\", \"vkformat\": %d, \"bpp\": %u, "
                        "\"usage\": %u, \"descriptors\": %u, \"pid\": %ld%s}\n",
                     p.w, p.h, formato(p.formato).c_str(), (int)p.formato, p.bpp, p.uso, p.descriptores, (long)getpid(),
                     p.extra.c_str());
        std::fclose(o);
      }
      d->unmap(d->dev, p.mem);
      anota("[volcar] escrito %s.raw (%ux%u %s, uso 0x%x, descriptores 0x%x)", base.c_str(), p.w, p.h,
            formato(p.formato).c_str(), p.uso, p.descriptores);
    } else if (!p.color && d->map(d->dev, p.mem, 0, VK_WHOLE_SIZE, 0, &ptr) == VK_SUCCESS) {
      const size_t n = (size_t)p.w * p.h;
      std::vector<float> f(n);
      if (p.formato == VK_FORMAT_D16_UNORM || p.formato == VK_FORMAT_D16_UNORM_S8_UINT) {
        const uint16_t *s = (const uint16_t *)ptr;
        for (size_t i = 0; i < n; i++) f[i] = s[i] / 65535.0f;
      } else if (p.formato == VK_FORMAT_X8_D24_UNORM_PACK32 || p.formato == VK_FORMAT_D24_UNORM_S8_UINT) {
        const uint32_t *s = (const uint32_t *)ptr;
        for (size_t i = 0; i < n; i++) f[i] = (s[i] & 0xFFFFFFu) / 16777215.0f;
      } else {
        std::memcpy(f.data(), ptr, n * 4);
      }
      d->unmap(d->dev, p.mem);
      int k;
      {
        std::lock_guard<std::mutex> g(g_mx);
        k = ++d->volcados;
      }
      const std::string base = carpetaVolcados() + "/profundidad-" + std::to_string((long)getpid()) + "-" + std::to_string(k);
      if (FILE *o = std::fopen((base + ".r32f").c_str(), "wb")) {
        std::fwrite(f.data(), 4, n, o);
        std::fclose(o);
      }
      if (FILE *o = std::fopen((base + ".json").c_str(), "w")) {
        std::fprintf(o, "{\"width\": %u, \"height\": %u, \"format\": \"%s\", \"pid\": %ld}\n", p.w, p.h,
                     formato(p.formato).c_str(), (long)getpid());
        std::fclose(o);
      }
      size_t ceros = 0, unos = 0;
      for (float v : f) { ceros += v <= 0.0f; unos += v >= 1.0f; }
      anota("[volcar] escrito %s.r32f (%ux%u %s) · %zu puntos a 0 y %zu a 1", base.c_str(), p.w, p.h,
            formato(p.formato).c_str(), ceros, unos);
    }
    d->destroyBuffer(d->dev, p.buf, nullptr);
    d->free(d->dev, p.mem, nullptr);
  }
}

/* ---------- phase 2: the memory shared with the viewer (capa/protocolo.h) ---------- */
/* when the game's process exits the one this process made is deleted: many games (Cyberpunk) exit without destroying their
   Vulkan device, and it stayed in /dev/shm (the viewer deletes it too if it sees that the game no longer exists) */
struct BorrarAlSalir {
  std::string nombre;
  ~BorrarAlSalir() {
    if (nombre.empty()) return;
    const int fd = shm_open(nombre.c_str(), O_RDONLY, 0);
    if (fd < 0) return;
    OdvkProfCabecera c{};
    const bool mia = pread(fd, &c, sizeof c, 0) == (ssize_t)sizeof c && c.pid == (int32_t)getpid();
    close(fd);
    if (mia) shm_unlink(nombre.c_str());
  }
} g_borrarAlSalir;
std::string nombreShm() {
  if (const char *e = std::getenv("ODYSSEYVK_PROFUNDIDAD_SHM")) return e;
  return "/odysseyvk-profundidad-" + std::to_string((long)getuid());
}
uint64_t monotonoNs() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

/* (3.5.6) THE PRESENT MAP (present_map.h): with SPATIALHUB_PRESENT_MAP=1 (the launcher's Neural Forge two-GPU route) each
   present of each swapchain is written down with its lineage count, the way Neural Forge counts them below us, and the newest
   depth copy recorded so far. One region per process, made on the first present by whichever device presents; the device
   that made it removes it when it closes. Everything here runs under g_mx */
bool presentMapWanted() {
  static const bool w = [] {
    const char *e = std::getenv("SPATIALHUB_PRESENT_MAP");
    return e && std::strcmp(e, "1") == 0 && !bridgeOnly();
  }();
  return w;
}
struct PresentMapRegion {
  volatile ShPresentMapHead *head = nullptr;
  Dispositivo *owner = nullptr;
  bool failed = false;
  char name[64] = {};
} g_presentMap;
uint32_t g_lineEpochs = 0;

bool presentMapOpen(Dispositivo *d) {
  if (g_presentMap.head) return true;
  if (g_presentMap.failed) return false;
  /* those of games that were killed: a pid that no longer exists */
  if (DIR *dir = opendir("/dev/shm")) {
    while (dirent *e = readdir(dir)) {
      long other = 0;
      if (std::sscanf(e->d_name, "spatialhub-present-%ld", &other) == 1 && other > 0 && other != (long)getpid() &&
          kill((pid_t)other, 0) != 0 && errno == ESRCH)
        shm_unlink((std::string("/") + e->d_name).c_str());
    }
    closedir(dir);
  }
  shPresentMapName((long)getpid(), g_presentMap.name, sizeof g_presentMap.name);
  shm_unlink(g_presentMap.name);   /* that of an earlier process with this pid */
  const int fd = shm_open(g_presentMap.name, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
  void *m = MAP_FAILED;
  if (fd >= 0 && ftruncate(fd, SH_PRESENT_MAP_BYTES) == 0)
    m = mmap(nullptr, SH_PRESENT_MAP_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  const int err = errno;
  if (fd >= 0) close(fd);
  if (m == MAP_FAILED) {
    if (fd >= 0) shm_unlink(g_presentMap.name);
    g_presentMap.failed = true;
    anota("[present-map] could not make %s: %s", g_presentMap.name, std::strerror(err));
    return false;
  }
  volatile ShPresentMapHead *h = (volatile ShPresentMapHead *)m;
  h->version = SH_PRESENT_MAP_VERSION, h->pid = (int32_t)getpid(), h->entries = SH_PRESENT_MAP_ENTRIES, h->written = 0;
  __atomic_store_n(&h->magic, SH_PRESENT_MAP_MAGIC, __ATOMIC_RELEASE);
  g_presentMap.head = h, g_presentMap.owner = d;
  anota("[present-map] %s: each present's lineage count and depth copy, for Neural Forge's finished frames", g_presentMap.name);
  return true;
}

void publishPresent(Dispositivo *d, Dispositivo::Swap &sw, uint64_t now) {
  ShPresentEntry e{};
  e.present = ++sw.line.presents;
  e.devicePresents = (uint64_t)d->presentes;
  e.depthSeq = d->seq;
  e.presentNs = now;
  e.epoch = sw.line.epoch;
  e.width = (uint16_t)std::min<uint32_t>(sw.ext.width, 65535u), e.height = (uint16_t)std::min<uint32_t>(sw.ext.height, 65535u);
  shPresentWrite(g_presentMap.head, &e);
}

/* counted before the call goes down: Neural Forge counts at its own entry, below us. Only what goes down counts: the presents
   of a swapchain the bridge takes are answered by the layer itself (directPresent) and Neural Forge never sees them, so
   counting them would put our count ahead of its own for the rest of the lineage (a switch from our frames to its, or a
   bridge started before `frames = forge`). In a present that mixes both, the window's own swapchains still go down */
void publishPresents(Dispositivo *d, const VkPresentInfoKHR *pi) {
  if (!presentMapOpen(d)) return;
  const uint64_t now = monotonoNs();
  for (uint32_t i = 0; i < pi->swapchainCount; i++) {
    const auto it = d->swaps.find(pi->pSwapchains[i]);
    if (it != d->swaps.end() && !it->second.bridged) publishPresent(d, it->second, now);
  }
}

/* the bridge's own presents down the chain: the window's first frame of a swapchain it takes (directPresent's `down`) */
void publishWentDown(Dispositivo *d, const std::vector<VkSwapchainKHR> &down) {
  if (down.empty() || !presentMapOpen(d)) return;
  const uint64_t now = monotonoNs();
  for (VkSwapchainKHR sw : down) {
    const auto it = d->swaps.find(sw);
    if (it != d->swaps.end()) publishPresent(d, it->second, now);
  }
}

void presentMapClose(Dispositivo *d) {
  if (!g_presentMap.head || g_presentMap.owner != d) return;
  munmap((void *)g_presentMap.head, SH_PRESENT_MAP_BYTES);
  shm_unlink(g_presentMap.name);
  g_presentMap.head = nullptr, g_presentMap.owner = nullptr;
}

/* Releases the current region WITHOUT waiting for the card: only valid for one the card has not used (a failure when
   creating it) or when closing the device, after waiting for it (cerrarCompartidas).
   MEASURED (26 Nov 16:50, Cyberpunk frozen on changing DLSS from 1920x1080 to 1280x720): the card used to be waited for
   here (vkDeviceWaitIdle) inside the DLSS launch and with g_mx taken. The card was waiting for work the game had not
   submitted yet, and the thread that submits it was stopped at g_mx (vkQueueSubmit and, since phase 3c, each
   vkCmdBeginRendering go through it): a deadlock for ever. Now the old region is retired whole (retirarCompartida) and
   lives until the device is closed: the card may still be copying into it, and vkd3d-proton may submit an already recorded
   command buffer again. */
/* (v1.18) the mirror's thread (see Dispositivo::Espejo): it looks at what the card left in its buffer and, when there is a
   whole new frame, passes it to the shared memory in the same order the card would use (protocolo.h): seqAntes, the data,
   seqDespues and the header's ultimoSeq. If the card started stepping on that slot while it was being copied (its seqAntes
   is no longer the same), it is not taken as good. It does not take g_mx */
void pasarEspejo(Dispositivo::Espejo *e, uint64_t &hecho, size_t dondeSeq, uint64_t inicio, uint64_t tamHueco, uint64_t slots) {
  uint64_t seq;
  std::memcpy(&seq, e->de + dondeSeq, 8);
  if (!seq || seq == hecho || !tamHueco || !slots) return;
  const uint64_t off = inicio + (seq % slots) * tamHueco;
  uint64_t antes, despues;
  std::memcpy(&antes, e->de + off, 8);
  std::memcpy(&despues, e->de + off + tamHueco - 8, 8);
  if (antes != seq || despues != seq) return;   /* still being written, or already stepped on: to the next one */
  std::memcpy(e->a + off, &seq, 8);
  std::atomic_thread_fence(std::memory_order_release);
  std::memcpy(e->a + off + 8, e->de + off + 8, tamHueco - 16);
  std::memcpy(&antes, e->de + off, 8);
  if (antes != seq) return;
  std::atomic_thread_fence(std::memory_order_release);
  std::memcpy(e->a + off + tamHueco - 8, &seq, 8);
  std::atomic_thread_fence(std::memory_order_release);
  std::memcpy(e->a + dondeSeq, &seq, 8);
  hecho = seq;
  e->pasados++;
}
void hiloEspejo(Dispositivo::Espejo *e) {
  uint64_t prof = 0, hud = 0;
  while (!e->parar.load()) {
    /* (3.5.6) the depth ring may hold more slots than the HUD's three */
    pasarEspejo(e, prof, offsetof(OdvkProfCabecera, ultimoSeq), ODVK_PROF_CABECERA, e->tamHueco, e->huecos);
    pasarEspejo(e, hud, offsetof(OdvkProfCabecera, hudUltimoSeq), e->hudInicio, e->hudTamHueco, ODVK_PROF_HUECOS);
    std::this_thread::sleep_for(std::chrono::microseconds(1500));
  }
}
void pararEspejo(Dispositivo *d) {
  if (!d->espejo) return;
  d->espejo->parar.store(true);
  if (d->espejo->hilo.joinable()) d->espejo->hilo.join();
  delete d->espejo;
  d->espejo = nullptr;
}

void liberarCompartida(Dispositivo *d, bool borrar) {
  pararEspejo(d);
  if (d->stageBuf) d->destroyBuffer(d->dev, d->stageBuf, nullptr);
  if (d->stageMem) d->free(d->dev, d->stageMem, nullptr);
  d->stageBuf = VK_NULL_HANDLE, d->stageMem = VK_NULL_HANDLE, d->stageSlot = 0, d->stageFailed = false;
  if (d->shmBuf) d->destroyBuffer(d->dev, d->shmBuf, nullptr);
  if (d->shmMem) d->free(d->dev, d->shmMem, nullptr);
  d->shmBuf = VK_NULL_HANDLE;
  d->shmMem = VK_NULL_HANDLE;
  if (d->shm) munmap(d->shm, d->shmTam);
  if (d->shmFd >= 0) close(d->shmFd);
  d->shm = nullptr;
  d->shmFd = -1;
  d->shmTam = 0;
  if (borrar) shm_unlink(nombreShm().c_str());
}

/* the current region is set aside without touching it (see liberarCompartida) and its name is deleted: the new one will be
   another object (another inode, the viewer opens it again), and the old one stays alive while it is mapped here */
void retirarCompartida(Dispositivo *d) {
  if (!d->shm) return;
  pararEspejo(d);   /* the old region's is no longer needed: the card may go on writing in its buffer, which is still alive */
  d->retiradas.push_back({d->shmFd, d->shm, d->shmTam, d->shmBuf, d->shmMem});
  d->shmFd = -1, d->shm = nullptr, d->shmTam = 0, d->shmBuf = VK_NULL_HANDLE, d->shmMem = VK_NULL_HANDLE;
  if (d->stageBuf || d->stageMem) d->retiradas.push_back({-1, nullptr, 0, d->stageBuf, d->stageMem});   /* the card may still copy through it */
  d->stageBuf = VK_NULL_HANDLE, d->stageMem = VK_NULL_HANDLE, d->stageSlot = 0, d->stageFailed = false;
  shm_unlink(nombreShm().c_str());
  anota("[compartir] la region vieja se aparta (%zu apartadas): se suelta al cerrar el dispositivo", d->retiradas.size());
}
/* when closing the device, outside g_mx: there the card can be waited for */
void cerrarCompartidas(Dispositivo *d) {
  const bool habia = d->shm != nullptr;
  if (habia || !d->retiradas.empty() || d->hudA) d->devWaitIdle(d->dev);
  liberarCompartida(d, habia);   /* and it is deleted: the viewer goes back to the network */
  for (const Dispositivo::Retirada &r : d->retiradas) {
    if (r.buf) d->destroyBuffer(d->dev, r.buf, nullptr);
    if (r.mem) d->free(d->dev, r.mem, nullptr);
    if (r.shm) munmap(r.shm, r.tam);
    if (r.fd >= 0) close(r.fd);
  }
  d->retiradas.clear();
}

/* (3.5.6) THE DEPTH RING'S LENGTH. Neural Forge's finished frame reaches the viewer 50-90 ms after the game's present (3-5
   frames at 60 FPS), and the viewer reads the depth of that very present (present_map.h): three slots are long gone by then.
   SPATIALHUB_DEPTH_SLOTS (the launcher sets 8 in that route) asks for 3 to 16; the ring is cut so that it stays within
   192 MiB, never below 3. The HUD mask and the card's stage buffer keep three */
uint32_t depthSlots(uint64_t slotBytes) {
  static const uint32_t wanted = [] {
    const char *e = std::getenv("SPATIALHUB_DEPTH_SLOTS");
    const long v = e && *e ? std::strtol(e, nullptr, 10) : (long)ODVK_PROF_HUECOS;
    return (uint32_t)std::max(3L, std::min(16L, v));
  }();
  uint32_t n = wanted;
  while (n > ODVK_PROF_HUECOS && (uint64_t)n * slotBytes > (192ull << 20)) n--;
  return n;
}

/* the whole region (header + the depth slots + the HUD's three), mapped here and imported in Vulkan */
bool crearCompartida(Dispositivo *d, const Imagen &im) {
  retirarCompartida(d);
  const bool dos = im.formato == VK_FORMAT_D16_UNORM || im.formato == VK_FORMAT_D16_UNORM_S8_UINT;
  const uint64_t bpp = dos ? 2 : 4;
  const uint64_t a = d->alineacionHost < 4096 ? 4096 : d->alineacionHost;
  auto redondea = [a](uint64_t v) { return (v + a - 1) / a * a; };
  const uint64_t hueco = redondea(ODVK_PROF_DATOS + (uint64_t)im.w * im.h * bpp + 8);
  const uint32_t slots = depthSlots(hueco);
  /* (version 2) and behind, the three of the HUD mask: 2 MB per layer (version 3: two layers) */
  const uint64_t hudInicio = redondea(ODVK_PROF_CABECERA + slots * hueco);
  const uint64_t hudHueco = redondea(ODVK_PROF_DATOS + ODVK_HUD_CAPAS * (uint64_t)ODVK_HUD_ANCHO * ODVK_HUD_ALTO * 4 + 8);
  const uint64_t total = hudInicio + ODVK_PROF_HUECOS * hudHueco;
  const std::string nombre = nombreShm();
  shm_unlink(nombre.c_str());   /* always a new object: that of an earlier game that crashed, or the retired one */
  d->shmFd = shm_open(nombre.c_str(), O_CREAT | O_RDWR, 0600);
  if (d->shmFd < 0 || ftruncate(d->shmFd, (off_t)total) != 0) {
    anota("[compartir] no se pudo crear %s: %s", nombre.c_str(), std::strerror(errno));
    liberarCompartida(d, false);
    return false;
  }
  /* the address has to be aligned to what the driver asks for (4096 on NVIDIA): if it asks for more, spare room is reserved
   and the shared memory is put on top, at the aligned
     point */
  void *base = MAP_FAILED;
  if (a <= (uint64_t)sysconf(_SC_PAGESIZE)) {
    base = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, d->shmFd, 0);
  } else {
    void *reserva = mmap(nullptr, total + a, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (reserva != MAP_FAILED) {
      uint8_t *al = (uint8_t *)(((uintptr_t)reserva + a - 1) / a * a);
      base = mmap(al, total, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, d->shmFd, 0);
    }
  }
  if (base == MAP_FAILED) {
    anota("[compartir] mmap fallo: %s", std::strerror(errno));
    liberarCompartida(d, false);
    return false;
  }
  d->shm = (uint8_t *)base;
  d->shmTam = total;
  g_borrarAlSalir.nombre = nombre;
  std::memset(d->shm, 0, ODVK_PROF_CABECERA);
  OdvkProfCabecera *c = (OdvkProfCabecera *)d->shm;
  c->version = ODVK_PROF_VERSION;
  c->pid = (int32_t)getpid();
  c->ancho = im.w, c->alto = im.h;
  c->formato = (uint32_t)im.formato;
  c->bytesPunto = (uint32_t)bpp;
  c->huecos = slots;
  c->tamHueco = hueco;
  d->profHuecos = slots;
  c->hudAncho = ODVK_HUD_ANCHO, c->hudAlto = ODVK_HUD_ALTO;
  c->hudBytesPunto = 4;
  c->hudHuecos = ODVK_PROF_HUECOS;
  c->hudInicio = hudInicio;
  c->hudTamHueco = hudHueco;
  c->hudCapasMax = ODVK_HUD_CAPAS;
  d->hudSeq = 0;

  static const bool kEspejoForzado = [] {
    const char *e = std::getenv("ODYSSEYVK_CAPA_ESPEJO");
    return e && e[0] == '1';
  }();
  /* first, let the card write straight into the shared memory (the usual way, the one that works on NVIDIA) */
  auto importar = [&]() -> const char * {
    if (!d->hostPtrProps) return "el dispositivo no tiene VK_EXT_external_memory_host";
    if (kEspejoForzado) return "ODYSSEYVK_CAPA_ESPEJO=1";
    VkMemoryHostPointerPropertiesEXT hp{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
    if (d->hostPtrProps(d->dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, d->shm, &hp) != VK_SUCCESS)
      return "vkGetMemoryHostPointerPropertiesEXT fallo";
    VkExternalMemoryBufferCreateInfo eb{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
    eb.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.pNext = &eb;
    bi.size = total;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (d->createBuffer(d->dev, &bi, nullptr, &d->shmBuf) != VK_SUCCESS) {
      d->shmBuf = VK_NULL_HANDLE;
      return "vkCreateBuffer de la memoria compartida fallo";
    }
    VkMemoryRequirements mr{};
    d->bufReqs(d->dev, d->shmBuf, &mr);
    uint32_t tipo = UINT32_MAX;
    const uint32_t bits = mr.memoryTypeBits & hp.memoryTypeBits;
    for (uint32_t i = 0; i < 32; i++)
      if (bits & (1u << i)) { tipo = i; break; }
    VkImportMemoryHostPointerInfoEXT imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
    imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    imp.pHostPointer = d->shm;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.pNext = &imp;
    ai.allocationSize = total;
    ai.memoryTypeIndex = tipo;
    if (tipo == UINT32_MAX || d->alloc(d->dev, &ai, nullptr, &d->shmMem) != VK_SUCCESS ||
        d->bind(d->dev, d->shmBuf, d->shmMem, 0) != VK_SUCCESS) {
      if (d->shmMem) d->free(d->dev, d->shmMem, nullptr);
      d->destroyBuffer(d->dev, d->shmBuf, nullptr);
      d->shmBuf = VK_NULL_HANDLE, d->shmMem = VK_NULL_HANDLE;
      return "el controlador no deja importar la memoria compartida";
    }
    return nullptr;
  };
  /* and otherwise, the mirror: a normal driver buffer, mapped, and a thread that passes it on (see Dispositivo::Espejo) */
  auto espejar = [&]() -> const char * {
    if (!d->map || !d->inst || !d->inst->memProps) return "sin vkMapMemory";
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = total;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (d->createBuffer(d->dev, &bi, nullptr, &d->shmBuf) != VK_SUCCESS) {
      d->shmBuf = VK_NULL_HANDLE;
      return "vkCreateBuffer del espejo fallo";
    }
    VkMemoryRequirements mr{};
    d->bufReqs(d->dev, d->shmBuf, &mr);
    VkPhysicalDeviceMemoryProperties mp{};
    d->inst->memProps(d->fisico, &mp);
    /* visible and coherent for the CPU (what the card writes is simply seen); better if it is also fast to read */
    const VkMemoryPropertyFlags hace = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t tipo = UINT32_MAX;
    for (int vuelta = 0; vuelta < 2 && tipo == UINT32_MAX; vuelta++)
      for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        const VkMemoryPropertyFlags f = mp.memoryTypes[i].propertyFlags;
        if (!(mr.memoryTypeBits & (1u << i)) || (f & hace) != hace) continue;
        if (vuelta == 0 && !(f & VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) continue;
        tipo = i;
        break;
      }
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = tipo;
    void *mapa = nullptr;
    if (tipo == UINT32_MAX || d->alloc(d->dev, &ai, nullptr, &d->shmMem) != VK_SUCCESS ||
        d->bind(d->dev, d->shmBuf, d->shmMem, 0) != VK_SUCCESS ||
        d->map(d->dev, d->shmMem, 0, VK_WHOLE_SIZE, 0, &mapa) != VK_SUCCESS || !mapa) {
      if (d->shmMem) d->free(d->dev, d->shmMem, nullptr);
      d->destroyBuffer(d->dev, d->shmBuf, nullptr);
      d->shmBuf = VK_NULL_HANDLE, d->shmMem = VK_NULL_HANDLE;
      return "no hay memoria del controlador que la CPU pueda leer";
    }
    std::memset(mapa, 0, ODVK_PROF_CABECERA);   /* its ultimoSeq, to zero: there is nothing yet */
    Dispositivo::Espejo *e = new Dispositivo::Espejo;
    e->de = (uint8_t *)mapa, e->a = d->shm;
    e->huecos = slots, e->tamHueco = hueco, e->hudInicio = hudInicio, e->hudTamHueco = hudHueco;
    e->hilo = std::thread(hiloEspejo, e);
    d->espejo = e;
    return nullptr;
  };
  const char *porQue = importar();
  if (porQue) {
    const char *porQue2 = espejar();
    if (porQue2) {
      anota("[compartir] no se pudo compartir la profundidad: %s; y el espejo tampoco: %s", porQue, porQue2);
      liberarCompartida(d, true);
      return false;
    }
    anota("[compartir] la tarjeta no escribe directamente en la memoria compartida (%s): va por el espejo, un bufer del "
          "controlador que un hilo de la capa pasa en cada cuadro", porQue);
  }
  d->shmW = im.w, d->shmH = im.h, d->shmFmt = im.formato;
  d->shmCreada = ahora();
  std::atomic_thread_fence(std::memory_order_release);
  c->magia = ODVK_PROF_MAGIA;   /* the last one: with it the viewer can read */
  anota("[compartir] %s ready: %ux%u %s, %u slots of %llu bytes (%.1f MB)", nombre.c_str(), im.w, im.h,
        formato(im.formato).c_str(), slots, (unsigned long long)hueco, total / 1048576.0);
  anota("[share] depth ring: %u slots of %.1f MB", slots, hueco / 1048576.0);
  return true;
}

/* the viewer has said it reads in the last 2 s */
bool hayLector(Dispositivo *d) {
  if (!d->shm) return false;
  const uint64_t latido = ((volatile OdvkProfCabecera *)d->shm)->lectorLatido;
  const uint64_t t = monotonoNs();
  return latido > 0 && t >= latido && t - latido < 2000000000ull;
}

/* ---------- (3.0.24) Smoke (feature_guard.h) ---------- */
#ifndef SPATIALHUB_LAYER_VERSION
#define SPATIALHUB_LAYER_VERSION "dev"
#endif
std::string guardApp() {
  const char *a = std::getenv("SteamAppId");
  if (!a || !*a) a = std::getenv("ODYSSEYVK_GAME_ID");
  return a && *a ? a : "";
}
/* SPATIALHUB_SMOKE=0 turns Smoke off (it still logs nothing then); the per-game memory is not read either */
bool guardActive() {
  static const bool s = [] {
    const char *e = std::getenv("SPATIALHUB_SMOKE");
    return !(e && e[0] == '0') && !bridgeOnly();
  }();
  return s;
}
/* (3.0.56) Smoke's timeline of the game session (crash_timeline.h): only under `spatialhub game` (SPATIALHUB_GAME_SESSION), a few
   lines per game. A game in a loop cannot flood it: at most kTimelineSwapchains swapchains are noted, and the file has its cap */
const std::string &timelineSession() {
  static const std::string s = bridgeOnly() ? std::string() : crashline::session();
  return s;
}
void timeline(const char *kind, const std::string &text) {
  if (!timelineSession().empty()) crashline::note(timelineSession(), kind, text);
}
constexpr int kTimelineSwapchains = 12;
std::atomic<int> g_timelineSwapchains{0};
crashline::Heartbeat g_heartbeat;   /* with g_mx: the time of the last present, once a second */
/* the other layers and tools that came into this game (its maps), once: they are named in a report, never blamed */
void timelineLayers() {
  static std::atomic<bool> done{false};
  if (timelineSession().empty() || done.exchange(true)) return;
  static const struct {
    const char *file, *name;
  } kKnown[] = {{"libMangoHud", "mangohud"},  {"vkbasalt", "vkbasalt"},     {"liblsfg-vk", "lsfg-vk"}, {"mako", "mako"},
                {"gamescope_wsi", "gamescope-wsi"}, {"VkLayer_FROG_gamescope", "gamescope-wsi"}, {"plugins/neural/layer.so", "neural-plugin"},
                {"neural_forge", "neural-forge"}, {"NeuralForge", "neural-forge"}, {"dxvk", "dxvk"}, {"vkd3d", "vkd3d"}, {"reshade", "reshade"}};
  std::string found;
  if (FILE *f = std::fopen("/proc/self/maps", "re")) {
    char line[1024];
    while (std::fgets(line, sizeof line, f))
      for (const auto &k : kKnown)
        if (std::strstr(line, k.file) && found.find(k.name) == std::string::npos) found += std::string(found.empty() ? "" : ", ") + k.name;
    std::fclose(f);
  }
  if (!found.empty()) timeline("layers", found);
}
/* THE SYNTHETIC SLOW PATH, for Smoke's live test: SPATIALHUB_SMOKE_SLOW=<feature>:<ms> (or that text in the file below) stops the game's present that long
   on each frame in which that feature worked (tools/smoke_games.py --slow uses it) */
struct SlowPath {
  int feature = -1;
  int ms = 0;
};
const SlowPath &slowPath() {
  static const SlowPath s = [] {
    SlowPath r;
    const char *e = std::getenv("SPATIALHUB_SMOKE_SLOW");
    std::string v = e ? e : "";
    if (v.empty()) {   /* or the file /tmp/odysseyvk-capa-<uid>/smoke-slow, read once when the game starts: no launch options touched */
      if (FILE *f = std::fopen((carpeta() + "/smoke-slow").c_str(), "re")) {
        char buf[64] = {};
        if (std::fgets(buf, sizeof buf, f)) v = buf;
        std::fclose(f);
        while (!v.empty() && (v.back() == '\n' || v.back() == ' ')) v.pop_back();
      }
    }
    if (v.empty()) return r;
    const size_t c = v.find(':');
    r.feature = fguard::featureOf(v.substr(0, c));
    r.ms = c == std::string::npos ? 50 : std::atoi(v.c_str() + c + 1);
    if (r.ms < 0 || r.ms > 2000) r.ms = 50;
    return r;
  }();
  return s;
}
// Both the copy and the present path observe reader changes: a stored cap
// must be bypassed on the first eligible copy, even during an existing probe.
void guardUpdateReader(Dispositivo *d) {
  const bool split = d->shm && depthdevice::separate(d->gamePci, (const OdvkProfCabecera *)d->shm, monotonoNs());
  if (d->guard.setSplitDepth(split))
    anota("[smoke] %s", split ? "depth reader on a separate GPU: performance limits bypassed for depth-copy"
                               : "depth reader on the same or an unknown GPU: normal depth-copy policy");
}
/* at device creation: the features Smoke switched off in this game with this same version stay off */
void guardRecall(Dispositivo *d) {
  if (!guardActive()) return;
  const std::string app = guardApp();
  if (app.empty()) return;
  for (const fguard::Record &r : fguard::readStore(fguard::storePath())) {
    if (r.app != app) continue;
    const int f = fguard::featureOf(r.feature);
    if (f < 0) continue;
    if (r.level == "kept") {   /* the user's choice holds across versions */
      d->guard.exempt(f);
      anota("[smoke] %s is left whole in this game by the user's choice (`spatialhub smoke keep`)", r.feature.c_str());
      continue;
    }
    if (r.version != SPATIALHUB_LAYER_VERSION) {
      anota("[smoke] %s was switched off in this game by SpatialHub %s (%s): this version (%s) tries it again", r.feature.c_str(),
            r.version.c_str(), r.why.c_str(), SPATIALHUB_LAYER_VERSION);
      continue;
    }
    d->guard.restore(f, r.level, r.why);
    anota("[smoke] restored %s verdict for %s (%s)", r.level.c_str(), r.feature.c_str(), r.why.c_str());
  }
}
/* with g_mx: what Smoke decided since the last present goes to the log; the switched-off ones, to `remember` (written
   outside g_mx by the caller) */
void guardEvents(Dispositivo *d, std::vector<fguard::Record> &remember) {
  fguard::Event e;
  while (d->guard.pop(&e)) {
    const char *k = fguard::key(e.feature);
    switch (e.kind) {
      case fguard::kProbe: anota("[smoke] %s held off for a moment to measure it (%s: %.1f ms per frame)", k, e.why.c_str(), e.onMs); break;
      case fguard::kClear: anota("[smoke] %s is not what slows the game (%s): it stays on", k, e.why.c_str()); break;
      case fguard::kSuspect: anota("[smoke] %s slows the game (%s): measured once more before acting", k, e.why.c_str()); break;
      case fguard::kReduced: {
        anota("[smoke] %s REDUCED in this game: at most %u times per second, measured again (%s)", k, fguard::kReducedPerSecond, e.why.c_str());
        timeline("smoke", std::string(k) + " reduced: " + e.why);
        if (!guardApp().empty()) {
          fguard::Record r{guardApp(), k, SPATIALHUB_LAYER_VERSION, e.why, (long)std::time(nullptr)};
          r.level = "reduced";
          remember.push_back(r);
        }
        break;
      }
      case fguard::kOff: {
        anota("[smoke] %s SWITCHED OFF in this game: it slowed or broke it (%s)%s. `spatialhub smoke on %s %s` turns it back on", k,
              e.why.c_str(), e.feature == fguard::kDepthCopy ? "; the viewer's depth network takes over (estimated depth)" : "",
              guardApp().empty() ? "APPID" : guardApp().c_str(), k);
        timeline("smoke", std::string(k) + " off: " + e.why);
        if (!guardApp().empty()) remember.push_back({guardApp(), k, SPATIALHUB_LAYER_VERSION, e.why, (long)std::time(nullptr)});
        break;
      }
    }
  }
}
/* without g_mx: the card was lost; what worked in the last two seconds goes off for this game (nothing is left to measure) */
void guardRemember(const std::vector<fguard::Record> &recs);
void guardDeviceLost(Dispositivo *d) {
  std::vector<fguard::Record> remember;
  {
    std::lock_guard<std::mutex> g(g_mx);
    const double t = ahora();
    for (int f = 0; f < fguard::kCount; f++)
      if (d->guard.recentlyWorked(f, t, 2.0)) d->guard.forceOff(f, "the card was lost (VK_ERROR_DEVICE_LOST) while it worked");
    guardEvents(d, remember);
  }
  guardRemember(remember);
}
void guardRemember(const std::vector<fguard::Record> &recs) {
  for (const fguard::Record &r : recs)
    if (!fguard::remember(fguard::storePath(), r)) anota("[smoke] could not write %s: %s", fguard::storePath().c_str(), std::strerror(errno));
}

/* (3.0.24) THE STOP IN THE CARD'S MEMORY. MEASURED on 7 Dec 2026 with Spyro Reignited Trilogy (2560x1440 D24_UNORM_S8_UINT,
   the depth by use) on the RTX 4090: 422 FPS on the plain desktop, 294 in the 3D session with ODYSSEYVK_COMPARTIR=0 and 8
   with the copy on, the card at 99 % and only 110-160 W. The same 8 through the mirror (ODYSSEYVK_CAPA_ESPEJO=1): the cost is
   the image-to-buffer copy whose destination is in the computer's memory, not the import. A depth image goes to a buffer
   through a format conversion (D24 gives 4 bytes per point with its stencil byte left out), and with the destination across
   PCIe that conversion's scattered small writes cross the bus one by one. Now the image is copied into a buffer in the
   card's own memory and that buffer, whole and linear, to the shared memory (vkCmdCopyBuffer: one plain transfer). Raji's
   D32 was not hit as hard, but it takes the same path. If the card's buffer cannot be made, the copy goes straight as before.
   ODYSSEYVK_CAPA_DIRECTA=1 forces the old way (to compare) */
bool copiaDirecta() {
  static const bool s = [] {
    const char *e = std::getenv("ODYSSEYVK_CAPA_DIRECTA");
    return e && e[0] == '1';
  }();
  return s;
}
uint64_t stageSlotSize(const Imagen &im, uint64_t bpp) { return ((uint64_t)im.w * im.h * bpp + 255) / 256 * 256; }
bool hacerEtapa(Dispositivo *d, const Imagen &im, uint64_t bpp) {
  if (d->stageBuf) return true;
  if (d->stageFailed || copiaDirecta() || !d->copyBuf) return false;
  d->stageSlot = stageSlotSize(im, bpp);
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = d->stageSlot * ODVK_PROF_HUECOS;
  bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VkMemoryRequirements mr{};
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  bool ok = d->createBuffer(d->dev, &bi, nullptr, &d->stageBuf) == VK_SUCCESS;
  if (ok) {
    d->bufReqs(d->dev, d->stageBuf, &mr);
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = tipoMemoria(d, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    ok = ai.memoryTypeIndex != UINT32_MAX && d->alloc(d->dev, &ai, nullptr, &d->stageMem) == VK_SUCCESS &&
         d->bind(d->dev, d->stageBuf, d->stageMem, 0) == VK_SUCCESS;
  }
  if (!ok) {
    if (d->stageMem) d->free(d->dev, d->stageMem, nullptr);
    if (d->stageBuf) d->destroyBuffer(d->dev, d->stageBuf, nullptr);
    d->stageBuf = VK_NULL_HANDLE, d->stageMem = VK_NULL_HANDLE, d->stageFailed = true;
    anota("[compartir] no room in the card's memory for the depth's stop: it is copied straight to the shared memory");
    return false;
  }
  anota("[compartir] the depth goes through the card's memory (%u slots of %.1f MB) and from there, whole, to the shared memory",
        ODVK_PROF_HUECOS, d->stageSlot / 1048576.0);
  return true;
}

/* the card's four writes (see protocolo.h), in DLSS's command buffer */
/* `desde`: the layout the image is in if known (test mode, at the end of a render pass: compressed in
   DEPTH_STENCIL_ATTACHMENT_OPTIMAL); UNDEFINED = not known and it is copied as GENERAL, which is what is valid in the DLSS
   launch (there the game already left it in a read layout) */
void grabarCompartida(Dispositivo *d, VkCommandBuffer cb, VkImage img, const Imagen &im, VkImageLayout desde) {
  marcarLectura(d, img);
  const OdvkProfCabecera *c = (const OdvkProfCabecera *)d->shm;
  const uint64_t seq = ++d->seq;
  const uint64_t hueco = odvkHueco(c, seq % d->profHuecos);   /* (3.5.6) the ring's own length; the stage below keeps three */
  VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  auto paso = [&](VkPipelineStageFlags de, VkAccessFlags acDe) {
    mb.srcAccessMask = acDe;
    mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    d->barrier(cb, de, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
  };
  paso(VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_WRITE_BIT);
  d->updateBuf(cb, d->shmBuf, hueco, 8, &seq);
  paso(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  const uint64_t bpp = c->bytesPunto;
  const bool etapa = hacerEtapa(d, im, bpp);
  VkBufferImageCopy reg{};
  reg.bufferOffset = etapa ? (seq % ODVK_PROF_HUECOS) * d->stageSlot : hueco + ODVK_PROF_DATOS;
  reg.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
  reg.imageExtent = {im.w, im.h, 1};
  const bool conStencil = im.formato == VK_FORMAT_D16_UNORM_S8_UINT || im.formato == VK_FORMAT_D24_UNORM_S8_UINT ||
                          im.formato == VK_FORMAT_D32_SFLOAT_S8_UINT;
  VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  ib.image = img;
  /* (v1.18) with the depth-only layouts (those the game uses if it carries depth and stencil separately) the barrier goes
   only over the depth: the stencil is in another layout and is not touched */
  const bool soloProf = desde == VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL || desde == VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
  ib.subresourceRange = {(VkImageAspectFlags)(VK_IMAGE_ASPECT_DEPTH_BIT | (conStencil && !soloProf ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)), 0, 1, 0, 1};
  if (desde != VK_IMAGE_LAYOUT_UNDEFINED) {
    ib.oldLayout = desde, ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    ib.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    ib.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    d->barrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
  }
  d->copyImgBuf(cb, img, desde != VK_IMAGE_LAYOUT_UNDEFINED ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL,
                etapa ? d->stageBuf : d->shmBuf, 1, &reg);
  if (desde != VK_IMAGE_LAYOUT_UNDEFINED) {
    ib.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, ib.newLayout = desde;
    ib.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    ib.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
  }
  if (etapa) {   /* the card's buffer, whole, to the shared slot */
    paso(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkBufferCopy bc{};
    bc.srcOffset = reg.bufferOffset;
    bc.dstOffset = hueco + ODVK_PROF_DATOS;
    bc.size = (uint64_t)im.w * im.h * bpp;
    d->copyBuf(cb, d->stageBuf, d->shmBuf, 1, &bc);
  }
  paso(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  d->updateBuf(cb, d->shmBuf, hueco + odvkSeqDespues(c), 8, &seq);
  paso(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  d->updateBuf(cb, d->shmBuf, offsetof(OdvkProfCabecera, ultimoSeq), 8, &seq);
  mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT | VK_ACCESS_MEMORY_READ_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb,
             0, nullptr, 0, nullptr);
  d->copias++;
}

/* (v1.14) The layer's FPS limit as an EXACT AVERAGE. Each copy advances its turn by 1/limit; «at least 1/limit since the
   last one» is no good: the game's frames arrive in fixed jumps (16.7 ms at 60 fps) and with a limit of 50 «20 ms since the
   last one» lets one in every two through, 30 per second and not 50 (Rodolfo: «compensate the displayed frames to the
   loss»). That way 5 in every 6 come out, 50 per second. If the game runs slower than the limit, the turn does not fall
   behind by more than one interval: all its frames are copied, without bursts. 2 ms of slack for the clock's jitter. */
bool tocaPorTope(double &siguiente, double t, uint32_t tope) {
  const double intervalo = 1.0 / (double)tope;
  if (siguiente <= 0.0 || t - siguiente > intervalo) siguiente = t;
  if (t + 0.002 < siguiente) return false;
  siguiente += intervalo;
  return true;
}

/* (v1.18) The shared memory is remade with another depth measure only if the new one holds for half a second. If a game
   alternated two depths of different measures (Raji alternates two, but of the same one), remaking it on each frame would
   set one region aside per frame (tens of MB of /dev/shm, which is memory, until the game closes: see retirarCompartida)
   and would note two lines per frame. Meanwhile, the frames of the current measure are copied. A real change (another DLSS
   mode in the menu) stays: after 0.5 s it is remade */
bool medidaAguanta(Dispositivo *d, const Imagen &im, double t) {
  if (!d->shm) return true;   /* the first one, without waiting */
  if (d->nuevaDesde < 0.0 || d->nuevaW != im.w || d->nuevaH != im.h || d->nuevaFmt != im.formato)
    d->nuevaW = im.w, d->nuevaH = im.h, d->nuevaFmt = im.formato, d->nuevaDesde = t;
  return t - d->nuevaDesde >= 0.5;
}

/* on each DLSS launch: at most one copy every 4 ms (one per frame up to 250 per second) */
void compartir(Dispositivo *d, VkCommandBuffer cb, VkImage img, const Imagen &im,
               VkImageLayout desde = VK_IMAGE_LAYOUT_UNDEFINED) {
  static const bool kApagado = [] {
    const char *e = std::getenv("ODYSSEYVK_COMPARTIR");
    return e && e[0] == '0';
  }();
  if (kApagado || d->shmFallo || !d->updateBuf) return;   /* (v1.18) without an import the mirror goes: see crearCompartida */
  if (im.muestras != VK_SAMPLE_COUNT_1_BIT) return;
  if (d->shm && d->shmW == im.w && d->shmH == im.h && d->shmFmt == im.formato) {
    d->nuevaDesde = -1.0;   /* the current one comes back: the new one has to start counting again */
  } else {
    if (!medidaAguanta(d, im, ahora())) return;
    d->nuevaDesde = -1.0;
    if (!crearCompartida(d, im)) {
      d->shmFallo = true;
      return;
    }
  }
  if (!hayLector(d)) {
    if (d->latidoVisto) anota("[compartir] el visor dejo de leer: sin copias hasta que vuelva");
    d->latidoVisto = false;
    return;
  }
  if (!d->latidoVisto) anota("[compartir] el visor lee: copiando la profundidad cada cuadro");
  d->latidoVisto = true;
  const double t = ahora();
  /* (protocol v6) the layer's FPS limit, the one the viewer asks for (Ajustes → Fluidez), as an exact average (see
   tocaPorTope); with or without a limit, one copy every 4 ms at most */
  if (guardActive()) guardUpdateReader(d);
  const uint32_t tope = ((volatile OdvkProfCabecera *)d->shm)->lectorTopeFps;
  if (tope != d->topeVisto) {
    if (tope) anota("[compartir] tope de FPS de la capa: %u por segundo (lo pide el visor)", tope);
    else anota("[compartir] sin tope de FPS en la capa");
    d->topeVisto = tope;
  }
  if (t - d->ultimaCopia < 0.004) return;
  if (guardActive() && d->guard.hold(fguard::kDepthCopy)) return;   /* (3.0.24) measured, or switched off by Smoke */
  const uint32_t reducedCap = guardActive() && d->guard.reduced(fguard::kDepthCopy) ? fguard::kReducedPerSecond : 0;
  const uint32_t cap = reducedCap && (!tope || reducedCap < tope) ? reducedCap : tope;   /* Smoke's reduced way */
  if (cap > 0 && !tocaPorTope(d->siguienteCopia, t, cap)) return;
  d->ultimaCopia = t;
  grabarCompartida(d, cb, img, im, desde);
  d->guard.worked(fguard::kDepthCopy);
}

/* ---------- (v1.18) the depth by use: without DLSS, and with any card ---------- Rodolfo: «tambien quiero esto para que
   puedan usar mi programa en amd» and, with what was measured, «Sí, escríbela». DLSS's is found by the CUDA kernels, which
   only NVIDIA has. MEASURED with the names probe (below) in Cyberpunk, 28 Nov: the scene's depth buffer tells itself apart,
   by its use: 11 drawing passes per frame against one for each of the others, the same with DLSS (853x480) as with FSR2
   (1506x847); and the name of FSR's texture does not reach Vulkan in that game. It is ReShade's method:
     - WHICH (elegirPorUso, on each present): the depth buffer with most drawing passes in the frame, among those with the
       screen's shape (the shadows' are square) and a single sample. To change the chosen one, the new one has to win three
       frames in a row;
     - WHEN (copiaPorUso): right before the pass that CLEARS it, each frame's first. There it has whole the depth of the
       frame that has just ended, and the pass itself says which layout the image is in, which is what is needed to copy it
       well with the drivers that do look at layouts (AMD's and Intel's). It arrives one frame late;
     - WHERE TO: to the same shared memory, with compartir(): the viewer does not change.
   ODYSSEYVK_PROF_USO (until 29 Nov; the current one, in modoUso): not set (or 1), it is always valid when DLSS is not
   giving its own, with any card (at first, not set, it was only valid on those that are not NVIDIA; since the viewer's
   performance mode takes it too, Rodolfo: «Sí, hazlo», it is valid on all: a game without DLSS on an NVIDIA is exactly
   where it is needed); 2 = always, even if there is DLSS (to compare them); 0 = never. In the viewer the game depth's
   switch turns it off. What it does NOT do yet: games that draw with classic render passes (vkCmdBeginRenderPass); and if a
   game clears that buffer more than once per frame it is copied before the first one (the log says how many there are). */
/* (v1.18) «The native depth», by default the first one. Rodolfo: «la profundidad por imagen es mas rapida que la de dlss?,
   puedes nombrarla de forma especial y hacerla default si si, pero solo si es mas rapido correrlo asi en neuralforge
   activado». MEASURED on 29 Nov in Cyberpunk, in game, with DLSS (Transformer2, Ultra Performance) and its frame
   generation: DLSS's way delivers NO depth, with Neural Forge or without it (2.2 million launches, 0 with depth): the game
   now passes DLSS the depth in an 853x480 image of format 98 with an R32_SFLOAT view, which is not a depth one, and that
   way only recognises D16/D24/D32.
   The one by use does give it in both cases, and copying it takes no measurable frames from the game (with Neural Forge,
   164.8 and 164.8; without it, 258.9 without copying and 256.3 copying, within what the runs vary). So without setting
   anything it goes first, and DLSS's only when it has no buffer (a game of classic passes, which it does not count yet).
   ODYSSEYVK_PROF_USO=1 goes back to the earlier way (DLSS's first, and the one by use when DLSS does not give its own). */
int modoUso() {
  static const int m = [] {
    const char *e = std::getenv("ODYSSEYVK_PROF_USO");
    return e && e[0] >= '0' && e[0] <= '2' ? e[0] - '0' : -1;
  }();
  return m;
}
/* with g_mx */
/* with g_mx: what the viewer asks for (lectorFuente: its button, DLSS → Neural → Native); ODYSSEYVK_PROF_USO, if set, commands */
int wantedMode(Dispositivo *d) {
  const int m = modoUso();
  if (m >= 0 || !d->shm) return m;
  const uint32_t w = ((const volatile OdvkProfCabecera *)d->shm)->lectorFuente;
  return w == 1 ? 0 : w == 2 ? 2 : -1;
}
bool usoVale(Dispositivo *d) {
  const int m = wantedMode(d);
  if (m == 0) return false;
  if (m == 1) return ahora() - d->tLanzamiento >= 1.0;   /* the earlier way: not while DLSS is giving its own */
  return true;                                           /* by default (and with 2): whenever it has its buffer */
}
/* with g_mx: does DLSS's way share its own? With 2, never; by default, only if the one by use has gone a second without
   having its own ready (it chose no buffer, or the game stopped clearing it); with 0 or 1, whenever it has it */
bool dlssComparte(Dispositivo *d) {
  const int m = wantedMode(d);
  if (m == 2) return false;
  if (m == 0 || m == 1) return true;
  return ahora() - d->tUso >= 1.0;
}
/* on each present, with g_mx: which one it is, from what was counted in the frame */
void elegirPorUso(Dispositivo *d) {
  if (d->pasadasCuadro.empty()) return;   /* a present without draws: the generated frame's */
  VkImage mejor = VK_NULL_HANDLE;
  int pasadas = 0;
  uint32_t ancho = 0;
  for (const auto &kv : d->pasadasCuadro) {
    auto it = d->imagenes.find(kv.first);
    if (it == d->imagenes.end()) continue;
    const Imagen &m = it->second;
    if (!esProfundidad(m.formato) || m.muestras != VK_SAMPLE_COUNT_1_BIT || !(m.uso & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) continue;
    if (m.w < 320 || m.h < 180) continue;
    if (d->salidaW && d->salidaH) {   /* the screen's shape, with 3 % of slack */
      const double a = (double)m.w / (double)m.h, sal = (double)d->salidaW / (double)d->salidaH;
      if (a < sal * 0.97 || a > sal * 1.03) continue;
    }
    if (kv.second > pasadas || (kv.second == pasadas && m.w > ancho)) mejor = kv.first, pasadas = kv.second, ancho = m.w;
  }
  d->pasadasCuadro.clear();
  if (d->profUso != VK_NULL_HANDLE) d->usoLimpiezasAntes = d->usoLimpiezas;
  d->usoLimpiezas = 0;
  if (mejor == VK_NULL_HANDLE) return;
  d->switchesBy[d->depthFrames++ % 8] = d->runSwitches;
  d->runSwitches = 0;
  if (mejor == d->profUso) {
    d->candidataVeces = 0, d->usoPasadas = pasadas;
    return;
  }
  /* (v1.44) the pair: a game that keeps the previous frame's depth alternates two images, one per frame (Raji) */
  bool twins = false;
  if (auto e = d->imagenes.find(d->profUso); e != d->imagenes.end()) {
    const Imagen &a = e->second, &b = d->imagenes[mejor];
    twins = a.w == b.w && a.h == b.h && a.formato == b.formato;
    if (twins) {
      if (mejor != d->profPair && usoVale(d) && d->pairsTold++ < 5)
        anota("[uso] it alternates with another depth of the same size, %p: one copy per frame from both", (void *)mejor);
      d->profPair = mejor, d->pairWonAt = d->depthFrames;
    }
  }
  /* two images that alternate are one same candidate (v1.44): apart, neither would ever win 3 frames in a row */
  auto candidate = d->imagenes.find(d->profCandidata);
  const bool sameShape = candidate != d->imagenes.end() && candidate->second.w == d->imagenes[mejor].w &&
                         candidate->second.h == d->imagenes[mejor].h && candidate->second.formato == d->imagenes[mejor].formato;
  if (mejor != d->profCandidata) {
    if (!sameShape) d->candidataVeces = 0;
    d->profCandidata = mejor;
  }
  const bool sinElegida = d->profUso == VK_NULL_HANDLE || !d->imagenes.count(d->profUso);
  if (++d->candidataVeces < 3 && !sinElegida) return;
  d->profPair = twins ? d->profUso : VK_NULL_HANDLE;
  d->profUso = mejor, d->candidataVeces = 0, d->usoPasadas = pasadas, d->usoLimpiezasAntes = -1;
  const Imagen &m = d->imagenes[mejor];
  if (usoVale(d))
    anota("[uso] la profundidad por uso: %p %ux%u %s, %d pasadas de dibujo en el cuadro (la pantalla, %ux%u)", (void *)mejor,
          m.w, m.h, formato(m.formato).c_str(), pasadas, d->salidaW, d->salidaH);
}
/* with g_mx: is the game alternating profUso and profPair, one frame each? They take turns: about one change per frame, and
   the other one still wins frames. A game that draws into both in each frame changes twice or more (Unreal's custom depth,
   of the same size) */
bool pairActive(Dispositivo *d) {
  if (d->profPair == VK_NULL_HANDLE || !d->imagenes.count(d->profPair) || d->depthFrames - d->pairWonAt > 4) return false;
  int sum = 0;
  for (int x : d->switchesBy) sum += x;
  return sum >= 5 && sum <= 11;
}
/* before starting a drawing pass, WITHOUT g_mx: if it clears the chosen one, what it has is copied first. (v1.44) With a pair,
   when the game goes from one image to the other, the one it leaves holds the frame it has just finished: that one is copied.
   MEASURED in Raji (30 Nov, its passes recorded): each frame's first three passes into its image come before the clear, and it
   keeps the previous frame's: copying only on the clear of the chosen one, 12 depths per second for a game at 24, each one two
   frames old. Its layout is not known here; NVIDIA's driver does not look at it when copying (DLSS's way, above, does the
   same). On the other cards, the one being cleared, which is: one per frame, though older */
void copiaPorUso(Dispositivo *d, VkCommandBuffer cb, const VkRenderingInfo *ri) {
  const VkRenderingAttachmentInfo *pa = ri->pDepthAttachment;
  if (!pa || pa->imageView == VK_NULL_HANDLE) return;
  const bool clears = pa->loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR;
  std::lock_guard<std::mutex> g(g_mx);
  if (d->profUso == VK_NULL_HANDLE) return;
  auto v = d->vistas.find(pa->imageView);
  if (v == d->vistas.end()) return;
  const VkImage img = v->second.img;
  if (img != d->profUso && img != d->profPair) return;
  if (clears && img == d->profUso) d->usoLimpiezas++;
  /* the turn: the image left behind has just been finished */
  VkImage finished = VK_NULL_HANDLE;
  int finishedPasses = 0;
  if (img != d->runImage) {
    if (d->runImage != VK_NULL_HANDLE && (d->runImage == d->profUso || d->runImage == d->profPair)) {
      finished = d->runImage, finishedPasses = d->runPasses;
      d->lastRunPasses[finished] = finishedPasses;
      d->runSwitches++;
    }
    d->runImage = img, d->runPasses = 0;
  }
  d->runPasses++;
  if (ri->flags & VK_RENDERING_RESUMING_BIT) return;   /* it resumes a suspended pass: nothing can be recorded in between */
  if (!usoVale(d)) return;
  const bool pair = pairActive(d);
  VkImage source = VK_NULL_HANDLE;
  VkImageLayout layout = pa->imageLayout;
  if (pair && d->nvidia) {
    auto before = d->lastRunPasses.find(img);
    const bool enough = before == d->lastRunPasses.end() || finishedPasses * 2 >= before->second;
    if (finished != VK_NULL_HANDLE && d->imagenes.count(finished) && enough) source = finished, layout = VK_IMAGE_LAYOUT_UNDEFINED;
  } else if (pair) {
    if (clears && d->usoCopiadaEn != d->presentes) source = img;
  }
  /* without a pair, as always: the chosen one, when it is cleared, once per present. With one, only if nothing has come out in
     4 presents */
  if (source == VK_NULL_HANDLE) {
    if (!clears || img != d->profUso || d->usoCopiadaEn == d->presentes) return;
    if (pair && d->presentes - d->usoCopiadaEn < 4) return;
    source = img;
  }
  auto it = d->imagenes.find(source);
  if (it == d->imagenes.end()) return;
  d->usoCopiadaEn = d->presentes;
  d->tUso = ahora();   /* (v1.18) it has it ready: DLSS's way keeps quiet */
  const long antes = d->copias;
  const uint64_t beforeSeq = d->seq;
  compartir(d, cb, source, it->second, layout);
  if (d->shm && d->seq != beforeSeq) depth_timeline::recorded(d->shm, d->presentes, d->seq, 1);
  if (d->shm) ((volatile OdvkProfCabecera *)d->shm)->origen = 1;   /* the viewer says where it comes from */
  if (d->copias != antes && d->usoCopias++ == 0)
    anota("[uso] primera copia: antes de la limpieza, en el diseno %d · %d pasadas y %d limpiezas en el cuadro anterior",
          (int)pa->imageLayout, d->usoPasadas, d->usoLimpiezasAntes);
}

/* ---------- device hooks ---------- */
/* ---------- (v1.18) the names probe: towards FSR's depth ---------- Rodolfo: «hay forma de que veas como leer la
   profundidad en fsr?» and «Sí, haz la sonda, pero tambien quiero esto para que puedan usar mi programa en amd». DLSS's
   depth is found by something only NVIDIA has (the CUDA kernels, above). FSR are the game's compute shaders, with none of
   that; but (read in AMD's code) it keeps the game's depth in a texture of its own, `FSR2_DilatedDepth` (R32_FLOAT, at the
   render resolution; in FSR3, `FSR3UPSCALER_DilatedDepth`), and always gives it that name. With Proton, vkd3d-proton passes
   the names to Vulkan (vkSetDebugUtilsObjectNameEXT) if it carries `VKD3D_CONFIG=debug_utils` (the option is in GE-Proton's
   d3d12core.dll). This probe changes nothing of the game: with ODYSSEYVK_CAPA_NOMBRES=1 it notes in
   /tmp/odysseyvk-capa-<uid>/nombres-<pid>.log
     - whether the program turned VK_EXT_debug_utils on (without it no name arrives);
     - the images' names, with their format and size: the first 60 and all that sound like an upscaler or depth (fsr, xess,
       dlss, depth, dilated, motion, velocity...);
     - and once per second (the first 20; then every 10 s): the frames, the compute dispatches and the depth buffers most
       drawn in, which is the other way if the names do not arrive (ReShade's).
   Without the variable it hooks none of this. */
bool nombresActivo() {
  static const bool s = [] {
    const char *e = std::getenv("ODYSSEYVK_CAPA_NOMBRES");
    return e && e[0] == '1' && !bridgeOnly();
  }();
  return s;
}
struct SondaNombres {
  std::mutex mx;   /* always taken AFTER g_mx, never before */
  FILE *f = nullptr;
  long lineas = 0;
  long nombres = 0, deImagen = 0, interesan = 0;
  long despachos = 0, cuadros = 0;
  int resumenes = 0;
  double tUltimo = -1.0;
  std::unordered_map<VkImage, std::string> porImagen;
  std::unordered_map<VkImage, long> pasadasProf;   /* since the last summary */
  std::unordered_set<std::string> dichos;          /* the names of what is not an image, once each */
  bool candidatasDichas = false;
};
SondaNombres g_nom;
/* with g_nom.mx taken */
void anotaNom(const char *fmt, ...) {
  if (g_nom.lineas >= 6000) return;   /* the file's limit */
  if (!g_nom.f) {
    mkdir(carpeta().c_str(), 0700);
    g_nom.f = std::fopen((carpeta() + "/nombres-" + std::to_string((long)getpid()) + ".log").c_str(), "we");
    if (!g_nom.f) return;
  }
  va_list ap;
  va_start(ap, fmt);
  std::vfprintf(g_nom.f, fmt, ap);
  va_end(ap);
  std::fputc('\n', g_nom.f);
  std::fflush(g_nom.f);
  if (++g_nom.lineas == 6000) std::fputs("[nombres] tope de lineas: no se apunta mas\n", g_nom.f), std::fflush(g_nom.f);
}
bool nombreInteresa(const char *n) {
  std::string m;
  for (const char *p = n; *p; p++) m.push_back((char)std::tolower((unsigned char)*p));
  for (const char *k : {"fsr", "xess", "dlss", "depth", "dilated", "motion", "velocity", "upscal", "reactive"})
    if (m.find(k) != std::string::npos) return true;
  return false;
}
std::string formato(VkFormat f);
VKAPI_ATTR VkResult VKAPI_CALL SetDebugUtilsObjectNameEXT(VkDevice device, const VkDebugUtilsObjectNameInfoEXT *info) {
  Dispositivo *d;
  bool hayImagen = false;
  Imagen im{};
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
    if (info && info->objectType == VK_OBJECT_TYPE_IMAGE) {
      auto it = d->imagenes.find((VkImage)info->objectHandle);
      if (it != d->imagenes.end()) im = it->second, hayImagen = true;
    }
  }
  if (info && info->pObjectName) {
    std::lock_guard<std::mutex> g(g_nom.mx);
    g_nom.nombres++;
    const bool interesa = nombreInteresa(info->pObjectName);
    if (interesa) g_nom.interesan++;
    if (info->objectType == VK_OBJECT_TYPE_IMAGE) {
      g_nom.deImagen++;
      g_nom.porImagen[(VkImage)info->objectHandle] = info->pObjectName;
      /* those vkd3d-proton names by itself («Placed Texture (cookie 53)») say nothing: only the first 60 */
      const bool deVkd3d = std::strstr(info->pObjectName, " (cookie ") != nullptr;
      if (interesa || !deVkd3d || g_nom.deImagen <= 60) {
        if (hayImagen)
          anotaNom("[nombre] imagen %p «%s» %ux%u %s uso 0x%x%s", (void *)info->objectHandle, info->pObjectName, im.w, im.h,
                   formato(im.formato).c_str(), (unsigned)im.uso, interesa ? " · INTERESA" : "");
        else
          anotaNom("[nombre] imagen %p «%s» (no la vio crear la capa)%s", (void *)info->objectHandle, info->pObjectName,
                   interesa ? " · INTERESA" : "");
      }
    } else if (interesa && g_nom.dichos.size() < 1500 && g_nom.dichos.insert(info->pObjectName).second) {
      /* each different name once: Streamline's repeat on each frame */
      anotaNom("[nombre] objeto de tipo %d «%s» · INTERESA", (int)info->objectType, info->pObjectName);
    }
  }
  return d->ponNombre ? d->ponNombre(device, info) : VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL CmdDispatch(VkCommandBuffer cb, uint32_t x, uint32_t y, uint32_t z) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  {
    std::lock_guard<std::mutex> g(g_nom.mx);
    g_nom.despachos++;
  }
  d->despacha(cb, x, y, z);
}
VKAPI_ATTR void VKAPI_CALL CmdDispatchIndirect(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  {
    std::lock_guard<std::mutex> g(g_nom.mx);
    g_nom.despachos++;
  }
  d->despachaIndirecto(cb, b, o);
}
/* a drawing pass with a depth buffer: which one it is counted in. With g_mx NOT taken */
void sondaPasada(Dispositivo *d, const VkRenderingInfo *ri) {
  if (!ri->pDepthAttachment || ri->pDepthAttachment->imageView == VK_NULL_HANDLE) return;
  VkImage img = VK_NULL_HANDLE;
  {
    std::lock_guard<std::mutex> g(g_mx);
    auto v = d->vistas.find(ri->pDepthAttachment->imageView);
    if (v != d->vistas.end()) img = v->second.img;
  }
  if (img == VK_NULL_HANDLE) return;
  std::lock_guard<std::mutex> g(g_nom.mx);
  g_nom.pasadasProf[img]++;
}
/* on each present: the summary, once per second the first 20 and then every 10 s. With g_mx NOT taken */
void sondaPresenta(Dispositivo *d) {
  const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  std::vector<std::pair<long, VkImage>> prof;
  {
    std::lock_guard<std::mutex> g(g_nom.mx);
    g_nom.cuadros++;
    if (g_nom.tUltimo < 0.0) g_nom.tUltimo = t;
    if (t - g_nom.tUltimo < (g_nom.resumenes < 20 ? 1.0 : 10.0)) return;
    for (const auto &kv : g_nom.pasadasProf) prof.push_back({kv.second, kv.first});
  }
  std::sort(prof.begin(), prof.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
  if (prof.size() > 5) prof.resize(5);
  std::vector<Imagen> ims(prof.size());
  std::vector<bool> hay(prof.size(), false);
  {
    std::lock_guard<std::mutex> g(g_mx);
    for (size_t i = 0; i < prof.size(); i++) {
      auto it = d->imagenes.find(prof[i].second);
      if (it != d->imagenes.end()) ims[i] = it->second, hay[i] = true;
    }
  }
  /* once, in summary 12: the colour images of a single channel (or two) that measure the same as the most used depth
   buffer. Among them are the copies of the depth the upscalers make (FSR2's is R32_SFLOAT), whether
     they have a name or not */
  std::vector<std::pair<VkImage, Imagen>> cand;
  bool tocaCandidatas = false;
  {
    std::lock_guard<std::mutex> gn(g_nom.mx);
    tocaCandidatas = !g_nom.candidatasDichas && g_nom.resumenes >= 12 && !prof.empty() && hay[0];
  }
  if (tocaCandidatas) {
    std::lock_guard<std::mutex> g(g_mx);
    for (const auto &kv : d->imagenes) {
      const VkFormat f = kv.second.formato;
      const bool unCanal = f == VK_FORMAT_R32_SFLOAT || f == VK_FORMAT_R32_UINT || f == VK_FORMAT_R16_SFLOAT || f == VK_FORMAT_R16_UNORM ||
                           f == VK_FORMAT_R32G32_SFLOAT || f == VK_FORMAT_R16G16_SFLOAT;
      if (unCanal && kv.second.w == ims[0].w && kv.second.h == ims[0].h && cand.size() < 60) cand.push_back(kv);
    }
  }
  std::lock_guard<std::mutex> g(g_nom.mx);
  if (tocaCandidatas) {
    g_nom.candidatasDichas = true;
    anotaNom("[candidatas] imagenes de uno o dos canales de %ux%u (lo que mide el bufer de profundidad mas usado): %zu", ims[0].w,
             ims[0].h, cand.size());
    for (const auto &kv : cand) {
      const auto nm = g_nom.porImagen.find(kv.first);
      anotaNom("[candidata] %p %s uso 0x%x «%s»", (void *)kv.first, formato(kv.second.formato).c_str(), (unsigned)kv.second.uso,
               nm != g_nom.porImagen.end() ? nm->second.c_str() : "sin nombre");
    }
  }
  std::string lista;
  char tmp[256];
  for (size_t i = 0; i < prof.size(); i++) {
    const auto nm = g_nom.porImagen.find(prof[i].second);
    if (hay[i])
      std::snprintf(tmp, sizeof tmp, " [%ux%u %s x%ld%s%s%s]", ims[i].w, ims[i].h, formato(ims[i].formato).c_str(), prof[i].first,
                    nm != g_nom.porImagen.end() ? " «" : "", nm != g_nom.porImagen.end() ? nm->second.c_str() : "",
                    nm != g_nom.porImagen.end() ? "»" : "");
    else
      std::snprintf(tmp, sizeof tmp, " [%p x%ld]", (void *)prof[i].second, prof[i].first);
    lista += tmp;
  }
  anotaNom("[resumen] %.0f s: %ld cuadros · %ld despachos de computo · nombres %ld (%ld de imagen, %ld que interesan) · pasadas "
           "con profundidad, por bufer:%s",
           t - g_nom.tUltimo, g_nom.cuadros, g_nom.despachos, g_nom.nombres, g_nom.deImagen, g_nom.interesan,
           lista.empty() ? " ninguna" : lista.c_str());
  g_nom.tUltimo = t, g_nom.cuadros = 0, g_nom.despachos = 0;
  g_nom.pasadasProf.clear();
  g_nom.resumenes++;
}

VKAPI_ATTR VkResult VKAPI_CALL CreateImage(VkDevice device, const VkImageCreateInfo *ci, const VkAllocationCallbacks *a, VkImage *img) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  VkImageCreateInfo c = *ci;
  if (esProfundidad(c.format)) c.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;   /* to be able to copy it */
  motionUsage(d, c);   /* (3.1.4) and the float images that may be the motion vectors, to reduce them for Weft */
  /* phase 3 (probe): also the large colour ones of the formats that are saved, which DLSS may use */
  /* (phase 3b) and the colour render targets: among them is where the HUD is drawn */
  if (sonda() && bytesColor(c.format) && c.extent.width >= 1280 && c.samples == VK_SAMPLE_COUNT_1_BIT &&
      (c.usage & (VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)))
    c.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  /* phase 3c: the large RGBA8 targets, among which is the HUD's image, to be able to reduce it */
  if (hudActivo() && esRgba8(c.format) && c.extent.width >= 1280 && c.samples == VK_SAMPLE_COUNT_1_BIT &&
      (c.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT))
    c.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  const VkResult r = d->createImage(device, &c, a, img);
  if (r == VK_SUCCESS) {
    std::lock_guard<std::mutex> g(g_mx);
    d->imagenes[*img] = {c.format, c.extent.width, c.extent.height, c.samples, c.usage, c.flags};
    if (esProfundidad(c.format)) d->ultimaCreada = *img;
  }
  return r;
}
VKAPI_ATTR void VKAPI_CALL DestroyImage(VkDevice device, VkImage img, const VkAllocationCallbacks *a) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
    d->imagenes.erase(img);
    d->pasadasCuadro.erase(img);
    if (d->profUso == img) d->profUso = VK_NULL_HANDLE;
    if (d->profCandidata == img) d->profCandidata = VK_NULL_HANDLE;
    if (nombresActivo()) {
      std::lock_guard<std::mutex> gn(g_nom.mx);
      g_nom.porImagen.erase(img), g_nom.pasadasProf.erase(img);
    }
    d->vistasDeProfundidad.erase(img);
    d->colorDlss.erase(img);
    if (d->ultimaPedida == img) d->ultimaPedida = VK_NULL_HANDLE;
    if (d->ultimaCreada == img) d->ultimaCreada = VK_NULL_HANDLE;
    d->profundidadesDlss.erase(img);
    d->usoComoProfundidad.erase(img);
    d->lastRunPasses.erase(img);
    if (d->profPair == img) d->profPair = VK_NULL_HANDLE;
    if (d->runImage == img) d->runImage = VK_NULL_HANDLE;
    if (d->profElegida == img) d->profElegida = VK_NULL_HANDLE;
    d->profAnunciadas.erase(img);
    neuralForget(d, img);
    /* (v1.13) we read it just now: it is set aside (see kAplazar) */
    auto l = d->leidaEn.find(img);
    const bool aplazar = aplazarTodo() || (l != d->leidaEn.end() && d->presentes - l->second < kAplazar);
    if (l != d->leidaEn.end()) {
      if (aplazar && ++d->aplazadosTotal <= 40)
        anota("[aplazar] el juego destruye %p, que la tarjeta leyo por nosotros hace %ld presentaciones: se destruye "
              "dentro de %ld", (void *)img, d->presentes - l->second, kAplazar);
      d->leidaEn.erase(l);
    } else if (aplazar) {
      d->aplazadosTotal++;
    }
    d->memoriaDe.erase(img);
    if (aplazar) {
      d->aplazados.push_back({img, VK_NULL_HANDLE, a, d->presentes});
      return;
    }
  }
  d->destroyImage(device, img, a);
}

/* (v1.13) each image's memory, so as not to release it with a read of ours pending (see kAplazar) */
VKAPI_ATTR VkResult VKAPI_CALL BindImageMemory(VkDevice device, VkImage img, VkDeviceMemory mem, VkDeviceSize off) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  const VkResult r = d->bindImg(device, img, mem, off);
  if (r == VK_SUCCESS && mem != VK_NULL_HANDLE) {
    std::lock_guard<std::mutex> g(g_mx);
    d->memoriaDe[img] = mem;
  }
  return r;
}
VkResult bindImagenes2(VkDevice device, uint32_t n, const VkBindImageMemoryInfo *bi, bool khr) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  const VkResult r = khr ? d->bindImg2KHR(device, n, bi) : d->bindImg2(device, n, bi);
  if (r == VK_SUCCESS) {
    std::lock_guard<std::mutex> g(g_mx);
    for (uint32_t i = 0; i < n; i++)
      if (bi[i].memory != VK_NULL_HANDLE) d->memoriaDe[bi[i].image] = bi[i].memory;
  }
  return r;
}
VKAPI_ATTR VkResult VKAPI_CALL BindImageMemory2(VkDevice device, uint32_t n, const VkBindImageMemoryInfo *bi) {
  return bindImagenes2(device, n, bi, false);
}
VKAPI_ATTR VkResult VKAPI_CALL BindImageMemory2KHR(VkDevice device, uint32_t n, const VkBindImageMemoryInfo *bi) {
  return bindImagenes2(device, n, bi, true);
}
VKAPI_ATTR void VKAPI_CALL FreeMemory(VkDevice device, VkDeviceMemory mem, const VkAllocationCallbacks *a) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
    auto l = d->memLeidaEn.find(mem);
    const bool aplazar = mem != VK_NULL_HANDLE &&
                         (aplazarTodo() || (l != d->memLeidaEn.end() && d->presentes - l->second < kAplazar));
    if (l != d->memLeidaEn.end()) {
      if (aplazar && ++d->aplazadosTotal <= 40)
        anota("[aplazar] el juego suelta la memoria %p de una imagen que la tarjeta leyo por nosotros hace %ld "
              "presentaciones: se suelta dentro de %ld", (void *)mem, d->presentes - l->second, kAplazar);
      d->memLeidaEn.erase(l);
    } else if (aplazar) {
      d->aplazadosTotal++;
    }
    if (aplazar) {
      d->aplazados.push_back({VK_NULL_HANDLE, mem, a, d->presentes});
      return;
    }
  }
  d->free(device, mem, a);
}
/* releases what was set aside: what has completed kAplazar (or everything, when closing the device). Outside g_mx; first
   the images and then the memories */
void soltarAplazados(Dispositivo *d, std::vector<Dispositivo::Aplazado> &lista) {
  for (const Dispositivo::Aplazado &x : lista)
    if (x.img != VK_NULL_HANDLE) d->destroyImage(d->dev, x.img, x.a);
  for (const Dispositivo::Aplazado &x : lista)
    if (x.mem != VK_NULL_HANDLE) d->free(d->dev, x.mem, x.a);
  lista.clear();
}
VKAPI_ATTR VkResult VKAPI_CALL CreateImageView(VkDevice device, const VkImageViewCreateInfo *ci, const VkAllocationCallbacks *a, VkImageView *v) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  const VkResult r = d->createView(device, ci, a, v);
  if (r == VK_SUCCESS) {
    std::lock_guard<std::mutex> g(g_mx);
    d->vistas[*v] = {ci->image, ci->format};
  }
  return r;
}
VKAPI_ATTR void VKAPI_CALL DestroyImageView(VkDevice device, VkImageView v, const VkAllocationCallbacks *a) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
    d->vistas.erase(v);
  }
  d->destroyView(device, v, a);
}

void apuntarNumero(Dispositivo *d, const VkImageViewHandleInfoNVX *info, uint64_t n) {
  d->pedidos++;
  d->numeros[n] = info->imageView;
  d->numeros32.insert((uint32_t)n);
  neuralNoteHandle(d, info, n);
  {
    auto v = d->vistas.find(info->imageView);
    if (v != d->vistas.end()) {
      auto im = d->imagenes.find(v->second.img);
      if (im != d->imagenes.end() && esProfundidad(im->second.formato)) {
        d->ultimaPedida = v->second.img;
        d->profundidadesDlss.insert(v->second.img);
      }
      else if (im != d->imagenes.end()) d->colorDlss[v->second.img] |= 1u << (uint32_t)info->descriptorType;
    }
  }
  if (d->pedidos <= 300) {
    auto v = d->vistas.find(info->imageView);
    if (v != d->vistas.end()) {
      auto im = d->imagenes.find(v->second.img);
      if (im != d->imagenes.end())
        anota("[numero] %ld · %ux%u %s (vista %s) · descriptor %d", d->pedidos, im->second.w, im->second.h,
              formato(im->second.formato).c_str(), formato(v->second.formato).c_str(), (int)info->descriptorType);
    }
  }
}
VKAPI_ATTR uint32_t VKAPI_CALL GetImageViewHandleNVX(VkDevice device, const VkImageViewHandleInfoNVX *info) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  const uint32_t n = d->handle32(device, info);
  std::lock_guard<std::mutex> g(g_mx);
  apuntarNumero(d, info, n);
  return n;
}
VKAPI_ATTR uint64_t VKAPI_CALL GetImageViewHandle64NVX(VkDevice device, const VkImageViewHandleInfoNVX *info) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  const uint64_t n = d->handle64(device, info);
  std::lock_guard<std::mutex> g(g_mx);
  apuntarNumero(d, info, n);
  return n;
}

/* the view numbers that appear in the launch's parameters */
void buscarEn(Dispositivo *d, const uint8_t *p, size_t bytes, std::vector<VkImageView> &out) {
  for (size_t o = 0; o + 4 <= bytes; o += 4) {
    uint32_t v32;
    std::memcpy(&v32, p + o, 4);
    if (v32 && d->numeros32.count(v32)) {
      auto it = d->numeros.find(v32);
      if (it != d->numeros.end()) out.push_back(it->second);
    }
    if ((o % 8) == 0 && o + 8 <= bytes) {
      uint64_t v64;
      std::memcpy(&v64, p + o, 8);
      if (v64 > 0xFFFFFFFFull) {
        auto it = d->numeros.find(v64);
        if (it != d->numeros.end()) out.push_back(it->second);
      }
    }
  }
}

/* (v1.13) The depth that is copied, with g_mx taken. MEASURED in Cyberpunk, 26 Nov 17:07: on entering and leaving the menu
   the game remakes its images and DLSS asks for a number for several depth ones in a row (41 to 65); the LAST one asked for
   used to be copied, and that one did not have to be the one the game uses in that frame. The game freed it while our copy
   waited on the card: «NVRM: Xid 31 ... MMU Fault: ENGINE CE0 ...
   FAULT_PTE ACCESS_TYPE_VIRT_READ» (the copy engine reading memory that no longer existed) and the game crashed with
   «Device Removed». It is the same that at 15:54 gave a depth full of NaN (then the memory still existed). Now only an
   image DLSS asked a number for AND the game used as a depth target in the last 3 frames is valid: that one is used by the
   game itself in this frame and it does not release it until finishing it, after our copy. If there is none, it is not
   copied (the viewer waits half a second and goes back to the network). */
VkImage elegirProfundidad(Dispositivo *d, Imagen *im) {
  VkImage mejor = VK_NULL_HANDLE;
  long uso = 0;
  for (VkImage i : d->profundidadesDlss) {
    auto u = d->usoComoProfundidad.find(i);
    if (u == d->usoComoProfundidad.end()) continue;
    if (mejor == VK_NULL_HANDLE || u->second > uso) mejor = i, uso = u->second;
  }
  auto it = mejor != VK_NULL_HANDLE ? d->imagenes.find(mejor) : d->imagenes.end();
  const bool vale = it != d->imagenes.end() && uso >= d->presentes - 3;
  if (vale && mejor != d->profElegida && d->profAnunciadas.insert(mejor).second)
    anota("[compartir] la profundidad de DLSS: %p %ux%u %s, banderas 0x%x (el juego la usa como profundidad en este "
          "cuadro%s)", (void *)mejor, it->second.w, it->second.h, formato(it->second.formato).c_str(),
          (unsigned)it->second.flags, d->profAnunciadas.size() > 1 ? "; las ya vistas no se vuelven a apuntar" : "");
  else if (!vale && (d->profElegida != VK_NULL_HANDLE || !d->profAvisada))
    anota("[compartir] ninguna profundidad de DLSS en uso en este cuadro (%zu pedidas): no se copia hasta que vuelva una",
          d->profundidadesDlss.size());
  d->profAvisada = true;
  d->profElegida = vale ? mejor : VK_NULL_HANDLE;
  if (!vale) return VK_NULL_HANDLE;
  *im = it->second;
  return mejor;
}

VKAPI_ATTR void VKAPI_CALL CmdCuLaunchKernelNVX(VkCommandBuffer cb, const VkCuLaunchInfoNVX *li) {
  Dispositivo *d;
  NeuralLaunch neural;   /* (2.6.31) only filled with the plugin in: see neural_hook.h */
  VkImage motionDepth = VK_NULL_HANDLE;   /* (3.1.4) this launch's depth: its size is the render size the vectors have */
  Imagen motionDepthIm{};
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
    d->lanzamientos++;
    if (d->primerLanzamiento <= 0.0) {
      d->primerLanzamiento = ahora();
      anota("[lanzar] primer lanzamiento de nucleo (DLSS u otro NGX)");
    }
    mirarPeticion(d);
    if (sonda()) d->cbs[cb].trasDlss = true;   /* phase 3b: what is drawn later in this buffer goes after DLSS */
    std::vector<VkImageView> vistas;
    /* the parameters: each one is a pointer to its value (sizes we do not know: 4 bytes are read) */
    for (size_t i = 0; li && i < li->paramCount; i++)
      if (li->pParams && li->pParams[i]) buscarEn(d, (const uint8_t *)li->pParams[i], 4, vistas);
    /* CUDA's «extras»: {BUFFER_POINTER=1, ptr, BUFFER_SIZE=2, &size, END=0} */
    if (li && li->pExtras && li->extraCount > 0 && d->extrasVistos < 6) {
      d->extrasVistos++;
      std::string crudo;
      char tmp[64];
      for (size_t i = 0; i < li->extraCount && i < 8; i++) {
        std::snprintf(tmp, sizeof tmp, " [%zu]=%p", i, li->pExtras[i]);
        crudo += tmp;
      }
      anota("[extra] lanzamiento %ld · %zu extra:%s", d->lanzamientos, li->extraCount, crudo.c_str());
      for (size_t i = 0; i < li->extraCount && i < 2; i++) {
        const uintptr_t v = (uintptr_t)li->pExtras[i];
        if (v > 0x10000 &&
#if UINTPTR_MAX > UINT32_MAX
            v < 0x7fffffffffffull &&
#endif
            (v % 8) == 0) {
          const uint32_t *w = (const uint32_t *)li->pExtras[i];
          std::string hex;
          for (int k = 0; k < 16; k++) {
            std::snprintf(tmp, sizeof tmp, " %08x", w[k]);
            hex += tmp;
          }
          anota("[extra]   [%zu] apunta a:%s", i, hex.c_str());
        }
      }
    }
    const void *bufp = nullptr;
    size_t buft = 0;
    for (size_t i = 0; li && li->pExtras && i + 1 < li->extraCount; i += 2) {
      const uintptr_t clave = (uintptr_t)li->pExtras[i];
      if (clave == 0) break;
      if (clave == 1) bufp = li->pExtras[i + 1];
      else if (clave == 2 && li->pExtras[i + 1]) buft = *(const size_t *)li->pExtras[i + 1];
    }
    if (bufp && buft && buft < (1u << 20)) buscarEn(d, (const uint8_t *)bufp, buft, vistas);
    VkImage prof = VK_NULL_HANDLE;
    Imagen improf{};
    std::string lista;
    for (VkImageView v : vistas) {
      auto vv = d->vistas.find(v);
      if (vv == d->vistas.end()) continue;
      auto im = d->imagenes.find(vv->second.img);
      if (im == d->imagenes.end()) continue;
      if (d->detallados < 60) lista += " " + std::to_string(im->second.w) + "x" + std::to_string(im->second.h) + ":" + formato(im->second.formato);
      if (esProfundidad(im->second.formato) && prof == VK_NULL_HANDLE) prof = vv->second.img, improf = im->second;
    }
    if (d->detallados < 60 && (!vistas.empty() || d->detallados < 10)) {
      d->detallados++;
      anota("[lanzar] %ld · parametros %zu, extra %zu (bufer de %zu bytes) · imagenes:%s", d->lanzamientos,
            li ? li->paramCount : 0, li ? li->extraCount : 0, buft, lista.empty() ? " (ninguna conocida)" : lista.c_str());
    }
    /* this launch's one, if the parameters named it (they do not in Cyberpunk); otherwise, elegirProfundidad */
    VkImage elegida = prof;
    Imagen imElegida = improf;
    if (elegida == VK_NULL_HANDLE) elegida = elegirProfundidad(d, &imElegida);
    if (prof == VK_NULL_HANDLE && d->armado && elegida != VK_NULL_HANDLE) {
      anota("[volcar] por la profundidad de DLSS que el juego usa en este cuadro (los parametros no la nombran)");
      grabarCopia(d, cb, elegida, imElegida);
    }
    /* phase 2 (with ODYSSEYVK_PROF_USO=2, DLSS's keeps quiet: only the depth by use goes, to compare them) */
    /* (v1.18) while DLSS gives a depth, the depth by use does not copy. It counts that it GIVES it, not that it launches:
   MEASURED in Cyberpunk's menu, DLSS launches kernels on each frame (frame generation) without asking
       for any depth image («0 pedidas»), and counting launches the one by use never came in there */
    if (elegida != VK_NULL_HANDLE) d->tLanzamiento = ahora();
    motionDepth = elegida, motionDepthIm = imElegida;
    if (d->neural) neuralGather(d, li, elegida, imElegida, &neural);
    /* (3.0.54) Smoke leaves the plugin's hook alone (feature_guard.h, «debe excluirlo»): the plugin has its own watchdog */
    if (elegida != VK_NULL_HANDLE && dlssComparte(d)) {
      const uint64_t beforeSeq = d->seq;
      compartir(d, cb, elegida, imElegida);
      if (d->shm && d->seq != beforeSeq) depth_timeline::recorded(d->shm, d->presentes, d->seq, 0);
      if (d->shm) ((volatile OdvkProfCabecera *)d->shm)->origen = 0;
    }
    if (prof != VK_NULL_HANDLE) {
      d->conProfundidad++;
      if (!d->vistasDeProfundidad.count(prof)) {
        d->vistasDeProfundidad.insert(prof);
        anota("[profundidad] DLSS lee una imagen de profundidad: %ux%u %s (%zu distintas hasta ahora)", improf.w, improf.h,
              formato(improf.formato).c_str(), d->vistasDeProfundidad.size());
      }
      if (d->armado) grabarCopia(d, cb, prof, improf);
    }
    const double t = ahora();
    if (t - d->ultimoResumen >= 10.0) {
      d->ultimoResumen = t;
      anota("[resumen] numeros pedidos %ld · lanzamientos %ld · con profundidad %ld · imagenes de profundidad leidas %zu · "
            "copias al visor %ld · mascaras del HUD %ld (capas en el ultimo cuadro %d) · apartadas %ld (%zu ahora)",
            d->pedidos, d->lanzamientos, d->conProfundidad, d->vistasDeProfundidad.size(), d->copias, d->hudCopias,
            d->hudCapasCuadro, d->aplazadosTotal, d->aplazados.size());
    }
  }
  /* (2.6.31) the plugin's work goes right before the first kernel that reads the colour input, and right after the one
     that writes the output: recorded here, in the game's own command buffer, like the depth's copy above */
  /* (3.1.4) the game's motion vectors for Weft, before the launch that reads them (motion_export.h) */
  motionAtLaunch(d, cb, li, motionDepth, motionDepthIm, neural.named);
  if (neural.wanted) neuralBeforeLaunch(d, cb, neural);
  d->cuLaunch(cb, li);
  if (neural.wanted) neuralAfterLaunch(d, cb, neural);
}

/* ---------- phase 3 (probe): the presented frame, with the HUD ---------- */
VKAPI_ATTR void VKAPI_CALL GetDeviceQueue(VkDevice device, uint32_t familia, uint32_t indice, VkQueue *q) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  d->getQueue(device, familia, indice, q);
  std::lock_guard<std::mutex> g(g_mx);
  if (q && *q) d->familias[*q] = familia;
}
VKAPI_ATTR void VKAPI_CALL GetDeviceQueue2(VkDevice device, const VkDeviceQueueInfo2 *info, VkQueue *q) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  d->getQueue2(device, info, q);
  std::lock_guard<std::mutex> g(g_mx);
  if (q && *q) d->familias[*q] = info->queueFamilyIndex;
}
VKAPI_ATTR VkResult VKAPI_CALL CreateSwapchainKHR(VkDevice device, const VkSwapchainCreateInfoKHR *ci, const VkAllocationCallbacks *a,
                                                  VkSwapchainKHR *sw) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  VkSwapchainCreateInfoKHR c = *ci;
  if (sonda()) c.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;   /* to copy the frame with the HUD */
  bool copiable = sonda();
  /* (v1.27) in FIFO (see fifoForzado): the swapchain's mode and, if it brings the list of modes it intends to change
   between, that list (it is the game's: it is given back as it was on returning) */
  static const VkPresentModeKHR kFifo = VK_PRESENT_MODE_FIFO_KHR;
  VkSwapchainPresentModesCreateInfoEXT *lista = nullptr;
  uint32_t listaN = 0;
  const VkPresentModeKHR *listaP = nullptr;
  if (fifoForzado()) {
    if (c.presentMode != VK_PRESENT_MODE_FIFO_KHR) {
      anota("[fifo] la cadena pedia el modo de presentacion %d: se crea en FIFO (ODYSSEYVK_FIFO)", (int)c.presentMode);
      c.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    }
    for (VkBaseOutStructure *p = (VkBaseOutStructure *)c.pNext; p; p = p->pNext)
      if (p->sType == VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_MODES_CREATE_INFO_EXT) {
        lista = (VkSwapchainPresentModesCreateInfoEXT *)p;
        listaN = lista->presentModeCount, listaP = lista->pPresentModes;
        lista->presentModeCount = 1, lista->pPresentModes = &kFifo;
        break;
      }
  }
  /* (3.2.34) the frames straight to the viewer: whether this swapchain's go that way (direct_present.h) */
  bool directo = false;
  uint32_t directoPorque = SH_DIRECT_WHY_NONE;
  if (d->direct && (directo = directWanted(d, ci, &directoPorque))) directPrepare(d, c);
  VkResult r = d->createSwapchain(device, &c, a, sw);
  if (r != VK_SUCCESS && directo) {   /* not with what the path adds to the window's swapchain: as it was */
    directo = false, directoPorque = SH_DIRECT_WHY_DEVICE;
    c.imageUsage = ci->imageUsage | (sonda() ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
    c.imageSharingMode = ci->imageSharingMode, c.queueFamilyIndexCount = ci->queueFamilyIndexCount, c.pQueueFamilyIndices = ci->pQueueFamilyIndices;
    r = d->createSwapchain(device, &c, a, sw);
  }
  if (lista) lista->presentModeCount = listaN, lista->pPresentModes = listaP;
  if (r == VK_SUCCESS) g_modoPresenta.store((uint32_t)c.presentMode + 1);   /* (v1.27) for the viewer */
  if (r != VK_SUCCESS && sonda()) {
    copiable = false;
    r = d->createSwapchain(device, ci, a, sw);
  }
  if (r == VK_SUCCESS) {
    std::lock_guard<std::mutex> g(g_mx);
    Dispositivo::Swap &w = d->swaps[*sw];
    w.fmt = ci->imageFormat, w.ext = ci->imageExtent, w.copiable = copiable;
    w.bridged = false;   /* (3.5.6) set below once the bridge says it takes it */
    if (presentMapWanted()) {   /* (3.5.6) oldSwapchain carries the count on, as in Neural Forge */
      const auto old = ci->oldSwapchain ? d->swaps.find(ci->oldSwapchain) : d->swaps.end();
      w.line = shLineageForNew(old != d->swaps.end() && old->first != *sw ? &old->second.line : nullptr, &g_lineEpochs);
    }
    /* phase 3c: the output size, the HUD's */
    d->salidaW = ci->imageExtent.width, d->salidaH = ci->imageExtent.height;
    anota("[cadena] de presentacion %ux%u %s%s", ci->imageExtent.width, ci->imageExtent.height,
          formato(ci->imageFormat).c_str(), sonda() && !copiable ? " (no se puede copiar)" : "");
  }
  if (r == VK_SUCCESS && d->direct && directCreated(d, *sw, ci, c.presentMode, directo, directoPorque) &&   /* (3.2.34) */
      presentMapWanted()) {   /* (3.5.6) its presents do not reach Neural Forge: not counted (publishPresents) */
    std::lock_guard<std::mutex> g(g_mx);
    const auto it = d->swaps.find(*sw);
    if (it != d->swaps.end()) it->second.bridged = true;
  }
  if (r == VK_SUCCESS && g_timelineSwapchains.fetch_add(1) < kTimelineSwapchains) {   /* (3.0.56) */
    static const char *kModes[] = {"IMMEDIATE", "MAILBOX", "FIFO", "FIFO_RELAXED"};
    const int m = (int)c.presentMode;
    timeline("swapchain", std::to_string(ci->imageExtent.width) + "x" + std::to_string(ci->imageExtent.height) + " " +
                              (m >= 0 && m < 4 ? kModes[m] : std::to_string(m).c_str()));
  }
  return r;
}
VKAPI_ATTR VkResult VKAPI_CALL GetSwapchainImagesKHR(VkDevice device, VkSwapchainKHR sw, uint32_t *n, VkImage *imgs) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  VkResult r = VK_SUCCESS;
  if (!d->direct || !directImages(d, sw, n, imgs, &r)) r = d->getSwapImages(device, sw, n, imgs);   /* (3.2.34) the layer's own */
  if (imgs && (r == VK_SUCCESS || r == VK_INCOMPLETE)) {
    std::lock_guard<std::mutex> g(g_mx);
    d->swaps[sw].imgs.assign(imgs, imgs + *n);
  }
  return r;
}
// Protected by g_mx. Renew the epoch when presenting a different chain, even if it later switches back.
uint16_t nextFrameGeneration() {
  static uint16_t serial = 0;
  if (++serial == 0) ++serial;
  return serial;
}
uint16_t g_publishedFrameGeneration = 0;
#ifdef VK_NV_low_latency2
VKAPI_ATTR VkResult VKAPI_CALL SetLatencySleepModeNV(VkDevice device, VkSwapchainKHR swapchain, const VkLatencySleepModeInfoNV *info) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> lock(g_mx);
    d = dispositivo(device);
  }
  if (!d || !d->setLatencyMode) return VK_ERROR_EXTENSION_NOT_PRESENT;
  const VkResult result = d->setLatencyMode(device, swapchain, info);
  if (result == VK_SUCCESS) {
    const auto mode = !info || !info->lowLatencyMode ? reflexstate::Off : info->lowLatencyBoost ? reflexstate::Boost : reflexstate::On;
    std::lock_guard<std::mutex> lock(g_mx);
    d->swaps[swapchain].reflex = mode;
    d->hasReflexMode = true;
  }
  return result;
}
VKAPI_ATTR void VKAPI_CALL SetLatencyMarkerNV(VkDevice device, VkSwapchainKHR swapchain, const VkSetLatencyMarkerInfoNV *info) {
  PFN_vkSetLatencyMarkerNV next;
  {
    std::lock_guard<std::mutex> lock(g_mx);
    Dispositivo *d = dispositivo(device);
    if (!d || !d->setMarker) return;
    next = d->setMarker;
    if (info && info->marker == VK_LATENCY_MARKER_SIMULATION_START_NV) {
      auto &frames = d->swaps[swapchain].frames;
      const uint16_t epoch = !frames.generation || info->presentID < frames.lastId ? nextFrameGeneration() : frames.generation;
      frames.simulation(info->presentID, epoch);
      d->hasReflexFrames = true;
    } else if (info && info->marker == VK_LATENCY_MARKER_OUT_OF_BAND_RENDERSUBMIT_START_NV) {
      ++d->swaps[swapchain].frames.extraRenders;
    }
  }
  next(device, swapchain, info);
}

#endif

VKAPI_ATTR void VKAPI_CALL DestroySwapchainKHR(VkDevice device, VkSwapchainKHR sw, const VkAllocationCallbacks *a) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
    if (sw) d->swaps.erase(sw);   /* its images are gone: nothing may take another image for one of them */
  }
  if (d->direct && sw) directForget(d, sw);
  d->destroySwapchain(device, sw, a);
}
VKAPI_ATTR VkResult VKAPI_CALL AcquireNextImageKHR(VkDevice device, VkSwapchainKHR sw, uint64_t timeout, VkSemaphore sem, VkFence fence,
                                                   uint32_t *idx) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  VkResult r = VK_SUCCESS;
  if (d->direct && directAcquire(d, sw, timeout, sem, fence, idx, &r)) return r;
  return d->acquireImage(device, sw, timeout, sem, fence, idx);
}
VKAPI_ATTR VkResult VKAPI_CALL AcquireNextImage2KHR(VkDevice device, const VkAcquireNextImageInfoKHR *info, uint32_t *idx) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  VkResult r = VK_SUCCESS;
  if (d->direct && directAcquire(d, info->swapchain, info->timeout, info->semaphore, info->fence, idx, &r)) return r;
  return d->acquireImage2(device, info, idx);
}
VKAPI_ATTR VkResult VKAPI_CALL ReleaseSwapchainImagesEXT(VkDevice device, const VkReleaseSwapchainImagesInfoEXT *info) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  VkResult r = VK_SUCCESS;
  if (d->direct && directRelease(d, info, &r)) return r;
  return d->releaseImages(device, info);
}
VKAPI_ATTR VkResult VKAPI_CALL WaitForPresentKHR(VkDevice device, VkSwapchainKHR sw, uint64_t presentId, uint64_t timeout) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  VkResult r = VK_SUCCESS;
  if (d->direct && directWaitPresent(d, sw, timeout, &r)) return r;
  return d->waitForPresent(device, sw, presentId, timeout);
}
#ifdef VK_KHR_present_wait2
/* (3.2.38) the newer form of the same wait: on one of the layer's swapchains the window's own never sees that present */
VKAPI_ATTR VkResult VKAPI_CALL WaitForPresent2KHR(VkDevice device, VkSwapchainKHR sw, const VkPresentWait2InfoKHR *info) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  VkResult r = VK_SUCCESS;
  if (d->direct && info && directWaitPresent(d, sw, info->timeout, &r)) return r;
  return d->waitForPresent2(device, sw, info);
}
#endif

/* The copy goes in a command buffer of its own, on the same queue: it waits for what the present was waiting for, copies
   the image and signals with a semaphore of ours, which is what the real present waits for. Then the queue is waited for
   once (a one-frame stutter per dump) and the file is written. */
/* WITHOUT g_mx: waits for the queue (see liberarCompartida); what it needs from d is copied with the lock */
VkResult presentarCapturando(Dispositivo *d, VkQueue q, const VkPresentInfoKHR *pi) {
  Dispositivo::Swap w;
  bool hay;
  uint32_t fam;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d->capturarPresente = false;
    auto it = d->swaps.find(pi->pSwapchains[0]);
    hay = it != d->swaps.end();
    if (hay) w = it->second;
    fam = d->familias.count(q) ? d->familias[q] : 0;
  }
  const uint32_t idx = pi->pImageIndices[0];
  if (!hay || !w.copiable || idx >= w.imgs.size() || !bytesColor(w.fmt)) {
    anota("[sonda] el cuadro presentado no se puede copiar (cadena desconocida, sin TRANSFER_SRC o formato %s)",
          hay ? formato(w.fmt).c_str() : "?");
    return d->present(q, pi);
  }
  const VkImage img = w.imgs[idx];
  const uint32_t bpp = bytesColor(w.fmt);
  const VkDeviceSize tam = (VkDeviceSize)w.ext.width * w.ext.height * bpp;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer cb = VK_NULL_HANDLE;
  VkSemaphore sem = VK_NULL_HANDLE;
  VkBuffer buf = VK_NULL_HANDLE;
  VkDeviceMemory mem = VK_NULL_HANDLE;
  auto limpiar = [&]() {
    if (sem) d->destroySem(d->dev, sem, nullptr);
    if (pool) d->destroyPool(d->dev, pool, nullptr);
    if (buf) d->destroyBuffer(d->dev, buf, nullptr);
    if (mem) d->free(d->dev, mem, nullptr);
  };
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
  pci.queueFamilyIndex = fam;
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandBufferCount = 1;
  cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = tam;
  bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  bool ok = d->createPool(d->dev, &pci, nullptr, &pool) == VK_SUCCESS;
  if (ok) {
    cai.commandPool = pool;
    ok = d->allocCb(d->dev, &cai, &cb) == VK_SUCCESS;
  }
  if (ok) {
    /* the command buffer is ours: it has to be given the loader's dispatch (the layer specification asks for it) */
    if (d->setLoaderData) d->setLoaderData(d->dev, cb);
    else *(void **)cb = *(void **)d->dev;
    ok = d->createSem(d->dev, &sci, nullptr, &sem) == VK_SUCCESS && d->createBuffer(d->dev, &bi, nullptr, &buf) == VK_SUCCESS;
  }
  if (ok) {
    VkMemoryRequirements mr{};
    d->bufReqs(d->dev, buf, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = tipoMemoria(d, mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    ok = ai.memoryTypeIndex != UINT32_MAX && d->alloc(d->dev, &ai, nullptr, &mem) == VK_SUCCESS && d->bind(d->dev, buf, mem, 0) == VK_SUCCESS;
  }
  if (!ok) {
    anota("[sonda] no se pudo preparar la copia del cuadro presentado");
    limpiar();
    return d->present(q, pi);
  }
  VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  d->beginCb(cb, &cbi);
  VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  ib.image = img;
  ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  ib.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  ib.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, ib.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  reg.imageExtent = {w.ext.width, w.ext.height, 1};
  d->copyImgBuf(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &reg);
  ib.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, ib.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
  ib.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT, ib.dstAccessMask = 0;
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
  d->endCb(cb);
  std::vector<VkPipelineStageFlags> etapas(pi->waitSemaphoreCount, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.waitSemaphoreCount = pi->waitSemaphoreCount;
  si.pWaitSemaphores = pi->pWaitSemaphores;
  si.pWaitDstStageMask = etapas.data();
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cb;
  si.signalSemaphoreCount = 1;
  si.pSignalSemaphores = &sem;
  if (d->submit(q, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS) {
    anota("[sonda] no se pudo enviar la copia del cuadro presentado");
    limpiar();
    return d->present(q, pi);
  }
  VkPresentInfoKHR p2 = *pi;
  p2.waitSemaphoreCount = 1;
  p2.pWaitSemaphores = &sem;
  const VkResult r = d->present(q, &p2);
  d->waitIdle(q);
  void *ptr = nullptr;
  if (d->map(d->dev, mem, 0, VK_WHOLE_SIZE, 0, &ptr) == VK_SUCCESS) {
    int k;
    {
      std::lock_guard<std::mutex> g(g_mx);
      k = ++d->volcadosPresente;
    }
    const std::string base = carpetaVolcados() + "/presente-" + std::to_string((long)getpid()) + "-" + std::to_string(k);
    if (FILE *o = std::fopen((base + ".raw").c_str(), "wb")) {
      std::fwrite(ptr, 1, (size_t)tam, o);
      std::fclose(o);
    }
    if (FILE *o = std::fopen((base + ".json").c_str(), "w")) {
      std::fprintf(o, "{\"width\": %u, \"height\": %u, \"format\": \"%s\", \"vkformat\": %d, \"bpp\": %u, \"pid\": %ld}\n",
                   w.ext.width, w.ext.height, formato(w.fmt).c_str(), (int)w.fmt, bpp, (long)getpid());
      std::fclose(o);
    }
    d->unmap(d->dev, mem);
    anota("[sonda] cuadro presentado escrito: %s.raw (%ux%u %s)", base.c_str(), w.ext.width, w.ext.height, formato(w.fmt).c_str());
  }
  limpiar();
  return r;
}
/* (v1.27) THE GAME'S FPS LIMIT: ODYSSEYVK_FPS=<n> (Integraciones → «Límite de FPS»; set by the Steam line and by `spatialhub game` on launching). Rodolfo: «si quiero un refresh rate limitado, que se autoajusten para que no se conflictuen y no
   causen los tirones». It goes HERE, on top of MAKO and gamescope, because it is the only place where it clashes with
   neither. MEASURED on 29 Nov with vkcube inside gamescope at 75 Hz: `gamescope --framerate-limit 50` does not limit the
   game (75 frames with FIFO, 21,500 without it: it goes without gamescope's WSI layer), and what limits the output below
   MAKO splits the limit among the multiplier (limit of 60 and x4: 15 real ones). Here the REAL frames are limited and MAKO,
   in adaptive mode, generates those missing up to the refresh.
   Each frame advances its turn by 1/n (an exact average, without piling up delay: if the game runs slower, the turn is set
   on time again) and sleeps until it, outside the layer's locks */
void limitarFps() {
  static const double paso = [] {
    const char *e = std::getenv("ODYSSEYVK_FPS");
    const int n = e ? std::atoi(e) : 0;
    if (n >= 10 && n <= 1000) anota("[limite] el juego va limitado a %d cuadros por segundo (ODYSSEYVK_FPS)", n);
    return n >= 10 && n <= 1000 ? 1.0 / (double)n : 0.0;
  }();
  if (paso <= 0.0) return;
  static std::mutex mx;
  static double siguiente = 0.0;
  double hasta;
  {
    std::lock_guard<std::mutex> g(mx);
    const double t = ahora();
    if (siguiente <= 0.0 || t - siguiente > 2.0 * paso) siguiente = t;
    hasta = siguiente, siguiente += paso;
  }
  const double falta = hasta - ahora();
  if (falta > 0.0) {
    timespec ts;
    ts.tv_sec = (time_t)falta, ts.tv_nsec = (long)((falta - (double)(time_t)falta) * 1e9);
    nanosleep(&ts, nullptr);
  }
}

/* (4.0) bridge only: the frame goes to the viewer or down to the window, and nothing is limited, counted or measured */
VkResult bridgePresent(VkQueue q, const VkPresentInfoKHR *pi) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(q);
  }
  VkResult r = VK_SUCCESS;
  if (d->direct && directPresent(d, q, pi, &r)) return r;
  return d->present(q, pi);
}

VKAPI_ATTR VkResult VKAPI_CALL QueuePresentKHR(VkQueue q, const VkPresentInfoKHR *pi) {
  if (bridgeOnly()) return bridgePresent(q, pi);
  limitarFps();
  /* (v1.27) in FIFO: the mode changes this present brings (back as they were on leaving, whichever way it leaves) */
  struct ModosDeVuelta {
    VkSwapchainPresentModeInfoEXT *m = nullptr;
    const VkPresentModeKHR *antes = nullptr;
    std::vector<VkPresentModeKHR> fifo;
    ~ModosDeVuelta() {
      if (m) m->pPresentModes = antes;
    }
  } modos;
  if (fifoForzado())
    for (VkBaseOutStructure *p = (VkBaseOutStructure *)pi->pNext; p; p = p->pNext)
      if (p->sType == VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_MODE_INFO_EXT) {
        modos.m = (VkSwapchainPresentModeInfoEXT *)p;
        modos.antes = modos.m->pPresentModes;
        modos.fifo.assign(modos.m->swapchainCount, VK_PRESENT_MODE_FIFO_KHR);
        modos.m->pPresentModes = modos.fifo.data();
        break;
      }
  /* (v1.27) and the mode the game changes to in this present, for the viewer */
  for (const VkBaseInStructure *p = (const VkBaseInStructure *)pi->pNext; p; p = p->pNext)
    if (p->sType == VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_MODE_INFO_EXT) {
      const VkSwapchainPresentModeInfoEXT *mi = (const VkSwapchainPresentModeInfoEXT *)p;
      if (mi->swapchainCount > 0 && mi->pPresentModes) g_modoPresenta.store((uint32_t)mi->pPresentModes[0] + 1, std::memory_order_relaxed);
      break;
    }
  Dispositivo *d;
  bool capturar;
  std::vector<Dispositivo::Aplazado> soltar;
  std::vector<fguard::Record> remember;   /* (3.0.24) what Smoke switched off, written outside g_mx */
  int slowMs = 0;
  if (nombresActivo()) {   /* (v1.18) the names probe: its summary */
    Dispositivo *dn;
    {
      std::lock_guard<std::mutex> g(g_mx);
      dn = dispositivo(q);
    }
    if (dn) sondaPresenta(dn);
  }
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(q);
    d->presentes++;
    if (d->shm && pi->swapchainCount == 1) depth_timeline::present(d->shm, d->presentes, monotonoNs());
    if (presentMapWanted()) publishPresents(d, pi);   /* (3.5.6) present_map.h */
    if (modoUso() != 0) elegirPorUso(d);   /* (v1.18) the depth by use */
    uint64_t reflexSignal = 0, frames = 0, renderWork = 0;
    if ((d->hasReflexMode || d->hasReflexFrames) && pi->swapchainCount == 1) {
      const auto swap = d->swaps.find(pi->pSwapchains[0]);
      if (swap != d->swaps.end()) {
        reflexSignal = reflexstate::signal(swap->second.reflex, d->gamePci);
        auto &counts = swap->second.frames;
        if (counts.generation && counts.generation != g_publishedFrameGeneration) counts.generation = nextFrameGeneration();
        frames = counts.present();
        renderWork = counts.renderWork();
      }
    }
    g_publishedFrameGeneration = uint16_t(frames >> 48);
    contarReal(reflexSignal, frames, renderWork);
    /* (3.0.24) Smoke measures this frame (feature_guard.h); the synthetic slow path, for its test */
    g_heartbeat.beat(ahora());   /* (3.0.56) for `spatialhub game`: the picture still moves */
    for (int f = 0; f < fguard::kCount; f++)
      if (!d->timelineWorked[f] && d->guard.workedNow(f)) d->timelineWorked[f] = true, timeline("feature", std::string(fguard::key(f)) + " started");
    if (guardActive()) {
      guardUpdateReader(d);
      const SlowPath &s = slowPath();
      if (s.feature >= 0 && d->guard.workedNow(s.feature)) slowMs = s.ms;
      d->guard.present(ahora());
      guardEvents(d, remember);
    }
    /* (v1.13) what was set aside and has completed its kAplazar presents */
    if (!d->aplazados.empty()) {
      std::vector<Dispositivo::Aplazado> quedan;
      for (const Dispositivo::Aplazado &x : d->aplazados)
        (d->presentes - x.desde >= kAplazar ? soltar : quedan).push_back(x);
      d->aplazados.swap(quedan);
    }
    /* (protocol v4) for the game's FPS in the viewer */
    if (d->shm) ((volatile OdvkProfCabecera *)d->shm)->presentes = (uint64_t)d->presentes;
    /* ODYSSEYVK_CAPA_PRESENTE_TRAS=<n> (workshop): captures the presented frame number n, without DLSS (vkcube) */
    static const long kTras = [] {
      const char *e = std::getenv("ODYSSEYVK_CAPA_PRESENTE_TRAS");
      return e ? std::atol(e) : -1L;
    }();
    if (kTras > 0 && d->presentes == kTras) d->capturarPresente = true;
    /* phase 3b: the render targets' window ends at the present after its opening; with the workshop's
   (ODYSSEYVK_CAPA_DESTINOS_TRAS=<n>, without DLSS) it opens at present n and n+1 is copied */
    if (d->ventana && d->presentes > d->ventanaPresente) {
      if (d->ventanaTaller) d->capturarPresente = true;
      cerrarVentana(d, "presentacion");
    }
    static const long kDestinos = [] {
      const char *e = std::getenv("ODYSSEYVK_CAPA_DESTINOS_TRAS");
      return e ? std::atol(e) : -1L;
    }();
    if (kDestinos > 0 && d->presentes == kDestinos) abrirVentana(d, true);
    capturar = d->capturarPresente && pi && pi->swapchainCount >= 1;
  }
  if (!soltar.empty()) soltarAplazados(d, soltar);
  if (!remember.empty()) guardRemember(remember);
  if (slowMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(slowMs));
  if (d->neural) neuralPresent(d, d->presentes);
  if (d->direct) {   /* (3.2.34) the layer's own swapchains: the frame goes to the viewer, not to the window */
    VkResult rd = VK_SUCCESS;
    std::vector<VkSwapchainKHR> wentDown;
    if (directPresent(d, q, pi, &rd, presentMapWanted() ? &wentDown : nullptr)) {
      if (!wentDown.empty()) {   /* (3.5.6) the window's first frame did reach Neural Forge: counted as it counts it */
        std::lock_guard<std::mutex> g(g_mx);
        publishWentDown(d, wentDown);
      }
      /* (3.2.38) a lost card is noted here too, as below */
      if (rd == VK_ERROR_DEVICE_LOST && !d->timelineLost) d->timelineLost = true, timeline("device-lost", "vkQueuePresentKHR");
      if (rd == VK_ERROR_DEVICE_LOST && guardActive()) guardDeviceLost(d);
      return rd;
    }
  }
  if (capturar) return presentarCapturando(d, q, pi);   /* outside g_mx: it waits for the queue */
  const VkResult r = d->present(q, pi);
  if (r == VK_ERROR_DEVICE_LOST && !d->timelineLost) d->timelineLost = true, timeline("device-lost", "vkQueuePresentKHR");   /* (3.0.56) */
  if (r == VK_ERROR_DEVICE_LOST && guardActive()) guardDeviceLost(d);
  return r;
}

/* ---------- phase 3b (probe): the render targets ---------- */
/* The drawing hooks go in each of the game's vkCmdDraw* (thousands per frame): the device and the open target drawing's
   counter are kept per thread, so as not to take the lock in each one (a command buffer is recorded in one thread at a
   time). Only with the probe: without it they are not even hooked. */
struct CacheCb {
  VkCommandBuffer cb = VK_NULL_HANDLE;
  Dispositivo *d = nullptr;
  long *dibujos = nullptr;
  uint64_t gen = 0;
};
thread_local CacheCb tl_cb;
/* with g_mx taken */
void cachear(Dispositivo *d, VkCommandBuffer cb) {
  tl_cb.cb = cb;
  tl_cb.d = d;
  tl_cb.dibujos = &d->cbs[cb].actual.dibujos;
  tl_cb.gen = g_generacion.load(std::memory_order_relaxed);
}
inline Dispositivo *dispositivoDibujo(VkCommandBuffer cb) {
  if (tl_cb.cb == cb && tl_cb.gen == g_generacion.load(std::memory_order_relaxed)) {
    ++*tl_cb.dibujos;
    return tl_cb.d;
  }
  std::lock_guard<std::mutex> g(g_mx);
  Dispositivo *d = dispositivo(cb);
  cachear(d, cb);
  ++*tl_cb.dibujos;
  return d;
}
VKAPI_ATTR void VKAPI_CALL CmdDraw(VkCommandBuffer cb, uint32_t a, uint32_t b, uint32_t c, uint32_t e) {
  dispositivoDibujo(cb)->draw(cb, a, b, c, e);
}
VKAPI_ATTR void VKAPI_CALL CmdDrawIndexed(VkCommandBuffer cb, uint32_t a, uint32_t b, uint32_t c, int32_t o, uint32_t e) {
  dispositivoDibujo(cb)->drawIndexed(cb, a, b, c, o, e);
}
VKAPI_ATTR void VKAPI_CALL CmdDrawIndirect(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, uint32_t n, uint32_t s) {
  dispositivoDibujo(cb)->drawIndirect(cb, b, o, n, s);
}
VKAPI_ATTR void VKAPI_CALL CmdDrawIndexedIndirect(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, uint32_t n, uint32_t s) {
  dispositivoDibujo(cb)->drawIndexedIndirect(cb, b, o, n, s);
}
VKAPI_ATTR void VKAPI_CALL CmdDrawIndirectCount(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkBuffer cbuf, VkDeviceSize co,
                                                uint32_t m, uint32_t s) {
  dispositivoDibujo(cb)->drawIndirectCount(cb, b, o, cbuf, co, m, s);
}
VKAPI_ATTR void VKAPI_CALL CmdDrawIndirectCountKHR(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkBuffer cbuf, VkDeviceSize co,
                                                   uint32_t m, uint32_t s) {
  dispositivoDibujo(cb)->drawIndirectCountKHR(cb, b, o, cbuf, co, m, s);
}
VKAPI_ATTR void VKAPI_CALL CmdDrawIndexedIndirectCount(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkBuffer cbuf,
                                                       VkDeviceSize co, uint32_t m, uint32_t s) {
  dispositivoDibujo(cb)->drawIndexedIndirectCount(cb, b, o, cbuf, co, m, s);
}
VKAPI_ATTR void VKAPI_CALL CmdDrawIndexedIndirectCountKHR(VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkBuffer cbuf,
                                                          VkDeviceSize co, uint32_t m, uint32_t s) {
  dispositivoDibujo(cb)->drawIndexedIndirectCountKHR(cb, b, o, cbuf, co, m, s);
}

VKAPI_ATTR VkResult VKAPI_CALL BeginCommandBuffer(VkCommandBuffer cb, const VkCommandBufferBeginInfo *bi) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
    d->cbs[cb] = CbSonda{};   /* recorded again: what was before no longer counts */
  }
  return d->beginCb(cb, bi);
}

void empezarAmbito(Dispositivo *d, VkCommandBuffer cb, const VkRenderingInfo *ri) {
  std::lock_guard<std::mutex> g(g_mx);
  CbSonda &c = d->cbs[cb];
  c.actual = Ambito{};
  Ambito &a = c.actual;
  a.w = ri->renderArea.extent.width, a.h = ri->renderArea.extent.height;
  a.reanuda = (ri->flags & VK_RENDERING_RESUMING_BIT) != 0;
  /* suspended: it goes on in another vkCmdBeginRendering with RESUMING and nothing can be recorded between the two */
  a.suspende = (ri->flags & VK_RENDERING_SUSPENDING_BIT) != 0;
  for (uint32_t i = 0; i < ri->colorAttachmentCount; i++) {
    const VkRenderingAttachmentInfo &at = ri->pColorAttachments[i];
    auto v = d->vistas.find(at.imageView);
    if (at.imageView == VK_NULL_HANDLE || v == d->vistas.end()) continue;
    a.colores.push_back(v->second.img);
    a.cargas.push_back((int)at.loadOp);
    a.limpia.push_back(at.clearValue.color);
  }
  a.conProf = ri->pDepthAttachment && ri->pDepthAttachment->imageView != VK_NULL_HANDLE;
  if (a.conProf) {   /* (v1.13) the game uses it in this frame: it can be copied (see elegirProfundidad) */
    auto v = d->vistas.find(ri->pDepthAttachment->imageView);
    if (v != d->vistas.end()) {
      d->usoComoProfundidad[v->second.img] = d->presentes;
      d->pasadasCuadro[v->second.img]++;   /* (v1.18) for the depth by use */
    }
  }
  cachear(d, cb);
}

bool esDeLaCadena(Dispositivo *d, VkImage img) {
  for (const auto &s : d->swaps)
    for (VkImage i : s.second.imgs)
      if (i == img) return true;
  return false;
}

/* ---------- phase 3c: the HUD mask ---------- */
/* The HUD's image, as MEASURED in Cyberpunk (phase 3b, the three in-game windows): the frame's only colour target that is
   at the output resolution, is RGBA8, is cleared to (0, 0, 0, 0), covers the whole image and goes without depth. No other
   pass of the frame meets the five things. */
bool esHud(Dispositivo *d, const Ambito &a, VkImage *img, const Imagen **im) {
  if (a.colores.size() != 1 || a.conProf || a.reanuda || a.suspende) return false;
  auto it = d->imagenes.find(a.colores[0]);
  if (it == d->imagenes.end()) return false;
  const Imagen &m = it->second;
  if (!esRgba8(m.formato) || m.muestras != VK_SAMPLE_COUNT_1_BIT || !(m.uso & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) return false;
  if (a.w != m.w || a.h != m.h || m.w < 1280) return false;
  if (!hudPrueba()) {
    const VkClearColorValue &l = a.limpia[0];
    if (a.cargas[0] != VK_ATTACHMENT_LOAD_OP_CLEAR || l.uint32[0] || l.uint32[1] || l.uint32[2] || l.uint32[3]) return false;
    if (d->salidaW && (m.w != d->salidaW || m.h != d->salidaH)) return false;
  }
  if (esDeLaCadena(d, a.colores[0])) return false;
  *img = a.colores[0];
  *im = &m;
  return true;
}

bool imagenPropia(Dispositivo *d, uint32_t w, uint32_t h, VkImage *img, VkDeviceMemory *mem) {
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D;
  ci.format = VK_FORMAT_R8G8B8A8_UNORM;
  ci.extent = {w, h, 1};
  ci.mipLevels = ci.arrayLayers = 1;
  ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.tiling = VK_IMAGE_TILING_OPTIMAL;
  ci.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (d->createImage(d->dev, &ci, nullptr, img) != VK_SUCCESS) return false;   /* the one below: we did not note it */
  VkMemoryRequirements mr{};
  d->imgReqs(d->dev, *img, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size;
  ai.memoryTypeIndex = tipoMemoria(d, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (ai.memoryTypeIndex == UINT32_MAX || d->alloc(d->dev, &ai, nullptr, mem) != VK_SUCCESS) return false;
  return d->bindImg(d->dev, *img, *mem, 0) == VK_SUCCESS;
}
bool prepararHud(Dispositivo *d) {
  if (d->hudA && d->hudB[ODVK_HUD_CAPAS - 1]) return true;
  bool ok = imagenPropia(d, ODVK_HUD_ANCHO * 2, ODVK_HUD_ALTO * 2, &d->hudA, &d->hudAMem);
  for (uint32_t k = 0; ok && k < ODVK_HUD_CAPAS; k++) ok = imagenPropia(d, ODVK_HUD_ANCHO, ODVK_HUD_ALTO, &d->hudB[k], &d->hudBMem[k]);
  if (!ok) {
    anota("[hud] no se pudieron crear las imagenes para reducir el HUD: sin mascara");
    d->hudFallo = true;
    return false;
  }
  return true;
}
void liberarHud(Dispositivo *d) {
  if (d->hudA) d->destroyImage(d->dev, d->hudA, nullptr);
  if (d->hudAMem) d->free(d->dev, d->hudAMem, nullptr);
  d->hudA = VK_NULL_HANDLE, d->hudAMem = VK_NULL_HANDLE;
  for (uint32_t k = 0; k < ODVK_HUD_CAPAS; k++) {
    if (d->hudB[k]) d->destroyImage(d->dev, d->hudB[k], nullptr);
    if (d->hudBMem[k]) d->free(d->dev, d->hudBMem[k], nullptr);
    d->hudB[k] = VK_NULL_HANDLE, d->hudBMem[k] = VK_NULL_HANDLE;
  }
}

/* in the game's command buffer, right after its HUD vkCmdEndRendering. The HUD's image is read as GENERAL without changing
   its layout, like the depth in phase 2 (NVIDIA's driver does not look at layouts; DLSS only exists there); ours go with
   their real layouts */
/* `k`: this frame's layer (0 the first). It is reduced to its image and the frame's k + 1 layers are published together in
   a slot: each publication carries everything of that frame so far */
void grabarHud(Dispositivo *d, VkCommandBuffer cb, VkImage img, const Imagen &im, uint32_t k) {
  marcarLectura(d, img);
  const OdvkProfCabecera *c = (const OdvkProfCabecera *)d->shm;
  const uint64_t seq = ++d->hudSeq;
  const uint64_t hueco = odvkHudHueco(c, seq % ODVK_PROF_HUECOS);
  const uint32_t aw = ODVK_HUD_ANCHO * 2, ah = ODVK_HUD_ALTO * 2, bw = ODVK_HUD_ANCHO, bh = ODVK_HUD_ALTO;
  VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  VkImageMemoryBarrier ib[2]{};
  for (VkImageMemoryBarrier &b : ib) {
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  }
  /* 1. what the game drew, visible to copy; our two to destination (what was before does not matter) */
  mb.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
  ib[0].image = d->hudA, ib[1].image = d->hudB[k];   /* this frame's earlier layers stay as they are */
  for (VkImageMemoryBarrier &b : ib) {
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcAccessMask = 0, b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  }
  d->barrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 2, ib);
  /* 2. to half, and again to half (with a linear filter and an exact measure, each step is the average of 2 x 2) */
  VkImageBlit r{};
  r.srcSubresource = r.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  r.srcOffsets[1] = {(int32_t)im.w, (int32_t)im.h, 1};
  r.dstOffsets[1] = {(int32_t)aw, (int32_t)ah, 1};
  d->blit(cb, img, VK_IMAGE_LAYOUT_GENERAL, d->hudA, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r, VK_FILTER_LINEAR);
  ib[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, ib[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  ib[0].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, ib[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib[0]);
  r.srcOffsets[1] = {(int32_t)aw, (int32_t)ah, 1};
  r.dstOffsets[1] = {(int32_t)bw, (int32_t)bh, 1};
  d->blit(cb, d->hudA, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, d->hudB[k], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r, VK_FILTER_LINEAR);
  ib[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, ib[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  ib[1].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, ib[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib[1]);
  /* 3. to the slot, with the usual four writes (see protocolo.h) */
  auto paso = [&]() {
    mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
  };
  d->updateBuf(cb, d->shmBuf, hueco, 8, &seq);
  const uint32_t cuantas = k + 1;
  d->updateBuf(cb, d->shmBuf, hueco + ODVK_HUD_CUANTAS, 4, &cuantas);
  paso();
  for (uint32_t j = 0; j <= k; j++) {
    VkBufferImageCopy reg{};
    reg.bufferOffset = hueco + ODVK_PROF_DATOS + (uint64_t)j * bw * bh * 4;
    reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    reg.imageExtent = {bw, bh, 1};
    d->copyImgBuf(cb, d->hudB[j], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, d->shmBuf, 1, &reg);
  }
  paso();
  d->updateBuf(cb, d->shmBuf, hueco + c->hudTamHueco - 8, 8, &seq);
  paso();
  d->updateBuf(cb, d->shmBuf, offsetof(OdvkProfCabecera, hudUltimoSeq), 8, &seq);
  mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT | VK_ACCESS_MEMORY_READ_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb,
             0, nullptr, 0, nullptr);
}

/* with g_mx taken, at the end of each drawing with a target */
void mirarHud(Dispositivo *d, VkCommandBuffer cb, const Ambito &a) {
  if (!hudActivo() || d->hudFallo || !d->blit || !d->imgReqs || !d->bindImg || !d->updateBuf) return;
  VkImage img = VK_NULL_HANDLE;
  const Imagen *im = nullptr;
  if (!esHud(d, a, &img, &im)) return;
  if (hudPrueba() && !d->shmFallo) {   /* workshop: without DLSS there is no depth to create it */
    /* ODYSSEYVK_CAPA_RECREAR_CADA=<s>: it is remade every so many seconds with another measure, as when DLSS changes mode
   (what froze Cyberpunk on 26 Nov: see liberarCompartida) */
    static const double kRecrear = [] {
      const char *e = std::getenv("ODYSSEYVK_CAPA_RECREAR_CADA");
      return e ? std::atof(e) : 0.0;
    }();
    if (!d->shm || (kRecrear > 0.0 && ahora() - d->shmCreada > kRecrear)) {
      const uint32_t lado = d->shmW == 64 ? 32 : 64;
      const Imagen falsa{VK_FORMAT_D32_SFLOAT, lado, lado, VK_SAMPLE_COUNT_1_BIT, 0};
      if (!crearCompartida(d, falsa)) d->shmFallo = true;
    }
  }
  if (!d->shm) return;
  {
    OdvkProfCabecera *c = (OdvkProfCabecera *)d->shm;
    c->hudFuenteAncho = im->w, c->hudFuenteAlto = im->h;
  }
  /* one line per image: MEASURED in Cyberpunk, in the menus two take turns on each frame (11,000 lines) */
  if (d->hudVistas.insert(img).second)
    anota("[hud] una capa del HUD: %p %ux%u %s%s (%zu distintas hasta ahora)", (void *)img, im->w, im->h,
          formato(im->formato).c_str(),
          hudPrueba() ? " (ODYSSEYVK_CAPA_HUD_PRUEBA: cualquier destino grande)" : ", limpiada a transparente",
          d->hudVistas.size());
  if (!hayLector(d)) return;
  /* (protocol v5) the viewer says whether it wants it: with the HUD setting off, the HUD's image is not even touched */
  {
    const bool quiere = ((volatile OdvkProfCabecera *)d->shm)->lectorQuiereHud != 0;
    if ((int)quiere != d->hudQuerido) {
      anota(quiere ? "[hud] el visor quiere la mascara del HUD" : "[hud] el visor no quiere la mascara del HUD (ajuste apagado): no se copia");
      d->hudQuerido = quiere ? 1 : 0;
    }
    if (!quiere) return;
  }
  /* this frame's layer: a new frame (another present, or more than 10 ms without any, as in the test without a game) starts
   at 0; a third one of the same frame does not fit and is left out */
  const double t = ahora();
  const bool nuevo = d->presentes != d->hudMarca || t - d->hudUltima > 0.010;
  /* (protocol v6) the layer's FPS limit for the mask too: a new frame only if 1/limit has gone by since the last one; the
   layers of one frame (the HUD and the menu) go together */
  if (nuevo) {
    uint32_t tope = ((volatile OdvkProfCabecera *)d->shm)->lectorTopeFps;
    if (guardActive() && d->guard.reduced(fguard::kHudMask) && (!tope || tope > fguard::kReducedPerSecond)) tope = fguard::kReducedPerSecond;   /* (3.0.24) */
    if (tope > 0 && !tocaPorTope(d->hudSiguiente, t, tope)) return;
  }
  const int k = nuevo ? 0 : d->hudCapa + 1;
  if (k >= (int)ODVK_HUD_CAPAS) return;
  if (!prepararHud(d)) return;
  d->hudMarca = d->presentes, d->hudCapa = k, d->hudUltima = t;
  d->hudCapasCuadro = k + 1;
  if (d->hudCapasCuadro > d->hudCapasMaxVistas) {
    d->hudCapasMaxVistas = d->hudCapasCuadro;
    anota("[hud] %d capas en un mismo cuadro: la mascara es su union", d->hudCapasMaxVistas);
  }
  if (guardActive() && d->guard.hold(fguard::kHudMask)) return;   /* (3.0.24) measured, or switched off by Smoke */
  grabarHud(d, cb, img, *im, (uint32_t)k);
  d->guard.worked(fguard::kHudMask);
  if (++d->hudCopias == 1) anota("[hud] primera mascara del HUD al visor (%ux%u)", ODVK_HUD_ANCHO, ODVK_HUD_ALTO);
}

/* with g_mx taken, after the vkCmdEndRendering below (already outside the drawing: it can be copied) */
void acabarAmbito(Dispositivo *d, VkCommandBuffer cb) {
  CbSonda &c = d->cbs[cb];
  const Ambito &a = c.actual;
  mirarHud(d, cb, a);
  if (!d->ventana || a.suspende) return;   /* (suspended: until it is resumed nothing can be recorded) */
  if (ahora() - d->ventanaDesde > 1.0) {
    cerrarVentana(d, "un segundo sin presentar");
    return;
  }
  const int k = ++d->ventanaAmbitos;
  /* DLSS's render size (its depth's): what is drawn at that size is from BEFORE DLSS (the next frame's scene, already being
   recorded); the HUD goes after, at the output resolution */
  uint32_t renderW = 0, renderH = 0;
  if (d->ultimaPedida != VK_NULL_HANDLE) {
    auto it = d->imagenes.find(d->ultimaPedida);
    if (it != d->imagenes.end()) renderW = it->second.w, renderH = it->second.h;
  }
  std::string lista;
  char tmp[192];
  for (size_t i = 0; i < a.colores.size(); i++) {
    const VkImage img = a.colores[i];
    auto it = d->imagenes.find(img);
    const VkClearColorValue &l = a.limpia[i];
    const char *carga = a.cargas[i] == VK_ATTACHMENT_LOAD_OP_CLEAR ? "limpia" : a.cargas[i] == VK_ATTACHMENT_LOAD_OP_LOAD ? "carga" : "da igual";
    if (it == d->imagenes.end()) {
      std::snprintf(tmp, sizeof tmp, " [%p %s %s]", (void *)img, esDeLaCadena(d, img) ? "de la cadena de presentacion" : "desconocida", carga);
      lista += tmp;
      continue;
    }
    const Imagen &im = it->second;
    std::snprintf(tmp, sizeof tmp, " [%p %ux%u %s %s%s]", (void *)img, im.w, im.h, formato(im.formato).c_str(), carga,
                  a.cargas[i] == VK_ATTACHMENT_LOAD_OP_CLEAR
                      ? (" a (" + std::to_string(l.float32[0]) + "," + std::to_string(l.float32[1]) + "," +
                         std::to_string(l.float32[2]) + "," + std::to_string(l.float32[3]) + ")").c_str()
                      : "");
    lista += tmp;
    /* those of the output resolution are copied, each image up to 3 times (the HUD may go in several passes), 16 copies per
   window at most (66 MB each in 4K RGBA16F) */
    const bool copiable = (im.uso & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) && bytesColor(im.formato) && im.w >= 1280 &&
                          im.muestras == VK_SAMPLE_COUNT_1_BIT && !(im.w == renderW && im.h == renderH);
    int &veces = d->ventanaCopiadas[img];
    if (copiable && veces < 3 && d->ventanaCopias < 16) {
      std::snprintf(tmp, sizeof tmp,
                    ", \"orden\": %d, \"dibujos\": %ld, \"carga\": %d, \"limpia\": [%g, %g, %g, %g], \"tras_dlss\": %s, "
                    "\"imagen\": \"%p\", \"vez\": %d",
                    k, a.dibujos, a.cargas[i], l.float32[0], l.float32[1], l.float32[2], l.float32[3],
                    c.trasDlss ? "true" : "false", (void *)img, veces + 1);
      if (grabarCopiaImagen(d, cb, img, im, true, 0, "destino", tmp)) {
        veces++;
        d->ventanaCopias++;
      }
    }
  }
  if (k <= 300)
    anota("[destinos] %d · %ux%u · %ld dibujos · %s%s%s · color:%s", k, a.w, a.h, a.dibujos,
          c.trasDlss ? "tras DLSS en su buffer" : "otro buffer", a.conProf ? " · con profundidad" : "",
          a.reanuda ? " · reanuda" : "", lista.empty() ? " ninguno" : lista.c_str());
}

VKAPI_ATTR void VKAPI_CALL CmdBeginRendering(VkCommandBuffer cb, const VkRenderingInfo *ri) {
  neuralPass(cb, true);
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  if (ri) empezarAmbito(d, cb, ri);
  if (ri && nombresActivo()) sondaPasada(d, ri);
  if (ri && modoUso() != 0) copiaPorUso(d, cb, ri);
  d->beginRendering(cb, ri);
}
VKAPI_ATTR void VKAPI_CALL CmdBeginRenderingKHR(VkCommandBuffer cb, const VkRenderingInfo *ri) {
  neuralPass(cb, true);
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  if (ri) empezarAmbito(d, cb, ri);
  if (ri && nombresActivo()) sondaPasada(d, ri);
  if (ri && modoUso() != 0) copiaPorUso(d, cb, ri);
  d->beginRenderingKHR(cb, ri);
}
VKAPI_ATTR void VKAPI_CALL CmdEndRendering(VkCommandBuffer cb) {
  neuralPass(cb, false);
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  d->endRendering(cb);
  std::lock_guard<std::mutex> g(g_mx);
  acabarAmbito(d, cb);
}
VKAPI_ATTR void VKAPI_CALL CmdEndRenderingKHR(VkCommandBuffer cb) {
  neuralPass(cb, false);
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  d->endRenderingKHR(cb);
  std::lock_guard<std::mutex> g(g_mx);
  acabarAmbito(d, cb);
}
/* the classic passes (vkCmdBeginRenderPass) are only counted: vkd3d-proton draws with vkCmdBeginRendering. If the log says
   there are many, the HUD could go that way and they would have to be followed too */
void contarClasica(Dispositivo *d) {
  std::lock_guard<std::mutex> g(g_mx);
  if (++d->pasadasClasicas == 1) anota("[destinos] el juego usa tambien pasadas clasicas (vkCmdBeginRenderPass)");
}
VKAPI_ATTR void VKAPI_CALL CmdBeginRenderPass(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, VkSubpassContents c) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  contarClasica(d);
  d->beginRenderPass(cb, bi, c);
}
VKAPI_ATTR void VKAPI_CALL CmdBeginRenderPass2(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, const VkSubpassBeginInfo *si) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  contarClasica(d);
  d->beginRenderPass2(cb, bi, si);
}
VKAPI_ATTR void VKAPI_CALL CmdBeginRenderPass2KHR(VkCommandBuffer cb, const VkRenderPassBeginInfo *bi, const VkSubpassBeginInfo *si) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  contarClasica(d);
  d->beginRenderPass2KHR(cb, bi, si);
}

/* ODYSSEYVK_CAPA_PRUEBA=1 (workshop): without DLSS, at the end of each render pass the last depth image created is shared.
   It serves to test the card's path to the shared memory with vkcube. */
bool modoPrueba() {
  static const bool p = [] {
    const char *e = std::getenv("ODYSSEYVK_CAPA_PRUEBA");
    return e && e[0] == '1' && !bridgeOnly();
  }();
  return p;
}
VKAPI_ATTR void VKAPI_CALL CmdEndRenderPass(VkCommandBuffer cb) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(cb);
  }
  d->endRenderPass(cb);
  std::lock_guard<std::mutex> g(g_mx);
  if (d->ultimaCreada != VK_NULL_HANDLE) {
    auto it = d->imagenes.find(d->ultimaCreada);
    if (it != d->imagenes.end()) compartir(d, cb, d->ultimaCreada, it->second, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
  }
}

VKAPI_ATTR VkResult VKAPI_CALL QueueSubmit(VkQueue q, uint32_t n, const VkSubmitInfo *s, VkFence f) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(q);
  }
  const VkResult r = d->submit(q, n, s, f);
  std::vector<Pendiente> listos;
  {
    std::lock_guard<std::mutex> g(g_mx);
    if (!d->pendientes.empty()) {
      std::vector<VkCommandBuffer> cbs;
      for (uint32_t i = 0; i < n; i++)
        for (uint32_t k = 0; k < s[i].commandBufferCount; k++) cbs.push_back(s[i].pCommandBuffers[k]);
      listos = sacarPendientes(d, cbs);
    }
  }
  leerPendientes(d, q, listos);
  return r;
}
VkResult submit2Comun(Dispositivo *d, VkQueue q, uint32_t n, const VkSubmitInfo2 *s, VkFence f, bool khr) {
  const VkResult r = khr ? d->submit2khr(q, n, s, f) : d->submit2(q, n, s, f);
  std::vector<Pendiente> listos;
  {
    std::lock_guard<std::mutex> g(g_mx);
    if (!d->pendientes.empty()) {
      std::vector<VkCommandBuffer> cbs;
      for (uint32_t i = 0; i < n; i++)
        for (uint32_t k = 0; k < s[i].commandBufferInfoCount; k++) cbs.push_back(s[i].pCommandBufferInfos[k].commandBuffer);
      listos = sacarPendientes(d, cbs);
    }
  }
  leerPendientes(d, q, listos);
  return r;
}
VKAPI_ATTR VkResult VKAPI_CALL QueueSubmit2(VkQueue q, uint32_t n, const VkSubmitInfo2 *s, VkFence f) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(q);
  }
  return submit2Comun(d, q, n, s, f, false);
}
VKAPI_ATTR VkResult VKAPI_CALL QueueSubmit2KHR(VkQueue q, uint32_t n, const VkSubmitInfo2 *s, VkFence f) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(q);
  }
  return submit2Comun(d, q, n, s, f, true);
}

VKAPI_ATTR void VKAPI_CALL DestroyDevice(VkDevice device, const VkAllocationCallbacks *a) {
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
    g_dev.erase(llave(device));
    g_generacion.fetch_add(1);   /* the drawings' per-thread cache pointed to this one */
    presentMapClose(d);          /* (3.5.6) */
    anota("[dispositivo] cerrado · numeros pedidos %ld · lanzamientos %ld · con profundidad %ld", d->pedidos,
          d->lanzamientos, d->conProfundidad);
  }
  timeline("device-closed", "");   /* (3.0.56) a clean shutdown */
  if (!d->aplazados.empty()) d->devWaitIdle(d->dev);
  directDestroy(d);       /* (3.2.34) waits for its copies and releases its images and the shared region */
  neuralDestroy(d);       /* (2.6.31) the plugin releases what it made on this device */
  cerrarCompartidas(d);   /* it waits for the card (here, outside g_mx, it can) and releases everything */
  liberarHud(d);
  motionClose(d);   /* (3.1.4) */
  if (!d->aplazados.empty()) {
    anota("[aplazar] al cerrar el dispositivo: %zu apartadas se sueltan ahora (%ld en total)", d->aplazados.size(),
          d->aplazadosTotal);
    std::vector<Dispositivo::Aplazado> todo;
    todo.swap(d->aplazados);
    soltarAplazados(d, todo);
  }
  PFN_vkDestroyDevice destruir = d->destroy;
  delete d;
  destruir(device, a);
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL GetDeviceProcAddr(VkDevice device, const char *nombre);

VKAPI_ATTR VkResult VKAPI_CALL CreateDevice(VkPhysicalDevice fisico, const VkDeviceCreateInfo *ci, const VkAllocationCallbacks *a,
                                            VkDevice *device) {
  VkLayerDeviceCreateInfo *li = (VkLayerDeviceCreateInfo *)ci->pNext;
  while (li && !(li->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && li->function == VK_LAYER_LINK_INFO))
    li = (VkLayerDeviceCreateInfo *)li->pNext;
  if (!li) return VK_ERROR_INITIALIZATION_FAILED;
  PFN_vkGetInstanceProcAddr gipa = li->u.pLayerInfo->pfnNextGetInstanceProcAddr;
  PFN_vkGetDeviceProcAddr gdpa = li->u.pLayerInfo->pfnNextGetDeviceProcAddr;
  PFN_vkSetDeviceLoaderData setLoader = nullptr;
  for (VkLayerDeviceCreateInfo *x = (VkLayerDeviceCreateInfo *)ci->pNext; x; x = (VkLayerDeviceCreateInfo *)x->pNext)
    if (x->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && x->function == VK_LOADER_DATA_CALLBACK)
      setLoader = x->u.pfnSetDeviceLoaderData;
  li->u.pLayerInfo = li->u.pLayerInfo->pNext;
  /* (3.2.38) each layer below moves this link on as the call goes down: a further attempt has to start from here again, or the
     layers below would find their own link already past them */
  VkLayerDeviceLink *const below = li->u.pLayerInfo;
  Instancia *inst;
  {
    std::lock_guard<std::mutex> g(g_mx);
    auto it = g_inst.find(llave(fisico));
    if (it == g_inst.end()) return VK_ERROR_INITIALIZATION_FAILED;
    inst = &it->second;
  }
  auto crearAbajo = (PFN_vkCreateDevice)gipa(inst->inst, "vkCreateDevice");
  std::vector<const char *> hostExtensions;
  bool usedForeign = false;
  auto crear = [&](VkPhysicalDevice f, const VkDeviceCreateInfo *info, const VkAllocationCallbacks *al, VkDevice *out) {
    usedForeign = false;
    if (!hostExtensions.empty()) {
      std::vector<const char *> names;
      for (uint32_t i = 0; i < info->enabledExtensionCount; ++i) names.push_back(info->ppEnabledExtensionNames[i]);
      for (const char *extra : hostExtensions)
        if (std::none_of(names.begin(), names.end(), [extra](const char *name) { return !std::strcmp(name, extra); }))
          names.push_back(extra);
      if (names.size() != info->enabledExtensionCount) {
        VkDeviceCreateInfo trial = *info;
        trial.enabledExtensionCount = (uint32_t)names.size(); trial.ppEnabledExtensionNames = names.data();
        li->u.pLayerInfo = below;
        if (crearAbajo(f, &trial, al, out) == VK_SUCCESS) { usedForeign = true; return VK_SUCCESS; }
      } else usedForeign = true;
    }
    li->u.pLayerInfo = below;
    return crearAbajo(f, info, al, out);
  };
  /* phase 2: the card writes the depth in the shared memory (VK_EXT_external_memory_host); it is turned on here if the
   device has it and the game did not ask for it already */
  VkDeviceCreateInfo c2 = *ci;
  std::vector<const char *> exts(ci->ppEnabledExtensionNames, ci->ppEnabledExtensionNames + ci->enabledExtensionCount);
  bool conHost = false, neuralFeatures = false, neuralAsked = false, creado = false;
  VkResult r = VK_ERROR_INITIALIZATION_FAILED;
  DirectQueueAsk directo;   /* (3.2.34) a queue of the layer's own for the frames straight to the viewer (direct_present.h) */
  const bool direct = !inerte() && directArmed(), neural = neuralWanted();
  const char *desktop = direct ? std::getenv("SPATIALHUB_DIRECT_DESKTOP_PCI") : nullptr;
  const char *display = neural ? std::getenv("SPATIALHUB_DISPLAY_PCI") : nullptr;
  const bool wantsReflex = std::any_of(exts.begin(), exts.end(), [](const char *name) { return !std::strcmp(name, "VK_NV_low_latency2"); });
  const std::string devicePci = (!inerte() && (guardActive() || wantsReflex)) || (desktop && *desktop) || (display && *display) ? physicalDevicePci(inst, fisico) : std::string();
  if (direct && !directOnDesktopCard(devicePci, desktop)) directRequestQueue(inst, fisico, c2, directo);
  /* (v1.18) with anticheat, the device exactly as the game asked for it; (4.0) and in for the frames alone, unless the path goes
     on this device: then with the shared memory the card writes them into, and the queue asked for above */
  if (!inerte() && (!bridgeOnly() || directo.asked)) {
    uint32_t n = 0;
    std::vector<VkExtensionProperties> todas;
    if (inst->enumExt && inst->enumExt(fisico, nullptr, &n, nullptr) == VK_SUCCESS) {
      todas.resize(n);
      inst->enumExt(fisico, nullptr, &n, todas.data());
    }
    bool hay = false, pedida = false;
    for (const VkExtensionProperties &e : todas)
      if (!std::strcmp(e.extensionName, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME)) hay = true;
    for (const char *e : exts)
      if (!std::strcmp(e, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME)) pedida = true;
    if (hay && !pedida) exts.push_back(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME);
    conHost = hay;
    if (hay && directo.asked && directupload::enabled() && (inst->hostCore11 || inst->hostInstanceCaps)) {
      hostExtensions = {VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME};
      if (!inst->hostCore11) {
        hostExtensions.push_back(VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME);
        hostExtensions.push_back(VK_KHR_GET_MEMORY_REQUIREMENTS_2_EXTENSION_NAME);
        hostExtensions.push_back(VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME);
      }
      const bool supported = std::all_of(hostExtensions.begin(), hostExtensions.end(), [&](const char *name) {
        return std::any_of(todas.begin(), todas.end(), [name](const auto &e) { return !std::strcmp(e.extensionName, name); });
      });
      if (!supported) hostExtensions.clear();
    }
    /* (2.6.31) what the neural plugin wants turned on in the device, if it is in (neural_hook.h) */
    if (neural) {
      const size_t sin = exts.size();
      const void *cadena = c2.pNext;
      neuralRequest(inst, fisico, todas, exts, c2, &neuralFeatures);
      neuralAsked = exts.size() != sin || c2.pNext != cadena;
      if (neuralAsked) {
        c2.enabledExtensionCount = (uint32_t)exts.size();
        c2.ppEnabledExtensionNames = exts.data();
        r = crear(fisico, &c2, a, device);
        if (r != VK_SUCCESS) {   /* not with what the plugin asked for: as before, and the plugin is told */
          anota("[neural-plugin] the device was not created with what the plugin asked for (%d): created without it", (int)r);
          exts.resize(sin);
          c2.pNext = cadena;
          neuralFeatures = false;
          neuralAsked = false;
        } else {
          creado = true;
        }
      }
    }
  }
  c2.enabledExtensionCount = (uint32_t)exts.size();
  c2.ppEnabledExtensionNames = exts.data();
  if (!creado) r = crear(fisico, &c2, a, device);
  if (r != VK_SUCCESS && directo.asked && !creado) {   /* (3.2.34) not with one more queue: with the game's own */
    anota("[direct] the device was not created with a queue of the layer's own (%d): created without it", (int)r);
    directo.asked = false;
    hostExtensions.clear();
    c2.queueCreateInfoCount = ci->queueCreateInfoCount;
    c2.pQueueCreateInfos = ci->pQueueCreateInfos;
    r = crear(fisico, &c2, a, device);
  }
  if (r != VK_SUCCESS && conHost && !creado) {
    conHost = false;   /* just in case: without the extension, as the game asked for it */
    directo.asked = false;
    hostExtensions.clear();
    c2 = *ci;
    r = crear(fisico, ci, a, device);
  }
  if (r != VK_SUCCESS) {   /* (3.1.2) said: a launcher's black window was a device nobody could make */
    anota("[device] vkCreateDevice failed below this layer (%d)%s", (int)r, inerte() ? ", with the device exactly as asked for" : "");
    return r;
  }
  Dispositivo *d = new Dispositivo;
  d->dev = *device;
  d->fisico = fisico;
  d->inst = inst;
  d->gdpa = gdpa;
  d->setLoaderData = setLoader;
#define CARGA(campo, nombre) d->campo = (decltype(d->campo))gdpa(*device, nombre)
  CARGA(destroy, "vkDestroyDevice");
  CARGA(createImage, "vkCreateImage");
  CARGA(destroyImage, "vkDestroyImage");
  CARGA(createView, "vkCreateImageView");
  CARGA(destroyView, "vkDestroyImageView");
  CARGA(handle32, "vkGetImageViewHandleNVX");
  CARGA(handle64, "vkGetImageViewHandle64NVX");
  CARGA(cuLaunch, "vkCmdCuLaunchKernelNVX");
  CARGA(submit, "vkQueueSubmit");
  CARGA(submit2, "vkQueueSubmit2");
  CARGA(submit2khr, "vkQueueSubmit2KHR");
  CARGA(waitIdle, "vkQueueWaitIdle");
  CARGA(createBuffer, "vkCreateBuffer");
  CARGA(destroyBuffer, "vkDestroyBuffer");
  CARGA(bufReqs, "vkGetBufferMemoryRequirements");
  CARGA(alloc, "vkAllocateMemory");
  CARGA(free, "vkFreeMemory");
  CARGA(bind, "vkBindBufferMemory");
  CARGA(map, "vkMapMemory");
  CARGA(unmap, "vkUnmapMemory");
  CARGA(barrier, "vkCmdPipelineBarrier");
  CARGA(copyImgBuf, "vkCmdCopyImageToBuffer");
  CARGA(copyBuf, "vkCmdCopyBuffer");
  CARGA(updateBuf, "vkCmdUpdateBuffer");
  CARGA(endRenderPass, "vkCmdEndRenderPass");
  CARGA(createSwapchain, "vkCreateSwapchainKHR");
  CARGA(getSwapImages, "vkGetSwapchainImagesKHR");
  CARGA(present, "vkQueuePresentKHR");
#ifdef VK_NV_low_latency2
  CARGA(setLatencyMode, "vkSetLatencySleepModeNV");
  CARGA(setMarker, "vkSetLatencyMarkerNV");
#endif
  CARGA(getQueue, "vkGetDeviceQueue");
  CARGA(getQueue2, "vkGetDeviceQueue2");
  CARGA(createPool, "vkCreateCommandPool");
  CARGA(destroyPool, "vkDestroyCommandPool");
  CARGA(allocCb, "vkAllocateCommandBuffers");
  CARGA(beginCb, "vkBeginCommandBuffer");
  CARGA(endCb, "vkEndCommandBuffer");
  CARGA(createSem, "vkCreateSemaphore");
  CARGA(destroySem, "vkDestroySemaphore");
  CARGA(devWaitIdle, "vkDeviceWaitIdle");
  CARGA(beginRendering, "vkCmdBeginRendering");
  CARGA(beginRenderingKHR, "vkCmdBeginRenderingKHR");
  CARGA(endRendering, "vkCmdEndRendering");
  CARGA(endRenderingKHR, "vkCmdEndRenderingKHR");
  CARGA(beginRenderPass, "vkCmdBeginRenderPass");
  CARGA(beginRenderPass2, "vkCmdBeginRenderPass2");
  CARGA(beginRenderPass2KHR, "vkCmdBeginRenderPass2KHR");
  CARGA(draw, "vkCmdDraw");
  CARGA(drawIndexed, "vkCmdDrawIndexed");
  CARGA(drawIndirect, "vkCmdDrawIndirect");
  CARGA(drawIndexedIndirect, "vkCmdDrawIndexedIndirect");
  CARGA(drawIndirectCount, "vkCmdDrawIndirectCount");
  CARGA(drawIndirectCountKHR, "vkCmdDrawIndirectCountKHR");
  CARGA(drawIndexedIndirectCount, "vkCmdDrawIndexedIndirectCount");
  CARGA(drawIndexedIndirectCountKHR, "vkCmdDrawIndexedIndirectCountKHR");
  CARGA(imgReqs, "vkGetImageMemoryRequirements");
  CARGA(bindImg, "vkBindImageMemory");
  CARGA(bindImg2, "vkBindImageMemory2");
  CARGA(bindImg2KHR, "vkBindImageMemory2KHR");
  CARGA(blit, "vkCmdBlitImage");
  CARGA(ponNombre, "vkSetDebugUtilsObjectNameEXT");
  CARGA(despacha, "vkCmdDispatch");
  CARGA(despachaIndirecto, "vkCmdDispatchIndirect");
  CARGA(destroySwapchain, "vkDestroySwapchainKHR");
  CARGA(acquireImage, "vkAcquireNextImageKHR");
  CARGA(acquireImage2, "vkAcquireNextImage2KHR");
  CARGA(releaseImages, "vkReleaseSwapchainImagesEXT");
  CARGA(waitForPresent, "vkWaitForPresentKHR");
#ifdef VK_KHR_present_wait2
  CARGA(waitForPresent2, "vkWaitForPresent2KHR");
#endif
  d->hostUpload = conHost && usedForeign && directo.asked;
  if (conHost) CARGA(hostPtrProps, "vkGetMemoryHostPointerPropertiesEXT");
#undef CARGA
  if (conHost && inst->props2) {
    VkPhysicalDeviceExternalMemoryHostPropertiesEXT hp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    p2.pNext = &hp;
    inst->props2(fisico, &p2);
    if (hp.minImportedHostPointerAlignment) d->alineacionHost = hp.minImportedHostPointerAlignment;
  }
  VkPhysicalDeviceProperties pp{};
  inst->props(fisico, &pp);
  d->nvidia = pp.vendorID == 0x10DE;   /* (v1.44) see copiaPorUso */
  std::string ext;
  for (uint32_t i = 0; i < ci->enabledExtensionCount; i++)
    if (std::strstr(ci->ppEnabledExtensionNames[i], "NVX")) ext += std::string(" ") + ci->ppEnabledExtensionNames[i];
  if (neural) neuralCreate(d, c2, neuralFeatures, pp.deviceName, pp.vendorID, pp.deviceID,
                           neuraloffload::automaticIn(devicePci, display ? display : "") == neuraloffload::SecondShows);
  if (directo.asked) directCreate(d, directo);   /* (3.2.34) */
  d->gamePci = depthdevice::pciId(devicePci.c_str());
  guardRecall(d);   /* (3.0.24) what Smoke switched off in this game before */
  timeline("device", pp.deviceName);   /* (3.0.56) Smoke's timeline */
  timelineLayers();
  {
    std::lock_guard<std::mutex> g(g_mx);
    g_dev[llave(*device)] = d;
    anota("[dispositivo] %s · extensiones NVX:%s · numeros %s · lanzar %s · memoria del anfitrion %s (alineacion %llu)",
          pp.deviceName, ext.empty() ? " ninguna" : ext.c_str(), (d->handle32 || d->handle64) ? "si" : "no",
          d->cuLaunch ? "si" : "no", d->hostPtrProps ? "si" : "no", (unsigned long long)d->alineacionHost);
  }
  return VK_SUCCESS;
}

/* ---------- instance hooks ---------- */
VKAPI_ATTR VkResult VKAPI_CALL CreateInstance(const VkInstanceCreateInfo *ci, const VkAllocationCallbacks *a, VkInstance *inst) {
  VkLayerInstanceCreateInfo *li = (VkLayerInstanceCreateInfo *)ci->pNext;
  while (li && !(li->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO && li->function == VK_LAYER_LINK_INFO))
    li = (VkLayerInstanceCreateInfo *)li->pNext;
  if (!li) return VK_ERROR_INITIALIZATION_FAILED;
  PFN_vkGetInstanceProcAddr gipa = li->u.pLayerInfo->pfnNextGetInstanceProcAddr;
  VkLayerInstanceLink *const below = li->u.pLayerInfo->pNext;
  auto create = (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance");
  const auto next = [&](const VkInstanceCreateInfo *info) {
    li->u.pLayerInfo = below; // Each attempt starts at the same next-layer link.
    return create(info, a, inst);
  };
  Instancia in;
  in.hostCore11 = ci->pApplicationInfo && ci->pApplicationInfo->apiVersion >= VK_API_VERSION_1_1;
  bool created = false;
  if (!in.hostCore11 && directupload::enabled() && directArmed() && !inerte()) {
    std::vector<const char *> names;
    for (uint32_t i = 0; i < ci->enabledExtensionCount; ++i) names.push_back(ci->ppEnabledExtensionNames[i]);
    std::vector<const char *> missing;
    for (const char *ext : {VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME, VK_KHR_EXTERNAL_MEMORY_CAPABILITIES_EXTENSION_NAME})
      if (std::none_of(names.begin(), names.end(), [ext](const char *n) { return !std::strcmp(n, ext); })) missing.push_back(ext);
    in.hostInstanceCaps = missing.empty();
    auto enumerate = (PFN_vkEnumerateInstanceExtensionProperties)gipa(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties");
    uint32_t n = 0;
    if (!missing.empty() && enumerate && enumerate(nullptr, &n, nullptr) == VK_SUCCESS && n) {
      std::vector<VkExtensionProperties> offered(n);
      if (enumerate(nullptr, &n, offered.data()) == VK_SUCCESS && std::all_of(missing.begin(), missing.end(), [&](const char *ext) {
            return std::any_of(offered.begin(), offered.begin() + n, [ext](const auto &e) { return !std::strcmp(e.extensionName, ext); });
          })) {
        names.insert(names.end(), missing.begin(), missing.end());
        VkInstanceCreateInfo trial = *ci;
        trial.enabledExtensionCount = (uint32_t)names.size(); trial.ppEnabledExtensionNames = names.data();
        created = in.hostInstanceCaps = next(&trial) == VK_SUCCESS;
      }
    }
    if (!in.hostInstanceCaps) anota("[direct] Vulkan 1.0 instance lacks external memory capabilities; using CPU staging");
  }
  if (!created) {
    const VkResult r = next(ci);
    if (r != VK_SUCCESS) return r;
  }
  in.inst = *inst;
  in.gipa = gipa;
  in.destroy = (PFN_vkDestroyInstance)gipa(*inst, "vkDestroyInstance");
  in.memProps = (PFN_vkGetPhysicalDeviceMemoryProperties)gipa(*inst, "vkGetPhysicalDeviceMemoryProperties");
  in.props = (PFN_vkGetPhysicalDeviceProperties)gipa(*inst, "vkGetPhysicalDeviceProperties");
  in.props2 = (PFN_vkGetPhysicalDeviceProperties2)gipa(*inst, in.hostInstanceCaps ? "vkGetPhysicalDeviceProperties2KHR" : "vkGetPhysicalDeviceProperties2");
  in.enumExt = (PFN_vkEnumerateDeviceExtensionProperties)gipa(*inst, "vkEnumerateDeviceExtensionProperties");
  std::lock_guard<std::mutex> g(g_mx);
  g_inst[llave(*inst)] = in;
  anota("[instancia] creada (%s)", ci->pApplicationInfo && ci->pApplicationInfo->pApplicationName ? ci->pApplicationInfo->pApplicationName : "sin nombre");
  static bool roleSaid = false;   /* under g_mx */
  if (processRole().helper && !roleSaid)   /* (3.1.2) said once per process, whatever else holds */
    roleSaid = true, anota("[process] %s is a launcher or helper, not the game (%s): the layer stands aside in it, every call straight to the layer below, "
          "and the neural plugin is not opened",
          processRole().name.c_str(), processRole().reason.c_str());
  else if (inerte() && !processRole().helper)
    anota("[anticheat] este juego lleva %s: la capa se queda inerte (no engancha nada ni comparte la profundidad); el 3D usa la de la red",
          anticheatDelJuego().c_str());
  static bool bridgeSaid = false;   /* under g_mx */
  if (bridgeOnly() && !inerte() && !bridgeSaid)   /* (4.0) said once per process */
    bridgeSaid = true, anota(directArmed() ? "[bridge] the layer is off for this game and was loaded for its frames alone (%s=1): they go straight to the "
                                             "viewer while it asks for them; no depth, no HUD mask, no neural plugin, no frame limit, no frame count"
                                           : "[bridge] loaded for the frames alone (%s=1) and the direct frames are not armed: nothing is hooked",
                             SH_DIRECT_BRIDGE_ENV);
  if (nombresActivo()) {   /* (v1.18) the names probe: without VK_EXT_debug_utils on none can arrive */
    bool con = false;
    for (uint32_t i = 0; i < ci->enabledExtensionCount; i++)
      con = con || !std::strcmp(ci->ppEnabledExtensionNames[i], VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    std::lock_guard<std::mutex> gn(g_nom.mx);
    anotaNom("[instancia] %s · motor %s · VK_EXT_debug_utils %s",
             ci->pApplicationInfo && ci->pApplicationInfo->pApplicationName ? ci->pApplicationInfo->pApplicationName : "sin nombre",
             ci->pApplicationInfo && ci->pApplicationInfo->pEngineName ? ci->pApplicationInfo->pEngineName : "?",
             con ? "encendida: los nombres pueden llegar"
                 : "SIN encender: no llegara ningun nombre (en vkd3d-proton la enciende VKD3D_CONFIG=debug_utils)");
  }
  return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL DestroyInstance(VkInstance inst, const VkAllocationCallbacks *a) {
  PFN_vkDestroyInstance destruir;
  {
    std::lock_guard<std::mutex> g(g_mx);
    auto it = g_inst.find(llave(inst));
    if (it == g_inst.end()) return;
    destruir = it->second.destroy;
    g_inst.erase(it);
  }
  destruir(inst, a);
}

PFN_vkVoidFunction gancho(const char *n) {
#define G(nombre, fn) if (!std::strcmp(n, nombre)) return (PFN_vkVoidFunction)&fn
  if (inerte()) {   /* (v1.18) with anticheat: only release what was noted when closing the device; the rest, to the one below */
    G("vkDestroyDevice", DestroyDevice);
    return nullptr;
  }
  if (bridgeOnly()) {   /* (4.0) only what names a swapchain's images, for the frames straight to the viewer (see «bridge only») */
    G("vkDestroyDevice", DestroyDevice);
    if (!directArmed()) return nullptr;
    G("vkCreateSwapchainKHR", CreateSwapchainKHR);
    G("vkGetSwapchainImagesKHR", GetSwapchainImagesKHR);
    G("vkDestroySwapchainKHR", DestroySwapchainKHR);
    G("vkAcquireNextImageKHR", AcquireNextImageKHR);
    G("vkAcquireNextImage2KHR", AcquireNextImage2KHR);
    G("vkReleaseSwapchainImagesEXT", ReleaseSwapchainImagesEXT);
    G("vkReleaseSwapchainImagesKHR", ReleaseSwapchainImagesEXT);
    G("vkWaitForPresentKHR", WaitForPresentKHR);
#ifdef VK_KHR_present_wait2
    G("vkWaitForPresent2KHR", WaitForPresent2KHR);
#endif
    G("vkQueuePresentKHR", QueuePresentKHR);
    return nullptr;
  }
  /* (2.6.31) the neural plugin's own hooks, only with it in: the game's compute state and where its command buffers are */
  if (neuralWanted())
    if (PFN_vkVoidFunction f = neuralHook(n)) return f;
  G("vkCreateImage", CreateImage);
  G("vkDestroyImage", DestroyImage);
  G("vkCreateImageView", CreateImageView);
  G("vkDestroyImageView", DestroyImageView);
  G("vkQueueSubmit", QueueSubmit);
  G("vkQueueSubmit2", QueueSubmit2);
  G("vkQueueSubmit2KHR", QueueSubmit2KHR);
  G("vkDestroyDevice", DestroyDevice);
  if (modoPrueba()) G("vkCmdEndRenderPass", CmdEndRenderPass);
  /* phase 3c: the swapchain (its size) and the render targets, for the HUD; and since 26 Nov, to choose the depth that is
   copied (elegirProfundidad): whenever it is shared */
  if (sonda() || hudActivo() || compartirActivo() || neuralWanted()) {
    /* (v1.13) so as not to release what we read (see kAplazar) */
    G("vkBindImageMemory", BindImageMemory);
    G("vkBindImageMemory2", BindImageMemory2);
    G("vkBindImageMemory2KHR", BindImageMemory2KHR);
    G("vkFreeMemory", FreeMemory);
    G("vkCreateSwapchainKHR", CreateSwapchainKHR);
    G("vkGetSwapchainImagesKHR", GetSwapchainImagesKHR);
    G("vkCmdBeginRendering", CmdBeginRendering);
    G("vkCmdBeginRenderingKHR", CmdBeginRenderingKHR);
    G("vkCmdEndRendering", CmdEndRendering);
    G("vkCmdEndRenderingKHR", CmdEndRenderingKHR);
  }
  if (sonda() || hudActivo() || compartirActivo() || nombresActivo() || limiteActivo() || fifoForzado() || neuralWanted())
    G("vkQueuePresentKHR", QueuePresentKHR);   /* the frames */
#ifdef VK_NV_low_latency2
  G("vkSetLatencySleepModeNV", SetLatencySleepModeNV);
  G("vkSetLatencyMarkerNV", SetLatencyMarkerNV);
#endif
  G("vkDestroySwapchainKHR", DestroySwapchainKHR);
  if (fifoForzado()) G("vkCreateSwapchainKHR", CreateSwapchainKHR);   /* (v1.27) */
  if (presentMapWanted()) {   /* (3.5.6) each present's lineage count for Neural Forge's finished frames (present_map.h) */
    G("vkCreateSwapchainKHR", CreateSwapchainKHR);
    G("vkQueuePresentKHR", QueuePresentKHR);
  }
  if (directArmed()) {   /* (3.2.34) the frames straight to the viewer: everything that names a swapchain's images */
    G("vkCreateSwapchainKHR", CreateSwapchainKHR);
    G("vkGetSwapchainImagesKHR", GetSwapchainImagesKHR);
    G("vkAcquireNextImageKHR", AcquireNextImageKHR);
    G("vkAcquireNextImage2KHR", AcquireNextImage2KHR);
    G("vkReleaseSwapchainImagesEXT", ReleaseSwapchainImagesEXT);
    G("vkReleaseSwapchainImagesKHR", ReleaseSwapchainImagesEXT);
    G("vkWaitForPresentKHR", WaitForPresentKHR);
#ifdef VK_KHR_present_wait2
    G("vkWaitForPresent2KHR", WaitForPresent2KHR);
#endif
    G("vkQueuePresentKHR", QueuePresentKHR);
  }
  if (nombresActivo()) {   /* (v1.18) the names probe: see SetDebugUtilsObjectNameEXT */
    G("vkSetDebugUtilsObjectNameEXT", SetDebugUtilsObjectNameEXT);
    G("vkCmdDispatch", CmdDispatch);
    G("vkCmdDispatchIndirect", CmdDispatchIndirect);
    G("vkCreateImageView", CreateImageView);
    G("vkCmdBeginRendering", CmdBeginRendering);
    G("vkCmdBeginRenderingKHR", CmdBeginRenderingKHR);
  }
  if (sonda()) {   /* phase 3: the presented frame, only with the probe */
    G("vkGetDeviceQueue", GetDeviceQueue);
    G("vkGetDeviceQueue2", GetDeviceQueue2);
    /* phase 3b: each target's draws */
    G("vkBeginCommandBuffer", BeginCommandBuffer);
    G("vkCmdBeginRenderPass", CmdBeginRenderPass);
    G("vkCmdBeginRenderPass2", CmdBeginRenderPass2);
    G("vkCmdBeginRenderPass2KHR", CmdBeginRenderPass2KHR);
    G("vkCmdDraw", CmdDraw);
    G("vkCmdDrawIndexed", CmdDrawIndexed);
    G("vkCmdDrawIndirect", CmdDrawIndirect);
    G("vkCmdDrawIndexedIndirect", CmdDrawIndexedIndirect);
    G("vkCmdDrawIndirectCount", CmdDrawIndirectCount);
    G("vkCmdDrawIndirectCountKHR", CmdDrawIndirectCountKHR);
    G("vkCmdDrawIndexedIndirectCount", CmdDrawIndexedIndirectCount);
    G("vkCmdDrawIndexedIndirectCountKHR", CmdDrawIndexedIndirectCountKHR);
  }
#undef G
  return nullptr;
}
/* NVX's only if the device below has them: otherwise, returning them would make one believe they exist */
PFN_vkVoidFunction ganchoNvx(const char *n) {
  if (inerte() || bridgeOnly()) return nullptr;   /* (v1.18) with anticheat; (4.0) or in for the frames alone */
  if (!std::strcmp(n, "vkGetImageViewHandleNVX")) return (PFN_vkVoidFunction)&GetImageViewHandleNVX;
  if (!std::strcmp(n, "vkGetImageViewHandle64NVX")) return (PFN_vkVoidFunction)&GetImageViewHandle64NVX;
  if (!std::strcmp(n, "vkCmdCuLaunchKernelNVX")) return (PFN_vkVoidFunction)&CmdCuLaunchKernelNVX;
  return nullptr;
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL GetDeviceProcAddr(VkDevice device, const char *n) {
  if (!std::strcmp(n, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)&GetDeviceProcAddr;
  Dispositivo *d;
  {
    std::lock_guard<std::mutex> g(g_mx);
    d = dispositivo(device);
  }
  if (!d) return nullptr;
  if (PFN_vkVoidFunction f = gancho(n)) {
    if (!d->gdpa(device, n)) return nullptr;   /* vkQueueSubmit2 without 1.3, for instance */
    return f;
  }
  if (PFN_vkVoidFunction f = ganchoNvx(n)) return d->gdpa(device, n) ? f : nullptr;
  return d->gdpa(device, n);
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL GetInstanceProcAddr(VkInstance inst, const char *n) {
  if (!std::strcmp(n, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)&GetInstanceProcAddr;
  if (!std::strcmp(n, "vkCreateInstance")) return (PFN_vkVoidFunction)&CreateInstance;
  if (!std::strcmp(n, "vkDestroyInstance")) return (PFN_vkVoidFunction)&DestroyInstance;
  if (!std::strcmp(n, "vkCreateDevice")) return (PFN_vkVoidFunction)&CreateDevice;
  if (!std::strcmp(n, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)&GetDeviceProcAddr;
  if (!inst) return nullptr;
  PFN_vkGetInstanceProcAddr siguiente;
  {
    std::lock_guard<std::mutex> g(g_mx);
    auto it = g_inst.find(llave(inst));
    if (it == g_inst.end()) return nullptr;
    siguiente = it->second.gipa;
  }
  PFN_vkVoidFunction abajo = siguiente(inst, n);
  /* the device ones, only if those below exist (vkQueueSubmit2 without 1.3, NVX's without NVIDIA) */
  if (abajo) {
    if (PFN_vkVoidFunction f = gancho(n)) return f;
    if (PFN_vkVoidFunction f = ganchoNvx(n)) return f;
    if (PFN_vkVoidFunction f = directInstanceHook(n)) return f;   /* (3.2.34) the kind of window */
  }
  return abajo;
}

}  // namespace

/* ---- (v1.18) the counter: a second layer in this library, below MAKO ---- Rodolfo: «you can see what are the generating
   frames, look how vkbasalt_overlay does it». vkDaedalus does it like this: a minimal layer that only counts
   vkQueuePresentKHR (VK_LAYER_VKDAEDALUS_present_counter), put below MAKO by a meta-layer (MAKO generates below the main
   layer: the real ones are seen above, real and generated ones below). The same here: VK_LAYER_odysseyvk_contador (explicit
   manifest) and the meta-layer VK_LAYER_odysseyvk_mako_contado, with ODYSSEYVK_CONTAR_MAKO=1: [this layer, MAKO, the
   counter]. MEASURED on 27 Nov with the loader (VK_LOADER_DEBUG=layer): it comes out as Neural Forge → OdysseyVK → MAKO →
   counter; with the counter alone in the meta-layer, the loader put the meta-layer ahead of the other implicit ones and
   this layer ended up BELOW MAKO.
   Both counts go to /odysseyvk-fg-<pid> (protocolo.h: OdvkFgCuenta). The two layers are the same library, so the pointer is
   the same; the counter creates it when its device is created. No per-frame logging: two additions. */
namespace {

std::atomic<OdvkFgCuenta *> g_fgCuenta{nullptr};
bool g_fgMia = false;

/* (v1.27) how the game presents (its swapchain's VkPresentModeKHR + 1), so that the viewer knows (Rodolfo: «no te lo exijo,
   pero detectalo»): it goes to the count's region */
std::atomic<uint32_t> g_modoPresenta{0};
void abrirFg();
/* (v1.27) The real ones are ALWAYS counted, with the counter below MAKO or without it (Rodolfo: «el fps no muestra los
   generados»). The counter does not go with Neural Forge (see integraciones.cpp: it would bring MAKO above Neural Forge),
   which is how those games run, and then there was no region: the box had to split by eye the frames that arrive with the
   profile's multiplier. Without the counter, this layer opens the region at the game's first present, with the output at
   zero: the viewer knows the real frames and works out the generated ones from those that reach it through the capture */
void contarReal(uint64_t reflexSignal, uint64_t frames, uint64_t renderWork) {
  OdvkFgCuenta *c = g_fgCuenta.load(std::memory_order_relaxed);
  if (!c) {
    static std::atomic<bool> intentada{false};
    if (intentada.exchange(true)) return;
    abrirFg();
    c = g_fgCuenta.load();
    if (!c) return;
  }
  if (__atomic_load_n(&c->reflexDeviceMode, __ATOMIC_RELAXED) != reflexSignal)
    __atomic_store_n(&c->reflexDeviceMode, reflexSignal, __ATOMIC_RELEASE);
  if (frames || __atomic_load_n(&c->reflexFrames, __ATOMIC_RELAXED)) {
    __atomic_store_n(&c->reflexRenderWork, renderWork, __ATOMIC_RELAXED);
    __atomic_store_n(&c->reflexFrames, frames, __ATOMIC_RELEASE);
  }
  __atomic_fetch_add(&c->reales, 1, __ATOMIC_RELAXED);
  const uint32_t m = g_modoPresenta.load(std::memory_order_relaxed);
  if (c->modoPresenta != m) c->modoPresenta = m;
}

std::string nombreFg() { return "/odysseyvk-fg-" + std::to_string((long)getpid()); }

void abrirFg() {
  static std::mutex mx;
  std::lock_guard<std::mutex> g(mx);
  if (g_fgCuenta.load()) return;
  /* MAKO's generator (mako-fg-host) is another Vulkan program with the game's environment: it loads these layers too, but
   presents nothing. MEASURED: its region came out empty next to the game's */
  {
    char exe[512];
    const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0 && std::strstr(std::string(exe, (size_t)n).c_str(), "mako-fg-host")) return;
  }
  /* those of games that were killed (without their destructor): those of a pid that no longer exists */
  if (DIR *dir = opendir("/dev/shm")) {
    while (dirent *e = readdir(dir)) {
      long otro = 0;
      if (std::sscanf(e->d_name, "odysseyvk-fg-%ld", &otro) == 1 && otro > 0 && otro != (long)getpid() && kill((pid_t)otro, 0) != 0 &&
          errno == ESRCH)
        shm_unlink((std::string("/") + e->d_name).c_str());
    }
    closedir(dir);
  }
  const std::string nombre = nombreFg();
  shm_unlink(nombre.c_str());   /* that of an earlier game with the same pid */
  const int fd = shm_open(nombre.c_str(), O_CREAT | O_RDWR, 0600);
  if (fd < 0) return;
  void *m = MAP_FAILED;
  if (ftruncate(fd, ODVK_FG_TAM) == 0) m = mmap(nullptr, ODVK_FG_TAM, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (m == MAP_FAILED) {
    shm_unlink(nombre.c_str());
    return;
  }
  OdvkFgCuenta *c = (OdvkFgCuenta *)m;
  c->version = ODVK_FG_VERSION, c->pid = (int32_t)getpid();
  __atomic_store_n(&c->magia, ODVK_FG_MAGIA, __ATOMIC_RELEASE);
  g_fgMia = true;
  g_fgCuenta.store(c);
  anota("[contador] los cuadros del juego se cuentan en %s (reales encima de MAKO; la salida, si el contador va debajo)", nombre.c_str());
}

__attribute__((destructor)) void cerrarFg() {
  if (g_fgMia) shm_unlink(nombreFg().c_str());
}

struct ContInstancia {
  VkInstance instancia = VK_NULL_HANDLE;
  PFN_vkGetInstanceProcAddr gipa = nullptr;
  PFN_vkDestroyInstance destruir = nullptr;
};
struct ContDispositivo {
  PFN_vkGetDeviceProcAddr gdpa = nullptr;
  PFN_vkDestroyDevice destruir = nullptr;
  PFN_vkQueuePresentKHR presentar = nullptr;
};
std::mutex g_contMx;
std::unordered_map<void *, ContInstancia> g_contInst;
std::unordered_map<void *, ContDispositivo> g_contDisp;

template <typename H>
void *claveCont(H h) {
  return *reinterpret_cast<void **>(h);
}

VKAPI_ATTR VkResult VKAPI_CALL ContCreateInstance(const VkInstanceCreateInfo *ci, const VkAllocationCallbacks *a, VkInstance *inst) {
  auto *l = (VkLayerInstanceCreateInfo *)ci->pNext;
  while (l && !(l->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO && l->function == VK_LAYER_LINK_INFO))
    l = (VkLayerInstanceCreateInfo *)l->pNext;
  if (!l || !l->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
  const PFN_vkGetInstanceProcAddr sig = l->u.pLayerInfo->pfnNextGetInstanceProcAddr;
  l->u.pLayerInfo = l->u.pLayerInfo->pNext;
  auto crear = (PFN_vkCreateInstance)sig(VK_NULL_HANDLE, "vkCreateInstance");
  if (!crear) return VK_ERROR_INITIALIZATION_FAILED;
  const VkResult r = crear(ci, a, inst);
  if (r != VK_SUCCESS) return r;
  std::lock_guard<std::mutex> g(g_contMx);
  g_contInst[claveCont(*inst)] = {*inst, sig, (PFN_vkDestroyInstance)sig(*inst, "vkDestroyInstance")};
  return r;
}

VKAPI_ATTR void VKAPI_CALL ContDestroyInstance(VkInstance inst, const VkAllocationCallbacks *a) {
  if (!inst) return;
  PFN_vkDestroyInstance destruir = nullptr;
  {
    std::lock_guard<std::mutex> g(g_contMx);
    auto it = g_contInst.find(claveCont(inst));
    if (it == g_contInst.end()) return;
    destruir = it->second.destruir;
    g_contInst.erase(it);
  }
  if (destruir) destruir(inst, a);
}

VKAPI_ATTR VkResult VKAPI_CALL ContCreateDevice(VkPhysicalDevice f, const VkDeviceCreateInfo *ci, const VkAllocationCallbacks *a, VkDevice *dev) {
  auto *l = (VkLayerDeviceCreateInfo *)ci->pNext;
  while (l && !(l->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && l->function == VK_LAYER_LINK_INFO))
    l = (VkLayerDeviceCreateInfo *)l->pNext;
  if (!l || !l->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
  const PFN_vkGetInstanceProcAddr sigI = l->u.pLayerInfo->pfnNextGetInstanceProcAddr;
  const PFN_vkGetDeviceProcAddr sigD = l->u.pLayerInfo->pfnNextGetDeviceProcAddr;
  l->u.pLayerInfo = l->u.pLayerInfo->pNext;
  VkInstance inst = VK_NULL_HANDLE;
  {
    std::lock_guard<std::mutex> g(g_contMx);
    auto it = g_contInst.find(claveCont(f));
    if (it != g_contInst.end()) inst = it->second.instancia;
  }
  if (inst == VK_NULL_HANDLE) return VK_ERROR_INITIALIZATION_FAILED;
  auto crear = (PFN_vkCreateDevice)sigI(inst, "vkCreateDevice");
  if (!crear) return VK_ERROR_INITIALIZATION_FAILED;
  const VkResult r = crear(f, ci, a, dev);
  if (r != VK_SUCCESS) return r;
  ContDispositivo d;
  d.gdpa = sigD;
  d.destruir = (PFN_vkDestroyDevice)sigD(*dev, "vkDestroyDevice");
  d.presentar = (PFN_vkQueuePresentKHR)sigD(*dev, "vkQueuePresentKHR");
  {
    std::lock_guard<std::mutex> g(g_contMx);
    g_contDisp[claveCont(*dev)] = d;
  }
  if (inerte()) d.presentar = nullptr;   /* (v1.18) with anticheat nothing is counted nor is the count's memory opened */
  if (d.presentar) abrirFg();
  return r;
}

VKAPI_ATTR void VKAPI_CALL ContDestroyDevice(VkDevice dev, const VkAllocationCallbacks *a) {
  if (!dev) return;
  PFN_vkDestroyDevice destruir = nullptr;
  {
    std::lock_guard<std::mutex> g(g_contMx);
    auto it = g_contDisp.find(claveCont(dev));
    if (it == g_contDisp.end()) return;
    destruir = it->second.destruir;
    g_contDisp.erase(it);
  }
  if (destruir) destruir(dev, a);
}

VKAPI_ATTR VkResult VKAPI_CALL ContQueuePresentKHR(VkQueue q, const VkPresentInfoKHR *pi) {
  PFN_vkQueuePresentKHR presentar = nullptr;
  {
    std::lock_guard<std::mutex> g(g_contMx);
    auto it = g_contDisp.find(claveCont(q));
    if (it != g_contDisp.end()) presentar = it->second.presentar;
  }
  if (OdvkFgCuenta *c = g_fgCuenta.load(std::memory_order_relaxed)) __atomic_fetch_add(&c->salida, 1, __ATOMIC_RELAXED);
  return presentar ? presentar(q, pi) : VK_ERROR_DEVICE_LOST;
}

}  // namespace

EXPORTA VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL OdysseyContador_GetDeviceProcAddr(VkDevice dev, const char *n);
EXPORTA VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL OdysseyContador_GetInstanceProcAddr(VkInstance inst, const char *n);

EXPORTA VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL OdysseyContador_GetDeviceProcAddr(VkDevice dev, const char *n) {
  if (!std::strcmp(n, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)&OdysseyContador_GetDeviceProcAddr;
  if (!std::strcmp(n, "vkDestroyDevice")) return (PFN_vkVoidFunction)&ContDestroyDevice;
  PFN_vkGetDeviceProcAddr sig = nullptr;
  bool presenta = false;
  {
    std::lock_guard<std::mutex> g(g_contMx);
    auto it = g_contDisp.find(claveCont(dev));
    if (it == g_contDisp.end()) return nullptr;
    sig = it->second.gdpa, presenta = it->second.presentar != nullptr;
  }
  if (!std::strcmp(n, "vkQueuePresentKHR") && presenta) return (PFN_vkVoidFunction)&ContQueuePresentKHR;
  return sig(dev, n);
}

EXPORTA VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL OdysseyContador_GetInstanceProcAddr(VkInstance inst, const char *n) {
  if (!std::strcmp(n, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)&OdysseyContador_GetInstanceProcAddr;
  if (!std::strcmp(n, "vkCreateInstance")) return (PFN_vkVoidFunction)&ContCreateInstance;
  if (!std::strcmp(n, "vkDestroyInstance")) return (PFN_vkVoidFunction)&ContDestroyInstance;
  if (!std::strcmp(n, "vkCreateDevice")) return (PFN_vkVoidFunction)&ContCreateDevice;
  if (!std::strcmp(n, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)&OdysseyContador_GetDeviceProcAddr;
  if (!std::strcmp(n, "vkDestroyDevice")) return (PFN_vkVoidFunction)&ContDestroyDevice;
  if (inst == VK_NULL_HANDLE) return nullptr;
  PFN_vkGetInstanceProcAddr sig = nullptr;
  {
    std::lock_guard<std::mutex> g(g_contMx);
    auto it = g_contInst.find(claveCont(inst));
    if (it == g_contInst.end()) return nullptr;
    sig = it->second.gipa;
  }
  return sig(inst, n);
}

/* the counter with its own negotiation, named in its manifest: otherwise, the loader looks in the library for the
   default-named one (vkNegotiateLoaderLayerInterfaceVersion), which is the main layer's, and puts the main layer below MAKO
   too. MEASURED on 27 Nov: vkcube crashed (SIGSEGV inside MAKO's vkCreateInstance) */
EXPORTA VKAPI_ATTR VkResult VKAPI_CALL OdysseyContador_Negotiate(VkNegotiateLayerInterface *v) {
  if (!v || v->sType != LAYER_NEGOTIATE_INTERFACE_STRUCT) return VK_ERROR_INITIALIZATION_FAILED;
  if (v->loaderLayerInterfaceVersion >= 2) {
    v->pfnGetInstanceProcAddr = &OdysseyContador_GetInstanceProcAddr;
    v->pfnGetDeviceProcAddr = &OdysseyContador_GetDeviceProcAddr;
    v->pfnGetPhysicalDeviceProcAddr = nullptr;
    v->loaderLayerInterfaceVersion = 2;
  }
  return VK_SUCCESS;
}

/* (v1.26) INSIDE GAMESCOPE, WITHOUT ITS WSI LAYER, HOWEVER THE GAME IS LAUNCHED.
   Rodolfo, with 1.25 and Stray closed after 12 s: «stray se me acaba de cerrar, ve si fue lo mismo, recuerda que debe
   aplicar general el fix». It was the same (22:45:06: «timeline: SyncobjFdToHandle failed», «vkImportSemaphoreFdKHR failed»
   and gamescope down): the game inside gamescope with gamescope's WSI layer. The Steam line carries DISABLE_GAMESCOPE_WSI=1
   since 29 Nov and `spatialhub game` sets it on launching, but the lines are only written with Steam closed (there were 11
   pending) and Stray's did not carry that wrapper. What they all do carry is ODYSSEYVK=1, which loads this layer inside the
   game: so the variable is set here, in the process itself, before the Vulkan loader decides which implicit layers the
   instance carries. The loader looks at each implicit layer's variables when creating each instance, and the one that turns
   off rules over the one that turns on (gamescope sets ENABLE_GAMESCOPE_WSI=1 on what it launches). This layer comes in
   earlier in two places: its «before the instance» functions (the manifest: `pre_instance_functions`; Wine and DXVK ask for
   the version and the extensions before creating the instance) and, in case a program asks for nothing, when the library is
   loaded (valid from that process's next instance). It is not touched if the line already says something
   (DISABLE_GAMESCOPE_WSI) or goes with gamescope's HDR, which needs that layer and carries __NV_DISABLE_EXPLICIT_SYNC=1;
   ODYSSEYVK_GAMESCOPE_WSI=1 leaves it by force.
   (3.0.4) Rodolfo: «que solo corran con arreglo en MAKO o en lsfg». Inside gamescope, DISABLE_GAMESCOPE_WSI=1 only where MAKO's
   layer is loaded or lsfg-vk is on (they never go with gamescope's WSI layer); any other game keeps the layer with
   __NV_DISABLE_EXPLICIT_SYNC=1, which it needs. Outside gamescope (no GAMESCOPE_WAYLAND_DISPLAY), ENABLE_GAMESCOPE_WSI=1 loads a
   layer that finds no gamescope, shows zenity's «Gamescope WSI Layer Error» and fails the swapchain (NINJA GAIDEN 2 Black,
   6 Dec 2026: a white window at 0 fps): it is taken out */
static void arreglarGamescope() {
  static bool mirado = false;
  if (mirado) return;
  mirado = true;
  if (bridgeOnly()) return;   /* (4.0) in for the frames alone: the game's variables stay as its line and the launcher left them */
  const char *g = std::getenv("GAMESCOPE_WAYLAND_DISPLAY");
  if (const char *q = std::getenv("ODYSSEYVK_GAMESCOPE_WSI"); q && q[0] == '1') return;
  if (!(g && *g)) {
    if (std::getenv("ENABLE_GAMESCOPE_WSI")) {
      ::unsetenv("ENABLE_GAMESCOPE_WSI");
      std::fprintf(stderr, "[odysseyvk capa] outside gamescope: ENABLE_GAMESCOPE_WSI taken out (gamescope's WSI layer fails without gamescope)\n");
    }
    return;
  }
  if (std::getenv("DISABLE_GAMESCOPE_WSI") || std::getenv("__NV_DISABLE_EXPLICIT_SYNC")) return;
  const char *mako = std::getenv("ENABLE_MAKO"), *lsfg = std::getenv("ENABLE_LSFG"), *lsfgProcess = std::getenv("LSFG_PROCESS");
  const bool makoIn = mako && std::strcmp(mako, "1") == 0 && !std::getenv("DISABLE_MAKO");
  const bool lsfgIn = (lsfg && std::strcmp(lsfg, "1") == 0) || (lsfgProcess && *lsfgProcess);
  if (makoIn || lsfgIn) {
    ::setenv("DISABLE_GAMESCOPE_WSI", "1", 1);
    std::fprintf(stderr, "[odysseyvk capa] inside gamescope with %s: DISABLE_GAMESCOPE_WSI=1 set here (the Steam line did not carry it)\n", makoIn ? "MAKO" : "lsfg-vk");
  } else {
    ::setenv("__NV_DISABLE_EXPLICIT_SYNC", "1", 1);
    std::fprintf(stderr, "[odysseyvk capa] inside gamescope: __NV_DISABLE_EXPLICIT_SYNC=1 set here for gamescope's WSI layer (the Steam line did not carry it)\n");
  }
}
__attribute__((constructor)) static void alCargarLaCapa() { arreglarGamescope(); }
EXPORTA VKAPI_ATTR VkResult VKAPI_CALL OdysseyVK_AntesVersion(const VkEnumerateInstanceVersionChain *c, uint32_t *version) {
  arreglarGamescope();
  return c->pfnNextLayer(c->pNextLink, version);
}
EXPORTA VKAPI_ATTR VkResult VKAPI_CALL OdysseyVK_AntesExtensiones(const VkEnumerateInstanceExtensionPropertiesChain *c, const char *capa,
                                                                 uint32_t *n, VkExtensionProperties *props) {
  arreglarGamescope();
  return c->pfnNextLayer(c->pNextLink, capa, n, props);
}

EXPORTA VKAPI_ATTR VkResult VKAPI_CALL vkNegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface *v) {
  if (!v || v->sType != LAYER_NEGOTIATE_INTERFACE_STRUCT) return VK_ERROR_INITIALIZATION_FAILED;
  if (v->loaderLayerInterfaceVersion >= 2) {
    v->pfnGetInstanceProcAddr = &GetInstanceProcAddr;
    v->pfnGetDeviceProcAddr = &GetDeviceProcAddr;
    v->pfnGetPhysicalDeviceProcAddr = nullptr;
    v->loaderLayerInterfaceVersion = 2;
  }
  return VK_SUCCESS;
}
