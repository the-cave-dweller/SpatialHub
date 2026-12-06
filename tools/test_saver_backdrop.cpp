/* test_saver_backdrop.cpp — (2.6.27) a scene with the wallpaper's video behind it, as each eye sees it in Full 3D mode, without a window or a
   screen: the screen saver's own pass (src/scene_pass.h) on a device with no surface, with the numbers the desktop gives it.

   Rodolfo: «si puede mantener el relieve sin que choque el salvapantallas, mejor». With `mode.y` 2.25 (screensavers/head.glsl) the video
   keeps its relief in the wallpaper's band of depth and the scene's figures are drawn from kFigureFar on. Here a probe drawing
   (tools/saver_backdrop_probe.frag) puts a bar on each of the five layers; the «video» is a ruler whose colours say which column each point
   came from, and its map is far on the left and near on the right. It measures, in points of a 3840-wide screen, where each eye sees the
   video and each bar, and checks them against src/saver_media.h: the video's relief is there, the head moves it, and no part of the
   video is nearer than a bar.

     tools/test_saver_backdrop.sh BUILD_DIR [PICTURES_DIR]    compiles the probe and runs this; with a folder, it also leaves there what
                                                              each eye sees of a real scene over a picture with relief */
#include "glutil.h"
#include "saver_media.h"
#include "scene_pass.h"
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
int failures = 0;
void check(bool ok, const std::string &what) {
  if (!ok) ++failures;
  std::printf("%s  %s\n", ok ? "ok   " : "FAIL ", what.c_str());
}
[[noreturn]] void die(const std::string &why) {
  std::fprintf(stderr, "test_saver_backdrop: %s\n", why.c_str());
  std::exit(2);
}

constexpr int W = 3840, H = 2160;
/* as the desktop sets the converter (desk3d::gain(1.0) and desk3d::kPlane): the wallpaper at the panel's own limit inwards */
constexpr double kGain = 9.98 / 3840.0 / 0.78, kPlane = 0.78;
/* screensavers/head.glsl's shiftAt, without limits: how much what is that near shifts, in widths of the screen */
double shiftAt(double d) { return (d - kPlane) * kGain; }
/* the ruler: two triangles a quarter of their period apart say where a point is within 64 columns, to an eighth of a point */
constexpr int kPeriod = 64;
double triangle(double x) {
  const double t = std::fmod(std::fmod(x, kPeriod) + kPeriod, kPeriod);
  return 255.0 * (1.0 - std::fabs(t - kPeriod / 2.0) / (kPeriod / 2.0));
}

struct Bench {
  VkDev dev;
  ScenePass pass;
  VkImg colour, near, ruler, map, none;
  VkBuffer back = VK_NULL_HANDLE;
  VkDeviceMemory backMem = VK_NULL_HANDLE;

  static void barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = b.dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;
    b.oldLayout = from, b.newLayout = to, b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
  }
  void picture(const std::vector<uint8_t> &rgba, int w, int h, VkImg &out) {
    std::string err;
    VkBuffer b = VK_NULL_HANDLE;
    VkDeviceMemory m = VK_NULL_HANDLE;
    if (!dev.createImage(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT, out, &err) ||
        !dev.createBuffer(rgba.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, b, m, &err))
      die(err);
    void *p = nullptr;
    if (vkMapMemory(dev.device(), m, 0, VK_WHOLE_SIZE, 0, &p) != VK_SUCCESS) die("the picture's memory");
    std::memcpy(p, rgba.data(), rgba.size());
    vkUnmapMemory(dev.device(), m);
    VkCommandBuffer cb = dev.beginOneTime(&err);
    if (!cb) die(err);
    barrier(cb, out.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy r{};
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, r.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(cb, b, out.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
    barrier(cb, out.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    if (!dev.endOneTime(cb, &err)) die(err);
    vkDestroyBuffer(dev.device(), b, nullptr), vkFreeMemory(dev.device(), m, nullptr);
  }
  void open() {
    std::string err;
    if (!dev.init({}, &err) || !dev.createDevice({}, VK_NULL_HANDLE, &err)) die(err);
    const VkImageUsageFlags use = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!dev.createImage(W, H, VK_FORMAT_R8G8B8A8_UNORM, use, colour, &err) || !dev.createImage(W, H, VK_FORMAT_R8G8B8A8_UNORM, use, near, &err) ||
        !dev.createBuffer((VkDeviceSize)W * H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, back, backMem, &err))
      die(err);
    /* the ruler, as large as the screen so that a column of it is a point of the screen */
    std::vector<uint8_t> px((size_t)W * H * 4);
    for (int x = 0; x < W; ++x) {
      const uint8_t g = (uint8_t)std::lround(triangle(x)), b = (uint8_t)std::lround(triangle(x + kPeriod / 4.0));
      for (int y = 0; y < H; ++y) {
        uint8_t *p = &px[((size_t)y * W + x) * 4];
        p[0] = 40, p[1] = g, p[2] = b, p[3] = 255;
      }
    }
    picture(px, W, H, ruler);
    /* its map: the farthest on the left third, the nearest on the right one, and a slope between them */
    const int mw = 256, mh = 16;
    std::vector<uint8_t> depth((size_t)mw * mh * 4);
    for (int x = 0; x < mw; ++x) {
      const double u = (x + 0.5) / mw;
      const uint8_t v = (uint8_t)std::lround(255.0 * std::clamp((u - 1.0 / 3.0) * 3.0, 0.0, 1.0));
      for (int y = 0; y < mh; ++y) std::memset(&depth[((size_t)y * mw + x) * 4], v, 4);
    }
    picture(depth, mw, mh, map);
    picture({0, 0, 0, 255}, 1, 1, none);
    if (!pass.init(dev, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, 2, &err)) die(err);
  }
  void drawing(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (bytes.size() < 20 || bytes.size() % 4) die("not a drawing: " + path);
    std::vector<uint32_t> words(bytes.size() / 4);
    std::memcpy(words.data(), bytes.data(), bytes.size());
    std::string err;
    vkDeviceWaitIdle(dev.device());
    if (!pass.setShader(words.data(), words.size(), &err)) die(err);
  }
  /* what one eye sees: `eye` is how.w (-1 the left one, 1 the right one, and the head's move added to it), `behind` is mode.y */
  std::vector<uint8_t> eye(float eye, float behind, const VkImg &depth, const VkImg &video, float seconds = 3.0f) {
    SceneBlock b;
    b.res[0] = W, b.res[1] = H, b.res[2] = (float)H / W, b.res[3] = seconds;
    b.how[0] = 1.0f, b.how[1] = 1.0f, b.how[2] = 1.0f, b.how[3] = eye;
    b.shift[0] = (float)kGain, b.shift[1] = (float)kPlane, b.shift[2] = b.shift[3] = 1.0f;
    b.mode[0] = eye == 0.0f ? 0.0f : eye < 0.0f ? -1.0f : -2.0f, b.mode[1] = behind, b.mode[2] = 1.0f;
    for (size_t k = 0; k < 24 * 4; k++) b.folk[k] = k % 4 == 2 ? -1.0f : 0.0f;
    pass.set(0, b, depth.view, video.view);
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
    vkCmdBeginRendering(cb, &ri);
    const VkViewport vp{0.0f, 0.0f, (float)W, (float)H, 0.0f, 1.0f};
    const VkRect2D sc{{0, 0}, {(uint32_t)W, (uint32_t)H}};
    vkCmdSetViewport(cb, 0, 1, &vp), vkCmdSetScissor(cb, 0, 1, &sc);
    pass.draw(cb, 0);
    vkCmdEndRendering(cb);
    barrier(cb, colour.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy r{};
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, r.imageExtent = {(uint32_t)W, (uint32_t)H, 1};
    vkCmdCopyImageToBuffer(cb, colour.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, back, 1, &r);
    if (!dev.endOneTime(cb, &err)) die(err);
    std::vector<uint8_t> out((size_t)W * H * 4);
    void *p = nullptr;
    if (vkMapMemory(dev.device(), backMem, 0, VK_WHOLE_SIZE, 0, &p) != VK_SUCCESS) die("reading the picture back");
    std::memcpy(out.data(), p, out.size());
    vkUnmapMemory(dev.device(), backMem);
    return out;
  }
  void close() {
    vkDeviceWaitIdle(dev.device());
    pass.destroy();
    for (VkImg *i : {&colour, &near, &ruler, &map, &none}) dev.destroyImg(*i);
    vkDestroyBuffer(dev.device(), back, nullptr), vkFreeMemory(dev.device(), backMem, nullptr);
  }
};

/* how many points to the right of itself this point of the picture took the ruler from; the middle value of a few neighbours, in a row
   above the bars */
double rulerShift(const std::vector<uint8_t> &px, double u) {
  std::vector<double> found;
  const int y = H / 5;
  for (int k = -12; k <= 12; ++k) {
    const int x = (int)(u * W) + 5 * k;
    const uint8_t *p = &px[((size_t)y * W + x) * 4];
    double best = 0.0, least = 1e9;
    for (double s = -24.0; s <= 24.0; s += 1.0 / 16.0) {
      const double e = std::fabs(triangle(x + s) - p[1]) + std::fabs(triangle(x + s + kPeriod / 4.0) - p[2]);
      if (e < least) least = e, best = s;
    }
    found.push_back(best);
  }
  std::sort(found.begin(), found.end());
  return found[found.size() / 2];
}
/* where the bar of that layer is seen, in points; < 0 if it is not there */
double barAt(const std::vector<uint8_t> &px, int layer) {
  const int y = H / 2, centre = (int)((0.10 + 0.20 * layer) * W);
  /* the ruler's red is 40 everywhere and the bar's is whole: what is over 40 is how much of the bar there is at each point */
  double sum = 0.0, weight = 0.0;
  for (int x = centre - 60; x <= centre + 60; ++x) {
    const double w = std::max(0, (int)px[((size_t)y * W + x) * 4] - 40);
    sum += w * (x + 0.5), weight += w;
  }
  return weight > 500.0 ? sum / weight : -1.0;
}
std::string points(double v) {
  char b[32];
  std::snprintf(b, sizeof b, "%+.2f", v);
  return b;
}
}  // namespace

int main(int argc, char **argv) {
  if (argc < 2) die("usage: test_saver_backdrop PROBE.spv [SCENE.spv PICTURES_DIR]");
  using screensavers::backdropDepth;
  using screensavers::figureDepth;
  check(screensavers::kBackdropNear < screensavers::kFigureFar && figureDepth(0.0) == screensavers::kFigureFar && figureDepth(1.0) == 1.0 &&
            backdropDepth(1.0) == screensavers::kBackdropNear && backdropDepth(0.0) == 0.0,
        "the video's band of depth ends before the figures' begins");
  Bench bench;
  bench.open();
  std::printf("on %s, %dx%d\n", bench.dev.deviceName().c_str(), W, H);
  bench.drawing(argv[1]);
  const double layers[5] = {0.05, 0.2625, 0.475, 0.6875, 0.90};   /* head.glsl's layerAt, covering the screen */
  const double farAt = 1.0 / 6.0, nearAt = 5.0 / 6.0;             /* the middle of the map's far third, and of its near one */
  const double tolerance = 0.30, barTolerance = 0.30;             /* points: the ruler reads to 1/16, and a bar fades from its middle */

  /* ---- the video with its relief behind the scene, each eye ---- */
  for (const float eye : {-1.0f, 1.0f}) {
    const std::string who = eye < 0 ? "left eye" : "right eye";
    const auto px = bench.eye(eye, 2.25f, bench.map, bench.ruler);
    /* the picture takes the ruler from u + eye * shift: that many points to the right of itself */
    const double far = rulerShift(px, farAt), near = rulerShift(px, nearAt);
    const double wantFar = eye * shiftAt(backdropDepth(0.0)) * W, wantNear = eye * shiftAt(backdropDepth(1.0)) * W;
    std::printf("  %s: the video's far part %s (expected %s), its near part %s (expected %s)\n", who.c_str(), points(far).c_str(), points(wantFar).c_str(),
                points(near).c_str(), points(wantNear).c_str());
    check(std::fabs(far - wantFar) < tolerance && std::fabs(near - wantNear) < tolerance, who + ": the video's far and near parts are where its map puts them, in the wallpaper's band");
    check(std::fabs((near - far) - eye * (shiftAt(backdropDepth(1.0)) - shiftAt(0.0)) * W) < tolerance && std::fabs(near - far) > 4.0,
          who + ": the video has its relief (" + points(std::fabs(near - far)) + " points between its far and its near part)");
    /* a thing at depth d is seen at its place minus eye * shift(d): the nearer, the farther that way. The video's nearest, as a bar would be */
    const double videoNearest = -eye * shiftAt(backdropDepth(1.0)) * W;
    bool placed = true, front = true;
    for (int l = 0; l < 5; ++l) {
      const double seen = barAt(px, l), home = (0.10 + 0.20 * l) * W;
      const double want = -eye * shiftAt(figureDepth(layers[l])) * W;
      placed = placed && seen >= 0.0 && std::fabs((seen - home) - want) < barTolerance;
      /* in front of the video's nearest point: farther along the way near things go for this eye */
      front = front && seen >= 0.0 && -eye * ((seen - home) - videoNearest) > 0.5;
      std::printf("  %s: layer %d (%.2f) drawn at %.2f, %s points from its place (expected %s)\n", who.c_str(), l, layers[l], figureDepth(layers[l]),
                  points(seen - home).c_str(), points(want).c_str());
    }
    check(placed, who + ": the scene's five layers are drawn from kFigureFar on");
    check(front, who + ": every layer is in front of the video's nearest point");
  }
  /* ---- the head moves it: half an eye's distance to one side changes every shift by that much ---- */
  {
    const auto px = bench.eye(-0.5f, 2.25f, bench.map, bench.ruler);
    const double far = rulerShift(px, farAt), near = rulerShift(px, nearAt);
    check(std::fabs(far - -0.5 * shiftAt(0.0) * W) < tolerance && std::fabs(near - -0.5 * shiftAt(backdropDepth(1.0)) * W) < tolerance,
          "with the head half an eye's distance to the side, the video's relief moves with it (" + points(far) + " and " + points(near) + ")");
  }
  /* ---- until the first map comes: the video on the farthest plane, the figures already where they stay ---- */
  {
    const auto px = bench.eye(-1.0f, 2.25f, bench.none, bench.ruler);
    const double far = rulerShift(px, farAt), near = rulerShift(px, nearAt);
    bool placed = true;
    for (int l = 0; l < 5; ++l) placed = placed && std::fabs((barAt(px, l) - (0.10 + 0.20 * l) * W) - shiftAt(figureDepth(layers[l])) * W) < barTolerance;
    check(std::fabs(far - -shiftAt(0.0) * W) < tolerance && std::fabs(near - far) < tolerance && placed,
          "without a map yet, the video is flat on the farthest plane and the figures do not move when it comes");
  }
  /* ---- a picture, or a video of two images: flat behind everything, and the scene as it has always been ---- */
  {
    const auto px = bench.eye(-1.0f, 2.0f, bench.map, bench.ruler);
    const double far = rulerShift(px, farAt), near = rulerShift(px, nearAt);
    bool placed = true;
    for (int l = 0; l < 5; ++l) placed = placed && std::fabs((barAt(px, l) - (0.10 + 0.20 * l) * W) - shiftAt(layers[l]) * W) < barTolerance;
    check(std::fabs(far - -shiftAt(0.0) * W) < tolerance && std::fabs(near - far) < tolerance, "a picture behind the scene (mode.y 2) stays flat on the farthest plane, whatever is in uBack");
    check(placed, "and the scene's layers are where they were before 2.6.27");
  }
  /* ---- without 3D (a flat screen's window): nothing shifts, with or without the map ---- */
  {
    const auto px = bench.eye(0.0f, 2.25f, bench.map, bench.ruler);
    bool placed = true;
    for (int l = 0; l < 5; ++l) placed = placed && std::fabs(barAt(px, l) - (0.10 + 0.20 * l) * W) < barTolerance;
    check(std::fabs(rulerShift(px, farAt)) < tolerance && std::fabs(rulerShift(px, nearAt)) < tolerance && placed, "without 3D nothing shifts");
  }
  /* ---- for the eyes: a real scene over a picture with relief, the left and the right eye and where they differ ---- */
  if (argc > 3) {
    const int pw = 960, ph = 540;
    std::vector<uint8_t> photo((size_t)pw * ph * 4), relief((size_t)pw * ph * 4);
    for (int y = 0; y < ph; ++y)
      for (int x = 0; x < pw; ++x) {
        /* hills that come nearer towards the bottom, under a far sky with stripes to see the shift by */
        const double u = (double)x / pw, v = (double)y / ph;
        const double hill = 0.52 + 0.10 * std::sin(u * 9.0) + 0.06 * std::sin(u * 23.0 + 1.0);
        const bool ground = v > hill;
        const double nearness = ground ? std::min(1.0, 0.35 + 1.3 * (v - hill)) : 0.0;
        const bool stripe = ((int)(u * 48.0) + (int)(v * 27.0)) % 2 == 0;
        uint8_t *p = &photo[((size_t)y * pw + x) * 4];
        p[0] = (uint8_t)(ground ? 40 + 150 * nearness : stripe ? 70 : 50), p[1] = (uint8_t)(ground ? 90 + 120 * nearness : stripe ? 110 : 90);
        p[2] = (uint8_t)(ground ? 50 : stripe ? 190 : 160), p[3] = 255;
        std::memset(&relief[((size_t)y * pw + x) * 4], (uint8_t)std::lround(255.0 * nearness), 4);
      }
    VkImg photoImg, reliefImg;
    bench.picture(photo, pw, ph, photoImg), bench.picture(relief, pw, ph, reliefImg);
    bench.drawing(argv[2]);
    const std::string dir = argv[3];
    const auto left = bench.eye(-1.0f, 2.25f, reliefImg, photoImg), right = bench.eye(1.0f, 2.25f, reliefImg, photoImg);
    std::vector<uint8_t> differ(left.size());
    for (size_t k = 0; k < left.size(); k += 4) {
      for (int c = 0; c < 3; ++c) differ[k + c] = (uint8_t)std::min(255, 6 * std::abs((int)left[k + c] - (int)right[k + c]));
      differ[k + 3] = 255;
    }
    const bool saved = glPngSave(dir + "/behind-scene-left-eye.png", W, H, left.data()) && glPngSave(dir + "/behind-scene-right-eye.png", W, H, right.data()) &&
                       glPngSave(dir + "/behind-scene-difference.png", W, H, differ.data());
    check(saved, "what each eye sees of a real scene over a picture with relief, in " + dir);
    vkDeviceWaitIdle(bench.dev.device());
    bench.dev.destroyImg(photoImg), bench.dev.destroyImg(reliefImg);
  }
  bench.close();
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
