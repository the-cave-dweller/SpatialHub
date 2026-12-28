/* direct_share.h — (3.2.34) the game's finished frames, from the layer (inside the game) straight to the viewer.
   Both include it: capa/direct_present.h writes, src/direct_frames.h reads.

   WHAT IT COMES FROM. Rodolfo, 12 Dec 2026, the first time he put the game on one card (RTX 4090) and the 3D monitor on the
   other (RTX 5080): NINJA GAIDEN 2 at 9 frames a second, and at every turn of the camera the picture cut in horizontal bands.
   MEASURED that day: the frame of a card that is not the desktop's cannot be handed over as it is (the kernel logs
   `[nvidia-drm] Failed to import NVKMS memory to GEM object`), so a present to an X11 window goes pixel by pixel through
   Xwayland at some 270 to 300 MB a second: vkcube at 4317 frames a second in 64x64, 267 in 640x360, 34 in 1920x1080, which is
   9 at 3840x2160; the bands are the next frame half copied over the last one. A present to a Wayland window crosses cards by a
   copy too (16 frames a second at 3840x2160 against 36 at 1920x1080), and the other card cannot present to an X11 window at
   all. His words: «si hace falta hay que hacer el forzado», and «quiero que consideres tanto wayland como xwayland en el
   layer».

   WHAT IT DOES. While the viewer shows the game and asks for it, the layer gives the game images of its own instead of the
   window's (capa/direct_present.h), whatever the window is (X11 through Xwayland, or Wayland), and at each present the game's
   card copies the whole frame into this region; the viewer uploads it to the monitor's card. The window itself gets the first
   frame only: it stays mapped and focused, and nothing is presented to it across cards again.

   The region is `/dev/shm/spatialhub-direct-<pid>` (SPATIALHUB_DIRECT_SHM changes it, for testing): a 4096-byte header and,
   once the game has a swapchain the frames can come from, three slots of that swapchain's size. The layer imports the whole
   region as Vulkan memory (VK_EXT_external_memory_host, as the depth's and the motion's regions) and the card writes, in one
   command buffer of the layer's own queue:
     1. the slot's head, with seqBefore = seq       (vkCmdUpdateBuffer)
     2. the pixels                                  (vkCmdCopyImageToBuffer, rows tightly packed)
     3. the slot's seqAfter = seq                   (vkCmdUpdateBuffer, the slot's last 8 bytes)
     4. header.lastSeq = seq
   with slot = seq % slots. The reader takes lastSeq, checks that slot's seqBefore and seqAfter are both seq, copies the
   pixels and checks seqBefore again: a slot the card started on meanwhile is thrown away.

   Written by the viewer: `readerBeat` (CLOCK_MONOTONIC in ns), `readerWants` (1 = it shows this game and takes its frames from
   here) and the screen's refresh. The layer goes back to the game's own window when the viewer stops asking or is not heard
   from for two seconds, so a game is never left drawing where nobody looks. Either change is made when the game makes its
   swapchain again, which the layer asks for with VK_ERROR_OUT_OF_DATE_KHR at its next acquire.

   Pure: no Vulkan here. tools/test_direct_frames.cpp walks it. */
#pragma once
#include <stdint.h>
#include <string.h>

#define SH_DIRECT_MAGIC 0x46444853u   /* "SHDF" */
#define SH_DIRECT_VERSION 1u
#define SH_DIRECT_SLOTS 3u
#define SH_DIRECT_HEADER 4096u
#define SH_DIRECT_DATA 64u            /* each slot's pixels start here; its head is before them */
#define SH_DIRECT_STALE_NS 2000000000ull   /* the reader's beat older than this: nobody is looking */

/* (4.0) The layer loaded for these frames alone, in a game whose own switch has it off: the launcher exports this variable as 1
   together with ODYSSEYVK=1 (src/direct_arm.h says when), and the layer then hooks what the direct path needs and nothing
   else (capa/spatialhub_layer.cpp, bridgeOnly). A layer that carries this name knows the mode: the launcher looks for it in
   the installed library before it loads one for the frames alone (src/layer_bridge.h) */
#define SH_DIRECT_BRIDGE_ENV "SPATIALHUB_LAYER_BRIDGE"

/* ShDirectHeader::state, written by the layer */
#define SH_DIRECT_PASS 0u             /* the game presents to its own window, as always */
#define SH_DIRECT_ON 1u               /* the game draws into the layer's images and its frames come through here */

/* ShDirectHeader::reason: why the state is PASS */
#define SH_DIRECT_WHY_NONE 0u
#define SH_DIRECT_WHY_NO_READER 1u    /* no viewer asks for the frames */
#define SH_DIRECT_WHY_FORMAT 2u       /* the swapchain's format is not one the frames can be copied in (HDR, 10 bits) */
#define SH_DIRECT_WHY_DEVICE 3u       /* the device gave no queue of the layer's own, or no shared memory */
#define SH_DIRECT_WHY_SHAPE 4u        /* layers, protected or shared-present swapchains */
#define SH_DIRECT_WHY_BUSY 5u         /* another swapchain of the game already has the path (the region carries one at a time) */
#define SH_DIRECT_MAX_SIDE 16384u     /* no frame is wider or taller: what a reader accepts from a header it did not write */

/* ShDirectSlot::format: four bytes a pixel, in memory order */
#define SH_DIRECT_BGRA8 1u
#define SH_DIRECT_RGBA8 2u

/* ShDirectHeader::surface: the kind of window the game presents to */
#define SH_DIRECT_SURFACE_OTHER 0u
#define SH_DIRECT_SURFACE_X11 1u      /* xcb or xlib: through Xwayland on a Wayland desktop */
#define SH_DIRECT_SURFACE_WAYLAND 2u

typedef struct ShDirectHeader {
  uint32_t magic;
  uint32_t version;
  int32_t pid;                /* the game's process */
  uint32_t slots;             /* SH_DIRECT_SLOTS */
  uint64_t generation;        /* +1 each time the slots are laid out again (another size): the reader maps them again */
  uint64_t slotSize;          /* bytes of each slot; 0 = no slots yet */
  uint64_t total;             /* the whole region: SH_DIRECT_HEADER + slots * slotSize, rounded up */
  uint64_t lastSeq;           /* written by the card after the frame's pixels; 0 = nothing yet */
  uint32_t state;             /* SH_DIRECT_PASS / SH_DIRECT_ON */
  uint32_t reason;            /* SH_DIRECT_WHY_* */
  uint32_t surface;           /* SH_DIRECT_SURFACE_* */
  uint32_t presentMode;       /* the game's VkPresentModeKHR + 1 */
  uint32_t width, height;     /* the game's swapchain */
  uint64_t layerBeat;         /* CLOCK_MONOTONIC ns of the game's last present, whatever the state */
  uint64_t presents;          /* frames that went through here */
  uint64_t waits;             /* acquires that had to wait for a copy to end */
  uint64_t switches;          /* times the layer asked the game for a new swapchain to change the state */
  /* written by the viewer */
  uint64_t readerBeat;        /* CLOCK_MONOTONIC ns */
  uint32_t readerWants;       /* 1 = the viewer shows this game and takes its frames from here */
  uint32_t readerRefreshMhz;  /* the screen's refresh in mHz, for a game that presents with vsync; 0 = not known */
  /* Optional extension in the v1 header's reserved page. Old readers/writers ignore these fields. */
  uint32_t hostVersion;
  uint64_t hostRequest, hostBeat; /* reader session nonce and its own heartbeat */
  uint64_t hostInode;            /* immutable mailbox currently offered by the producer */
  uint64_t hostSecondInode;      /* optional second mailbox, with its own transfers and lease */
  uint64_t hostSecondRequest;    /* the reader's nonce when it opts into two slots */
  uint32_t hostSlotLimit;        /* zero in older producers, which offer one slot */
} ShDirectHeader;

/* the head of each slot, written by the card with the pixels (step 1) */
typedef struct ShDirectSlot {
  uint64_t seqBefore;
  uint64_t presentNs;         /* CLOCK_MONOTONIC when the game presented it */
  uint32_t width, height;
  uint32_t stride;            /* bytes per row */
  uint32_t format;            /* SH_DIRECT_BGRA8 / SH_DIRECT_RGBA8 */
  uint64_t generation;        /* the layout it was written in */
} ShDirectSlot;

static inline uint64_t shDirectRound(uint64_t v, uint64_t align) {
  const uint64_t a = align < 4096 ? 4096 : align;
  return (v + a - 1) / a * a;
}
/* a slot for frames of w x h: its head, the pixels and the closing seq */
static inline uint64_t shDirectSlotSize(uint32_t w, uint32_t h, uint64_t align) {
  return shDirectRound(SH_DIRECT_DATA + (uint64_t)w * h * 4u + 8u, align);
}
static inline uint64_t shDirectTotal(uint64_t slotSize, uint64_t align) {
  return shDirectRound(SH_DIRECT_HEADER + SH_DIRECT_SLOTS * slotSize, align);
}
static inline uint64_t shDirectSlotOffset(uint64_t slotSize, uint64_t i) { return SH_DIRECT_HEADER + i * slotSize; }
static inline uint64_t shDirectSlotOf(uint64_t seq) { return seq % SH_DIRECT_SLOTS; }

/* the viewer asks for the frames and was heard from lately. A beat a little ahead of `nowNs` is one written after the caller
   looked at the clock (MEASURED: with a reader that beats on every turn, taking those for «nobody» sent the game back to its
   window several times a second); one far ahead (another clock, a stale file) is not a beat */
static inline int shDirectReaderOn(const ShDirectHeader *h, uint64_t nowNs) {
  const uint64_t beat = __atomic_load_n(&h->readerBeat, __ATOMIC_RELAXED);
  if (__atomic_load_n(&h->readerWants, __ATOMIC_RELAXED) != 1u || beat == 0) return 0;
  if (beat > nowNs) return beat - nowNs < SH_DIRECT_STALE_NS;
  return nowNs - beat < SH_DIRECT_STALE_NS;
}

/* What the reader found. `slots` is where the slots start (the region past the header), of `slotsBytes` bytes */
typedef struct ShDirectFrame {
  uint64_t seq;
  uint64_t presentNs;
  uint32_t width, height, stride, format;
  const uint8_t *pixels;      /* inside the region: copy them, then ask shDirectStill */
  uint64_t slot;
} ShDirectFrame;

/* The newest whole frame, if it is newer than `after`. 0 = none (nothing new, or the card is writing it right now) */
static inline int shDirectLatest(const ShDirectHeader *h, const uint8_t *slots, uint64_t slotsBytes, uint64_t after, ShDirectFrame *out) {
  const uint64_t slotSize = h->slotSize;
  const uint64_t seq = __atomic_load_n(&h->lastSeq, __ATOMIC_ACQUIRE);
  /* (3.2.38) the header is another process's: every size is checked so that nothing here multiplies past 64 bits or reads past
     what the reader mapped, whatever the header says */
  const uint64_t kMaxSlot = SH_DIRECT_DATA + (uint64_t)SH_DIRECT_MAX_SIDE * SH_DIRECT_MAX_SIDE * 4u + 8u + 65536u;
  if (seq == 0 || seq <= after || slotSize < SH_DIRECT_DATA + 8u || slotSize > kMaxSlot) return 0;
  const uint64_t i = shDirectSlotOf(seq);
  if (slotsBytes / slotSize <= i) return 0;   /* mapped before the layout grew */
  const uint8_t *s = slots + i * slotSize;
  ShDirectSlot head;
  uint64_t tail;
  memcpy(&head, s, sizeof head);
  memcpy(&tail, s + slotSize - 8u, sizeof tail);
  if (head.seqBefore != seq || tail != seq) return 0;
  if (head.generation != h->generation) return 0;
  if (head.width == 0 || head.height == 0 || head.width > SH_DIRECT_MAX_SIDE || head.height > SH_DIRECT_MAX_SIDE) return 0;
  if (head.stride < head.width * 4u || head.stride > SH_DIRECT_MAX_SIDE * 4u) return 0;
  if (SH_DIRECT_DATA + (uint64_t)head.stride * head.height + 8u > slotSize) return 0;
  if (head.format != SH_DIRECT_BGRA8 && head.format != SH_DIRECT_RGBA8) return 0;
  out->seq = seq, out->presentNs = head.presentNs;
  out->width = head.width, out->height = head.height, out->stride = head.stride, out->format = head.format;
  out->pixels = s + SH_DIRECT_DATA, out->slot = i;
  return 1;
}

/* after copying the pixels: the card did not start on that slot meanwhile */
static inline int shDirectStill(const uint8_t *slots, uint64_t slotSize, const ShDirectFrame *f) {
  uint64_t before;
  memcpy(&before, slots + f->slot * slotSize, sizeof before);
  return before == f->seq;
}
