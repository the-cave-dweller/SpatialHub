/* motion_share.h — (3.1.4) the game's motion vectors, from the layer (inside the game) to Weft in the viewer.
   Both include it: capa/motion_export.h writes, src/game_motion.h reads.

   Why: Weft makes its frames from the captured picture alone, by measuring the motion between two real frames (optical
   flow, weft.h). With few real frames and a fast turn of the camera that measure fails: MEASURED live in Cyberpunk 2077 with
   path tracing and Ray Reconstruction, 26 real frames a second, 7 to 8 generated per real one, and the camera turning
   showed heavy artifacts. The game knows its motion exactly and hands it to DLSS on every frame: the same evaluate the layer
   already copies the depth from (protocolo.h) reads the motion vectors, and capa/neural_hook.h already tells which image
   they are (neural_motion.h).

   A region of its own, `/dev/shm/spatialhub-motion-<uid>` (SPATIALHUB_MOTION_SHM changes it, for testing), apart from the
   depth's so neither protocol changes: a 4096-byte header and three slots of a fixed size (the largest field), so it is
   made once per device and never remade when DLSS changes its render size. The layer imports the whole region as Vulkan
   memory (VK_EXT_external_memory_host; DLSS only runs on NVIDIA, where the import works) and the game's card writes it in
   DLSS's own command buffer, right before the launch that reads the vectors:
     1. the slot's head, with seqBefore = seq       (vkCmdUpdateBuffer: what the card writes, so it always matches the data)
     2. the vectors, reduced on the game's card     (vkCmdBlitImage, nearest, to at most kMaxW x kMaxH, then
                                                     vkCmdCopyImageToBuffer: R16G16_SFLOAT, two channels whatever the game's)
     3. the slot's seqAfter = seq                   (vkCmdUpdateBuffer, the slot's last 8 bytes)
     4. header.lastSeq = seq
   with slot = seq % kSlots and barriers between the steps, as protocolo.h. The viewer reads lastSeq, then that slot's
   seqAfter, the data and its seqBefore: if both are seq the slot is whole.

   The vectors are as the game gives them: at DLSS's render size (before upscaling), in whatever units the game uses (pixels
   of the render size, UV or clip space, and either sign). The layer cannot read DLSS's own scale parameters, so the viewer
   learns the units by comparing the vectors with its own flow (src/game_motion.h, Units). The camera's jitter is a fraction
   of a render pixel: far below what Weft measures, and not separated.

   Written by the viewer: `readerBeat` (CLOCK_MONOTONIC in ns) and `readerWants` (1 = Weft runs over this game and wants
   them). The layer copies nothing unless both say so within the last 2 s: a game without Weft pays nothing. */
#pragma once
#include <stdint.h>

#define SH_MOTION_MAGIC 0x564d4853u   /* "SHMV" */
#define SH_MOTION_VERSION 1u
#define SH_MOTION_SLOTS 3u
#define SH_MOTION_HEADER 4096u
#define SH_MOTION_DATA 64u           /* each slot's data starts here; its head is before it */
#define SH_MOTION_MAX_W 480u         /* the field: the render size divided by a whole factor until it fits */
#define SH_MOTION_MAX_H 272u
#define SH_MOTION_BYTES 4u           /* R16G16_SFLOAT */

/* where the layer took the vectors from (ShMotionSlot::flags) */
#define SH_MOTION_FROM_NEURAL 1u     /* the neural hook's identification (neural_motion.h): two or four channels */
#define SH_MOTION_FROM_LAUNCH 2u     /* the layer's own: the two-channel float image the launch names (motion_export.h) */

typedef struct ShMotionHeader {
  uint32_t magic;
  uint32_t version;
  int32_t pid;             /* the game's process */
  uint32_t slots;          /* SH_MOTION_SLOTS */
  uint64_t slotSize;       /* bytes of each slot: 64 + kMaxW * kMaxH * 4 + 8, rounded up to 4096 */
  uint64_t lastSeq;        /* written by the card; 0 = nothing yet */
  uint64_t readerBeat;     /* written by the viewer */
  uint32_t readerWants;    /* written by the viewer: 1 = Weft over this game wants the vectors */
  uint32_t copies;         /* written by the layer's CPU: slots recorded (for the log) */
} ShMotionHeader;

/* the head of each slot, written by the card with the data (step 1) */
typedef struct ShMotionSlot {
  uint64_t seqBefore;
  uint64_t presents;       /* the game's presents when the copy was recorded: the frame it belongs to is the next one */
  uint64_t recordNs;       /* CLOCK_MONOTONIC when it was recorded (the card writes it later) */
  uint32_t renderW, renderH;   /* the vectors' own size (DLSS's render size) */
  uint32_t fieldW, fieldH;     /* the data's size */
  uint32_t sourceFormat;       /* the vectors' VkFormat */
  uint32_t flags;              /* SH_MOTION_FROM_* */
  uint64_t depthSeq;           /* the depth region's seq recorded in the same evaluate (0 = none) */
} ShMotionSlot;

static inline uint64_t shMotionSlotOffset(const ShMotionHeader *h, uint64_t i) { return SH_MOTION_HEADER + i * h->slotSize; }
static inline uint64_t shMotionSlotSize(uint64_t align) {
  const uint64_t a = align < 4096 ? 4096 : align;
  const uint64_t bytes = SH_MOTION_DATA + (uint64_t)SH_MOTION_MAX_W * SH_MOTION_MAX_H * SH_MOTION_BYTES + 8;
  return (bytes + a - 1) / a * a;
}
/* the field for vectors of w x h: divided by the least whole factor that fits it in kMaxW x kMaxH */
static inline void shMotionField(uint32_t w, uint32_t h, uint32_t *fw, uint32_t *fh) {
  uint32_t f = 1;
  while ((w + f - 1) / f > SH_MOTION_MAX_W || (h + f - 1) / f > SH_MOTION_MAX_H) f++;
  *fw = w / f > 0 ? w / f : 1, *fh = h / f > 0 ? h / f : 1;
}
