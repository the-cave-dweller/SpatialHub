#pragma once
/* formats.h — DXGI formats as the rest of SpatialHub speaks them: the back buffer's as a VkFormat (the viewer imports the
   shared textures with it), the depth's as capa/depth_pick.h's Format and as the VkFormat number capa/protocolo.h's readers
   know, and the typeless families a copy between two textures needs. Windows only (DXGI's enum), no calls. */
#include "../../../capa/depth_pick.h"
#include "../../../capa/host_slots.h"

#include <dxgiformat.h>

#include <cstdint>

namespace dxhook {

/* VkFormat numbers (vulkan_core.h), so this header does not need Vulkan */
constexpr uint32_t kVkR8G8B8A8Unorm = 37, kVkB8G8R8A8Unorm = 44, kVkA2B10G10R10Unorm = 64, kVkR16G16B16A16Sfloat = 97;

struct ColorFormat {
  DXGI_FORMAT copy = DXGI_FORMAT_UNKNOWN;   /* the format our copy textures are made in (UNORM: the viewer reads bytes) */
  DXGI_FORMAT family = DXGI_FORMAT_UNKNOWN; /* its typeless family */
  uint32_t vk = 0;
  bool srgb = false;                        /* the game's view was sRGB: the bytes are sRGB-encoded */
  bool hostable = false;                    /* 8 bits a channel: capa/direct_share.h's slots take it */
  uint32_t direct = 0;                      /* SH_DIRECT_BGRA8 / SH_DIRECT_RGBA8 */
};

inline ColorFormat colorFormat(DXGI_FORMAT f) {
  ColorFormat c;
  switch (f) {
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: c.srgb = true; [[fallthrough]];
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
      c.copy = DXGI_FORMAT_R8G8B8A8_UNORM, c.family = DXGI_FORMAT_R8G8B8A8_TYPELESS, c.vk = kVkR8G8B8A8Unorm;
      c.hostable = true, c.direct = SH_DIRECT_RGBA8;
      break;
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: c.srgb = true; [[fallthrough]];
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
      c.copy = DXGI_FORMAT_B8G8R8A8_UNORM, c.family = DXGI_FORMAT_B8G8R8A8_TYPELESS, c.vk = kVkB8G8R8A8Unorm;
      c.hostable = true, c.direct = SH_DIRECT_BGRA8;
      break;
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: c.srgb = true; [[fallthrough]];
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_TYPELESS:
      c.copy = DXGI_FORMAT_B8G8R8X8_UNORM, c.family = DXGI_FORMAT_B8G8R8X8_TYPELESS, c.vk = kVkB8G8R8A8Unorm;
      c.hostable = true, c.direct = SH_DIRECT_BGRA8;
      break;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R10G10B10A2_TYPELESS:
      c.copy = DXGI_FORMAT_R10G10B10A2_UNORM, c.family = DXGI_FORMAT_R10G10B10A2_TYPELESS, c.vk = kVkA2B10G10R10Unorm;
      break;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_TYPELESS:
      c.copy = DXGI_FORMAT_R16G16B16A16_FLOAT, c.family = DXGI_FORMAT_R16G16B16A16_TYPELESS, c.vk = kVkR16G16B16A16Sfloat;
      break;
    default: break;
  }
  return c;
}

struct DepthFormat {
  depthpick::Format pick = depthpick::Format::Unknown;
  DXGI_FORMAT family = DXGI_FORMAT_UNKNOWN;   /* the typeless family our copy is made in */
  DXGI_FORMAT read = DXGI_FORMAT_UNKNOWN;     /* the shader view of its depth (the effects' DEPTH texture) */
  uint32_t vk = 0;                            /* capa/protocolo.h's `formato` */
  uint32_t bytes = 0;                         /* a point of the copy as read back (8 for D32_FLOAT_S8X24) */
  uint32_t slotBytes = 0;                     /* a point in the depth region (capa/protocolo.h's bytesPunto) */
};

/* a depth-stencil view's or resource's format, typed or typeless */
inline DepthFormat depthFormat(DXGI_FORMAT f) {
  DepthFormat d;
  switch (f) {
    case DXGI_FORMAT_D16_UNORM:
    case DXGI_FORMAT_R16_TYPELESS:
    case DXGI_FORMAT_R16_UNORM:
      d = {depthpick::Format::D16, DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R16_UNORM, hostslots::kVkD16, 2, 2};
      break;
    case DXGI_FORMAT_D24_UNORM_S8_UINT:
    case DXGI_FORMAT_R24G8_TYPELESS:
    case DXGI_FORMAT_R24_UNORM_X8_TYPELESS:
      d = {depthpick::Format::D24S8, DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_R24_UNORM_X8_TYPELESS, hostslots::kVkD24S8, 4, 4};
      break;
    case DXGI_FORMAT_D32_FLOAT:
    case DXGI_FORMAT_R32_TYPELESS:
    case DXGI_FORMAT_R32_FLOAT:
      d = {depthpick::Format::D32, DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R32_FLOAT, hostslots::kVkD32, 4, 4};
      break;
    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
    case DXGI_FORMAT_R32G8X24_TYPELESS:
    case DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS:
      d = {depthpick::Format::D32S8, DXGI_FORMAT_R32G8X24_TYPELESS, DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS, hostslots::kVkD32S8, 8, 4};
      break;
    default: break;
  }
  return d;
}

/* D3D12 reads back one plane of a depth-stencil resource: the depth's footprint format and its size a point */
inline DXGI_FORMAT depthPlaneFormat(const DepthFormat &d) {
  switch (d.pick) {
    case depthpick::Format::D16: return DXGI_FORMAT_R16_TYPELESS;
    case depthpick::Format::D24S8: return DXGI_FORMAT_R24G8_TYPELESS;   /* plane 0: 32 bits, the depth in the low 24 */
    case depthpick::Format::D32:
    case depthpick::Format::D32S8: return DXGI_FORMAT_R32_TYPELESS;     /* plane 0: the float alone */
    default: return DXGI_FORMAT_UNKNOWN;
  }
}
inline uint32_t depthPlaneBytes(const DepthFormat &d) { return d.pick == depthpick::Format::D16 ? 2u : 4u; }

}  // namespace dxhook
