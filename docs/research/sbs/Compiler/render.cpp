// Offscreen check of the production effect chain. Run with a Lavapipe-only manifest.
#include "efectos_vk.h"
#include "vkdev.h"
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <thread>

namespace {
std::string error;
void require(bool ok, const char *where) {
  if (!ok)
    throw std::runtime_error(std::string(where) + " " + error);
}
struct Buffer {
  VkDevice device;
  VkBuffer handle{};
  VkDeviceMemory mem{};
  ~Buffer() {
    vkDestroyBuffer(device, handle, nullptr);
    vkFreeMemory(device, mem, nullptr);
  }
};
void upload(VkDev &dev, VkImg &img, VkFormat format, int w, int h, const std::vector<unsigned char> &bytes) {
  require(dev.createImage(w, h, format, VK_IMAGE_USAGE_SAMPLED_BIT, img, &error), "source");
  Buffer stage{dev.device()};
  require(dev.uploadBytes(bytes.data(), bytes.size(), stage.handle, stage.mem, &error), "staging");
  VkCommandBuffer cb = dev.beginOneTime(&error);
  require(cb, "commands");
  VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  barrier.image = img.img;
  barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr,
                       0, nullptr, 1, &barrier);
  VkBufferImageCopy copy{};
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = {uint32_t(w), uint32_t(h), 1};
  vkCmdCopyBufferToImage(cb, stage.handle, img.img, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
  barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
  barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &barrier);
  require(dev.endOneTime(cb, &error), "submit sources");
}
} // namespace

int main(int argc, char **argv) try {
  if (argc != 3 || !std::getenv("VK_DRIVER_FILES"))
    return 2;
  const auto root = std::filesystem::current_path();
  require(std::getenv("HOME") && root / "home" == std::getenv("HOME") &&
              root / "cpu.json" == std::getenv("VK_DRIVER_FILES"),
          "run from the isolated harness");
  int w = std::stoi(argv[1]), h = w * 9 / 16;
  if (w != 640 && w != 1920 && w != 3840)
    return 2;
  std::filesystem::create_directories(argv[2]);
  VkDev dev;
  require(dev.init({}, &error), "instance");
  uint32_t count = 1;
  VkPhysicalDevice only{};
  require(vkEnumeratePhysicalDevices(dev.instance(), &count, &only) == VK_SUCCESS && count == 1,
          "one device");
  VkPhysicalDeviceProperties properties{};
  vkGetPhysicalDeviceProperties(only, &properties);
  require(properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU, "requires CPU Vulkan");
  require(dev.createDevice({}, VK_NULL_HANDLE, &error), "device");
  std::cout << dev.deviceName() << ' ' << w << 'x' << h << '\n';
  const int dw = 960, dh = 540;
  std::vector<unsigned char> pixels(w * h * 4, 255), planes(dw * dh * 2, 0);
  std::mt19937 rng(42);
  // Bilinear interpolation between unique random grid samples.
  const int stride = w / 5 + 2;
  std::vector<int> grid(stride * (h / 5 + 2));
  for (auto &value : grid)
    value = 10 + rng() % 236;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const int p = (y / 5) * stride + x / 5, i = x % 5, j = y % 5;
      const int a = grid[p] * (5 - i) + grid[p + 1] * i,
                b = grid[p + stride] * (5 - i) + grid[p + stride + 1] * i;
      for (int c = 0; c < 3; ++c)
        pixels[4 * (y * w + x) + c] = (a * (5 - j) + b * j) / 25;
    }
  const unsigned char nearValue[4] = {255, 32, 4, 0};
  for (int y = 0; y < dh; ++y)
    for (int x = 0; x < dw; ++x)
      planes[2 * (y * dw + x)] = nearValue[4 * y / dh];
  VkImg colour, depth;
  upload(dev, colour, VK_FORMAT_R8G8B8A8_UNORM, w, h, pixels);
  upload(dev, depth, VK_FORMAT_R8G8_UNORM, dw, dh, planes);
  Buffer out{dev.device()};
  require(dev.createBuffer(pixels.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           out.handle, out.mem, &error),
          "readback");
  CadenaEfectos chain;
  chain.iniciar(&dev);
  for (std::string mode : {"default", "reverse", "swap", "flat"}) {
    auto cfg = efectos::cargar("sbs-probe");
    require(cfg.propio && cfg.puestos && cfg.lista.size() == 1, "test profile");
    auto &fx = cfg.lista.front();
    const auto value = [&](const char *name) {
      auto v = fx.valor(name);
      return v ? *v : std::string{};
    };
    require(fx.nombre == "Depth3D" && fx.activo && fx.route == efectos::EffectRoute::Viewer &&
                value("Depth_Map") == "1" && value("Stereoscopic_Mode") == "0" && value("Eye_Swap") == "0" &&
                value("Theater_Mode") == "0",
            "test profile values");
    if (mode == "default")
      fx.fijar("Depth_Map", "0");
    if (mode == "swap")
      fx.fijar("Eye_Swap", "1");
    chain.ajustar(cfg);
    VkImageView view{};
    for (int t = 0; t < 2500 && !chain.preparar(w, h, &view); ++t)
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    std::cerr << mode << " " << chain.resumen() << '\n';
    require(view && chain.conProfundidad(), "depth chain not ready");
    // The second pass reads the previous frame's luminance target.
    for (int frame = 0; frame < 4; ++frame) {
      VkCommandBuffer cb = dev.beginOneTime(&error);
      require(cb, "commands");
      chain.grabar(cb, colour.img, w, h, mode == "flat" ? VK_NULL_HANDLE : depth.img, dw, dh);
      VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
      barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
      barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1,
                           &barrier, 0, nullptr, 0, nullptr);
      VkBufferImageCopy copy{};
      copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      copy.imageExtent = {uint32_t(w), uint32_t(h), 1};
      vkCmdCopyImageToBuffer(cb, chain.imagenSalida(), VK_IMAGE_LAYOUT_GENERAL, out.handle, 1, &copy);
      require(dev.endOneTime(cb, &error), "submit effect");
      void *data = nullptr;
      require(vkMapMemory(dev.device(), out.mem, 0, pixels.size(), 0, &data) == VK_SUCCESS, "map");
      std::ofstream dst(std::filesystem::path(argv[2]) /
                            (std::to_string(w) + "-" + mode + "-" + std::to_string(frame) + ".rgba"),
                        std::ios::binary);
      dst.write(static_cast<const char *>(data), pixels.size());
      vkUnmapMemory(dev.device(), out.mem);
      require(bool(dst), "write");
    }
  }
  chain.destruir();
  dev.destroyImg(depth);
  dev.destroyImg(colour);
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
