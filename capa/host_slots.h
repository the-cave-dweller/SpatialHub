/* host_slots.h — writing the existing game channels from the processor: capa/direct_share.h's frame slots and
   capa/protocolo.h's depth slots, for a game side that has the pixels in its own memory (the DirectX hook maps them from
   a readback texture; docs/PORT-WINDOWS.md, M5). On Linux the Vulkan layer has the card write the same slots straight
   into the shared memory; the layout, the order of the writes and the checks the readers make are the same, so the
   viewer reads these with the readers it has (src/direct_frames.h's shDirectLatest, src/game_depth_reader.h,
   src/profjuego.cpp).

   Order of a slot, as the card's on Linux: its head with seqBefore = seq; a release fence; the pixels and the rest of the
   head; a release fence; the tail (its last 8 bytes) = seq; the header's last sequence = seq, with release. A reader that
   sees both ends equal to seq after copying has a whole frame.

   Pure: only memory. tools/test_host_slots.cpp writes with these and reads back with the Linux readers' own checks. */
#pragma once

#include "msvc_atomics.h"   /* first: the protocol headers use the GCC atomic builtins */
#include "direct_share.h"
#include "protocolo.h"

#include <cstdint>
#include <cstring>

namespace hostslots {

/* ---- capa/direct_share.h ---- */

/* the size of the slots for frames of w x h (4 bytes a pixel), and the whole region: on Linux the slots follow the header
   in one region; on Windows (capa/dx_share.h) they are a section of their own of `slotsBytes` */
inline uint64_t directSlotSize(uint32_t w, uint32_t h) { return shDirectSlotSize(w, h, 4096); }
inline uint64_t directSlotsBytes(uint64_t slotSize) { return (uint64_t)SH_DIRECT_SLOTS * slotSize; }

/* The header for a new layout of the slots (a new size): `generation` goes up by one, nothing is in any slot */
inline void directLayout(ShDirectHeader *h, int32_t pid, uint32_t w, uint32_t hgt, uint64_t slotSize) {
  if (__atomic_load_n(&h->magic, __ATOMIC_ACQUIRE) != SH_DIRECT_MAGIC) {
    h->version = SH_DIRECT_VERSION;
    h->slots = SH_DIRECT_SLOTS;
  }
  h->pid = pid;
  __atomic_store_n(&h->lastSeq, (uint64_t)0, __ATOMIC_RELEASE);
  h->width = w, h->height = hgt;
  h->slotSize = slotSize;
  h->total = shDirectTotal(slotSize, 4096);
  __atomic_thread_fence(__ATOMIC_RELEASE);
  __atomic_store_n(&h->generation, h->generation + 1, __ATOMIC_RELEASE);
  __atomic_store_n(&h->magic, SH_DIRECT_MAGIC, __ATOMIC_RELEASE);
}

/* One frame into slot seq % slots. `src` rows are `srcPitch` bytes apart (a mapped texture's RowPitch); they are packed
   tight in the slot. False if it does not fit the layout */
inline bool directWrite(ShDirectHeader *h, uint8_t *slots, uint64_t slotsBytes, uint64_t seq, uint64_t presentNs, uint32_t w,
                        uint32_t hgt, uint32_t format, const uint8_t *src, uint32_t srcPitch) {
  const uint64_t slotSize = h->slotSize;
  const uint32_t stride = w * 4u;
  if (!seq || !w || !hgt || w > SH_DIRECT_MAX_SIDE || hgt > SH_DIRECT_MAX_SIDE || srcPitch < stride) return false;
  if (SH_DIRECT_DATA + (uint64_t)stride * hgt + 8u > slotSize) return false;
  const uint64_t i = shDirectSlotOf(seq);
  if ((i + 1) * slotSize > slotsBytes) return false;
  uint8_t *s = slots + i * slotSize;
  ShDirectSlot head{};
  head.seqBefore = seq;
  __atomic_store_n((uint64_t *)s, seq, __ATOMIC_RELAXED);   /* seqBefore first: a reader on this slot now throws it away */
  __atomic_thread_fence(__ATOMIC_RELEASE);
  head.presentNs = presentNs, head.width = w, head.height = hgt, head.stride = stride, head.format = format;
  head.generation = h->generation;
  std::memcpy(s + sizeof(uint64_t), (const uint8_t *)&head + sizeof(uint64_t), sizeof head - sizeof(uint64_t));
  uint8_t *dst = s + SH_DIRECT_DATA;
  if (srcPitch == stride) {
    std::memcpy(dst, src, (size_t)stride * hgt);
  } else {
    for (uint32_t y = 0; y < hgt; y++) std::memcpy(dst + (size_t)y * stride, src + (size_t)y * srcPitch, stride);
  }
  __atomic_thread_fence(__ATOMIC_RELEASE);
  __atomic_store_n((uint64_t *)(s + slotSize - 8u), seq, __ATOMIC_RELAXED);
  __atomic_store_n(&h->lastSeq, seq, __ATOMIC_RELEASE);
  __atomic_store_n(&h->presents, h->presents + 1, __ATOMIC_RELAXED);
  return true;
}

/* ---- capa/protocolo.h (the depth) ---- */

/* VkFormat numbers the depth readers know (src/game_depth_reader.h, `known`) */
constexpr uint32_t kVkD16 = 124, kVkX8D24 = 125, kVkD32 = 126, kVkD24S8 = 129, kVkD32S8 = 130;

inline uint64_t depthRound(uint64_t v) { return (v + 4095u) / 4096u * 4096u; }
/* one slot for a w x h depth of `bpp` bytes a point, and the whole region (no HUD mask: hudHuecos = 0) */
inline uint64_t depthSlotSize(uint32_t w, uint32_t h, uint32_t bpp) { return depthRound(ODVK_PROF_DATOS + (uint64_t)w * h * bpp + 8u); }
inline uint64_t depthTotal(uint32_t w, uint32_t h, uint32_t bpp) { return ODVK_PROF_CABECERA + ODVK_PROF_HUECOS * depthSlotSize(w, h, bpp); }

/* The header of a region of `total` bytes for a new depth (all of it, magic last, as the layer does). The viewer's part
   (its beat, what it wants, its cap and card) is kept. False if it does not fit */
inline bool depthLayout(uint8_t *base, uint64_t total, int32_t pid, uint32_t w, uint32_t h, uint32_t vkFormat, uint32_t bpp) {
  if ((bpp != 2 && bpp != 4) || !w || !h || depthTotal(w, h, bpp) > total) return false;
  OdvkProfCabecera *c = (OdvkProfCabecera *)base;
  const uint64_t beat = c->lectorLatido, pci = c->readerPci, pciAt = c->readerPciAt;
  const uint32_t hud = c->lectorQuiereHud, cap = c->lectorTopeFps, source = c->lectorFuente;
  __atomic_store_n(&c->magia, 0u, __ATOMIC_RELEASE);
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  std::memset(base, 0, ODVK_PROF_CABECERA);
  c->lectorLatido = beat, c->readerPci = pci, c->readerPciAt = pciAt;
  c->lectorQuiereHud = hud, c->lectorTopeFps = cap, c->lectorFuente = source;
  c->version = ODVK_PROF_VERSION;
  c->pid = pid;
  c->ancho = w, c->alto = h;
  c->formato = vkFormat;
  c->bytesPunto = bpp;
  c->huecos = ODVK_PROF_HUECOS;
  c->tamHueco = depthSlotSize(w, h, bpp);
  c->hudHuecos = 0;    /* no HUD mask from this side */
  c->origen = 1;       /* the most used depth buffer, without DLSS */
  __atomic_thread_fence(__ATOMIC_RELEASE);
  __atomic_store_n(&c->magia, ODVK_PROF_MAGIA, __ATOMIC_RELEASE);
  return true;
}

/* the viewer reads (its beat is less than two seconds old) and its cap lets a copy through now */
inline bool depthWanted(const OdvkProfCabecera *c, uint64_t nowNs, uint64_t lastCopyNs) {
  const uint64_t beat = __atomic_load_n(&c->lectorLatido, __ATOMIC_ACQUIRE);
  if (!beat || (beat <= nowNs ? nowNs - beat : beat - nowNs) >= 2000000000ull) return false;
  const uint32_t fps = __atomic_load_n(&c->lectorTopeFps, __ATOMIC_RELAXED);
  return fps == 0 || lastCopyNs == 0 || nowNs < lastCopyNs || nowNs - lastCopyNs + 500000ull >= 1000000000ull / fps;
}

/* One depth into slot seq % huecos. `src` holds `srcBpp` bytes a point (2, 4, or 8 for D32_FLOAT_S8X24, whose first 4
   bytes are the depth), rows `srcPitch` apart; the slot gets the header's bytesPunto. False if it does not fit */
inline bool depthWrite(uint8_t *base, uint64_t total, uint64_t seq, const uint8_t *src, uint32_t srcPitch, uint32_t srcBpp) {
  OdvkProfCabecera *c = (OdvkProfCabecera *)base;
  const uint32_t w = c->ancho, h = c->alto, bpp = c->bytesPunto;
  const uint64_t slotSize = c->tamHueco;
  if (!seq || (srcBpp != bpp && !(srcBpp == 8 && bpp == 4)) || srcPitch < w * srcBpp) return false;
  if (ODVK_PROF_DATOS + (uint64_t)w * h * bpp + 8u > slotSize || ODVK_PROF_CABECERA + c->huecos * slotSize > total) return false;
  uint8_t *s = base + odvkHueco(c, seq % c->huecos);
  __atomic_store_n((uint64_t *)s, seq, __ATOMIC_RELAXED);   /* seqAntes */
  __atomic_thread_fence(__ATOMIC_RELEASE);
  uint8_t *dst = s + ODVK_PROF_DATOS;
  const size_t row = (size_t)w * bpp;
  for (uint32_t y = 0; y < h; y++) {
    const uint8_t *from = src + (size_t)y * srcPitch;
    uint8_t *to = dst + y * row;
    if (srcBpp == bpp) {
      std::memcpy(to, from, row);
    } else {
      for (uint32_t x = 0; x < w; x++) std::memcpy(to + (size_t)x * 4u, from + (size_t)x * 8u, 4);
    }
  }
  __atomic_thread_fence(__ATOMIC_RELEASE);
  __atomic_store_n((uint64_t *)(s + odvkSeqDespues(c)), seq, __ATOMIC_RELAXED);
  __atomic_store_n(&c->ultimoSeq, seq, __ATOMIC_RELEASE);
  return true;
}

/* every present, copied or not (the viewer derives the game's frame rate from it) */
inline void depthPresented(uint8_t *base) {
  OdvkProfCabecera *c = (OdvkProfCabecera *)base;
  __atomic_store_n(&c->presentes, c->presentes + 1, __ATOMIC_RELAXED);
}

}  // namespace hostslots
