/* Test of Weft (src/weft.h) without a window: it only computes on the card and reads the result back.
   What it measures: the milliseconds each real frame's analysis and each generated frame take, and how close the generated
   middle frame is to the real one that was left out (PSNR over R, G, B and SSIM over luminance), next to the plain blend of
   the two neighbours, which is what there is without a flow.

     weft_test synth WIDTH HEIGHT OUTDIR
         a drawn scene: a textured background that pans, a textured disc and a small fast square crossing it the other way
         (what they cover and uncover), and a still bar on top, like a game's HUD
     weft_test multi WIDTH HEIGHT OUTDIR [SPAN]
         (2.7.5) the same scene for the multipliers x2 to x6: a and b SPAN scene frames apart (2 by default, what synth leaves
         between them; 4 is a 30 fps source with the motion of a 15 fps one), each generated frame at k/x against the scene
         drawn at that moment and against the plain blend, and the time of each batch. OUTDIR gets the frames of x6
     weft_test ribs WIDTH HEIGHT OUTDIR [PERIOD PAIRS]
         (2.7.15) a ribbed knit drifting slowly (ribs PERIOD px apart at 1080 rows, 26 by default) and a fast hand with
         flexing fingers over it, 24 fps: x2, x4 and x6 over PAIRS pairs (8), measured apart over the hand and over the
         ribs, and the share of the ribs' flow that took the wrong rib. OUTDIR gets crops of a, the truth, Weft, the blend, b
     weft_test clip RAWDIR FRAMES WIDTH HEIGHT OUTDIR [SAVE_FROM SAVE_COUNT]
         RAWDIR/001.rgba, 002.rgba...: every even frame is left out and generated from its two neighbours
     weft_test carry RAWDIR FRAMES WIDTH HEIGHT
         (2.7.5) the flow as the motion of a HISTORY (the neural pass in the viewer, src/neural_stage.h, which hands the network's
         previous answer on along it): for each frame and the one before, the flow's last two channels say where each texel
         came from; the frame before is read there and compared with the new one. Printed per pair: the mean difference
         with that carry and without it (0 to 255), and how many texels the carry leaves worse than not moving at all.
         The frames are given at the size the stage analyses them at (about 540 rows)
     weft_test compare WIDTH HEIGHT A.rgba B.rgba
         the two measures between two frames (to measure another generator's output with the same ruler)
     weft_test png WIDTH HEIGHT FILE.rgba...
         each raw frame as FILE.png next to it (another generator's output, to look at it)
     weft_test viewer WIDTH HEIGHT [HZ FPS]
         FgVideo with Weft as the viewer drives it (src/fgvideo.h), on a device made by VkDev with no window: first in batches
         (x2: the frame halfway, against the true one), then filling to the refresh of a screen of HZ (75) from a source of FPS
         (30): the frame FgVideo gives for every refresh, against the drawn scene at that very moment
     weft_test offload WIDTH HEIGHT [HZ FPS]
         (2.6.20) the same drive with Weft's analysis on another card (src/weft_remote.h): each real frame's luminance goes to a
         second Vulkan device and its flow comes back. The frames FgVideo gives must be the ones it gives with the analysis on
         its own card, both when every flow is waited for and when none comes in time (it is then measured here). CARD2=name
         picks the second card; without it, a second device on the same card, which is how it runs on the CPU driver
     weft_test share
         (2.6.20) whether two cards can share memory without the processor's: device groups, a buffer of one as a DMA-BUF into
         the other, and the same ordinary memory taken by both. It allocates 4 MB on each and draws nothing
     weft_test profile
         no card: what is kept of Weft in each game (src/weft_profile.h) is written and read back in the HOME given (a temporary
         one), and the launcher's question, whether MAKO stays out of a game, answers by the model alone
     weft_test route
         no card: what the viewer's generation does over a video and over a game (fgpacing::route, the decision the viewer
         follows): the engine, the multiplier, filling to the refresh and the way of presenting. Nothing in it depends on where
         the depth comes from, so Weft goes the same with the network, with the game's depth and in performance mode
     weft_test launch
         no card: how a game is launched (src/launch_decision.h), for every combination of who generates its frames, gamescope,
         its HDR, Neural Forge, an anticheat, MAKO installed or not, x0 allowed or not and what the game's own variables say
         about gamescope's layer. It fails if MAKO and gamescope's WSI layer ever meet, and on each rule it was written from
     weft_test pacing
         no card: the moments each generated frame is shown at (src/fg_pacing.h, what FgVideo follows), against a simulated
         screen presenting in FIFO and in Mailbox, for several sources, multipliers and refreshes. It fails if a picture
         ever goes back in time or stalls
   OUTDIR gets a, b, truth, own and blend of the saved frames (.rgba and .png) and flow.png, the flow Weft measured (the
   colour is the direction, its strength the speed).
   CARD=name picks the card (a part of its name; by default the first discrete one). WEFT_ROWS, WEFT_LEVEL, WEFT_POLISH,
   WEFT_SEEDS=0 (the narrow seeds) and WEFT_FILL=0 (no filling) are Weft::Options. WEFT_DEPTH=1 gives Weft the drawn scene's
   depth maps (synth only): the filling is then guided by depth, and the generated frame's depth map is measured against
   the true one. */
#include "../src/weft.h"
#include "../src/fg_pacing.h"
#include "../src/fgvideo.h"
#include "../src/weft_profile.h"
#include "../src/launch_decision.h"
#include "../src/offload.h"

#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

/* mako.cpp, which fgvideo.cpp needs for MAKO FG's host, words its errors through the interface's language: here, as they are */
namespace idioma {
const char *tr(const char *text) { return text; }
}  // namespace idioma

namespace {
[[noreturn]] void die(const std::string &m) {
  std::fprintf(stderr, "ERROR: %s\n", m.c_str());
  std::exit(1);
}
#define VK(x)                                                                       \
  do {                                                                              \
    VkResult r_ = (x);                                                              \
    if (r_ != VK_SUCCESS) die(std::string(#x) + " = " + std::to_string((int)r_)); \
  } while (0)

double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

using Frame = std::vector<uint8_t>;

/* ---- the two measures ---- */
double psnr(const Frame &a, const Frame &b) {
  double sum = 0.0;
  size_t n = 0;
  for (size_t i = 0; i + 3 < a.size(); i += 4)
    for (int c = 0; c < 3; c++) {
      const double d = (double)a[i + c] - (double)b[i + c];
      sum += d * d, n++;
    }
  const double mse = sum / (double)std::max<size_t>(n, 1);
  return mse <= 1e-9 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mse);
}
double ssim(const Frame &a, const Frame &b, int w, int h) {
  std::vector<float> la((size_t)w * h), lb((size_t)w * h);
  for (size_t i = 0; i < la.size(); i++) {
    la[i] = 0.299f * a[i * 4] + 0.587f * a[i * 4 + 1] + 0.114f * a[i * 4 + 2];
    lb[i] = 0.299f * b[i * 4] + 0.587f * b[i * 4 + 1] + 0.114f * b[i * 4 + 2];
  }
  const double c1 = 6.5025, c2 = 58.5225;
  double total = 0.0;
  long windows = 0;
  for (int y = 0; y + 8 <= h; y += 4)
    for (int x = 0; x + 8 <= w; x += 4) {
      double ma = 0, mb = 0, saa = 0, sbb = 0, sab = 0;
      for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
          const double p = la[(size_t)(y + j) * w + x + i], q = lb[(size_t)(y + j) * w + x + i];
          ma += p, mb += q, saa += p * p, sbb += q * q, sab += p * q;
        }
      ma /= 64, mb /= 64;
      const double va = saa / 64 - ma * ma, vb = sbb / 64 - mb * mb, cov = sab / 64 - ma * mb;
      total += ((2 * ma * mb + c1) * (2 * cov + c2)) / ((ma * ma + mb * mb + c1) * (va + vb + c2));
      windows++;
    }
  return total / (double)std::max(windows, 1L);
}

Frame load(const std::string &path, int w, int h) {
  Frame f((size_t)w * h * 4);
  std::ifstream in(path, std::ios::binary);
  if (!in || !in.read((char *)f.data(), (std::streamsize)f.size())) die("cannot read " + path);
  return f;
}
void save(const std::string &path, const Frame &f) {
  std::ofstream out(path, std::ios::binary);
  out.write((const char *)f.data(), (std::streamsize)f.size());
}
/* a PNG with no compression (stored deflate blocks): nothing to link, and these are only looked at */
void savePng(const std::string &path, const uint8_t *rgba, int w, int h) {
  static uint32_t table[256];
  if (!table[1])
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
  std::vector<uint8_t> raw;
  raw.reserve((size_t)h * ((size_t)w * 3 + 1));
  for (int y = 0; y < h; y++) {
    raw.push_back(0);
    for (int x = 0; x < w; x++) raw.insert(raw.end(), rgba + ((size_t)y * w + x) * 4, rgba + ((size_t)y * w + x) * 4 + 3);
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t s1 = 1, s2 = 0;
  for (size_t at = 0; at < raw.size();) {
    const size_t n = std::min<size_t>(65535, raw.size() - at);
    const uint8_t header[5] = {(uint8_t)(at + n == raw.size()), (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)~n, (uint8_t)(~n >> 8)};
    z.insert(z.end(), header, header + 5);
    z.insert(z.end(), raw.begin() + (long)at, raw.begin() + (long)(at + n));
    for (size_t i = at; i < at + n; i++) s1 = (s1 + raw[i]) % 65521, s2 = (s2 + s1) % 65521;
    at += n;
  }
  const uint32_t adler = (s2 << 16) | s1;
  for (int i = 3; i >= 0; i--) z.push_back((uint8_t)(adler >> (i * 8)));
  std::ofstream out(path, std::ios::binary);
  auto chunk = [&](const char *type, const std::vector<uint8_t> &data) {
    std::vector<uint8_t> c(type, type + 4);
    c.insert(c.end(), data.begin(), data.end());
    uint32_t crc = 0xffffffffu;
    for (uint8_t b : c) crc = table[(crc ^ b) & 0xff] ^ (crc >> 8);
    crc = ~crc;
    const uint32_t n = (uint32_t)data.size();
    const uint8_t length[4] = {(uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n};
    const uint8_t sum[4] = {(uint8_t)(crc >> 24), (uint8_t)(crc >> 16), (uint8_t)(crc >> 8), (uint8_t)crc};
    out.write((const char *)length, 4), out.write((const char *)c.data(), (std::streamsize)c.size()), out.write((const char *)sum, 4);
  };
  out.write("\x89PNG\r\n\x1a\n", 8);
  chunk("IHDR", {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w, (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8),
                 (uint8_t)h, 8, 2, 0, 0, 0});
  chunk("IDAT", z);
  chunk("IEND", {});
}
/* a frame, raw and as a picture */
void keep(const std::string &base, const Frame &f, int w, int h) {
  save(base + ".rgba", f);
  savePng(base + ".png", f.data(), w, h);
}
float halfToFloat(uint16_t v) {
  const int e = (v >> 10) & 31, m = v & 1023;
  const float f = e == 0 ? std::ldexp((float)m, -24) : e == 31 ? 0.0f : std::ldexp((float)(m + 1024), e - 25);
  return v & 0x8000 ? -f : f;
}
Frame blend(const Frame &a, const Frame &b) {
  Frame r(a.size());
  for (size_t i = 0; i < a.size(); i++) r[i] = (uint8_t)(((int)a[i] + (int)b[i] + 1) / 2);
  return r;
}
/* (2.7.5) the plain blend at t (what compose falls back to there) */
Frame blendAt(const Frame &a, const Frame &b, float t) {
  Frame r(a.size());
  for (size_t i = 0; i < a.size(); i++) r[i] = (uint8_t)std::lround((1.0f - t) * a[i] + t * b[i]);
  return r;
}

/* ---- the drawn scene ---- */
float hash(int x, int y, int seed) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}
float noise(float x, float y, int seed) {
  const float fx = std::floor(x), fy = std::floor(y);
  const int ix = (int)fx, iy = (int)fy;
  float tx = x - fx, ty = y - fy;
  tx = tx * tx * (3 - 2 * tx), ty = ty * ty * (3 - 2 * ty);
  const float a = hash(ix, iy, seed), b = hash(ix + 1, iy, seed), c = hash(ix, iy + 1, seed), d = hash(ix + 1, iy + 1, seed);
  return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
}
float texture(float x, float y, int seed) {
  return 0.5f * noise(x / 64, y / 64, seed) + 0.3f * noise(x / 16, y / 16, seed + 1) + 0.2f * noise(x / 5, y / 5, seed + 2);
}
/* `time` in frames; the sizes and speeds follow the height, so 4K moves twice the pixels of 1080p.
   `depth`: its depth map too, near = bright: the bar on the screen's plane, the square, the disc and the background far */
Frame scene(int w, int h, float time, Frame *depth = nullptr) {
  Frame f((size_t)w * h * 4);
  if (depth) depth->assign((size_t)w * h * 4, 255);
  const float s = (float)h / 1080.0f;
  const float panX = 7.0f * s * time, panY = 2.0f * s * time;
  const float discX = 0.30f * w + 26.0f * s * time, discY = 0.55f * h - 6.0f * s * time, discR = 0.17f * h;
  const float boxX = 0.75f * w - 44.0f * s * time, boxY = 0.30f * h + 10.0f * s * time, boxR = 0.045f * h;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float r, g, b, z;
      const float dx = x + 0.5f - discX, dy = y + 0.5f - discY;
      const float bx = std::fabs(x + 0.5f - boxX), by = std::fabs(y + 0.5f - boxY);
      if (y < (int)(0.06f * h)) {   /* the still bar */
        const bool mark = ((int)(x / (24 * s)) % 3 == 0) && y > (int)(0.015f * h) && y < (int)(0.045f * h);
        r = g = b = mark ? 0.92f : 0.12f, z = 1.0f;
      } else if (bx < boxR && by < boxR) {
        const float v = texture((x - boxX) / s * 2 + 500, (y - boxY) / s * 2 + 500, 31);
        r = 0.9f * v + 0.1f, g = 0.25f + 0.3f * v, b = 0.15f, z = 0.8f;
      } else if (dx * dx + dy * dy < discR * discR) {
        const float v = texture(dx / s + 900, dy / s + 900, 17);
        r = 0.15f + 0.3f * v, g = 0.35f + 0.6f * v, b = 0.95f * v + 0.05f, z = 0.6f;
      } else {
        z = 0.15f + 0.2f * (float)y / (float)h;
        const float u = (x + panX) / s, v2 = (y + panY) / s;
        const float v = texture(u, v2, 3);
        const bool tile = (((int)std::floor(u / 96) + (int)std::floor(v2 / 96)) & 1) != 0;
        r = v * (tile ? 0.95f : 0.6f), g = v * 0.8f, b = 0.25f + 0.5f * (1 - v);
      }
      uint8_t *p = &f[((size_t)y * w + x) * 4];
      p[0] = (uint8_t)std::lround(std::min(1.0f, r) * 255), p[1] = (uint8_t)std::lround(std::min(1.0f, g) * 255);
      p[2] = (uint8_t)std::lround(std::min(1.0f, b) * 255), p[3] = 255;
      if (depth) {
        uint8_t *d = &(*depth)[((size_t)y * w + x) * 4];
        d[0] = d[1] = d[2] = (uint8_t)std::lround(z * 255);
      }
    }
  return f;
}

/* ---- Vulkan, with no window ---- */
struct Gpu {
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice phys = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  uint32_t family = 0;
  VkQueue queue = VK_NULL_HANDLE;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer cb = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
};
uint32_t memoryType(Gpu &g, uint32_t bits, VkMemoryPropertyFlags wanted) {
  VkPhysicalDeviceMemoryProperties mp;
  vkGetPhysicalDeviceMemoryProperties(g.phys, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
    if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
  die("no memory type");
}
void open(Gpu &g) {
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_2;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  VK(vkCreateInstance(&ici, nullptr, &g.instance));
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(g.instance, &n, nullptr);
  std::vector<VkPhysicalDevice> all(n);
  vkEnumeratePhysicalDevices(g.instance, &n, all.data());
  const char *wanted = std::getenv("CARD");
  for (VkPhysicalDevice p : all) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(p, &props);
    const bool match = wanted ? std::strstr(props.deviceName, wanted) != nullptr : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    if (match && !g.phys) {
      g.phys = p;
      std::printf("card: %s\n", props.deviceName);
    }
  }
  if (!g.phys) die("the card is not there");
  uint32_t nq = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(g.phys, &nq, nullptr);
  std::vector<VkQueueFamilyProperties> qs(nq);
  vkGetPhysicalDeviceQueueFamilyProperties(g.phys, &nq, qs.data());
  for (uint32_t i = 0; i < nq; i++)
    if (qs[i].queueFlags & VK_QUEUE_COMPUTE_BIT) {
      g.family = i;
      break;
    }
  const float priority = 1.0f;
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = g.family, qci.queueCount = 1, qci.pQueuePriorities = &priority;
  VkPhysicalDeviceFeatures has{}, features{};
  vkGetPhysicalDeviceFeatures(g.phys, &has);
  features.shaderStorageImageExtendedFormats = has.shaderStorageImageExtendedFormats;
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1, dci.pQueueCreateInfos = &qci, dci.pEnabledFeatures = &features;
  VK(vkCreateDevice(g.phys, &dci, nullptr, &g.device));
  vkGetDeviceQueue(g.device, g.family, 0, &g.queue);
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = g.family;
  VK(vkCreateCommandPool(g.device, &pci, nullptr, &g.pool));
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = g.pool, cai.commandBufferCount = 1;
  VK(vkAllocateCommandBuffers(g.device, &cai, &g.cb));
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VK(vkCreateFence(g.device, &fci, nullptr, &g.fence));
}
void begin(Gpu &g) {
  VK(vkResetCommandBuffer(g.cb, 0));
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  VK(vkBeginCommandBuffer(g.cb, &bi));
}
/* submits and waits; the seconds it took */
double finish(Gpu &g) {
  VK(vkEndCommandBuffer(g.cb));
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1, si.pCommandBuffers = &g.cb;
  const double t0 = now();
  VK(vkQueueSubmit(g.queue, 1, &si, g.fence));
  VK(vkWaitForFences(g.device, 1, &g.fence, VK_TRUE, 10000000000ull));
  const double t1 = now();
  VK(vkResetFences(g.device, 1, &g.fence));
  return t1 - t0;
}
struct Image {
  VkImage image;
  VkDeviceMemory memory;
  VkImageView view;
};
Image frameImage(Gpu &g, int w, int h) {
  Image r{};
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D, ci.format = VK_FORMAT_R8G8B8A8_UNORM, ci.extent = {(uint32_t)w, (uint32_t)h, 1};
  ci.mipLevels = 1, ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  VK(vkCreateImage(g.device, &ci, nullptr, &r.image));
  VkMemoryRequirements mr;
  vkGetImageMemoryRequirements(g.device, r.image, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size, ai.memoryTypeIndex = memoryType(g, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  VK(vkAllocateMemory(g.device, &ai, nullptr, &r.memory));
  VK(vkBindImageMemory(g.device, r.image, r.memory, 0));
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = r.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = ci.format, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VK(vkCreateImageView(g.device, &vi, nullptr, &r.view));
  return r;
}
struct Staging {
  VkBuffer buffer;
  VkDeviceMemory memory;
  void *bytes;
};
Staging staging(Gpu &g, VkDeviceSize size) {
  Staging r{};
  VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  ci.size = size, ci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VK(vkCreateBuffer(g.device, &ci, nullptr, &r.buffer));
  VkMemoryRequirements mr;
  vkGetBufferMemoryRequirements(g.device, r.buffer, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size;
  ai.memoryTypeIndex = memoryType(g, mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  VK(vkAllocateMemory(g.device, &ai, nullptr, &r.memory));
  VK(vkBindBufferMemory(g.device, r.buffer, r.memory, 0));
  VK(vkMapMemory(g.device, r.memory, 0, size, 0, &r.bytes));
  return r;
}
VkImageMemoryBarrier barrier(VkImage image, VkImageLayout from, VkAccessFlags src, VkAccessFlags dst) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = src, b.dstAccessMask = dst, b.oldLayout = from, b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  return b;
}

struct Bench {
  Gpu g;
  int w = 0, h = 0;
  Image in[2], depthIn[2];
  Staging stage;
  Weft fg;
  bool first = true, guided = false;
  std::vector<double> analysis, generate;

  void start(int width, int height, bool withDepth = false, uint32_t outputs = 1) {
    w = width, h = height, guided = withDepth;
    open(g);
    for (Image &i : in) i = frameImage(g, w, h);
    if (guided)
      for (Image &i : depthIn) i = frameImage(g, w, h);
    stage = staging(g, (VkDeviceSize)w * h * 8);   /* a frame, or the flow in halves (carry) */
    Weft::Options o;
    if (const char *e = std::getenv("WEFT_ROWS")) o.analysisRows = std::atoi(e);
    if (const char *e = std::getenv("WEFT_LEVEL")) o.flowLevel = std::atoi(e);
    if (const char *e = std::getenv("WEFT_POLISH")) o.polish = std::atoi(e);
    if (const char *e = std::getenv("WEFT_SEEDS")) o.wideSeeds = std::atoi(e) != 0;
    if (const char *e = std::getenv("WEFT_FILL")) o.fill = std::atoi(e) != 0;
    const VkImageView views[2] = {in[0].view, in[1].view};
    Weft::Depth depth;
    depth.views[0] = depthIn[0].view, depth.views[1] = depthIn[1].view, depth.w = w, depth.h = h;
    std::string err;
    if (!fg.init(g.phys, g.device, w, h, views, outputs, o, &err, guided ? &depth : nullptr)) die(err);
    std::printf("frame %dx%d · flow %dx%d · %d pyramid levels · %d polish round(s) · %s seeds · %s\n", w, h, fg.flowWidth(), fg.flowHeight(),
                fg.levels(), o.polish, o.wideSeeds ? "3x3" : "2x2", !o.fill ? "no filling" : guided ? "filling guided by depth" : "filling guided by luminance");
  }
  void upload(const Frame &f, int which, bool depth = false) {
    const Image &to = depth ? depthIn[which] : in[which];
    std::memcpy(stage.bytes, f.data(), f.size());
    begin(g);
    VkImageMemoryBarrier pre = barrier(to.image, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(g.cb, stage.buffer, to.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    VkImageMemoryBarrier post = barrier(to.image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
  }
  Frame download(VkImage image, int width, int height) {
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)width, (uint32_t)height, 1};
    vkCmdCopyImageToBuffer(g.cb, image, VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    Frame out((size_t)width * height * 4);
    std::memcpy(out.data(), stage.bytes, out.size());
    return out;
  }
  /* the flow of the last analysis as a picture: the colour is the direction, its strength the speed (full at 4 % of the width) */
  void saveFlow(const std::string &path) {
    const int fw = fg.flowWidth(), fh = fg.flowHeight();
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)fw, (uint32_t)fh, 1};
    vkCmdCopyImageToBuffer(g.cb, fg.flowImage(), VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    const uint16_t *half = (const uint16_t *)stage.bytes;
    Frame picture((size_t)fw * fh * 4, 255);
    for (int i = 0; i < fw * fh; i++) {
      const float x = halfToFloat(half[i * 4]), y = halfToFloat(half[i * 4 + 1]);
      const float speed = std::min(1.0f, std::sqrt(x * x + y * y) / (0.04f * (float)fw)), angle = std::atan2(y, x);
      for (int k = 0; k < 3; k++)
        picture[(size_t)i * 4 + k] = (uint8_t)std::lround(255.0f * (1.0f - speed + speed * (0.5f + 0.5f * std::cos(angle - 2.0944f * (float)k))));
    }
    savePng(path, picture.data(), fw, fh);
  }
  /* the frame halfway between a and b; `repeat` runs measure the time. With depth maps, the halfway one comes out in `depthOut` */
  Frame middle(const Frame &a, const Frame &b, int repeat, const Frame *depthA = nullptr, const Frame *depthB = nullptr, Frame *depthOut = nullptr) {
    upload(a, 0);
    if (guided && depthA) upload(*depthA, 0, true);
    if (first) {
      upload(b, 1);
      if (guided && depthB) upload(*depthB, 1, true);
    }
    first = false;
    begin(g);
    fg.recordAnalysis(g.cb, 0);   /* a's pyramid, as when it arrived */
    finish(g);
    upload(b, 1);
    if (guided && depthB) upload(*depthB, 1, true);
    for (int i = 0; i < repeat; i++) {
      begin(g);
      fg.recordAnalysis(g.cb, 1);
      const double ta = finish(g);
      begin(g);
      fg.recordGenerate(g.cb, 1, 0.5f, 0);
      const double tg = finish(g);
      if (i > 0 || repeat == 1) analysis.push_back(ta * 1000), generate.push_back(tg * 1000);
    }
    if (depthOut && fg.hasDepth()) *depthOut = download(fg.depthOutput(0), w, h);
    return download(fg.output(0), w, h);
  }
  /* (2.7.5) the frames of a multiplier between a and b: generated `mult - 1`, at 1/mult, 2/mult... as FgVideo's batch does,
     all in one command buffer like the viewer's. `repeat` runs measure the time of the analysis and of the whole batch */
  std::vector<Frame> batch(const Frame &a, const Frame &b, int mult, int repeat, double *batchMs) {
    upload(a, 0);
    if (first) upload(b, 1);
    first = false;
    begin(g);
    fg.recordAnalysis(g.cb, 0);
    finish(g);
    upload(b, 1);
    std::vector<double> took;
    for (int i = 0; i < repeat; i++) {
      begin(g);
      fg.recordAnalysis(g.cb, 1);
      const double ta = finish(g);
      begin(g);
      for (int k = 1; k < mult; k++) fg.recordGenerate(g.cb, 1, (float)k / (float)mult, (uint32_t)(k - 1));
      const double tg = finish(g);
      if (i > 0 || repeat == 1) analysis.push_back(ta * 1000), took.push_back(tg * 1000);
    }
    std::sort(took.begin(), took.end());
    if (batchMs) *batchMs = took.empty() ? 0.0 : took[took.size() / 2];
    std::vector<Frame> out;
    for (int k = 1; k < mult; k++) out.push_back(download(fg.output((uint32_t)(k - 1)), w, h));
    return out;
  }
  /* (2.7.5) the flow from `a` to `b` as Weft leaves it (RGBA16F, flowWidth x flowHeight): b's analysis against a */
  std::vector<float> flowBetween(const Frame &a, const Frame &b) {
    upload(a, 0);
    if (first) upload(b, 1);
    first = false;
    begin(g);
    fg.recordAnalysis(g.cb, 0);
    finish(g);
    upload(b, 1);
    begin(g);
    fg.recordAnalysis(g.cb, 1);
    analysis.push_back(finish(g) * 1000);
    const int fw = fg.flowWidth(), fh = fg.flowHeight();
    begin(g);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)fw, (uint32_t)fh, 1};
    vkCmdCopyImageToBuffer(g.cb, fg.flowImage(), VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    finish(g);
    const uint16_t *half = (const uint16_t *)stage.bytes;
    std::vector<float> flow((size_t)fw * fh * 4);
    for (size_t i = 0; i < flow.size(); i++) flow[i] = halfToFloat(half[i]);
    return flow;
  }
  void times() {
    auto median = [](std::vector<double> v) {
      std::sort(v.begin(), v.end());
      return v.empty() ? 0.0 : v[v.size() / 2];
    };
    auto worst = [](std::vector<double> v) {
      std::sort(v.begin(), v.end());
      return v.empty() ? 0.0 : v[v.size() * 95 / 100];
    };
    std::printf("time per real frame (analysis): median %.2f ms, p95 %.2f · per generated frame: median %.2f ms, p95 %.2f · x2 total %.2f ms\n",
                median(analysis), worst(analysis), median(generate), worst(generate), median(analysis) + median(generate));
  }
};

/* ---- the pace, with no card: what the viewer's loop does with FgVideo's plan, against a screen ----
   A source of `fps` frames, generated up to x`mult`, on a screen of `hz`. The loop turns as the way of presenting lets it:
   in FIFO once per refresh (the present call waits), in Mailbox whenever it is done (a turn costs `cost`) but drawing at
   most once per refresh (fgpacing::nextTurn), and the screen shows at each refresh the last picture drawn before it.
   Each picture is known by its moment in the source (the real frame j is j / fps; the generated one i of its batch, the
   fraction of the way from j - 1). Checked: that moment never goes back, it never falls more than the batch's delay plus
   two refreshes behind, and with a screen fast enough every frame of every batch gets a refresh. */
struct Paced {
  long refreshes = 0, shown = 0, missed = 0, backwards = 0;
  double worstLag = 0.0;
  /* (2.7.5) how unevenly the picture moves: at each refresh it should advance by one refresh of the source's time. The root
     mean square of what it advances by less that, over the refresh (0 = as even as the screen allows; a picture held for
     two refreshes is 1 there and 1 at the next one) */
  double judder = 0.0;
  double meanLag = 0.0;   /* (2.7.5) how far behind the source the picture on screen is, on average (its moment against the refresh) */
};
/* `byPlace`: ShaderBeam by itself, where the screen's refreshes come in groups of `mult` per real frame and each one
   takes the slot of its place in the group (fgpacing::slotOfPlace), with no clock */
Paced pace(fgpacing::Present present, double fps, int mult, double hz, double cost, double seconds, bool byPlace = false) {
  Paced r;
  const double interval = 1.0 / fps, refresh = 1.0 / hz;
  std::vector<fgpacing::Slot> plan;
  long batch = 0, taken = 0;   /* the real frame the plan belongs to, and how many arrived */
  double drawn = -1.0, before = -1.0, turn = 0.0, lastDraw = -1.0;
  std::vector<char> seen;
  long seenBatch = -1;
  size_t place = 0;
  long steps = 0, lags = 0;
  uint32_t noise = 12345;
  /* the screen has a refresh for every frame, with room to spare, and the way of presenting drops none: then none may be lost.
     Mailbox is «the newest wins»: a frame may go without its refresh there, and it is only counted */
  const bool enough = (hz >= fps * (double)mult * 1.05 && present == fgpacing::Present::Fifo) || byPlace;
  for (long tick = 1; (double)tick * refresh < seconds; tick++) {
    const double vblank = (double)tick * refresh;
    /* the loop's turns up to this refresh */
    while (turn < vblank) {
      const double now = turn;
      /* a real frame arrived (with a little jitter in its arrival, as a capture has; by place, the source keeps the screen's beat) */
      noise = noise * 1664525u + 1013904223u;
      const double jitter = byPlace ? 0.0 : 0.0015 * (double)(noise >> 16) / 65535.0;
      bool fresh = false;
      while ((double)(taken + 1) * interval + jitter <= now + 1e-7) {
        taken++, fresh = true;
        if (taken > 1) plan = fgpacing::plan(now, interval, mult - 1), batch = taken;
      }
      place = fresh ? 0 : place + 1;
      const bool may = present == fgpacing::Present::Fifo || lastDraw < 0.0 || now >= fgpacing::nextTurn(lastDraw, hz) - 1e-9;
      if (!plan.empty() && may) {
        const fgpacing::Slot &slot = plan[byPlace ? fgpacing::slotOfPlace(plan, place) : fgpacing::slotAt(plan, fgpacing::lookAt(present, now, hz, true))];
        drawn = slot.frame < 0 ? (double)batch * interval : ((double)(batch - 1) + (double)(slot.frame + 1) / (double)mult) * interval;
        lastDraw = now;
        if (batch != seenBatch) {
          if (seenBatch >= 0)
            for (char c : seen) r.missed += c ? 0 : 1;
          seen.assign((size_t)mult, 0), seenBatch = batch;
        }
        seen[(size_t)(slot.frame < 0 ? mult - 1 : slot.frame)] = 1;
      }
      /* FIFO: the present call returns at the next refresh. Mailbox: the turn's own cost, or a short nap when held back */
      turn = present == fgpacing::Present::Fifo ? vblank + 1e-6 : now + (may ? cost : 0.0004);
    }
    if (drawn < 0.0) continue;
    r.refreshes++;
    if (drawn != before) r.shown++;
    if (drawn < before - 1e-9) r.backwards++;
    if (vblank > 1.0 && before >= 0.0) {
      const double off = (drawn - before - refresh) / refresh;
      r.judder += off * off, steps++;
    }
    before = drawn;
    if (vblank > 1.0) r.worstLag = std::max(r.worstLag, vblank - drawn), r.meanLag += vblank - drawn, lags++;
  }
  if (!enough) r.missed = -r.missed;   /* some may go, and it is no failure */
  r.judder = steps ? std::sqrt(r.judder / (double)steps) : 0.0;
  r.meanLag = lags ? r.meanLag / (double)lags : 0.0;
  return r;
}
int repeats();

int pacing() {
  /* Rodolfo's two screens: the Odyssey at 165 Hz and the 4:3 CRT at 75 Hz (FIFO, and ShaderBeam by its refreshes); and the usual 60 and 120 */
  const struct {
    double fps;
    int mult;
    double hz;
    bool byPlace;
  } cases[] = {{37.5, 2, 75, false}, {37.5, 2, 75, true}, {25, 3, 75, false}, {25, 3, 75, true}, {30, 2, 75, false}, {24, 3, 75, false},
               {45, 2, 75, false},   {60, 2, 75, false},  {82.5, 2, 165, false}, {82.5, 2, 165, true}, {60, 2, 165, false}, {55, 3, 165, true},
               {48, 3, 165, false},  {30, 4, 165, false}, {24, 4, 165, false},  {60, 3, 165, false},  {24, 2, 60, false},  {30, 2, 60, false},
               {48, 2, 120, false},  {60, 2, 120, false},
               /* (2.7.5) x5 and x6: a low source on the Odyssey's 165 Hz, and a fast one the screen caps */
               {27.5, 6, 165, false}, {25, 6, 165, false}, {30, 6, 165, false}, {33, 5, 165, false}, {30, 5, 165, false}, {72, 6, 165, false}, {22, 6, 165, false}};
  bool bad = false;
  std::printf("source x mult on screen  | way              | pictures/s | frames with no refresh | went back | judder | mean delay | worst delay (limit)\n");
  for (const auto &c : cases)
    for (int way = 0; way < (c.byPlace ? 1 : 2); way++) {
      const fgpacing::Present present = way ? fgpacing::Present::Mailbox : fgpacing::Present::Fifo;
      const double seconds = 20.0;
      const Paced r = pace(present, c.fps, c.mult, c.hz, 0.0021, seconds, c.byPlace);
      /* the batch runs (mult - 1) / mult of an interval behind, a frame may wait a whole interval for the next one to be
         generated against, and a picture drawn is seen up to two refreshes later */
      const double limit = (1.0 + (double)(c.mult - 1) / (double)c.mult) / c.fps + 2.0 / c.hz + 0.002;
      const bool failed = r.backwards > 0 || r.worstLag > limit || r.missed > 0;
      bad = bad || failed;
      char missed[48];
      if (r.missed < 0) std::snprintf(missed, sizeof missed, "%ld (allowed)", -r.missed);
      else std::snprintf(missed, sizeof missed, "%ld", r.missed);
      std::printf("%5.1f x%d on %5.1f Hz    | %-16s | %10.1f | %22s | %9ld | %6.2f | %7.1f ms | %.1f ms (%.1f)%s\n", c.fps, c.mult, c.hz,
                  c.byPlace ? "FIFO, by place" : way ? "Mailbox" : "FIFO", (double)r.shown / seconds, missed, r.backwards, r.judder, r.meanLag * 1000.0, r.worstLag * 1000.0,
                  limit * 1000.0, failed ? "  FAILED" : "");
    }
  /* filling to the refresh, what a CRT gets: fgpacing::Filler as FgVideo drives it, against a FIFO screen. The loop turns once
     per refresh (the turn starts a little after it, never at the same moment twice), takes the real frames that came, and asks
     for the frame of its refresh. Checked after the first two seconds: every refresh got a frame of its own, no frame was
     shown twice and none went back, and the picture advanced by the same step at every refresh */
  const struct {
    double fps, hz;
    int every;   /* a frame for each refresh, or for one in so many (a target of half the screen's rate) */
  } fills[] = {{30, 75, 1}, {37.5, 75, 1}, {45, 75, 1}, {60, 75, 1}, {24, 75, 1}, {50, 75, 1}, {37.4, 75, 1},
               {30, 60, 1}, {48, 85, 1}, {60, 165, 1}, {90, 165, 1}, {48, 165, 2}, {60, 165, 2},
               /* (2.7.5) where x5 and x6 are capped at the refresh (fgpacing::capped): what replaces their batches above */
               {30, 165, 1}, {33, 165, 1}, {27.5, 165, 1}, {72, 165, 1}};
  std::printf("\nfilling to the refresh (FIFO) | real + generated per s | refreshes without a new frame | went back | uneven steps (worst) | judder | mean delay | delay\n");
  for (const auto &c : fills) {
    fgpacing::Filler filler;
    const double interval = 1.0 / c.fps, refresh = 1.0 / c.hz, step = (double)c.every * refresh / interval, seconds = 20.0;
    long taken = 0, stale = 0, backwards = 0, uneven = 0, reals = 0, made = 0, counted = 0, between = 0;
    double before = -1e9, worstStep = 0.0, worstLag = 0.0, judder = 0.0, lagSum = 0.0, shownPlace = -1.0;
    long judged = 0;
    uint32_t noise = 777;
    for (long tick = 1; (double)tick * refresh < seconds; tick++) {
      noise = noise * 1664525u + 1013904223u;
      const double now = (double)tick * refresh + 0.0002 + 0.0006 * (double)(noise >> 16) / 65535.0;
      noise = noise * 1664525u + 1013904223u;
      const double jitter = 0.0015 * (double)(noise >> 16) / 65535.0;
      while ((double)(taken + 1) * interval + jitter <= now) taken++, filler.arrived(now);
      if (!filler.fills(c.hz / (double)c.every)) continue;
      const fgpacing::Filler::Turn t = filler.turn(now, c.hz, c.every);
      if (now < 2.0) {
        before = t.fresh ? t.place : before;
        continue;
      }
      counted++;
      /* with a frame for one refresh in `every`, the others keep it: only its own refreshes are looked at */
      if (c.every > 1 && !t.fresh) {
        between++;
        continue;
      }
      if (!t.fresh || t.place <= before + 1e-6) stale++;
      {   /* (2.7.5) the same judder and delay as the batches above: the picture is on screen at the next refresh */
        const double place = t.fresh ? t.place : shownPlace;
        if (shownPlace >= 0.0) {
          const double off = ((place - shownPlace) * interval - refresh) / refresh;
          judder += off * off, lagSum += std::ceil(now / refresh) * refresh - (place + 1.0) * interval, judged++;
        }
        shownPlace = place;
      }
      if (t.fresh && t.place < before - 1e-6) backwards++;
      if (t.fresh) {
        const double off = std::fabs(t.place - before - step) / step;
        worstStep = std::max(worstStep, off);
        if (off > 0.12) uneven++;
        (t.kind == fgpacing::Filler::Between ? made : reals)++;
        /* frame n of the source is the one that arrived at (n + 1) * interval */
        worstLag = std::max(worstLag, now - (t.place + 1.0) * interval);
        before = t.place;
      }
    }
    const bool failed = stale > 0 || backwards > 0 || uneven > 0 || counted < (long)((seconds - 2.1) * c.hz) || worstLag > 2.2 * interval + 2.0 * refresh ||
                        (c.every > 1 && std::labs(between * (long)c.every - counted * (long)(c.every - 1)) > 2 * (long)c.every);
    bad = bad || failed;
    std::printf("%5.1f on %5.1f Hz %-4s        | %8.1f + %-11.1f | %29ld | %9ld | %7ld (%4.1f %%)    | %6.2f | %7.1f ms | %.1f ms%s\n", c.fps, c.hz, c.every > 1 ? "(/2)" : "",
                (double)reals / (seconds - 2.0), (double)made / (seconds - 2.0), stale, backwards, uneven, worstStep * 100.0,
                judged ? std::sqrt(judder / (double)judged) : 0.0, judged ? lagSum / (double)judged * 1000.0 : 0.0, worstLag * 1000.0,
                failed ? "  FAILED" : "");
  }
  /* just in time over FIFO (fgpacing::JustInTime), against a simulated screen: refreshes at whole periods, and a desktop that
     takes what it will show `latch` before each one. A turn waits for its last picture's refresh, sleeps what JustInTime says,
     works for a while that trembles (and, once, for far too long) and presents; its picture is on screen at the first refresh
     whose latch comes after the work ended. Measured: how old the turn's inputs are when they reach the screen, against plain
     FIFO (a turn that starts as soon as the refresh before has passed). Checked: the long turn is seen as a miss and the margin
     grows with it, misses stay rare afterwards, the margin comes down again, and the inputs are fresher than in plain FIFO.
     (2.6.31) And what Rodolfo's log of 6 Dec 2026 showed it did not do: after the one long turn the screen keeps getting a
     picture for each refresh (before, a margin that had grown sent every turn two refreshes ahead); and through six seconds
     in which one turn in five takes 1.45 refreshes (a real frame that waits for its flow: 8.6 ms on 6.06) it stands down,
     once, the turns go as fast as plain FIFO would take them (before: one picture every three refreshes), and it comes back
     by itself when the turns are short again */
  std::printf("\njust in time over FIFO      | age of the inputs on screen (plain FIFO) | misses | margin: start, after the late turn, end | budget  | pictures after the late turn | with long turns (plain FIFO) | stood down, back\n");
  /* (2.7.x) and under a compositor: each picture is said to be on screen `reportLag` refreshes after the one it was latched for
     (KWin, measured in Raji on 6 Dec 2026). Before, every picture was taken as late and it stood down within a second */
  const struct {
    double hz;
    double reportLag;   /* in refreshes */
  } jitCases[] = {{165.0, 0.0}, {75.0, 0.0}, {165.0, 1.0}, {75.0, 1.0}, {165.0, 2.0}};
  for (const auto &jc : jitCases) {
    const double hz = jc.hz;
    fgpacing::JustInTime jit;
    std::vector<double> reportedAt(1, 0.0);   /* by present number, from 1 */
    const double period = 1.0 / hz, latch = 0.0012, work = 0.0022;
    const double heavyFrom = 20.0, heavyTo = 26.0, longTurn = 1.45 * period, share = 0.21;
    uint32_t noise = 4242;
    auto roll = [&]() {
      noise = noise * 1664525u + 1013904223u;
      return (double)(noise >> 16) / 65535.0;
    };
    double now = 0.0, shownAt = -1.0, age = 0.0, plainAge = 0.0, marginStart = 0.0, marginAfter = 0.0, spikeAt = -1.0, downAt = -1.0, backAt = -1.0;
    long turns = 0, missesBefore = 0, missesAtSpike = 0, lateMisses = 0, afterSpike = 0, heavyTurns = 0, heldWhileDown = 0, downs = 0, backs = 0;
    const long spike = (long)(10.0 * hz);
    for (long i = 0; now < 40.0; i++) {
      if (shownAt >= 0.0 && jit.standingDown()) {
        /* stood down, the viewer is in plain FIFO: the present call waits for room in the swapchain (a picture ahead), not
           for the picture to be seen */
        now = std::max(now, shownAt - period);
      } else if (shownAt >= 0.0 && (long)reportedAt.size() - 1 > jit.behind()) {   /* the wait for the picture `behind` presents back */
        const uint64_t id = (uint64_t)(reportedAt.size() - 1 - (size_t)jit.behind());
        now = std::max(now, reportedAt[id] + 0.0001 + 0.0003 * roll());
        const bool missed = jit.shown(now, period, id);
        /* late ones are counted where the turns are short: after the one long turn, and before and well after the six seconds */
        if (missed && i > spike + 2 && now > 12.0 && (now < heavyFrom || now > heavyTo + 6.0)) lateMisses++;
      }
      if (i == spike) missesBefore = jit.misses, marginStart = jit.marginNow(), spikeAt = now;
      if (i == spike + 3) missesAtSpike = jit.misses - missesBefore, marginAfter = jit.marginNow();
      const double slept = jit.wait(now, period);
      if (const int change = jit.changed(); change > 0) downs++, downAt = now;
      else if (change < 0) backs++, backAt = now;
      if (jit.standingDown() && slept > 0.0) heldWhileDown++;
      now += slept;
      const double started = now;
      const bool longOnes = started >= heavyFrom && started < heavyTo;
      jit.begin(now);
      now += work * (0.85 + 0.3 * roll()) + (roll() > 0.97 ? 0.0006 : 0.0) + (i == spike ? 1.4 * period : 0.0);
      if (longOnes && roll() < share) now = started + longTurn * (0.95 + 0.1 * roll());
      /* on screen at the first refresh whose latch is after the present, and never before the picture before it */
      const double first = std::ceil((now + latch) / period) * period;
      shownAt = std::max(first, shownAt + period);
      reportedAt.push_back(shownAt + jc.reportLag * period);
      jit.end(now, (uint64_t)(reportedAt.size() - 1));
      if (i > spike && started < spikeAt + 2.0) afterSpike++;
      if (longOnes) heavyTurns++;
      if (started > 32.0) {
        turns++, age += shownAt - started;
        /* plain FIFO: the turn starts when the refresh before has passed and its picture waits for the next one */
        plainAge += period - 0.0003;
      }
    }
    /* plain FIFO through those six seconds: a short turn is a refresh, a long one two */
    const double plainHeavy = (heavyTo - heavyFrom) * hz / (1.0 + share);
    const double meanAge = age / (double)std::max(1L, turns), meanPlain = plainAge / (double)std::max(1L, turns);
    const bool failed = missesAtSpike < 1 || marginAfter <= marginStart || lateMisses > turns / 200 || jit.marginNow() >= marginAfter || meanAge >= meanPlain ||
                        (double)afterSpike < 0.97 * 2.0 * hz || (double)heavyTurns < 0.97 * plainHeavy || downs != 1 || backs != 1 || heldWhileDown > 0 ||
                        downAt < heavyFrom || downAt > heavyFrom + 1.0 || backAt < heavyTo || backAt > heavyTo + fgpacing::JustInTime::kHold + 1.5;
    bad = bad || failed;
    std::printf("%5.1f Hz%s, turns of %.1f ms   | %.2f ms (%.2f ms)                       | %6ld | %.2f, %.2f, %.2f ms                     | %.2f ms | %ld in 2 s (%.0f refreshes)   | %ld (%.0f)                 | %ld at %.2f s, %ld at %.2f s%s\n",
                hz, jc.reportLag == 0.0 ? "     " : jc.reportLag == 1.0 ? " +1  " : " +2  ", work * 1000.0, meanAge * 1000.0, meanPlain * 1000.0, jit.misses, marginStart * 1000.0, marginAfter * 1000.0, jit.marginNow() * 1000.0,
                jit.budget() * 1000.0, afterSpike, 2.0 * hz, heavyTurns, plainHeavy, downs, downAt, backs, backAt, failed ? "  FAILED" : "");
  }
  /* (2.6.31) «En pantalla» in the FPS box (fgpacing::ShownCount): what the viewer is given to draw, turn by turn, for 32 real
     frames a second on a 165 Hz screen, x2 and x3, with and without the frame held while a flow comes from the other card.
     Rodolfo: «32+32 no suman 96 fps, está mal el counter»: the held frame was counted as a third picture */
  std::printf("\npictures counted as shown   | x2: real + generated | counted, no hold | counted, with the held frame | x3, with the held frame\n");
  {
    const int reals = 32;
    const auto count = [&](int multiplier, bool hold) {
      fgpacing::ShownCount pictures;
      int views[4] = {0, 0, 0, 0};   /* stand-ins for the views: [0] the held frame, the others each generated one */
      for (int frame = 0; frame < reals; frame++) {
        /* the turn that takes the real frame: with the other card measuring, the held frame; otherwise the first generated one */
        if (hold) {
          pictures.turn(&views[0], true, true);
          for (int idle = 0; idle < 2; idle++) pictures.turn(&views[0], false, true);   /* turns that go on while the flow comes */
          pictures.turn(&views[1], false, false);
        } else {
          pictures.turn(&views[1], true, false);
        }
        pictures.turn(&views[1], false, false);                                         /* the same picture, a refresh later: not another */
        for (int k = 2; k < multiplier; k++) pictures.turn(&views[k], false, false);    /* the other generated ones */
        pictures.turn(nullptr, false, false);                                           /* and the real frame that closes the batch */
        pictures.turn(nullptr, false, false);
      }
      return pictures.generated == pictures.shown - reals ? pictures.shown : -1;   /* (2.7.x) and of them, the generated ones */
    };
    fgpacing::ShownCount plain;   /* nothing generated: each real frame is a picture */
    for (int frame = 0; frame < reals; frame++) plain.turn(nullptr, true, false), plain.turn(nullptr, false, false);
    const long x2 = count(2, false), x2held = count(2, true), x3held = count(3, true);
    /* (2.7.x) the next real frame comes before a batch reaches its own real one (the flow took a third of the interval, Raji
       on 6 Dec 2026): the held frame is the only time each real frame is seen, and it counts */
    fgpacing::ShownCount cut;
    int stand[3] = {0, 0, 0};
    cut.turn(&stand[2], false, false);    /* a generated one of the batch before on screen */
    for (int frame = 0; frame < reals; frame++) {
      cut.turn(&stand[0], true, true);    /* the held frame: the real one before, never seen otherwise */
      cut.turn(&stand[1], false, false);  /* one generated one, and the next real frame comes */
    }
    const bool cutOk = cut.shown == 2 * reals + 1 && cut.generated == reals + 1;
    const bool failed = x2 != 2 * reals || x2held != 2 * reals || x3held != 3 * reals || plain.shown != reals || plain.generated != 0 || !cutOk;
    bad = bad || failed;
    std::printf("%d real frames a second     | %d + %d              | %ld               | %ld                           | %ld%s\n", reals, reals, reals, x2, x2held,
                x3held, failed ? "  FAILED" : "");
  }
  bad = repeats() != 0 || bad;
  std::printf(bad ? "pacing: FAILED\n" : "pacing: ok (no picture went back or stalled, no frame lost its refresh in FIFO where the screen has one for each, and filling gave every refresh its own frame)\n");
  return bad ? 1 : 0;
}

/* (2.7.5) A VIDEO WHOSE CAPTURE BRINGS REPEATS. Rodolfo: «just in time frames sometimes have slight cuts; it's also being
   miscalculated». A video of 24 frames in the browser, on the 165 Hz screen, Weft x4 just in time: the compositor brings a
   buffer whenever something drew, and in his log of 6 Dec 2026 that was 24 to 131 a second. Here: the video's own 24, and
   for stretches (4-8 s and 20-24 s at 60 a second, 12-14 s at every refresh, with the cursor moving over the picture)
   buffers of the same picture between them. Every other frame of the video changes only a mouth's worth of it (75 pixels
   wide on three of the 48 rows read back, at 1920 wide), the hardest change to tell from a repeat.
   Two ways, against the same buffers: as before (every buffer a real frame, taken in its turn) and as now (FgVideo: each one
   compared with the one before by its rows, fgpacing::samePicture, and taken the turn after or let go). Checked as now: 24
   real frames a second counted, the multiplier never capped at the refresh nor back (fgpacing::route every 2 s, as the
   viewer looks), and in batches and filling to the refresh no picture goes back and the steps are as even as 24 x4 on 165
   Hz allows (the batches' 0.85 of pacing above; filling, 0.01) */
static int repeatsOn(double hz, int mult) {
  const double refresh = 1.0 / hz, fps = 24.0, seconds = 30.0;
  const int w = 1920, rows = 48;
  struct Buffer {
    double at;
    long content;
    int cursor;   /* where the cursor crosses row 10; -1 = not there */
  };
  /* the compositor's buffers, on its refreshes: the video's frames, and with `busy` the ones of the same picture between them */
  const auto make = [&](bool busy) {
    std::vector<Buffer> buffers;
    const auto extra = [&](double t) { return !busy ? 0.0 : t >= 4.0 && t < 8.0 ? 60.0 : t >= 12.0 && t < 14.0 ? hz : t >= 20.0 && t < 24.0 ? 60.0 : 0.0; };
    long last = -1;
    double nextExtra = 0.0;
    for (long k = 1; (double)k * refresh < seconds; k++) {
      const double t = (double)k * refresh;
      const long c = (long)std::floor(t * fps);
      bool comes = c != last;
      if (const double rate = extra(t); rate > 0.0 && t >= nextExtra - 1e-9) comes = true, nextExtra = t + 1.0 / rate;
      if (!comes) continue;
      buffers.push_back({t + 0.0005, c, busy && t >= 12.0 && t < 14.0 ? (int)((k * 37) % (w - 16)) : -1});
      last = c;
    }
    return buffers;
  };
  const std::vector<Buffer> buffers = make(true), clean = make(false);
  /* the rows read back of a buffer: a picture that changes whole every other frame and only in a mouth (rows 20 to 22, x 900
     to 975) in between, and the cursor 16 pixels wide on row 10 */
  const auto rowsOf = [&](const Buffer &b) {
    std::vector<uint8_t> px((size_t)w * rows * 4);
    for (int y = 0; y < rows; y++)
      for (int x = 0; x < w; x++) {
        const bool mouth = y >= 20 && y <= 22 && x >= 900 && x < 975;
        const uint32_t v = (uint32_t)(hash(x, y, mouth ? (int)b.content * 2 + 1 : (int)(b.content / 2) * 2) * 255.0f);
        uint8_t *p = &px[((size_t)y * w + x) * 4];
        p[0] = (uint8_t)v, p[1] = (uint8_t)(v * 3), p[2] = (uint8_t)(v * 7), p[3] = 255;
        if (y == 10 && b.cursor >= 0 && x >= b.cursor && x < b.cursor + 16) p[0] = p[1] = p[2] = 255;
      }
    return px;
  };
  /* what FgVideo's comparison says of each buffer against the one before */
  std::vector<char> same(buffers.size(), 0);
  long wrong = 0;
  {
    std::vector<uint8_t> before;
    for (size_t i = 0; i < buffers.size(); i++) {
      std::vector<uint8_t> now = rowsOf(buffers[i]);
      same[i] = i > 0 && fgpacing::samePicture(now.data(), before.data(), (size_t)w * rows);
      /* a video frame that moved only its mouth is not a repeat; the cursor alone does not make one new */
      const bool truth = i > 0 && buffers[i].content == buffers[i - 1].content;
      if (i > 0 && (bool)same[i] != truth) wrong++;
      before.swap(now);
    }
  }
  bool bad = wrong > 0;
  std::printf("\na 24 fps video, x%d on %.0f Hz                 | buffers/s | real frames/s | capped and back | batches: judder, went back | filling: judder, went back\n", mult, hz);
  double cleanJudder = 0.0, cleanFill = 0.0;   /* the same video without repeats, as it always went: what «as now» is held to */
  for (int way : {2, 0, 1}) {
    const bool now = way == 1;
    const std::vector<Buffer> &source = way == 2 ? clean : buffers;
    size_t next = 0;
    long a = -1, b = -1, newest = -1, taken = 0, windowTaken = 0, flips = 0, backwards = 0, fillBack = 0, steps = 0, fillSteps = 0;
    std::vector<fgpacing::Slot> plan;
    double interval = 1.0 / 24.0, last = -1.0, before = -1.0, fillBefore = -1.0, judder = 0.0, fillJudder = 0.0, window = 0.0;
    fgpacing::Cadence cadence;
    fgpacing::Filler filler;
    std::vector<long> contents;   /* the Filler's frames by number */
    bool trial = false, capped = false;
    size_t trialAt = 0;
    int looks = 0;
    const auto take = [&](const Buffer &buf, double at) {
      taken++, windowTaken++;
      if (last > 0.0) {
        const double dt = at - last;
        if (now) cadence.add(dt), interval = cadence.interval(interval);
        else if (dt > 1.0 / 90.0 && dt < 0.2) interval = interval * 0.8 + dt * 0.2;
      }
      last = at;
      a = b, b = buf.content;
      if (a >= 0) plan = fgpacing::plan(at, interval, mult - 1);
      filler.arrived(at), contents.push_back(buf.content);
    };
    for (long tick = 1; (double)tick * refresh < seconds; tick++) {
      const double turn = (double)tick * refresh + 0.0003;
      if (trial) {   /* the turn after: taken, or let go */
        trial = false;
        if (!same[trialAt]) take(buffers[trialAt], turn);
      }
      while (next < source.size() && source[next].at <= turn) {
        newest = source[next].content;
        if (!now) take(source[next], turn);
        else {
          if (trial && !same[trialAt]) take(buffers[trialAt], turn);
          trial = true, trialAt = next;
        }
        next++;
      }
      /* every 2 s the viewer looks at the route, with the real frames of the last stretch */
      if (turn - window >= 2.0) {
        fgpacing::RouteInput in;
        in.notGame = true, in.video.on = true, in.video.weft = true, in.video.multiplier = mult, in.video.justInTime = true, in.hz = hz;
        in.realFps = (double)windowTaken / (turn - window), in.capped = capped;
        fgpacing::Route r = fgpacing::route(in);
        if (now && r.capped != capped && ++looks < 2) in.realFps = 0.0, r = fgpacing::route(in);   /* two looks in a row */
        else looks = 0;
        if (r.capped != capped && turn > 2.5) flips++;
        capped = r.capped, window = turn, windowTaken = 0;
      }
      /* batches: the source moment on screen at the next refresh */
      double moment = (double)std::max(0L, newest) / fps;
      if (!plan.empty()) {
        const fgpacing::Slot &slot = plan[fgpacing::slotAt(plan, fgpacing::lookAt(fgpacing::Present::Fifo, turn, hz, true))];
        moment = slot.frame < 0 ? (double)(now && trial ? b : newest) / fps : ((double)a + (double)(slot.frame + 1) / mult * (double)(b - a)) / fps;
      }
      if (turn > 1.0 && before >= 0.0) {
        const double off = (moment - before - refresh) / refresh;
        judder += off * off, steps++;
        if (moment < before - 1e-9) backwards++;
      }
      before = moment;
      /* filling to the refresh, from the same real frames */
      if (filler.fills(hz)) {
        const fgpacing::Filler::Turn t = filler.turn(turn, hz);
        if (t.fresh) {
          const long i0 = (long)std::floor(t.place);
          const double frac = t.place - (double)i0;
          const double m = i0 + 1 < (long)contents.size() ? ((double)contents[(size_t)i0] + frac * (double)(contents[(size_t)i0 + 1] - contents[(size_t)i0])) / fps
                                                         : (double)contents[(size_t)std::min<long>(i0, (long)contents.size() - 1)] / fps;
          if (turn > 2.0 && fillBefore >= 0.0) {
            const double off = (m - fillBefore - refresh) / refresh;
            fillJudder += off * off, fillSteps++;
            if (m < fillBefore - 1e-9) fillBack++;
          }
          fillBefore = m;
        }
      }
    }
    judder = steps ? std::sqrt(judder / (double)steps) : 0.0, fillJudder = fillSteps ? std::sqrt(fillJudder / (double)fillSteps) : 0.0;
    const double perSecond = (double)taken / seconds;
    if (way == 2) cleanJudder = judder, cleanFill = fillJudder;
    const bool failed = now && (perSecond < 23.5 || perSecond > 24.5 || flips > 0 || backwards > 0 || fillBack > 0 || judder > cleanJudder + 0.05 ||
                                fillJudder > cleanFill + 0.02);
    bad = bad || failed;
    std::printf("%-46s | %9.1f | %13.1f | %15ld | %6.2f, %ld %13s | %6.2f, %ld%s\n",
                way == 2 ? "without repeats (the reference)" : now ? "as now: repeats let go, a turn later" : "as before: every buffer a real frame",
                (double)source.size() / seconds, perSecond, flips, judder, backwards, "", fillJudder, fillBack, failed ? "  FAILED" : "");
  }
  if (wrong) std::printf("the comparison of rows was wrong for %ld buffers  FAILED\n", wrong);
  return bad ? 1 : 0;
}
/* the Odyssey's 165 Hz with x4 (batches), and the 75 Hz CRT, which always fills to its refresh */
int repeats() { return repeatsOn(165.0, 4) | repeatsOn(75.0, 2); }

/* ---- FgVideo with Weft, as the viewer drives it ---- */
/* (2.6.20) `share`: can two cards share memory without going through the processor's? What each pair of dedicated cards says,
   asked of the driver and not assumed: whether they are one device group (the only way Vulkan gives one image to two cards),
   whether a buffer of one, exported as a DMA-BUF, is taken by the other, and whether both can use the same ordinary memory
   (VK_EXT_external_memory_host: the crossing that is left when the first two fail, without the copy between two buffers) */
int share() {
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_2;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  VkInstance instance = VK_NULL_HANDLE;
  VK(vkCreateInstance(&ici, nullptr, &instance));
  uint32_t groups = 0;
  vkEnumeratePhysicalDeviceGroups(instance, &groups, nullptr);
  std::vector<VkPhysicalDeviceGroupProperties> group(groups, VkPhysicalDeviceGroupProperties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GROUP_PROPERTIES});
  vkEnumeratePhysicalDeviceGroups(instance, &groups, group.data());
  uint32_t largest = 0;
  for (const VkPhysicalDeviceGroupProperties &g : group) largest = std::max(largest, g.physicalDeviceCount);
  std::printf("device groups: %u, the largest of %u card(s)%s\n", groups, largest, largest > 1 ? "" : ": no two cards are one device, so no image is shared between them");
  struct Card {
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    std::string name;
    bool dmaBuf = false, hostPointer = false;
    VkDeviceSize hostAlign = 0;
  };
  std::vector<Card> cards;
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(instance, &n, nullptr);
  std::vector<VkPhysicalDevice> all(n);
  vkEnumeratePhysicalDevices(instance, &n, all.data());
  for (VkPhysicalDevice p : all) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(p, &props);
    if (props.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU && all.size() > 1) continue;
    Card c;
    c.phys = p, c.name = props.deviceName;
    uint32_t en = 0;
    vkEnumerateDeviceExtensionProperties(p, nullptr, &en, nullptr);
    std::vector<VkExtensionProperties> ex(en);
    vkEnumerateDeviceExtensionProperties(p, nullptr, &en, ex.data());
    auto has = [&](const char *name) {
      for (const VkExtensionProperties &e : ex)
        if (std::strcmp(e.extensionName, name) == 0) return true;
      return false;
    };
    std::vector<const char *> names;
    c.dmaBuf = has("VK_KHR_external_memory_fd") && has("VK_EXT_external_memory_dma_buf");
    c.hostPointer = has("VK_EXT_external_memory_host");
    if (c.dmaBuf) names.push_back("VK_KHR_external_memory_fd"), names.push_back("VK_EXT_external_memory_dma_buf");
    if (c.hostPointer) {
      names.push_back("VK_EXT_external_memory_host");
      VkPhysicalDeviceExternalMemoryHostPropertiesEXT host{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
      VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
      p2.pNext = &host;
      vkGetPhysicalDeviceProperties2(p, &p2);
      c.hostAlign = host.minImportedHostPointerAlignment;
    }
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = 0, qci.queueCount = 1, qci.pQueuePriorities = &priority;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1, dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = (uint32_t)names.size(), dci.ppEnabledExtensionNames = names.data();
    if (vkCreateDevice(p, &dci, nullptr, &c.device) != VK_SUCCESS) continue;
    std::printf("card: %s · DMA-BUF export and import %s · ordinary memory by its address %s", c.name.c_str(), c.dmaBuf ? "yes" : "no", c.hostPointer ? "yes" : "no");
    if (c.hostPointer) std::printf(" (aligned to %llu bytes)", (unsigned long long)c.hostAlign);
    std::printf("\n");
    cards.push_back(c);
  }
  auto typeFor = [](VkPhysicalDevice phys, uint32_t bits, VkMemoryPropertyFlags wanted) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
      if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
    return UINT32_MAX;
  };
  const VkDeviceSize size = 4u << 20;
  for (const Card &a : cards)
    for (const Card &b : cards) {
      if (&a == &b) continue;
      /* a buffer of `a`, exported as a DMA-BUF, into `b` */
      std::string said = "not tried (one of them has no DMA-BUF)";
      if (a.dmaBuf && b.dmaBuf) {
        VkExternalMemoryBufferCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
        ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.pNext = &ext, bi.size = size, bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        int fd = -1;
        said = "the first card does not export it";
        if (vkCreateBuffer(a.device, &bi, nullptr, &buffer) == VK_SUCCESS) {
          VkMemoryRequirements mr;
          vkGetBufferMemoryRequirements(a.device, buffer, &mr);
          VkExportMemoryAllocateInfo exp{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO};
          exp.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
          VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
          ai.pNext = &exp, ai.allocationSize = mr.size, ai.memoryTypeIndex = typeFor(a.phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
          auto getFd = (PFN_vkGetMemoryFdKHR)vkGetDeviceProcAddr(a.device, "vkGetMemoryFdKHR");
          VkMemoryGetFdInfoKHR gi{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR};
          gi.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
          if (ai.memoryTypeIndex != UINT32_MAX && vkAllocateMemory(a.device, &ai, nullptr, &memory) == VK_SUCCESS && (gi.memory = memory, getFd) &&
              getFd(a.device, &gi, &fd) == VK_SUCCESS && fd >= 0) {
            auto fdProps = (PFN_vkGetMemoryFdPropertiesKHR)vkGetDeviceProcAddr(b.device, "vkGetMemoryFdPropertiesKHR");
            VkMemoryFdPropertiesKHR fp{VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
            const VkResult asked = fdProps ? fdProps(b.device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd, &fp) : VK_ERROR_FEATURE_NOT_PRESENT;
            VkImportMemoryFdInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR};
            imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, imp.fd = fd;
            VkMemoryAllocateInfo bi2{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            bi2.pNext = &imp, bi2.allocationSize = mr.size;
            VkDeviceMemory taken = VK_NULL_HANDLE;
            VkResult r = VK_ERROR_FORMAT_NOT_SUPPORTED;
            if (asked == VK_SUCCESS && fp.memoryTypeBits) {
              for (uint32_t i = 0; i < 32 && taken == VK_NULL_HANDLE; i++) {
                if (!(fp.memoryTypeBits & (1u << i))) continue;
                bi2.memoryTypeIndex = i;
                r = vkAllocateMemory(b.device, &bi2, nullptr, &taken);
              }
            }
            if (taken != VK_NULL_HANDLE) {
              said = "TAKEN: the second card has the first one's memory";
              vkFreeMemory(b.device, taken, nullptr);   /* the import owns the fd */
            } else {
              said = asked != VK_SUCCESS ? "refused when asked about it (vkGetMemoryFdPropertiesKHR = " + std::to_string((int)asked) + ")"
                     : !fp.memoryTypeBits ? "refused: no kind of memory of the second card takes it"
                                          : "refused on import (vkAllocateMemory = " + std::to_string((int)r) + ")";
              close(fd);
            }
          }
        }
        if (memory) vkFreeMemory(a.device, memory, nullptr);
        if (buffer) vkDestroyBuffer(a.device, buffer, nullptr);
      }
      std::printf("%s → %s, a buffer as a DMA-BUF: %s\n", a.name.c_str(), b.name.c_str(), said.c_str());
    }
  /* the same pages of ordinary memory, taken by every card at once */
  if (cards.size() >= 2) {
    VkDeviceSize align = 4096;
    bool every = true;
    for (const Card &c : cards) every = every && c.hostPointer, align = std::max(align, c.hostAlign);
    std::string said = "not every card has VK_EXT_external_memory_host";
    if (every) {
      void *pages = nullptr;
      if (posix_memalign(&pages, (size_t)align, (size_t)size) != 0) die("no memory");
      std::memset(pages, 0, (size_t)size);
      size_t took = 0;
      std::vector<VkDeviceMemory> held(cards.size(), VK_NULL_HANDLE);
      for (size_t i = 0; i < cards.size(); i++) {
        auto hostProps = (PFN_vkGetMemoryHostPointerPropertiesEXT)vkGetDeviceProcAddr(cards[i].device, "vkGetMemoryHostPointerPropertiesEXT");
        VkMemoryHostPointerPropertiesEXT hp{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
        if (!hostProps || hostProps(cards[i].device, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, pages, &hp) != VK_SUCCESS || !hp.memoryTypeBits) continue;
        VkImportMemoryHostPointerInfoEXT imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
        imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, imp.pHostPointer = pages;
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.pNext = &imp, ai.allocationSize = size;
        for (uint32_t t = 0; t < 32 && held[i] == VK_NULL_HANDLE; t++) {
          if (!(hp.memoryTypeBits & (1u << t))) continue;
          ai.memoryTypeIndex = t;
          if (vkAllocateMemory(cards[i].device, &ai, nullptr, &held[i]) != VK_SUCCESS) held[i] = VK_NULL_HANDLE;
        }
        if (held[i]) took++;
      }
      said = took == cards.size() ? "TAKEN by every card at once: a read-back of one card can be the upload of the other, with no copy between them"
                                  : "taken by " + std::to_string(took) + " of " + std::to_string(cards.size());
      for (size_t i = 0; i < cards.size(); i++)
        if (held[i]) vkFreeMemory(cards[i].device, held[i], nullptr);
      std::free(pages);
    }
    std::printf("the same %llu MB of ordinary memory, by its address: %s\n", (unsigned long long)(size >> 20), said.c_str());
  }
  for (Card &c : cards) vkDestroyDevice(c.device, nullptr);
  vkDestroyInstance(instance, nullptr);
  return 0;
}

int viewer(int w, int h, double hz, double fps, bool offload = false) {
  VkDev dev;
  std::string err;
  if (!dev.init({}, &err)) die("VkDev: " + err);
  int card = -1;   /* CARD=name here too: which card is the viewer's (without it, the one VkDev takes by itself) */
  if (const char *wanted = std::getenv("CARD"); wanted && *wanted) {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(dev.instance(), &count, nullptr);
    std::vector<VkPhysicalDevice> cards(count);
    vkEnumeratePhysicalDevices(dev.instance(), &count, cards.data());
    for (uint32_t i = 0; i < count && card < 0; i++) {
      VkPhysicalDeviceProperties p{};
      vkGetPhysicalDeviceProperties(cards[i], &p);
      if (std::strstr(p.deviceName, wanted)) card = (int)i;
    }
    if (card < 0) die("CARD: no card with that in its name");
  }
  if (!dev.createDevice({}, VK_NULL_HANDLE, &err, card)) die("VkDev: " + err);
  std::printf("card: %s%s%s\n", dev.deviceName().c_str(), dev.pci().empty() ? "" : " at ", dev.pci().c_str());
  Gpu g;   /* the helpers above, on VkDev's device and queue */
  g.phys = dev.phys(), g.device = dev.device(), g.family = dev.queueFamily(), g.queue = dev.queue();
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = g.family;
  VK(vkCreateCommandPool(g.device, &pci, nullptr, &g.pool));
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = g.pool, cai.commandBufferCount = 1;
  VK(vkAllocateCommandBuffers(g.device, &cai, &g.cb));
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VK(vkCreateFence(g.device, &fci, nullptr, &g.fence));
  const Image source = frameImage(g, w, h);   /* what the capture would be: the real frame, in GENERAL */
  Staging stage = staging(g, (VkDeviceSize)w * h * 4);
  bool first = true;
  auto put = [&](const Frame &f) {
    std::memcpy(stage.bytes, f.data(), f.size());
    begin(g);
    VkImageMemoryBarrier pre = barrier(source.image, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(g.cb, stage.buffer, source.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    VkImageMemoryBarrier post = barrier(source.image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
    first = false;
  };
  auto get = [&](VkImage image) {
    begin(g);
    /* after whatever FgVideo's buffers wrote to it, and readable again for them (the validation layer's synchronization
       check, run on the CPU driver, flagged this copy without it) */
    VkImageMemoryBarrier pre = barrier(image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &pre);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyImageToBuffer(g.cb, image, VK_IMAGE_LAYOUT_GENERAL, stage.buffer, 1, &c);
    VkImageMemoryBarrier post = barrier(image, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
    vkCmdPipelineBarrier(g.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &post);
    finish(g);
    Frame out((size_t)w * h * 4);
    std::memcpy(out.data(), stage.bytes, out.size());
    return out;
  };
  VkImg real;
  real.img = source.image, real.view = source.view, real.w = w, real.h = h;
  bool bad = false;
  /* `other` >= 0: Weft's analysis on that Vulkan device (FgVideo::offloadTo), which is waited for before the first frame so
     that every pair's flow is the other card's. `kept`: every frame FgVideo gave, to compare two runs */
  struct Sent {
    long used = 0, late = 0;
    long heldBatches = 0, longestMs = 0;   /* (2.6.31) the batches the turns went on for with the frame before, and the longest call */
    double heldWorst = 99.0;                               /* the frame they showed, against the real frame before */
    WeftRemote::Figures figures;
  };
  auto ready = [&](FgVideo &fg, int other, bool fill) {
    if (other < 0) return;
    fg.offloadTo(std::string(), other);
    if (!fg.preparar(dev, w, h, 2, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft, fill)) die("FgVideo: " + err);
    for (int i = 0; i < 3000 && !fg.offloadWorking(); i++) usleep(10000);
    if (!fg.offloadWorking()) die("the other card did not come up in 30 s");
  };
  auto batches = [&](int other, std::vector<Frame> *kept, Sent *sent) {
    /* in batches, x2: each real frame is two steps of the scene on, and the generated one must be the step between */
    FgVideo fg;
    ready(fg, other, false);
    const double interval = 1.0 / 30.0;
    double worst = 99.0;
    for (int j = 0; j < 6; j++) {
      const double now = 10.0 + j * interval;
      put(scene(w, h, 2.0f * j));
      if (!fg.preparar(dev, w, h, 2, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft) || !fg.nuevoReal(real, now, &err)) die("FgVideo: " + err);
      bool changed = false;
      /* (2.6.31) with the analysis on another card a turn does not wait for the flow: it is given the real frame from before
         (which is checked to be it) and goes on, a refresh later each time, until the batch is made. No call may stand still */
      double at = now, longest = 0.0, heldWorst = 99.0;
      const auto turn = [&](double when) {
        const auto began = std::chrono::steady_clock::now();
        const VkImageView view = fg.vista(when, &changed);
        longest = std::max(longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        return view;
      };
      VkImageView first = turn(at);
      for (int held = 0; fg.holding(); held++) {
        if (held == 0 && j > 0) heldWorst = psnr(get(fg.imagenDe(first)), scene(w, h, 2.0f * (j - 1)));
        if (held > 200000) die("FgVideo: the batch never came out of its hold");
        usleep(300);
        first = turn(at += 1.0 / 165.0);
      }
      const VkImageView then = turn(at + 0.6 * interval);
      if (sent) sent->longestMs = std::max(sent->longestMs, (long)std::lround(longest)), sent->heldWorst = std::min(sent->heldWorst, heldWorst);
      if (j == 0) continue;
      if (!first || then) die("FgVideo: the batch is not a generated frame and then the real one");
      const Frame made = get(fg.imagenDe(first));
      worst = std::min(worst, psnr(made, scene(w, h, 2.0f * j - 1.0f)));
      if (kept) kept->push_back(made);
    }
    if (sent)
      sent->used = fg.offloadUsed(), sent->late = fg.offloadLate(), sent->figures = fg.offloadFigures(), sent->heldBatches = fg.offloadHeldBatches();
    fg.cerrar();
    return worst;
  };
  struct Filled {
    long frames = 0, stale = 0, generated = 0;
    double worst = 99.0, sum = 0.0, cost = 0.0;
  };
  auto filling = [&](int other, std::vector<Frame> *kept, Sent *sent) {
    /* filling to the refresh: a turn per refresh, the real frames as they come, and each refresh's frame against the scene there */
    FgVideo fg;
    ready(fg, other, true);
    const double interval = 1.0 / fps, refresh = 1.0 / hz;
    long taken = 0;
    Filled r;
    for (long tick = 1; tick < (long)(1.6 * hz); tick++) {
      const double now = 20.0 + (double)tick * refresh + 0.0003;
      while ((double)(taken + 1) * interval <= now - 20.0) {
        put(scene(w, h, 2.0f * (float)taken));   /* frame n of the source is the scene at 2 n */
        if (!fg.preparar(dev, w, h, 2, VK_FORMAT_R8G8B8A8_UNORM, &err, 0, FgVideo::Engine::Weft, true) || !fg.nuevoReal(real, now, &err)) die("FgVideo: " + err);
        taken++;
      }
      if (!fg.abierto()) continue;
      bool changed = false;
      const VkImageView view = fg.vistaRefresh(now, hz, &changed);
      if (now - 20.0 < 1.0) continue;   /* the two clocks, settling */
      if (!view || !changed) {
        r.stale++;
        continue;
      }
      const Frame made = get(fg.imagenDe(view));
      const double p = psnr(made, scene(w, h, 2.0f * (float)fg.fillPlace()));
      r.frames++, r.sum += p, r.worst = std::min(r.worst, p);
      if (kept) kept->push_back(made);
    }
    r.generated = fg.generados(), r.cost = fg.costMs();
    if (sent) sent->used = fg.offloadUsed(), sent->late = fg.offloadLate(), sent->figures = fg.offloadFigures();
    fg.cerrar();
    return r;
  };
  if (!offload) {
    const double worst = batches(-1, nullptr, nullptr);
    std::printf("FgVideo + Weft in batches (x2): the generated frame against the true one, worst of 5: PSNR %.2f dB%s\n", worst, worst < 27.0 ? "  FAILED" : "");
    bad = bad || worst < 27.0;   /* a plain blend of this scene is 25 to 26 dB: under 27 it is not the frame between */
    const Filled r = filling(-1, nullptr, nullptr);
    const bool failed = r.stale > 0 || r.frames < (long)(0.55 * hz) || r.worst < 28.0;
    std::printf("FgVideo + Weft filling %.1f fps to %.1f Hz: %ld refreshes, %ld without a frame of their own, %ld generated in all; each against the scene at "
                "its moment: PSNR mean %.2f dB, worst %.2f%s\n",
                fps, hz, r.frames, r.stale, r.generated, r.frames ? r.sum / (double)r.frames : 0.0, r.worst, failed ? "  FAILED" : "");
    /* what the menu's «Ahora» says each generated frame costs, by the card's own clock */
    std::printf("FgVideo + Weft: the card takes %.2f ms per generated frame (FgVideo::costMs; 0 = this queue gives no timestamps)\n", r.cost);
    bad = bad || failed;
  } else {
    /* (2.6.20) the same two drives three times: with the analysis here; with it on the other device and every flow waited for
       (ODYSSEYVK_OFFLOAD_WAIT_MS, long); and with no wait at all, so that every flow comes late and is measured here instead.
       The frames must be the same ones each time: a flow that crossed is the flow, and a late one costs work, not the picture */
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(dev.instance(), &count, nullptr);
    std::vector<VkPhysicalDevice> cards(count);
    vkEnumeratePhysicalDevices(dev.instance(), &count, cards.data());
    int other = -1;
    const char *wanted = std::getenv("CARD2");
    for (uint32_t i = 0; i < count; i++) {
      VkPhysicalDeviceProperties p{};
      vkGetPhysicalDeviceProperties(cards[i], &p);
      if (wanted && *wanted ? std::strstr(p.deviceName, wanted) != nullptr : cards[i] == dev.phys()) other = (int)i;
    }
    if (other < 0) die("CARD2: no card with that in its name");
    {
      VkPhysicalDeviceProperties p{};
      vkGetPhysicalDeviceProperties(cards[(size_t)other], &p);
      std::printf("the analysis goes to: %s%s\n", p.deviceName, cards[(size_t)other] == dev.phys() ? " (the same card, through a second device: CARD2=name picks another)" : "");
    }
    int aw = 0, ah = 0;
    offload::analysisSize(w, h, &aw, &ah);
    auto alike = [&](const std::vector<Frame> &a, const std::vector<Frame> &b, const char *what) {
      double least = 99.0;
      for (size_t i = 0; i < a.size() && i < b.size(); i++) least = std::min(least, psnr(a[i], b[i]));
      const bool failed = a.size() != b.size() || a.empty() || least < 50.0;
      std::printf("  %s: %zu frames against %zu, the least alike at %.2f dB%s\n", what, b.size(), a.size(), least, failed ? "  FAILED" : "");
      bad = bad || failed;
    };
    std::vector<Frame> here, there, late;
    Sent sent, none;
    const double worstHere = batches(-1, &here, nullptr);
    setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "60000", 1);
    const double worstThere = batches(other, &there, &sent);
    setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "0", 1);
    batches(other, &late, &none);
    std::printf("in batches (x2): %.2f dB with the analysis here, %.2f dB with it there; %ld flows came from there and %ld did not (of 5)%s\n", worstHere,
                worstThere, sent.used, sent.late, sent.used != 5 || sent.late != 0 || worstThere < 27.0 ? "  FAILED" : "");
    std::printf("  a flow takes %.1f ms to be back: %.1f on this card and %.1f there (on the CPU driver these are not the cards' times)\n", sent.figures.total,
                sent.figures.here, sent.figures.there);
    bad = bad || sent.used != 5 || sent.late != 0 || worstThere < 27.0;
    {   /* (2.6.31) no turn stood waiting for a flow: the ones that came before it went on with the real frame from before */
      const bool failed = sent.longestMs > 4 || (sent.heldBatches > 0 && sent.heldWorst < 50.0);
      std::printf("  while a flow came the turns went on with the frame before for %ld of the batches (%s); the longest call for a picture took %ld ms%s\n",
                  sent.heldBatches,
                  sent.heldBatches == 0 ? "every flow was in already" : sent.heldWorst >= 50.0 ? "it is the real frame before, bit for bit or nearly" : "NOT the real frame before",
                  sent.longestMs, failed ? "  FAILED" : "");
      bad = bad || failed;
    }
    alike(here, there, "with the analysis there");
    alike(here, late, "with every flow late (measured here instead)");
    if (none.used != 0 || none.late < 1) std::printf("  with no wait, %ld flows still came and %ld were late  FAILED\n", none.used, none.late), bad = true;
    {   /* and with the wait the viewer uses, which says whether the other card answers in time (on the CPU driver it does not) */
      unsetenv("ODYSSEYVK_OFFLOAD_WAIT_MS");
      Sent usual;
      batches(other, nullptr, &usual);
      std::printf("  with the viewer's own wait (10 ms): %ld flows came in time and %ld did not\n", usual.used, usual.late);
    }

    here.clear(), there.clear(), late.clear();
    sent = Sent{}, none = Sent{};
    const Filled fillHere = filling(-1, &here, nullptr);
    setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "60000", 1);
    const Filled fillThere = filling(other, &there, &sent);
    setenv("ODYSSEYVK_OFFLOAD_WAIT_MS", "0", 1);
    filling(other, &late, &none);
    unsetenv("ODYSSEYVK_OFFLOAD_WAIT_MS");
    const bool fillFailed = fillThere.stale > 0 || fillThere.worst < 28.0 || sent.used < 1 || sent.late != 0;
    std::printf("filling %.1f fps to %.1f Hz: worst %.2f dB here, %.2f dB there; %ld flows came from there and %ld did not%s\n", fps, hz, fillHere.worst,
                fillThere.worst, sent.used, sent.late, fillFailed ? "  FAILED" : "");
    bad = bad || fillFailed;
    alike(here, there, "with the analysis there");
    alike(here, late, "with every flow late (measured here instead)");
    std::printf("  a flow takes %.1f ms to be back: %.1f on this card and %.1f there\n", sent.figures.total, sent.figures.here, sent.figures.there);
    {   /* this loop does not run at the screen's pace, so a flow is asked for sooner here than the viewer would ask for it */
      Sent usual;
      filling(other, nullptr, &usual);
      std::printf("  with the viewer's own wait (3 ms) and no time between turns: %ld flows came in time and %ld did not\n", usual.used, usual.late);
    }
    std::printf("what crosses for a %dx%d frame: %.2f MB of luminance out and %.2f MB of flow back (%dx%d), against %.2f MB for the frame\n", w, h,
                offload::weftBytesOut(w, h) / 1e6, offload::weftBytesBack(w, h) / 1e6, aw, ah, offload::pictureBytes(w, h) / 1e6);
  }
  vkDeviceWaitIdle(g.device);
  vkUnmapMemory(g.device, stage.memory);
  vkDestroyBuffer(g.device, stage.buffer, nullptr), vkFreeMemory(g.device, stage.memory, nullptr);
  vkDestroyImageView(g.device, source.view, nullptr), vkDestroyImage(g.device, source.image, nullptr), vkFreeMemory(g.device, source.memory, nullptr);
  vkDestroyFence(g.device, g.fence, nullptr), vkDestroyCommandPool(g.device, g.pool, nullptr);
  std::printf(bad ? "%s: FAILED\n" : "%s: ok\n", offload ? "offload" : "viewer");
  return bad ? 1 : 0;
}
/* what the viewer's generation does over what is under it (fgpacing::route). Its input has no depth source in it: the cases
   below are the whole of what decides, and they hold in every depth mode (the network, the game's buffer, performance mode) */
int route() {
  using namespace fgpacing;
  int bad = 0;
  const auto expect = [&](const char *what, bool ok) {
    if (!ok) bad++;
    std::printf("%s  %s\n", ok ? "ok   " : "FAIL ", what);
  };
  RouteInput game;
  game.overGame = true, game.game.weft = true, game.game.on = true, game.game.multiplier = 3;
  Route r = route(game);
  expect("Weft on over a game: Weft, its multiplier, FIFO", r.multiplier == 3 && r.weft && r.overGame && !r.fill && r.every == 1 && r.present == 0);
  game.game.justInTime = true, game.game.mailbox = true, r = route(game);
  expect("just in time goes before Mailbox", r.present == 2);
  game.game.justInTime = false, r = route(game);
  expect("Mailbox over a game", r.present == 1 && !r.fill);
  game.crt = true, r = route(game);
  expect("a CRT: filled to its refresh, in FIFO, whatever was chosen", r.fill && r.every == 1 && r.present == 0 && r.multiplier == 3);
  game.game.justInTime = true, r = route(game);
  expect("a CRT, just in time: still filled, FIFO just in time", r.fill && r.present == 2);
  game.beam = true, r = route(game);
  expect("ShaderBeam keeps its own places: no filling", !r.fill);
  game = RouteInput{}, game.overGame = true, game.game.weft = true, game.game.on = true, game.game.target = 2, r = route(game);
  expect("half the refresh, chosen on a screen that is not a CRT", r.fill && r.every == 2);
  game.game.on = false, r = route(game);
  expect("Weft off in the game: nothing generated", r.multiplier == 0 && !r.overGame && r.present == 0);
  game.game.on = true, game.game.weft = false, r = route(game);
  expect("another model in the game (MAKO's, inside it): the viewer generates nothing", r.multiplier == 0);
  game.video.on = true, game.video.weft = true, game.video.multiplier = 4, game.notGame = false, r = route(game);
  expect("the videos' generation never goes over a game", r.multiplier == 0);
  RouteInput video;
  video.notGame = true, video.video.on = true, video.video.multiplier = 4, video.video.weft = true, video.video.mailbox = true;
  r = route(video);
  expect("Weft over a video: its multiplier, Mailbox", r.multiplier == 4 && r.weft && !r.overGame && r.present == 1);
  video.movie = true, r = route(video);
  expect("Movie Mode: nothing generated", r.multiplier == 0 && r.present == 0);
  video.movie = false, video.video.weft = false, r = route(video);
  expect("MAKO FG over a video: no filling and nothing of Weft's presenting", r.multiplier == 4 && !r.weft && !r.fill && r.present == 0);
  video.notGame = false, r = route(video);
  expect("not yet known whether it is a game: the videos' generation waits", r.multiplier == 0);
  /* (2.7.5) x5 and x6, and the multiplier capped at the refresh (fgpacing::capped) */
  RouteInput low;
  low.overGame = true, low.game.weft = true, low.game.on = true, low.game.multiplier = 6, low.game.mailbox = true, low.hz = 165.0;
  r = route(low);
  expect("x6 with the source not measured yet: batches of six", r.multiplier == 6 && !r.fill && !r.capped && r.present == 1);
  low.realFps = 30.0, r = route(low);
  expect("x6 at 30 on 165 Hz in Mailbox (chosen for the delay): past the refresh, batches of six", r.multiplier == 6 && !r.fill && !r.capped && r.present == 1);
  low.game.mailbox = false, low.realFps = 25.0, r = route(low);
  expect("x6 at 25 real frames on 165 Hz (150 pictures), FIFO: batches", r.multiplier == 6 && !r.fill && !r.capped && r.present == 0);
  low.realFps = 30.0, r = route(low);
  expect("x6 at 30 on 165 Hz (180 pictures), FIFO: capped, filling to the refresh", r.multiplier == 6 && r.fill && r.capped && r.every == 1 && r.present == 0);
  low.game.justInTime = true, r = route(low);
  expect("and just in time: capped too", r.capped && r.fill && r.present == 2);
  low.game.justInTime = false;
  low.capped = true, low.realFps = 26.0, r = route(low);
  expect("capped at 30 and the source falls to 26 (156 pictures): it stays capped", r.capped && r.fill);
  low.realFps = 0.0, r = route(low);
  expect("capped, and the source not measured while the generation opens again to fill: still capped", r.capped && r.fill);
  low.realFps = 23.0, r = route(low);
  expect("and under 86 % of the refresh (138 pictures): batches again", !r.capped && !r.fill);
  low.capped = false, low.game.multiplier = 2, low.realFps = 72.0, r = route(low);
  expect("x2 at 72 on 165 Hz (144 pictures): batches", !r.capped && r.multiplier == 2);
  low.game.multiplier = 3, r = route(low);
  expect("x3 at 72 on 165 Hz: capped", r.capped && r.fill);
  low.beam = true, r = route(low);
  expect("ShaderBeam: never capped, it keeps its places", !r.capped && !r.fill);
  low.beam = false, low.game.target = 2, r = route(low);
  expect("half the refresh chosen: its own filling, not the cap", r.fill && r.every == 2 && !r.capped);
  RouteInput makoVideo;
  makoVideo.notGame = true, makoVideo.video.on = true, makoVideo.video.multiplier = 4, makoVideo.realFps = 60.0, makoVideo.hz = 165.0;
  r = route(makoVideo);
  expect("MAKO FG's host over a video: never capped (it only makes batches)", !r.capped && !r.fill && r.multiplier == 4);
  std::printf("route: %s\n", bad ? "FAILED" : "ok (and nothing in it asks where the depth comes from)");
  return bad ? 1 : 0;
}

/* how a game is launched (launch_decision.h): every combination against the rules, and the cases that were measured by name */
int launch() {
  using namespace launchdecision;
  int bad = 0, seen = 0;
  const auto fail = [&](const Input &in, const char *rule) {
    bad++;
    std::printf("FAIL  %s  [%s%s%s%s%s%s%s said=%d]\n", rule, name(in.generator), in.insideGamescope ? " gamescope" : "", in.hdrGamescope ? " hdr" : "",
                in.neuralForge ? " neural-forge" : "", in.anticheat ? " anticheat" : "", in.makoInstalled ? "" : " no-mako", in.asleepAllowed ? "" : " no-x0", (int)in.said);
  };
  for (const Generator g : {Generator::None, Generator::Weft, Generator::MakoFg, Generator::Lsfg})
    for (int bits = 0; bits < 64; bits++)
      for (const Said said : {Said::Nothing, Said::Wsi, Said::Xwayland}) {
        Input in;
        in.generator = g, in.said = said;
        in.insideGamescope = bits & 1, in.hdrGamescope = bits & 2, in.neuralForge = bits & 4, in.anticheat = bits & 8, in.makoInstalled = bits & 16, in.asleepAllowed = bits & 32;
        const Decision d = decide(in);
        seen++;
        const bool gen = inGame(g) && in.makoInstalled;   /* without MAKO there is nothing to generate with in the game */
        /* the rule everything else serves */
        if (d.makoLoaded && d.path == Path::Wsi) fail(in, "MAKO and gamescope's WSI layer in the same game");
        if (d.makoLoaded && !in.makoInstalled) fail(in, "MAKO loaded where it is not installed");
        if (g == Generator::Weft && (d.makoLoaded || d.x0)) fail(in, "MAKO in a game whose frames Weft generates");
        if (d.x0 && (!d.makoLoaded || g != Generator::None || in.anticheat || !in.asleepAllowed)) fail(in, "x0 where MAKO is out, generates, or may not sleep");
        if (d.neuralForgeKept != in.neuralForge) fail(in, "Neural Forge taken out, or put in");
        if (!in.insideGamescope) {
          if (d.path != Path::Direct || d.sync != Sync::None || d.notes || d.hdrKept) fail(in, "something of gamescope's outside gamescope");
          if (d.makoLoaded != (in.makoInstalled && g != Generator::Weft)) fail(in, "outside gamescope MAKO goes in, except with Weft");
          continue;
        }
        if (d.path == Path::Direct) fail(in, "no way of presenting inside gamescope");
        /* (2.6.32) the game's own way to Xwayland is overruled by Weft or Neural Forge, unless MAKO generates in it */
        const Generator real = inGame(g) && !in.makoInstalled ? Generator::None : g;
        const bool overruled = said == Said::Xwayland && !inGame(real) && (real == Generator::Weft || in.neuralForge);
        if (d.ownXwaylandIgnored != overruled || ((d.notes & kOwnXwaylandIgnored) != 0) != overruled) fail(in, "the game's own Xwayland overruled where it should not be, or kept");
        const Said ruling = overruled ? Said::Nothing : said;
        if (ruling != Said::Nothing) {
          if (d.path != (ruling == Said::Wsi ? Path::Wsi : Path::Xwayland) || d.sync != Sync::None) fail(in, "the game's own variables do not rule");
        } else {
          if (d.sync != (d.path == Path::Wsi ? Sync::NvDisableExplicitSync : Sync::DisableGamescopeWsi)) fail(in, "the variable is not its way's");
          if (gen && d.path != Path::Xwayland) fail(in, "MAKO or LSFG generating, and not through Xwayland");
          if (!gen && (g == Generator::Weft || in.neuralForge || in.hdrGamescope) && d.path != Path::Wsi) fail(in, "Weft, Neural Forge or gamescope's HDR, and not through the WSI layer");
          if (!gen && g != Generator::Weft && !in.neuralForge && !in.hdrGamescope && d.path != Path::Xwayland) fail(in, "nothing asks for the WSI layer, and it is used");
          if (gen && !d.makoLoaded) fail(in, "MAKO generates in the game and is not loaded");
        }
        if (d.path == Path::Xwayland && g == Generator::None && d.makoLoaded != (in.makoInstalled && in.asleepAllowed && !in.anticheat)) fail(in, "x0 through Xwayland");
        if (d.hdrKept != (in.hdrGamescope && d.path == Path::Wsi)) fail(in, "gamescope's HDR kept without its layer, or lost with it");
        if (((d.notes & kNeuralForgeStarvedOnXwayland) != 0) != (in.neuralForge && d.path == Path::Xwayland)) fail(in, "the Neural Forge note");
        if (((d.notes & kHdrLostOnXwayland) != 0) != (in.hdrGamescope && d.path == Path::Xwayland)) fail(in, "the HDR note");
        if (((d.notes & kMakoOutOnWsi) != 0) != (d.path == Path::Wsi && in.makoInstalled && g != Generator::Weft)) fail(in, "the note of MAKO left out by the layer");
        if (wsiPath(in) != (d.path == Path::Wsi)) fail(in, "wsiPath says another thing");
      }
  /* by name: the cases that were measured */
  const auto expect = [&](const char *what, bool ok) {
    if (!ok) bad++;
    std::printf("%s  %s\n", ok ? "ok   " : "FAIL ", what);
  };
  Input in;
  in.insideGamescope = true;
  Decision d = decide(in);
  expect("gamescope, nothing else: Xwayland with DISABLE_GAMESCOPE_WSI and MAKO asleep in x0", d.path == Path::Xwayland && d.sync == Sync::DisableGamescopeWsi && d.makoLoaded && d.x0 && !d.notes);
  in.neuralForge = true, d = decide(in);
  expect("Neural Forge (NINJA GAIDEN 2): the WSI layer with __NV_DISABLE_EXPLICIT_SYNC, and MAKO out", d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync && !d.makoLoaded && d.notes == kMakoOutOnWsi);
  in.generator = Generator::MakoFg, d = decide(in);
  expect("Neural Forge and MAKO FG (Raji): Xwayland, MAKO loaded, Neural Forge kept and its capture warned about",
         d.path == Path::Xwayland && d.makoLoaded && !d.x0 && d.neuralForgeKept && d.notes == kNeuralForgeStarvedOnXwayland);
  in.generator = Generator::Weft, d = decide(in);
  expect("Neural Forge and Weft: the WSI layer, no MAKO, nothing to warn about", d.path == Path::Wsi && !d.makoLoaded && d.neuralForgeKept && !d.notes);
  in = Input{}, in.insideGamescope = true, in.generator = Generator::Weft, d = decide(in);
  expect("Weft alone inside gamescope: the WSI layer", d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync && !d.makoLoaded);
  in.generator = Generator::Lsfg, in.hdrGamescope = true, d = decide(in);
  expect("LSFG with gamescope's HDR: Xwayland, and the HDR is said to be lost", d.path == Path::Xwayland && d.makoLoaded && !d.hdrKept && d.notes == kHdrLostOnXwayland);
  in.generator = Generator::None, d = decide(in);
  expect("gamescope's HDR alone: the WSI layer, HDR kept, MAKO out", d.path == Path::Wsi && d.hdrKept && !d.makoLoaded);
  in = Input{}, in.insideGamescope = true, in.anticheat = true, d = decide(in);
  expect("an anticheat inside gamescope: MAKO out unless it generates", !d.makoLoaded && !d.x0);
  in.generator = Generator::MakoFg, d = decide(in);
  expect("and with MAKO FG chosen in it, loaded", d.makoLoaded && !d.x0 && d.path == Path::Xwayland);
  in = Input{}, in.insideGamescope = true, in.generator = Generator::MakoFg, in.said = Said::Wsi, d = decide(in);
  expect("the game's own ENABLE_GAMESCOPE_WSI=1 with MAKO FG: the layer rules, and MAKO stays out", d.path == Path::Wsi && d.sync == Sync::None && !d.makoLoaded && (d.notes & kMakoOutOnWsi));
  in = Input{}, in.generator = Generator::MakoFg, in.makoInstalled = false, in.insideGamescope = true, in.neuralForge = true, d = decide(in);
  expect("MAKO FG chosen and MAKO gone: as with nobody generating", d.path == Path::Wsi && !d.makoLoaded && !d.notes);
  /* (2.6.32) a hand-written DISABLE_GAMESCOPE_WSI=1 (Raji, 6 Dec: no frame reached KWin while the mouse moved) */
  in = Input{}, in.insideGamescope = true, in.said = Said::Xwayland, in.generator = Generator::Weft, d = decide(in);
  expect("the game's own DISABLE_GAMESCOPE_WSI=1 with Weft: dropped, the WSI layer with __NV_DISABLE_EXPLICIT_SYNC",
         d.ownXwaylandIgnored && d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync && !d.makoLoaded && d.notes == kOwnXwaylandIgnored);
  in.generator = Generator::None, in.neuralForge = true, d = decide(in);
  expect("and with Neural Forge: dropped, the WSI layer, MAKO out", d.ownXwaylandIgnored && d.path == Path::Wsi && d.sync == Sync::NvDisableExplicitSync && !d.makoLoaded);
  in.generator = Generator::MakoFg, d = decide(in);
  expect("and with Neural Forge and MAKO FG: kept, Xwayland", !d.ownXwaylandIgnored && d.path == Path::Xwayland && d.sync == Sync::None && d.makoLoaded);
  in.generator = Generator::None, in.neuralForge = false, d = decide(in);
  expect("and with neither: kept, Xwayland", !d.ownXwaylandIgnored && d.path == Path::Xwayland && d.sync == Sync::None);
  expect("forcesXwayland: DISABLE_GAMESCOPE_WSI whatever its value, ENABLE_GAMESCOPE_WSI other than 1",
         forcesXwayland("DISABLE_GAMESCOPE_WSI", "1") && forcesXwayland("DISABLE_GAMESCOPE_WSI", "0") && forcesXwayland("ENABLE_GAMESCOPE_WSI", "0") &&
             !forcesXwayland("ENABLE_GAMESCOPE_WSI", "1") && !forcesXwayland("__NV_DISABLE_EXPLICIT_SYNC", "1"));
  /* who generates, from what is kept of the game */
  expect("generatorOf: Weft's choice goes first; MAKO's model only where MAKO generates",
         generatorOf(true, true, true, false) == Generator::Weft && generatorOf(false, true, true, false) == Generator::MakoFg && generatorOf(false, true, true, true) == Generator::Lsfg &&
             generatorOf(false, true, false, true) == Generator::None && generatorOf(false, false, true, false) == Generator::None && generatorNamed(name(Generator::Lsfg)) == Generator::Lsfg);
  /* the game's own variables */
  expect("saidBy: the off variable rules, whatever its value and its order",
         saidBy(Said::Nothing, "DISABLE_GAMESCOPE_WSI", "0") == Said::Xwayland && saidBy(Said::Xwayland, "ENABLE_GAMESCOPE_WSI", "1") == Said::Xwayland &&
             saidBy(Said::Nothing, "ENABLE_GAMESCOPE_WSI", "1") == Said::Wsi && saidBy(Said::Nothing, "ENABLE_GAMESCOPE_WSI", "0") == Said::Xwayland &&
             saidBy(Said::Wsi, "__NV_DISABLE_EXPLICIT_SYNC", "1") == Said::Wsi);
  /* the running game, read back, and what can be turned on in it */
  const std::map<std::string, std::string> wsi{{"GAMESCOPE_WAYLAND_DISPLAY", "gamescope-0"}, {"ENABLE_GAMESCOPE_WSI", "1"}, {"__NV_DISABLE_EXPLICIT_SYNC", "1"}, {"DISABLE_MAKO", "1"}, {"NEURAL_FORGE_ENABLE", "1"}};
  const std::map<std::string, std::string> xwl{{"GAMESCOPE_WAYLAND_DISPLAY", "gamescope-0"}, {"ENABLE_GAMESCOPE_WSI", "1"}, {"DISABLE_GAMESCOPE_WSI", "1"}, {"ENABLE_MAKO", "1"}};
  const std::map<std::string, std::string> plain{{"HOME", "/home/someone"}, {"ENABLE_MAKO", "1"}};
  const Launched a = launched(wsi), b = launched(xwl), c = launched(plain), none = launched({});
  expect("launched: the WSI layer, without MAKO and with Neural Forge", a.known && a.insideGamescope && a.path == Path::Wsi && a.makoOut && a.neuralForge);
  expect("launched: Xwayland with MAKO", b.known && b.insideGamescope && b.path == Path::Xwayland && !b.makoOut && !b.neuralForge);
  expect("launched: outside gamescope", c.known && !c.insideGamescope && c.path == Path::Direct && !c.makoOut);
  expect("launched: an environment that could not be read is not known", !none.known);
  expect("blocked: Weft and off are always allowed", blocked(a, Generator::Weft, false) == Blocked::No && blocked(a, Generator::None, false) == Blocked::No && blocked(none, Generator::Weft, false) == Blocked::No);
  expect("blocked: MAKO FG and LSFG, never in a game launched through the WSI layer",
         blocked(a, Generator::MakoFg, false) == Blocked::WsiPath && blocked(a, Generator::Lsfg, true) == Blocked::WsiPath);
  expect("blocked: nor where MAKO's layer is not in the game", blocked(b, Generator::MakoFg, false) == Blocked::MakoNotLoaded && blocked(none, Generator::Lsfg, false) == Blocked::MakoNotLoaded);
  expect("blocked: allowed through Xwayland, or outside gamescope, with MAKO in the game", blocked(b, Generator::MakoFg, true) == Blocked::No && blocked(c, Generator::Lsfg, true) == Blocked::No);
  /* (2.6.20) where the effects run: one layer, never vkDaedalus and vkBasalt together (they would apply them twice) */
  {
    for (int bits = 0; bits < 64; bits++) {
      EffectsInput fx;
      fx.inGame = bits & 1, fx.daedalusInstalled = bits & 2, fx.basaltInstalled = bits & 4, fx.daedalusOn = bits & 8, fx.daedalusRun = bits & 16,
      fx.basaltOn = bits & 32;
      const EffectsDecision e = effectsLayer(fx);
      seen++;
      const bool none = e.layer == EffectsLayer::None;
      expect("effects: in the viewer (the default) nothing goes in the game", fx.inGame || (none && !e.addEnable));
      expect("effects: only an installed layer", none || (e.layer == EffectsLayer::VkDaedalus ? fx.daedalusInstalled : fx.basaltInstalled));
      expect("effects: in the game whenever a layer is installed", !fx.inGame || !none || (!fx.daedalusInstalled && !fx.basaltInstalled));
      expect("effects: never vkDaedalus where the game already turns vkBasalt on", !(e.layer == EffectsLayer::VkDaedalus && fx.basaltOn && fx.basaltInstalled));
      expect("effects: the enable variable only where nothing else turns the layer on",
             !e.addEnable || (e.layer == EffectsLayer::VkDaedalus ? !fx.daedalusOn && !fx.daedalusRun : !fx.basaltOn));
    }
    EffectsInput fx;
    fx.inGame = true, fx.daedalusInstalled = true, fx.basaltInstalled = true;
    expect("effects: with both installed, vkDaedalus", effectsLayer(fx).layer == EffectsLayer::VkDaedalus && effectsLayer(fx).addEnable);
    fx.daedalusRun = true;
    expect("effects: with vkdaedalus-run, only its config", effectsLayer(fx).layer == EffectsLayer::VkDaedalus && !effectsLayer(fx).addEnable);
    fx.daedalusRun = false, fx.basaltOn = true;
    expect("effects: the game's own ENABLE_VKBASALT keeps vkBasalt, without a second enable", effectsLayer(fx).layer == EffectsLayer::VkBasalt && !effectsLayer(fx).addEnable);
    expect("effects: our config path is recognised, others are not",
           isEffectsLayerConfig("/home/a/.config/spatialhub/effects/layer/1091500.conf") && !isEffectsLayerConfig("/home/a/.config/vkBasalt/vkBasalt.conf") &&
               !isEffectsLayerConfig("/home/a/.config/spatialhub/effects/layer/sub/x.conf") && !isEffectsLayerConfig("/home/a/.config/spatialhub/effects/layer/.conf"));
    const std::string cfg = "/home/a/.config/spatialhub/effects/layer/1091500.conf";
    expect("launched: effects in vkDaedalus", launched({{"ENABLE_VKDAEDALUS", "1"}, {"VKDAEDALUS_CONFIG_FILE", cfg}}).effectsInGame);
    expect("launched: effects in vkBasalt", launched({{"ENABLE_VKBASALT", "1"}, {"VKBASALT_CONFIG_FILE", cfg}}).effectsInGame);
    expect("launched: vkdaedalus-run turns it on by itself", launched({{"VKDAEDALUS_RUN", "1"}, {"VKDAEDALUS_CONFIG_FILE", cfg}}).effectsInGame);
    expect("launched: not with the layer off, nor without our config, nor with the config alone",
           !launched({{"ENABLE_VKDAEDALUS", "1"}, {"DISABLE_VKDAEDALUS", "1"}, {"VKDAEDALUS_CONFIG_FILE", cfg}}).effectsInGame &&
               !launched({{"ENABLE_VKDAEDALUS", "1"}, {"VKDAEDALUS_CONFIG_FILE", "/home/a/.config/vkdaedalus/vkdaedalus.conf"}}).effectsInGame &&
               !launched({{"VKBASALT_CONFIG_FILE", cfg}}).effectsInGame && !a.effectsInGame);
  }
  std::printf("launch: %d combinations, %s\n", seen, bad ? "FAILED" : "ok");
  return bad ? 1 : 0;
}

/* ---- (2.7.15) a ribbed sweater and a fast hand: what ghosted in Rodolfo's video at x2 and up ----
   A knit of fine vertical ribs that drifts slowly (the body breathing), and over it a hand whose palm crosses fast and
   whose four fingers flex on their own (non-rigid). `time` in source frames (24 fps); sizes follow the height. `mask`, if
   given, gets 1 where the hand is. `period`: the ribs' spacing in pixels at 1080 rows */
Frame ribScene(int w, int h, float time, float period, std::vector<uint8_t> *mask = nullptr) {
  Frame f((size_t)w * h * 4);
  if (mask) mask->assign((size_t)w * h, 0);
  const float s = (float)h / 1080.0f, pi = 3.14159265f;
  const float panX = 1.6f * s * time + 3.0f * s * std::sin(2 * pi * time / 31.0f), panY = 0.6f * s * time;
  const float cx = 0.5f * w + 0.12f * w * std::sin(2 * pi * time / 20.0f), cy = 0.62f * h + 0.05f * h * std::sin(2 * pi * time / 13.0f);
  const float rx = 0.09f * h, ry = 0.065f * h, len = 0.11f * h, half = 0.017f * h;
  float bx[4], by[4], dx[4], dy[4];
  const float base = -0.3f + 0.35f * std::sin(2 * pi * time / 9.0f);
  for (int i = 0; i < 4; i++) {
    const float a = base + ((float)i - 1.5f) * 0.32f, phi = a + 0.45f * std::sin(2 * pi * time / 7.0f + (float)i * 1.3f);
    bx[i] = cx + 0.8f * rx * std::cos(a), by[i] = cy + 0.8f * ry * std::sin(a);
    dx[i] = std::cos(phi), dy[i] = std::sin(phi);
  }
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const float px = x + 0.5f, py = y + 0.5f;
      bool hand = ((px - cx) * (px - cx)) / (rx * rx) + ((py - cy) * (py - cy)) / (ry * ry) < 1.0f;
      float shade = 1.0f;
      for (int i = 0; i < 4 && !hand; i++) {
        const float qx = px - bx[i], qy = py - by[i];
        const float along = std::max(0.0f, std::min(len, qx * dx[i] + qy * dy[i]));
        const float ex = qx - along * dx[i], ey = qy - along * dy[i];
        const float d2 = ex * ex + ey * ey;
        if (d2 < half * half) hand = true, shade = 0.8f + 0.2f * std::sqrt(1.0f - d2 / (half * half));
      }
      float r, g, b;
      if (hand) {
        /* skin, in the hand's own frame (it moves with the palm) */
        const float v = texture((px - cx) / s * 2 + 300, (py - cy) / s * 2 + 300, 41);
        r = (0.80f + 0.15f * v) * shade, g = (0.58f + 0.12f * v) * shade, b = (0.52f + 0.10f * v) * shade;
      } else {
        const float u = (px + panX) / s, v2 = (py + panY) / s;
        const float rib = 0.5f + 0.5f * std::cos(2 * pi * u / period);
        const float knit = 0.8f + 0.4f * noise(u / 2.5f, v2 / 2.5f, 7) * (0.5f + 0.5f * noise(u / 9.0f, v2 / 40.0f, 9));
        const float l = (0.25f + 0.65f * std::pow(rib, 0.8f)) * knit;
        r = 0.30f * l + 0.05f, g = 0.42f * l + 0.06f, b = 0.95f * l + 0.08f;
      }
      uint8_t *p = &f[((size_t)y * w + x) * 4];
      p[0] = (uint8_t)std::lround(std::min(1.0f, r) * 255), p[1] = (uint8_t)std::lround(std::min(1.0f, g) * 255);
      p[2] = (uint8_t)std::lround(std::min(1.0f, b) * 255), p[3] = 255;
      if (mask && hand) (*mask)[(size_t)y * w + x] = 1;
    }
  return f;
}
/* the mask grown by `r` pixels (a square), cheaply: rows then columns */
std::vector<uint8_t> grown(const std::vector<uint8_t> &m, int w, int h, int r) {
  std::vector<uint8_t> a(m.size(), 0), b(m.size(), 0);
  for (int y = 0; y < h; y++) {
    int last = -1000000;
    for (int x = 0; x < w; x++) if (m[(size_t)y * w + x]) last = x; else if (x - last <= r) a[(size_t)y * w + x] = 1;
    last = 1000000;
    for (int x = w - 1; x >= 0; x--) { if (m[(size_t)y * w + x]) { last = x; a[(size_t)y * w + x] = 1; } else if (last - x <= r) a[(size_t)y * w + x] = 1; }
  }
  for (int x = 0; x < w; x++) {
    int last = -1000000;
    for (int y = 0; y < h; y++) if (a[(size_t)y * w + x]) last = y, b[(size_t)y * w + x] = 1; else if (y - last <= r) b[(size_t)y * w + x] = 1;
    last = 1000000;
    for (int y = h - 1; y >= 0; y--) if (a[(size_t)y * w + x]) last = y; else if (last - y <= r) b[(size_t)y * w + x] = 1;
  }
  return b;
}
/* PSNR and the share of pixels off by more than 40 (of 255, any channel) where `m` is `want` */
struct Region {
  double psnr = 0.0, off = 0.0;
};
Region region(const Frame &a, const Frame &b, const std::vector<uint8_t> &m, uint8_t want) {
  double sum = 0.0;
  size_t n = 0, bad = 0;
  for (size_t i = 0; i < m.size(); i++) {
    if (m[i] != want) continue;
    int worst = 0;
    for (int c = 0; c < 3; c++) {
      const int d = (int)a[i * 4 + c] - (int)b[i * 4 + c];
      sum += (double)d * d, worst = std::max(worst, std::abs(d));
    }
    n++, bad += worst > 40;
  }
  Region r;
  const double mse = sum / (double)std::max<size_t>(n * 3, 1);
  r.psnr = mse <= 1e-9 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mse);
  r.off = n ? (double)bad / (double)n : 0.0;
  return r;
}
/* a crop of several frames side by side, as one PNG */
void crops(const std::string &path, const std::vector<const Frame *> &frames, int w, int x0, int y0, int cw, int ch) {
  Frame out((size_t)cw * frames.size() * ch * 4);
  for (size_t k = 0; k < frames.size(); k++)
    for (int y = 0; y < ch; y++)
      std::memcpy(&out[(((size_t)y * cw * frames.size()) + k * cw) * 4], &(*frames[k])[(((size_t)(y0 + y) * w) + x0) * 4], (size_t)cw * 4);
  savePng(path, out.data(), cw * (int)frames.size(), ch);
}

/* weft_test ribs WIDTH HEIGHT OUTDIR [PERIOD PAIRS]: x2, x4 and x6 between consecutive source frames of ribScene, each
   generated frame against the scene drawn at its moment, apart over the hand (grown by 16 px over the hand in the two real
   frames and the true one) and over the ribs (the rest). Next to it the plain blend and the nearest real frame (what the
   screen shows with no generation). And the flow over the ribs: the share of texels whose horizontal motion is off by more
   than a third of a rib from the true drift (a vector that took the wrong rib) */
int ribs(int w, int h, const std::string &out, float period, int pairs) {
  Bench bench;
  bench.start(w, h, false, 5);
  const float s = (float)h / 1080.0f;
  const int mults[3] = {2, 4, 6};
  for (int mi = 0; mi < 3; mi++) {
    const int mult = mults[mi];
    double hand = 0, handOff = 0, rib = 0, ribOff = 0, handBlend = 0, handBlendOff = 0, handNear = 0, ribBlend = 0, ms = 0;
    int n = 0;
    for (int j = 0; j < pairs; j++) {
      std::vector<uint8_t> ma, mb;
      const Frame a = ribScene(w, h, (float)j, period, &ma), b = ribScene(w, h, (float)j + 1, period, &mb);
      double took = 0.0;
      const std::vector<Frame> made = bench.batch(a, b, mult, mi == 0 && j == 0 ? 12 : 1, &took);
      ms += took;
      for (int k = 1; k < mult; k++) {
        const float t = (float)k / (float)mult;
        std::vector<uint8_t> mt;
        const Frame truth = ribScene(w, h, (float)j + t, period, &mt);
        for (size_t i = 0; i < mt.size(); i++) mt[i] = mt[i] | ma[i] | mb[i];
        const std::vector<uint8_t> m = grown(mt, w, h, (int)(16 * s));
        const Frame plain = blendAt(a, b, t);
        const Region gh = region(made[(size_t)k - 1], truth, m, 1), gr = region(made[(size_t)k - 1], truth, m, 0);
        const Region bh = region(plain, truth, m, 1), br = region(plain, truth, m, 0);
        const Region nh = region(t < 0.5f ? a : b, truth, m, 1);
        hand += gh.psnr, handOff += gh.off, rib += gr.psnr, ribOff += gr.off, handBlend += bh.psnr, handBlendOff += bh.off, ribBlend += br.psnr, handNear += nh.psnr;
        n++;
        if ((mult == 2 && (j == 0 || j == pairs / 2)) || (j == pairs / 2 && k == 1)) {
          char name[96];
          std::snprintf(name, sizeof name, "/x%d-t%d-of-%d-pair%d.png", mult, k, mult, j);
          const int cw = (int)(0.42f * h), ch = (int)(0.36f * h);
          const float cx = 0.5f * w + 0.12f * w * std::sin(2 * 3.14159265f * ((float)j + t) / 20.0f);
          const int x0 = std::max(0, std::min(w - cw, (int)cx - cw / 2)), y0 = std::max(0, std::min(h - ch, (int)(0.62f * h) - ch / 2));
          crops(out + name, {&a, &truth, &made[(size_t)k - 1], &plain, &b}, w, x0, y0, cw, ch);
        }
      }
    }
    std::printf("x%d over %d pairs (%d generated): batch %.3f ms · hand %.2f dB, %.1f %% off (blend %.2f dB, %.1f %% off; nearest real %.2f dB) · ribs %.2f dB, %.2f %% off (blend %.2f dB)\n",
                mult, pairs, n, ms / pairs, hand / n, 100 * handOff / n, handBlend / n, 100 * handBlendOff / n, handNear / n, rib / n, 100 * ribOff / n, ribBlend / n);
  }
  /* the flow over the ribs */
  double wrong = 0.0, total = 0.0;
  std::vector<float> found;
  float firstTruth = 0.0f;
  for (int j = 0; j < pairs; j++) {
    std::vector<uint8_t> ma, mb;
    const Frame a = ribScene(w, h, (float)j, period, &ma), b = ribScene(w, h, (float)j + 1, period, &mb);
    const std::vector<float> flow = bench.flowBetween(a, b);
    const int fw = bench.fg.flowWidth(), fh = bench.fg.flowHeight();
    const float pi = 3.14159265f;
    auto pan = [&](float t) { return 1.6f * s * t + 3.0f * s * std::sin(2 * pi * t / 31.0f); };
    /* the ribs drift left by pan's growth: a texel of a goes to x - dpan in b */
    const float truthX = -(pan((float)j + 1) - pan((float)j)) * (float)fw / (float)w;
    const float ribTexels = period * s * (float)fw / (float)w;
    if (j == 0) firstTruth = truthX;
    const std::vector<uint8_t> m = grown(ma, w, h, (int)(40 * s)), m2 = grown(mb, w, h, (int)(40 * s));
    for (int y = 0; y < fh; y++)
      for (int x = 0; x < fw; x++) {
        const size_t at = (size_t)((y + 0.5f) * h / fh) * w + (size_t)((x + 0.5f) * w / fw);
        if (m[at] || m2[at]) continue;
        total++;
        const float fx = flow[((size_t)y * fw + x) * 4];
        if (std::fabs(fx - truthX) > ribTexels / 3.0f) wrong++;
        if (j == 0) found.push_back(fx);
      }
  }
  std::sort(found.begin(), found.end());
  if (!found.empty())
    std::printf("first pair, horizontal flow over the ribs: true %.2f texels, measured 10th/50th/90th percentile %.2f / %.2f / %.2f\n", firstTruth,
                found[found.size() / 10], found[found.size() / 2], found[found.size() * 9 / 10]);
  std::printf("flow over the ribs: %.2f %% of texels off by more than a third of a rib (a rib is %.1f texels at the analysis size)\n",
              100.0 * wrong / std::max(1.0, total), period * s * (float)bench.fg.flowWidth() / (float)w);
  bench.saveFlow(out + "/flow.png");
  bench.times();
  return 0;
}
}  // namespace

int main(int argc, char **argv) {
  const std::string mode = argc > 1 ? argv[1] : "";
  if (mode == "pacing") return pacing();
  if (mode == "launch") return launch();
  if (mode == "route") return route();
  if (mode == "profile") {
    weftprofile::Game g;
    g.selected = true, g.on = false, g.multiplier = 3, g.justInTime = true, g.target = 2;
    bool ok = weftprofile::store("Game-Win64-Shipping.exe", g) && weftprofile::store("Other.exe", weftprofile::Game{});
    const weftprofile::Game back = weftprofile::of("Game-Win64-Shipping.exe");
    ok = ok && back.selected && !back.on && back.multiplier == 3 && back.justInTime && !back.mailbox && back.target == 2;
    /* MAKO stays out of a game whose model is Weft, on or off; it does not of one that went back to MAKO's. (2.7.5) A game never
       seen gets Weft in x0, unless MAKO already generates in it; a written line rules over MAKO's profile */
    const weftprofile::Game unseen = weftprofile::of("Unseen.exe");
    ok = ok && weftprofile::makoStaysOut("Game-Win64-Shipping.exe") && !weftprofile::makoStaysOut("Other.exe") && weftprofile::makoStaysOut("Unseen.exe") &&
         weftprofile::makoStaysOut("") && unseen.selected && !unseen.on && !unseen.stored && back.stored && !weftprofile::makoStaysOut("Unseen.exe", true) &&
         weftprofile::makoStaysOut("Game-Win64-Shipping.exe", true);
    g.selected = false, g.on = true;
    ok = ok && weftprofile::store("Game-Win64-Shipping.exe", g) && !weftprofile::makoStaysOut("Game-Win64-Shipping.exe") &&
         weftprofile::of("Game-Win64-Shipping.exe").multiplier == 3;
    std::printf("profile (%s): %s\n", weftprofile::path().c_str(), ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
  }
  if (mode == "share") return share();
  if ((mode == "viewer" || mode == "offload") && argc >= 4)
    return viewer(std::atoi(argv[2]), std::atoi(argv[3]), argc > 4 ? std::atof(argv[4]) : 75.0, argc > 5 ? std::atof(argv[5]) : 30.0, mode == "offload");
  if (mode == "png" && argc >= 5) {
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    for (int i = 4; i < argc; i++) {
      const std::string path = argv[i];
      const Frame f = load(path, w, h);
      savePng((path.size() > 5 && path.substr(path.size() - 5) == ".rgba" ? path.substr(0, path.size() - 5) : path) + ".png", f.data(), w, h);
    }
    return 0;
  }
  if (mode == "compare" && argc >= 6) {
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    const Frame a = load(argv[4], w, h), b = load(argv[5], w, h);
    std::printf("PSNR %.2f dB · SSIM %.4f\n", psnr(a, b), ssim(a, b, w, h));
    return 0;
  }
  if (mode == "synth" && argc >= 5) {
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    const std::string out = argv[4];
    const char *wantDepth = std::getenv("WEFT_DEPTH");
    const bool guided = wantDepth && std::atoi(wantDepth) != 0;
    Bench bench;
    bench.start(w, h, guided);
    Frame depthA, depthTruth, depthB, depthOwn;
    const Frame a = scene(w, h, 0.0f, &depthA), truth = scene(w, h, 1.0f, &depthTruth), b = scene(w, h, 2.0f, &depthB);
    const Frame own = bench.middle(a, b, 30, &depthA, &depthB, &depthOwn), plain = blend(a, b);
    keep(out + "/a", a, w, h), keep(out + "/b", b, w, h), keep(out + "/truth", truth, w, h), keep(out + "/own", own, w, h), keep(out + "/blend", plain, w, h);
    bench.saveFlow(out + "/flow.png");
    std::printf("Weft: PSNR %.2f dB · SSIM %.4f\n", psnr(own, truth), ssim(own, truth, w, h));
    std::printf("plain blend:   PSNR %.2f dB · SSIM %.4f\n", psnr(plain, truth), ssim(plain, truth, w, h));
    if (!depthOwn.empty()) {
      /* the generated frame's depth map: Weft's, against using the newest real frame's as it is (what a viewer without this does) */
      keep(out + "/depth-own", depthOwn, w, h), keep(out + "/depth-truth", depthTruth, w, h);
      std::printf("depth map of the generated frame: Weft's PSNR %.2f dB · the newest real frame's %.2f dB · the two blended %.2f dB\n",
                  psnr(depthOwn, depthTruth), psnr(depthB, depthTruth), psnr(blend(depthA, depthB), depthTruth));
    }
    bench.times();
    return 0;
  }
  if (mode == "ribs" && argc >= 5)
    return ribs(std::atoi(argv[2]), std::atoi(argv[3]), argv[4], argc > 5 ? (float)std::atof(argv[5]) : 26.0f, argc > 6 ? std::atoi(argv[6]) : 8);
  if (mode == "multi" && argc >= 5) {
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    const std::string out = argv[4];
    const float span = argc > 5 ? (float)std::atof(argv[5]) : 2.0f;
    Bench bench;
    bench.start(w, h, false, 5);
    const Frame a = scene(w, h, 0.0f), b = scene(w, h, span);
    double worstOwn = 99.0, sumOwn = 0.0, sumBlend = 0.0;
    int frames = 0;
    for (int mult = 2; mult <= 6; mult++) {
      double ms = 0.0;
      const std::vector<Frame> made = bench.batch(a, b, mult, 12, &ms);
      std::printf("x%d: batch of %d generated %.2f ms (%.3f each) ·", mult, mult - 1, ms, ms / (mult - 1));
      for (int k = 1; k < mult; k++) {
        const Frame truth = scene(w, h, span * (float)k / (float)mult);
        const Frame plain = blendAt(a, b, (float)k / (float)mult);
        const double own = psnr(made[(size_t)k - 1], truth), flat = psnr(plain, truth);
        std::printf(" t=%d/%d %.2f dB (SSIM %.4f, blend %.2f)", k, mult, own, ssim(made[(size_t)k - 1], truth, w, h), flat);
        worstOwn = std::min(worstOwn, own), sumOwn += own, sumBlend += flat, frames++;
        if (mult == 6) {
          char name[64];
          std::snprintf(name, sizeof name, "/x6-%d", k);
          keep(out + name, made[(size_t)k - 1], w, h), keep(out + name + "-truth", truth, w, h);
        }
      }
      std::printf("\n");
    }
    std::printf("mean over %d generated frames: Weft %.2f dB, plain blend %.2f dB · the worst %.2f dB\n", frames, sumOwn / frames, sumBlend / frames, worstOwn);
    bench.saveFlow(out + "/flow.png");
    bench.times();
    return 0;
  }
  if (mode == "carry" && argc >= 6) {
    const std::string raw = argv[2];
    const int frames = std::atoi(argv[3]), w = std::atoi(argv[4]), h = std::atoi(argv[5]);
    Bench bench;
    bench.start(w, h);
    const int fw = bench.fg.flowWidth(), fh = bench.fg.flowHeight();
    auto path = [&](int i) {
      char name[600];
      std::snprintf(name, sizeof name, "%s/%03d.rgba", raw.c_str(), i);
      return std::string(name);
    };
    double sumCarried = 0, sumStill = 0, sumWorse = 0, sumSpeed = 0;
    int n = 0;
    Frame before = load(path(1), w, h);
    for (int i = 2; i <= frames; i++, n++) {
      const Frame now = load(path(i), w, h);
      const std::vector<float> flow = bench.flowBetween(before, now);
      double carried = 0, still = 0, speed = 0;
      long worse = 0;
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          /* this texel's flow (the nearest of the flow's own grid), in parts of the picture, as the pass uses it */
          const int fx = std::min(fw - 1, x * fw / w), fy = std::min(fh - 1, y * fh / h);
          const float *f = &flow[((size_t)fy * fw + fx) * 4];
          const float px = (float)x + f[2] * (float)w / (float)fw, py = (float)y + f[3] * (float)h / (float)fh;
          speed += std::sqrt(f[2] * f[2] + f[3] * f[3]) * (double)w / fw;
          const float cx = std::min((float)w - 1.001f, std::max(0.0f, px)), cy = std::min((float)h - 1.001f, std::max(0.0f, py));
          const int x0 = (int)cx, y0 = (int)cy;
          const float ax = cx - (float)x0, ay = cy - (float)y0;
          double dc = 0, ds = 0;
          for (int k = 0; k < 3; k++) {
            const auto at = [&](int xx, int yy) { return (float)before[((size_t)yy * w + xx) * 4 + (size_t)k]; };
            const float was = (at(x0, y0) * (1 - ax) + at(x0 + 1, y0) * ax) * (1 - ay) + (at(x0, y0 + 1) * (1 - ax) + at(x0 + 1, y0 + 1) * ax) * ay;
            const float is = (float)now[((size_t)y * w + x) * 4 + (size_t)k];
            dc += std::fabs(was - is), ds += std::fabs((float)before[((size_t)y * w + x) * 4 + (size_t)k] - is);
          }
          carried += dc / 3, still += ds / 3;
          if (dc > ds + 3.0) worse++;
        }
      const double pixels = (double)w * h;
      std::printf("frames %03d-%03d: carried along the flow %.3f · not carried %.3f (of 255) · worse than still on %.2f %% of the texels · mean speed %.2f texels\n", i - 1, i,
                  carried / pixels, still / pixels, 100.0 * (double)worse / pixels, speed / pixels);
      sumCarried += carried / pixels, sumStill += still / pixels, sumWorse += 100.0 * (double)worse / pixels, sumSpeed += speed / pixels;
      before = now;
    }
    if (n == 0) die("not enough frames");
    std::printf("mean of %d pairs: carried along the flow %.3f · not carried %.3f (of 255) · worse than still on %.2f %% of the texels · mean speed %.2f texels\n", n,
                sumCarried / n, sumStill / n, sumWorse / n, sumSpeed / n);
    bench.times();
    return 0;
  }
  if (mode == "clip" && argc >= 7) {
    const std::string raw = argv[2], out = argv[6];
    const int frames = std::atoi(argv[3]), w = std::atoi(argv[4]), h = std::atoi(argv[5]);
    const int saveFrom = argc > 7 ? std::atoi(argv[7]) : 2, saveCount = argc > 8 ? std::atoi(argv[8]) : 1;
    Bench bench;
    bench.start(w, h);
    auto path = [&](int i) {
      char name[600];
      std::snprintf(name, sizeof name, "%s/%03d.rgba", raw.c_str(), i);
      return std::string(name);
    };
    double ownP = 0, ownS = 0, plainP = 0, plainS = 0;
    int n = 0, saved = 0;
    for (int i = 2; i + 1 <= frames; i += 2, n++) {
      const Frame a = load(path(i - 1), w, h), truth = load(path(i), w, h), b = load(path(i + 1), w, h);
      const Frame own = bench.middle(a, b, 4), plain = blend(a, b);
      const double p = psnr(own, truth), s = ssim(own, truth, w, h), pp = psnr(plain, truth), ps = ssim(plain, truth, w, h);
      std::printf("frame %03d: Weft %.2f dB %.4f · plain blend %.2f dB %.4f\n", i, p, s, pp, ps);
      ownP += p, ownS += s, plainP += pp, plainS += ps;
      if (i >= saveFrom && saved < saveCount) {
        const std::string tag = out + "/" + std::to_string(i);
        keep(tag + "-a", a, w, h), keep(tag + "-b", b, w, h), keep(tag + "-truth", truth, w, h), keep(tag + "-own", own, w, h), keep(tag + "-blend", plain, w, h);
        bench.saveFlow(tag + "-flow.png");
        saved++;
      }
    }
    if (n == 0) die("not enough frames");
    std::printf("mean of %d: Weft PSNR %.2f dB · SSIM %.4f | plain blend PSNR %.2f dB · SSIM %.4f\n", n, ownP / n, ownS / n, plainP / n, plainS / n);
    bench.times();
    return 0;
  }
  die("usage: weft_test synth W H OUTDIR | clip RAWDIR FRAMES W H OUTDIR [SAVE_FROM SAVE_COUNT] | compare W H A.rgba B.rgba | png W H FILE.rgba... | viewer W H [HZ FPS] | pacing");
}
