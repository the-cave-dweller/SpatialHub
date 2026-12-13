/* protocolo.h — the game's depth, between the layer (inside the game) and OdysseyVK's viewer (v1.13, phase 2).
   Both include it: capa/spatialhub_layer.cpp writes, src/profjuego.cpp reads.

   Shared memory `/dev/shm/odysseyvk-profundidad-<uid>` (ODYSSEYVK_PROFUNDIDAD_SHM changes it, for testing): a 4096-byte
   header and three slots. The layer imports the WHOLE region as Vulkan memory (VK_EXT_external_memory_host) and the
   game's card writes into it directly, in DLSS's own command buffer, in this order and with barriers between steps:
     1. slot.seqAntes = seq          (vkCmdUpdateBuffer)
     2. the depth data               (vkCmdCopyImageToBuffer, depth aspect)
     3. slot.seqDespues = seq        (vkCmdUpdateBuffer)
     4. header.ultimoSeq = seq       (vkCmdUpdateBuffer)
   with slot = seq % huecos. The viewer reads ultimoSeq, goes to its slot, reads seqDespues, copies the data and reads
   seqAntes: if both are seq, the frame is whole (had the card already started overwriting that slot, seqAntes would be
   seq + huecos).

   Written by the layer's CPU (once, on creation): magic, version, pid, sizes, format. Written by the viewer:
   `lectorLatido` (CLOCK_MONOTONIC in ns) on every map; the layer only copies while that heartbeat is less than 2 s old,
   so a game without 3D on does not pay for the copy.

   Version 2 (phase 3c): after the depth slots, three more with THE HUD MASK: the image where the game draws its HUD
   (MEASURED in Cyberpunk: 3840x2160 RGBA8, cleared to transparent every frame), reduced on the game's card to 960x540
   RGBA8 (each point, the average of 4x4); its alpha is the HUD. Same write order and same check, with `hudUltimoSeq`.
   If the game has no such image, `hudUltimoSeq` stays at 0.

   Version 3: each HUD slot holds up to ODVK_HUD_CAPAS layers of the same frame (MEASURED in Cyberpunk: in the menus two
   images are cleared to transparent per frame, the HUD and the menu) and, in its byte 8, how many (uint32). The HUD is
   their union: the maximum of their alphas.

   Version 4: `presentes`, how many frames the game has presented (written by the layer's CPU on every
   vkQueuePresentKHR). From it and `ultimoSeq` the viewer derives the game's FPS and the layer's (the depths it sends):
   with DLSS frame generation, the game's are twice as many.

   Version 5: `lectorQuiereHud`, written by the viewer with its heartbeat: 1 = wants the HUD mask, 0 = does not (the
   setting «HUD del juego en el plano de la pantalla» off). With 0 the layer does not even touch the HUD image in the
   game: the switch also turns off the work on the game's card.

   Version 6: `lectorTopeFps`, also from the viewer: how many copies per second the layer makes at most (the depth and
   the HUD mask); 0 = no cap. It is the setting «Tope de FPS de la capa» (Settings → Smoothness): without a cap, the game
   copies on every frame.

   (v1.18, same version) `origen`, in what used to be padding: where the layer takes the depth from, so the viewer can say
   so. 0 = the one the game gives DLSS; 1 = the most used depth buffer (depth by usage, without DLSS and on any card; it
   arrives one frame late). */
#pragma once
#include <stdint.h>

#define ODVK_PROF_MAGIA 0x4f564450u   /* "PDVO" */
#define ODVK_PROF_VERSION 6u
#define ODVK_PROF_HUECOS 3u
#define ODVK_PROF_CABECERA 4096u
#define ODVK_PROF_DATOS 64u           /* each slot's data starts here; seqAntes is at 0 */
#define ODVK_HUD_ANCHO 960u
#define ODVK_HUD_ALTO 540u
#define ODVK_HUD_CAPAS 2u             /* layers per slot: layer k starts at 64 + k * width * height * 4 */
#define ODVK_HUD_CUANTAS 8u           /* where, inside the slot, the number of layers is (uint32) */

typedef struct OdvkProfCabecera {
  uint32_t magia;
  uint32_t version;
  int32_t pid;            /* the game's process */
  uint32_t ancho, alto;   /* of the depth (DLSS's render size) */
  uint32_t formato;       /* the image's VkFormat: D32_SFLOAT, D24_UNORM_S8_UINT, D16_UNORM... */
  uint32_t bytesPunto;    /* 4 (D32, D24 with its top byte) or 2 (D16) */
  uint32_t huecos;
  uint64_t tamHueco;      /* bytes of each slot: 64 + data + 8 (seqDespues), rounded up to 4096 */
  uint64_t ultimoSeq;     /* written by the card; 0 = nothing yet */
  uint64_t lectorLatido;  /* written by the viewer */
  /* version 2: the HUD mask */
  uint32_t hudAncho, hudAlto;            /* ODVK_HUD_ANCHO x ODVK_HUD_ALTO */
  uint32_t hudBytesPunto;                /* 4: RGBA8, the alpha is the HUD */
  uint32_t hudHuecos;                    /* ODVK_PROF_HUECOS */
  uint64_t hudInicio;                    /* where its first slot starts, from the beginning of the region */
  uint64_t hudTamHueco;                  /* 64 + data + 8, rounded up */
  uint64_t hudUltimoSeq;                 /* written by the card; 0 = there is no HUD (or it was not found) */
  uint32_t hudFuenteAncho, hudFuenteAlto;  /* the game's HUD image, for the log */
  uint32_t hudCapasMax;                  /* version 3: ODVK_HUD_CAPAS */
  uint32_t origen;                       /* (v1.18) where it comes from: 0 = the one the game gives DLSS · 1 = the most used
                                            depth buffer, without DLSS (formerly padding: old viewers do not read it) */
  uint64_t presentes;                    /* version 4: frames presented by the game (offset 112) */
  uint32_t lectorQuiereHud;              /* version 5: written by the viewer; 1 = wants the mask (offset 120) */
  uint32_t lectorTopeFps;                /* version 6: written by the viewer; copies per second, 0 = no cap (124) */
  uint32_t lectorFuente;                 /* (v1.45, same version) written by the viewer: 0 = whatever the layer decides · 1 = only
                                            DLSS's · 2 = only the most used buffer (128; padding in older layers) */
  uint32_t readerReserved;               /* keeps readerPci naturally aligned in both the 32-bit and 64-bit layers */
  uint64_t readerPci;                    /* offset 136, actual depth reader's device; zero with an older reader */
  uint64_t readerPciAt;                  /* CLOCK_MONOTONIC ns; old viewers never renew the device identity */
} OdvkProfCabecera;

/* (v1.18) MAKO'S FRAME GENERATION: how many frames the game presents (`reales`, counted by this layer, above MAKO) and how
   many arrive below MAKO (`salida`, real and generated: counted by the counter, a second layer in this same library,
   VK_LAYER_odysseyvk_contador, which the meta-layer VK_LAYER_odysseyvk_mako_contado puts below MAKO with
   ODYSSEYVK_CONTAR_MAKO=1). Like vkDaedalus's counter (VK_LAYER_VKDAEDALUS_present_counter). A separate region,
   /odysseyvk-fg-<pid> (the depth one only exists with DLSS), created by the counter or, since v1.27, by this layer on the
   first present; the viewer derives the FPS from both counts. Only atomic adds on each present: no logging, nothing else */
#define ODVK_FG_MAGIA 0x4746564fu   /* "OVFG" */
#define ODVK_FG_VERSION 1u
#define ODVK_FG_TAM 4096u
typedef struct OdvkFgCuenta {
  uint32_t magia, version;
  int32_t pid;
  uint32_t modoPresenta;   /* (v1.27, in what used to be padding) the VkPresentModeKHR of the game's swapchain + 1; 0 = unknown */
  uint64_t reales;   /* the game's (above MAKO) */
  uint64_t salida;   /* those coming out of MAKO (below): real and generated */
  uint64_t reflexDeviceMode;  /* offset 32, actual presenting device and accepted Reflex mode; zero in older layers */
  uint64_t reflexFrames;  /* offset 40: swapchain epoch, unique simulation starts and presents; zero when unavailable */
  uint64_t reflexRenderWork;  /* offset 48: matching epoch/present tag and out-of-band render submissions */
} OdvkFgCuenta;

/* where each thing is inside the region */
static inline uint64_t odvkHueco(const OdvkProfCabecera *c, uint64_t i) {
  return ODVK_PROF_CABECERA + i * c->tamHueco;
}
static inline uint64_t odvkSeqDespues(const OdvkProfCabecera *c) {
  return c->tamHueco - 8;   /* inside the slot */
}
static inline uint64_t odvkHudHueco(const OdvkProfCabecera *c, uint64_t i) {
  return c->hudInicio + i * c->hudTamHueco;
}
