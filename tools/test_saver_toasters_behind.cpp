/* test_saver_toasters_behind.cpp — (3.0.52) with «Tus ventanas» behind, the toasters stay behind the windows in Full 3D, the nearest ones too.
   Rodolfo: «background toasters still showing in front, just transparent». The screen saver's own pass (src/scene_pass.h) draws the toasters
   for the left eye on a device with no surface, with a window box in its block as the desktop gives it (vkview.cpp); then each point is put
   over a desktop as the weave does (weave.frag, scene()): the window seen by that eye where its depth puts it, and the scene's colour cut by
   how near it is. No point of a toaster may be left over the window, and some must be seen beside it. The same for the retro toasters,
   which the drawing itself paints (retro.frag, with `-` for the solids).

     ninja -C BUILD test_saver_toasters_behind && BUILD/test_saver_toasters_behind SCENES/2/toast.spv SCENES/2/toast.mesh [PICTURES_DIR [FRAME]]
     BUILD/test_saver_toasters_behind SCENES/2/retro.spv - [PICTURES_DIR [FRAME]]

   SCENES is the plugins repository's backgrounds/scenes. With a folder it leaves there what the left eye sees at the frame with the most
   toaster over the window (or at FRAME), and says which frame that was. Uses the card: not with a game running. */
#include "glutil.h"
#include "meshes.h"
#include "scene_pass.h"
#include "toasters.h"
#include "vkdev.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {
[[noreturn]] void die(const std::string &why) {
  std::fprintf(stderr, "test_saver_toasters_behind: %s\n", why.c_str());
  std::exit(2);
}
std::string readAll(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

constexpr int W = 1920, H = 1080;
constexpr double kGain = 9.98 / 3840.0 / 0.78, kPlane = 0.78;   /* as the desktop sets the converter (test_saver_backdrop.cpp) */
constexpr float kEye = -1.0f;                                    /* the left eye */
/* the window, in widths of the screen, and how near it is: a big one that does not have the focus (desk3d::behind(1)) */
constexpr float kBox[4] = {0.12f, 0.05f, 0.76f, 0.40f}, kNear = 0.50f;
double shiftAt(double d) { return (d - kPlane) * kGain; }

void barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = b.dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;
  b.oldLayout = from, b.newLayout = to, b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}

/* the desktop: a dark wallpaper and the window, light with a title bar and lines of text */
bool inWindow(double u, double v) { return u >= kBox[0] && u < kBox[0] + kBox[2] && v >= kBox[1] && v < kBox[1] + kBox[3]; }
void desktopAt(double u, double v, uint8_t *p) {
  if (inWindow(u, v)) {
    const double y = (v - kBox[1]) * W;
    const bool bar = y < 34, text = y > 70 && std::fmod(y, 38.0) < 12 && u > kBox[0] + 0.03 && u < kBox[0] + 0.03 + 0.45 + 0.2 * std::sin(y);
    const uint8_t g = bar ? 200 : text ? 175 : 236;
    p[0] = g, p[1] = g, p[2] = (uint8_t)std::min(255, g + 8);
  } else {
    p[0] = 14, p[1] = 24, p[2] = 44;
  }
  p[3] = 255;
}

struct Bench {
  VkDev dev;
  ScenePass pass;
  VkImg colour, near, back;
  VkBuffer read = VK_NULL_HANDLE;
  VkDeviceMemory readMem = VK_NULL_HANDLE;

  void open(const std::string &spv, const meshes::File &solids) {
    std::string err;
    if (!dev.init({}, &err) || !dev.createDevice({}, VK_NULL_HANDLE, &err)) die(err);
    const VkImageUsageFlags use = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (!dev.createImage(W, H, VK_FORMAT_R8G8B8A8_UNORM, use, colour, &err) || !dev.createImage(W, H, VK_FORMAT_R8G8B8A8_UNORM, use, near, &err) ||
        !dev.createBuffer((VkDeviceSize)W * H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, read, readMem, &err))
      die(err);
    /* the desktop, which the toasters' chrome reflects */
    std::vector<uint8_t> px((size_t)W * H * 4);
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) desktopAt((x + 0.5) / W, (y + 0.5) / W, &px[((size_t)y * W + x) * 4]);
    if (!dev.createImage(W, H, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, back, &err)) die(err);
    void *p = nullptr;
    if (vkMapMemory(dev.device(), readMem, 0, VK_WHOLE_SIZE, 0, &p) != VK_SUCCESS) die("memory");
    std::memcpy(p, px.data(), px.size());
    vkUnmapMemory(dev.device(), readMem);
    VkCommandBuffer cb = dev.beginOneTime(&err);
    if (!cb) die(err);
    barrier(cb, back.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy r{};
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, r.imageExtent = {(uint32_t)W, (uint32_t)H, 1};
    vkCmdCopyBufferToImage(cb, read, back.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
    barrier(cb, back.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    if (!dev.endOneTime(cb, &err)) die(err);
    if (!pass.init(dev, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, 1, &err)) die(err);
    const std::string bytes = readAll(spv);
    if (bytes.size() < 20 || bytes.size() % 4) die("not a drawing: " + spv);
    std::vector<uint32_t> words(bytes.size() / 4);
    std::memcpy(words.data(), bytes.data(), bytes.size());
    const bool any = !solids.parts.empty();
    if (!pass.setShader(words.data(), words.size(), &err, any ? &solids : nullptr) || (any && !pass.ensureDepth(W, H, &err))) die(err);
  }
  std::vector<uint8_t> take(const VkImg &img) {
    std::string err;
    VkCommandBuffer cb = dev.beginOneTime(&err);
    if (!cb) die(err);
    barrier(cb, img.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy r{};
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, r.imageExtent = {(uint32_t)W, (uint32_t)H, 1};
    vkCmdCopyImageToBuffer(cb, img.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, read, 1, &r);
    barrier(cb, img.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    if (!dev.endOneTime(cb, &err)) die(err);
    std::vector<uint8_t> out((size_t)W * H * 4);
    void *p = nullptr;
    if (vkMapMemory(dev.device(), readMem, 0, VK_WHOLE_SIZE, 0, &p) != VK_SUCCESS) die("reading back");
    std::memcpy(out.data(), p, out.size());
    vkUnmapMemory(dev.device(), readMem);
    return out;
  }
  /* the left eye's scene, as vkweave.cpp drawSaver gives it: the window in the block, then an empty one */
  void draw(const std::vector<meshes::Draw> &solids, float seconds, std::vector<uint8_t> &c, std::vector<uint8_t> &n) {
    SceneBlock b;
    b.res[0] = W, b.res[1] = H, b.res[2] = (float)H / W, b.res[3] = seconds;
    b.how[0] = 1.0f, b.how[1] = 1.0f, b.how[2] = 1.0f, b.how[3] = kEye;
    b.shift[0] = (float)kGain, b.shift[1] = (float)kPlane, b.shift[2] = b.shift[3] = 1.0f;
    b.mode[0] = -1.0f, b.mode[1] = 0.0f, b.mode[2] = 1.0f;
    for (size_t k = 0; k < 24 * 4; k++) b.folk[k] = k % 4 == 2 ? -1.0f : 0.0f;
    std::copy(kBox, kBox + 4, b.box), b.near[0] = kNear;
    pass.set(0, b, back.view, back.view);
    std::string err;
    VkCommandBuffer cb = dev.beginOneTime(&err);
    if (!cb) die(err);
    VkRenderingAttachmentInfo att[2]{};
    for (int i = 0; i < 2; i++) {
      const VkImg &img = i == 0 ? colour : near;
      barrier(cb, img.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
      att[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
      att[i].imageView = img.view, att[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
      att[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, att[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {(uint32_t)W, (uint32_t)H}}, ri.layerCount = 1, ri.colorAttachmentCount = 2, ri.pColorAttachments = att;
    VkRenderingAttachmentInfo z{};
    if (pass.solid()) pass.beforeSolids(cb, att[0], z), ri.pDepthAttachment = &z;
    vkCmdBeginRendering(cb, &ri);
    const VkViewport vp{0.0f, 0.0f, (float)W, (float)H, 0.0f, 1.0f};
    const VkRect2D sc{{0, 0}, {(uint32_t)W, (uint32_t)H}};
    vkCmdSetViewport(cb, 0, 1, &vp), vkCmdSetScissor(cb, 0, 1, &sc);
    pass.draw(cb, 0, &solids, nullptr);
    vkCmdEndRendering(cb);
    if (!dev.endOneTime(cb, &err)) die(err);
    c = take(colour), n = take(near);
  }
  void close() {
    vkDeviceWaitIdle(dev.device());
    pass.destroy();
    for (VkImg *i : {&colour, &near, &back}) dev.destroyImg(*i);
    vkDestroyBuffer(dev.device(), read, nullptr), vkFreeMemory(dev.device(), readMem, nullptr);
  }
};

/* the weave's composition for one eye (weave.frag, scene()): the desktop point this eye sees and its depth, and the scene over it cut by
   how near it is. `over`: how much toaster is left where the window is seen */
std::vector<uint8_t> weave(const std::vector<uint8_t> &c, const std::vector<uint8_t> &n, double &over, long &beside) {
  std::vector<uint8_t> out((size_t)W * H * 4);
  over = 0, beside = 0;
  const double windowShift = kEye * shiftAt(kNear), wallShift = kEye * shiftAt(0.0);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      const double u = (x + 0.5) / W, v = (y + 0.5) / W;
      const bool window = inWindow(u + windowShift, v);
      const double depth = window ? kNear : 0.0;
      uint8_t desk[4];
      desktopAt(u + (window ? windowShift : wallShift), v, desk);
      const size_t k = ((size_t)y * W + x) * 4;
      const double d = n[k] / 255.0, e = std::clamp((depth - (d - 0.014)) / 0.018, 0.0, 1.0), cut = 1.0 - e * e * (3.0 - 2.0 * e);
      const double a = c[k + 3] / 255.0 * cut;
      for (int i = 0; i < 3; i++) out[k + i] = (uint8_t)std::lround(std::min(255.0, desk[i] * (1.0 - a) + c[k + i] * cut));
      out[k + 3] = 255;
      if (window) over += a;
      else if (a > 0.5) beside++;
    }
  return out;
}
}  // namespace

int main(int argc, char **argv) {
  if (argc < 3) die("usage: test_saver_toasters_behind toast.spv toast.mesh [PICTURES_DIR [FRAME]]");
  meshes::File solids;
  if (std::string(argv[2]) != "-" && !meshes::read(readAll(argv[2]), solids)) die(std::string("not the toasters: ") + argv[2]);
  const std::string dir = argc > 3 ? argv[3] : "";
  const int fixed = argc > 4 ? std::atoi(argv[4]) : -1;
  Bench bench;
  bench.open(argv[1], solids);
  toasters::Flight flight;
  double worstOver = 0, overAll = 0;
  long besideAll = 0;
  int worst = -1;
  std::vector<uint8_t> worstPicture;
  for (int f = 0; f < 60 * 50; f++) {
    flight.step(1.0f / 60.0f, 1.0f);
    if (f < 60 * 10 || f % 30 != 0) continue;   /* every half second, once they have come */
    std::vector<uint8_t> c, n;
    bench.draw(solids.parts.empty() ? std::vector<meshes::Draw>() : flight.draws(solids), f / 60.0f, c, n);
    double over = 0;
    long beside = 0;
    std::vector<uint8_t> picture = weave(c, n, over, beside);
    overAll += over, besideAll += beside;
    if (fixed >= 0 ? f == fixed : over > worstOver || worst < 0) worstOver = over, worst = f, worstPicture.swap(picture);
  }
  bench.close();
  std::printf("toaster left over the window: %.0f points in all (%.0f at frame %d); %ld points of toaster beside it\n", overAll, worstOver, worst, besideAll);
  if (!dir.empty() && !worstPicture.empty()) {
    const std::string path = dir + (solids.parts.empty() ? "/retro-left-eye.png" : "/toasters-left-eye.png");
    std::printf("%s %s (frame %d)\n", glPngSave(path, W, H, worstPicture.data()) ? "wrote" : "could not write", path.c_str(), worst);
  }
  const bool ok = overAll < 1.0 && besideAll > 1000;
  std::printf(ok ? "test_saver_toasters_behind: all passed\n" : "test_saver_toasters_behind: FAIL\n");
  return ok ? 0 : 1;
}
