#pragma once
/* hook_source.h — the viewer's side of the DirectX hook (src/frame_source.h's Hook source; docs/PORT-WINDOWS.md, «Frame
   sources»). It opens the game's region (capa/dx_share.h), says on every turn who the viewer is (its adapter's LUID) and what
   it takes, and gives the frames:
     SHARED  the hook's three textures and its fence, imported once per generation by name: the textures as VkImages with
             VK_KHR_external_memory_win32 (D3D11_TEXTURE or D3D12_RESOURCE handles, dedicated allocations), the fence as a
             timeline semaphore with VK_KHR_external_semaphore_win32 (D3D12_FENCE, which D3D11 fences are too). latest() hands
             out the newest slot's image with the semaphore value to wait for; release() lets the hook have the slot again;
     HOST    capa/direct_share.h's slots in host memory (the game on another card): latestPixels() gives the newest whole
             frame where it lies, to be uploaded with the viewer's own upload path (the one Linux's direct frames use), and
             pixelsDone() says whether it stayed whole while it was copied.
   The device must have been made with VK_KHR_external_memory_win32, VK_KHR_external_semaphore_win32 and timeline semaphores
   (Vulkan 1.2): vkdev.cpp asks for them on Windows (M1).

   The depth does not come here: capa/protocolo.h's region is read by the viewer's Linux readers (src/game_depth_reader.h's
   Windows branch). Windows only. */
#include "../../frame_source.h"

#include "../../../capa/msvc_atomics.h"   /* first: the protocol headers use the GCC atomic builtins */
#include "../../../capa/direct_share.h"
#include "../../../capa/dx_share.h"
#include "../../../capa/shared_region.h"

#include <vulkan/vulkan.h>

#include <array>
#include <string>

namespace dxhook {

struct VulkanDevice {
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
};

/* capa/direct_share.h's host slots take this format (8 bits a channel): a failed SHARED import can fall back to them */
bool hostable(VkFormat f);
/* the game behind the viewer's source window (its uuid: the HWND as a number, Codex's `--uuid <HWND>` contract), for
   HookFrameSource and the game's depth; SPATIALHUB_DX_PID overrides it (tests). 0 = none */
long gamePidOfWindow(const std::string &uuid);

class HookFrameSource : public framesrc::FrameSource {
public:
  HookFrameSource(const VulkanDevice &vk, long gamePid);
  ~HookFrameSource() override;

  framesrc::Kind kind() const override { return framesrc::Kind::Hook; }
  bool latest(uint64_t after, framesrc::Frame &out) override;
  void release(const framesrc::Frame &f) override;
  void beat(bool wants, double refreshHz) override;
  bool alive() const override;
  std::string describe() const override;

  /* HOST: the newest whole frame after `after`, inside the shared slots (copy it, then ask pixelsDone) */
  bool latestPixels(uint64_t after, ShDirectFrame &out);
  bool pixelsDone(const ShDirectFrame &f) const;
  uint32_t path() const;
  long gamePid() const { return pid_; }
  /* why the shared textures of the current generation could not be imported; empty = they were, or none was tried */
  const std::string &importError() const { return importError_; }
  /* turns that found the newest frame still being copied on the game's card (taken a turn later) */
  uint64_t notReady() const { return notReady_; }

private:
  enum class Import { Done, NotYet, Failed };
  /* tries of a generation whose objects could not be opened by name yet, before the hook is asked for host memory */
  static constexpr int kImportTries = 4;
  Import importGeneration(uint64_t gen);
  void dropImports();
  bool mapHost();

  VulkanDevice vk_;
  long pid_ = 0;
  uint64_t luid_ = 0;
  shregion::Region region_;
  double lastOpen_ = -10.0;
  /* SHARED */
  uint64_t generation_ = 0;
  std::array<VkImage, SH_DX_SLOTS> images_{};
  std::array<VkImageView, SH_DX_SLOTS> views_{};
  std::array<VkDeviceMemory, SH_DX_SLOTS> memory_{};
  VkSemaphore fence_ = VK_NULL_HANDLE;
  VkFormat format_ = VK_FORMAT_UNDEFINED;
  uint32_t width_ = 0, height_ = 0;
  bool importFailed_ = false;
  uint64_t missGeneration_ = 0;
  int importMisses_ = 0;
  std::string importError_;
  uint64_t notReady_ = 0;
  /* HOST */
  shregion::Region directHeader_, directSlots_;
  uint64_t directGeneration_ = 0;
};

}  // namespace dxhook
