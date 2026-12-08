/* motion_export.h — (3.1.4) the layer's side of motion_share.h: the game's motion vectors, reduced on the game's card and
   copied to the viewer's Weft once per game frame. Included by spatialhub_layer.cpp after neural_hook.h; everything here
   runs on the game's threads, inside its DLSS launches.

   Which image: the neural hook's identification when the plugin is in (neural_motion.h: two channels, or Cyberpunk's
   R16G16B16A16, which only that hook can tell from the colour input, because only it knows which handles DLSS reads as
   textures), and only if this very launch names it, so the image is alive in this command buffer. Without the plugin, the
   two-channel float image that the launch names (DLSS Super Resolution's usual vectors): of the depth's size when the
   layer knows the frame's depth, or the only such image. With neither, nothing is copied and Weft goes on with its own
   flow.

   What it costs the game, by the rules of docs/RUNTIME-PERFORMANCE.md:
     - nothing at all unless the viewer's heartbeat and `readerWants` are less than 2 s old (Weft over this game);
     - one copy per game frame at most (the first evaluate after a present), nothing waited for on the CPU: a nearest
       vkCmdBlitImage to at most 480x272 and one vkCmdCopyImageToBuffer of at most 510 KB to the shared memory, which the
       card writes through the bus as one linear transfer (the same way the depth goes, the device-memory rule is about the
       scattered writes of a format conversion: the blit does that on the card, into an image of ours);
     - behind Smoke with the depth copy (feature_guard.h, kDepthCopy): what holds or reduces the depth copy holds or reduces
       this, and the probe that measures the depth copy measures both;
     - SPATIALHUB_WEFT_MOTION=0 switches it off (no TRANSFER_SRC added to any image either). */
#pragma once

#include "motion_share.h"

/* defined further down in spatialhub_layer.cpp */
void buscarEn(Dispositivo *d, const uint8_t *p, size_t bytes, std::vector<VkImageView> &out);
bool guardActive();
uint64_t monotonoNs();

struct MotionExport {
  int fd = -1;
  uint8_t *shm = nullptr;
  uint64_t size = 0, slotSize = 0;
  VkBuffer buf = VK_NULL_HANDLE;
  VkDeviceMemory mem = VK_NULL_HANDLE;
  VkImage field = VK_NULL_HANDLE;   /* ours: R16G16_SFLOAT, SH_MOTION_MAX_W x SH_MOTION_MAX_H */
  VkDeviceMemory fieldMem = VK_NULL_HANDLE;
  bool failed = false, readerSeen = false;
  uint64_t seq = 0;
  long lastPresents = -1;
  double nextReduced = 0.0;
  VkImage told = VK_NULL_HANDLE;    /* the last image noted in the log */
  long copies = 0, noSource = 0;
  long scanFrame = -1;   /* the game frame of the last launches looked through, and how many: at most kScans a frame */
  int scans = 0;
  std::string name;
};

bool motionWanted() {
  static const bool on = [] {
    const char *e = std::getenv("SPATIALHUB_WEFT_MOTION");
    return !(e && e[0] == '0');
  }();
  return on;
}

std::string motionShmName() {
  if (const char *e = std::getenv("SPATIALHUB_MOTION_SHM")) return e;
  return "/spatialhub-motion-" + std::to_string((long)getuid());
}

bool motionVectorFormat(VkFormat f) {
  return f == VK_FORMAT_R16G16_SFLOAT || f == VK_FORMAT_R32G32_SFLOAT || f == VK_FORMAT_R16G16B16A16_SFLOAT ||
         f == VK_FORMAT_R32G32B32A32_SFLOAT;
}

/* in vkCreateImage: a float image of two or four channels that a shader or a draw writes may be the vectors, and a blit
   needs TRANSFER_SRC. Only on NVIDIA (DLSS) and at least 320 wide; the HUD mask does the same with the RGBA8 targets */
void motionUsage(Dispositivo *d, VkImageCreateInfo &c) {
  if (!motionWanted() || !d || !d->nvidia || !motionVectorFormat(c.format) || c.extent.width < 320 || c.samples != VK_SAMPLE_COUNT_1_BIT) return;
  if (c.usage & (VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) c.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
}

/* the region and our field image, once per device; with g_mx */
bool motionOpen(Dispositivo *d) {
  if (!d->motion) d->motion = new MotionExport;
  MotionExport *m = d->motion;
  if (m->shm) return true;
  if (m->failed) return false;
  auto fail = [&](const char *why) {
    anota("[motion] no shared memory for the motion vectors (%s): Weft keeps its own flow", why);
    m->failed = true;
    return false;
  };
  if (!d->hostPtrProps || !d->createBuffer || !d->blit || !d->updateBuf || !d->imgReqs || !d->bindImg) return fail("the device lacks a function");
  const uint64_t a = d->alineacionHost < 4096 ? 4096 : d->alineacionHost;
  m->slotSize = shMotionSlotSize(a);
  m->size = (SH_MOTION_HEADER + SH_MOTION_SLOTS * m->slotSize + a - 1) / a * a;
  m->name = motionShmName();
  shm_unlink(m->name.c_str());
  m->fd = shm_open(m->name.c_str(), O_CREAT | O_RDWR, 0600);
  if (m->fd < 0 || ftruncate(m->fd, (off_t)m->size) != 0) return fail(std::strerror(errno));
  void *base = MAP_FAILED;
  if (a <= (uint64_t)sysconf(_SC_PAGESIZE)) {
    base = mmap(nullptr, m->size, PROT_READ | PROT_WRITE, MAP_SHARED, m->fd, 0);
  } else {
    void *spare = mmap(nullptr, m->size + a, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (spare != MAP_FAILED) base = mmap((void *)(((uintptr_t)spare + a - 1) / a * a), m->size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, m->fd, 0);
  }
  if (base == MAP_FAILED) return fail("mmap");
  m->shm = (uint8_t *)base;
  std::memset(m->shm, 0, SH_MOTION_HEADER);
  /* the card writes straight into it (the depth's usual way; no mirror: DLSS is NVIDIA's, whose driver imports it) */
  VkMemoryHostPointerPropertiesEXT hp{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
  if (d->hostPtrProps(d->dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, m->shm, &hp) != VK_SUCCESS) return fail("no host pointer import");
  VkExternalMemoryBufferCreateInfo eb{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
  eb.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.pNext = &eb, bi.size = m->size, bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  if (d->createBuffer(d->dev, &bi, nullptr, &m->buf) != VK_SUCCESS) return m->buf = VK_NULL_HANDLE, fail("vkCreateBuffer");
  VkMemoryRequirements mr{};
  d->bufReqs(d->dev, m->buf, &mr);
  uint32_t type = UINT32_MAX;
  for (uint32_t i = 0; i < 32; i++)
    if ((mr.memoryTypeBits & hp.memoryTypeBits) & (1u << i)) {
      type = i;
      break;
    }
  VkImportMemoryHostPointerInfoEXT imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
  imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, imp.pHostPointer = m->shm;
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.pNext = &imp, ai.allocationSize = m->size, ai.memoryTypeIndex = type;
  if (type == UINT32_MAX || d->alloc(d->dev, &ai, nullptr, &m->mem) != VK_SUCCESS || d->bind(d->dev, m->buf, m->mem, 0) != VK_SUCCESS)
    return fail("the driver does not import it");
  /* the field: the game's vectors reduced into it on the card, then copied whole */
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D, ci.format = VK_FORMAT_R16G16_SFLOAT, ci.extent = {SH_MOTION_MAX_W, SH_MOTION_MAX_H, 1};
  ci.mipLevels = ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT, ci.tiling = VK_IMAGE_TILING_OPTIMAL;
  ci.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if (d->createImage(d->dev, &ci, nullptr, &m->field) != VK_SUCCESS) return m->field = VK_NULL_HANDLE, fail("vkCreateImage");
  VkMemoryRequirements ir{};
  d->imgReqs(d->dev, m->field, &ir);
  VkMemoryAllocateInfo fi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  fi.allocationSize = ir.size, fi.memoryTypeIndex = tipoMemoria(d, ir.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (fi.memoryTypeIndex == UINT32_MAX || d->alloc(d->dev, &fi, nullptr, &m->fieldMem) != VK_SUCCESS || d->bindImg(d->dev, m->field, m->fieldMem, 0) != VK_SUCCESS)
    return fail("no memory for the field");
  ShMotionHeader *h = (ShMotionHeader *)m->shm;
  h->version = SH_MOTION_VERSION, h->pid = (int32_t)getpid(), h->slots = SH_MOTION_SLOTS, h->slotSize = m->slotSize;
  std::atomic_thread_fence(std::memory_order_release);
  h->magic = SH_MOTION_MAGIC;
  anota("[motion] %s ready: %u slots of %llu bytes, fields up to %ux%u R16G16_SFLOAT", m->name.c_str(), SH_MOTION_SLOTS,
        (unsigned long long)m->slotSize, SH_MOTION_MAX_W, SH_MOTION_MAX_H);
  return true;
}

/* when closing the device, outside g_mx */
void motionClose(Dispositivo *d) {
  MotionExport *m = d->motion;
  if (!m) return;
  if (m->buf || m->field) d->devWaitIdle(d->dev);
  if (m->field) d->destroyImage(d->dev, m->field, nullptr);
  if (m->fieldMem) d->free(d->dev, m->fieldMem, nullptr);
  if (m->buf) d->destroyBuffer(d->dev, m->buf, nullptr);
  if (m->mem) d->free(d->dev, m->mem, nullptr);
  bool mine = false;
  if (m->shm) {
    /* ours, and still the one under that name (another device of this game may have made a newer one since) */
    struct stat a{}, b{};
    mine = ((ShMotionHeader *)m->shm)->pid == (int32_t)getpid() && fstat(m->fd, &a) == 0 && stat(("/dev/shm" + m->name).c_str(), &b) == 0 &&
           a.st_ino == b.st_ino;
    if (m->copies) anota("[motion] closing: %ld fields of motion vectors sent to Weft", m->copies);
    munmap(m->shm, m->size);
  }
  if (m->fd >= 0) close(m->fd);
  if (mine) shm_unlink(m->name.c_str());
  delete m;
  d->motion = nullptr;
}

bool motionReader(MotionExport *m) {
  if (!m || !m->shm) return false;
  const volatile ShMotionHeader *h = (const volatile ShMotionHeader *)m->shm;
  const uint64_t beat = h->readerBeat, t = monotonoNs();
  return h->readerWants == 1 && beat > 0 && t >= beat && t - beat < 2000000000ull;
}

/* the images a launch names, with the size fix the neural hook uses for CUDA's extras (a 32-bit size read as 8 bytes) */
void motionNamed(Dispositivo *d, const VkCuLaunchInfoNVX *li, std::vector<VkImage> &out) {
  if (!li) return;
  std::vector<VkImageView> views;
  for (size_t i = 0; li->pParams && i < li->paramCount && i < 64; i++)
    if (li->pParams[i]) buscarEn(d, (const uint8_t *)li->pParams[i], 4, views);
  /* CUDA's extras {BUFFER_POINTER=1, ptr, BUFFER_SIZE=2, &size, END=0}: the driver says extraCount 1 for all of it (MEASURED
     in Cyberpunk and in the plugin's hold_test), so it is read up to its END, as the neural hook does */
  if (li->pExtras && li->extraCount >= 1 && (uintptr_t)li->pExtras[0] == 1) {
    const void *buf = nullptr;
    size_t size = 0;
    for (size_t i = 0; i + 1 < 8; i += 2) {
      const uintptr_t key = (uintptr_t)li->pExtras[i];
      if (key == 0) break;
      if (key == 1) buf = li->pExtras[i + 1];
      else if (key == 2 && li->pExtras[i + 1]) size = *(const size_t *)li->pExtras[i + 1];
      else if (key > 2) break;
    }
    if (size > (1u << 20)) size &= 0xffffffffu;
    if (buf && size >= 4 && size <= (1u << 20)) buscarEn(d, (const uint8_t *)buf, std::min<size_t>(size, 4096), views);
  }
  for (VkImageView v : views) {
    const auto vv = d->vistas.find(v);
    if (vv != d->vistas.end() && std::find(out.begin(), out.end(), vv->second.img) == out.end()) out.push_back(vv->second.img);
  }
}

/* the copy, in the game's command buffer (the four writes of motion_share.h); with g_mx */
void motionRecord(Dispositivo *d, VkCommandBuffer cb, VkImage img, const Imagen &im, uint32_t flags, uint64_t depthSeq) {
  MotionExport *m = d->motion;
  marcarLectura(d, img);
  const uint64_t seq = ++m->seq;
  const uint64_t slot = SH_MOTION_HEADER + (seq % SH_MOTION_SLOTS) * m->slotSize;
  uint32_t fw = 1, fh = 1;
  shMotionField(im.w, im.h, &fw, &fh);
  ShMotionSlot head{};
  head.seqBefore = seq, head.presents = (uint64_t)d->presentes, head.recordNs = monotonoNs();
  head.renderW = im.w, head.renderH = im.h, head.fieldW = fw, head.fieldH = fh, head.sourceFormat = (uint32_t)im.formato, head.flags = flags;
  head.depthSeq = depthSeq;
  VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  auto step = [&](VkPipelineStageFlags from, VkAccessFlags access) {
    mb.srcAccessMask = access, mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    d->barrier(cb, from, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
  };
  /* what the game wrote into the vectors, visible to the blit; our field to destination (what it held does not matter) */
  VkImageMemoryBarrier fb{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  fb.srcQueueFamilyIndex = fb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, fb.image = m->field;
  fb.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  fb.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, fb.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  fb.srcAccessMask = 0, fb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 1, &fb);
  d->updateBuf(cb, m->buf, slot, sizeof head, &head);
  /* the reduction: nearest, so no vector is invented across an object's edge. The game's image is read as GENERAL without
     changing its layout, like the depth and the HUD (NVIDIA's driver does not look at layouts; DLSS only exists there) */
  VkImageBlit r{};
  r.srcSubresource = r.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  r.srcOffsets[1] = {(int32_t)im.w, (int32_t)im.h, 1};
  r.dstOffsets[1] = {(int32_t)fw, (int32_t)fh, 1};
  d->blit(cb, img, VK_IMAGE_LAYOUT_GENERAL, m->field, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r, VK_FILTER_NEAREST);
  fb.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, fb.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  fb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, fb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &fb);
  VkBufferImageCopy c{};
  c.bufferOffset = slot + SH_MOTION_DATA;
  c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  c.imageExtent = {fw, fh, 1};
  d->copyImgBuf(cb, m->field, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m->buf, 1, &c);
  step(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  d->updateBuf(cb, m->buf, slot + m->slotSize - 8, 8, &seq);
  step(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  d->updateBuf(cb, m->buf, offsetof(ShMotionHeader, lastSeq), 8, &seq);
  /* visible to the viewer, and nothing the game records later touches the vectors before our blit has read them */
  mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT;
  mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT | VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
  ((ShMotionHeader *)m->shm)->copies = (uint32_t)++m->copies;
}

/* at each DLSS launch, before it goes down and outside g_mx: the vectors of this game frame, once. `depth` is the layer's
   choice of depth for this launch (its size is the render size); `named` what the neural hook gathered from this launch */
void motionAtLaunch(Dispositivo *d, VkCommandBuffer cb, const VkCuLaunchInfoNVX *li, VkImage depth, const Imagen &depthIm,
                    const std::vector<NeuralNamed> &named) {
  if (!motionWanted() || !d->nvidia) return;
  {
    std::lock_guard<std::mutex> g(g_mx);
    if (!d->motion) d->motion = new MotionExport;
    MotionExport *m = d->motion;
    if (m->failed) return;
    if (m->shm && !motionReader(m)) {
      if (m->readerSeen) anota("[motion] Weft stopped reading the motion vectors: no copies until it is back");
      m->readerSeen = false;
      return;
    }
    if (m->lastPresents == d->presentes) return;   /* once per game frame */
    /* the launches of an evaluate that name the vectors come early in it (the first that reads the colour input); a game
       whose kernels never name any is looked through for a few launches a frame, not all of them */
    constexpr int kScans = 24;
    if (m->scanFrame != d->presentes) m->scanFrame = d->presentes, m->scans = 0;
    if (++m->scans > kScans) return;
  }
  /* the neural hook's identification, if the plugin is in: only its lock, never with g_mx */
  std::vector<VkImage> identified;
  if (d->neural && d->neural->self) {
    std::lock_guard<std::mutex> g(d->neural->mx);
    for (const NeuralIdent &id : d->neural->idents)
      if (id.agreed >= 2 && id.motion.img != VK_NULL_HANDLE) identified.push_back(id.motion.img);
  }
  std::lock_guard<std::mutex> g(g_mx);
  VkImage pick = VK_NULL_HANDLE;
  uint32_t flags = 0;
  for (VkImage i : identified)
    for (const NeuralNamed &x : named)
      if (x.img == i && pick == VK_NULL_HANDLE) pick = i, flags = SH_MOTION_FROM_NEURAL;
  if (pick == VK_NULL_HANDLE) {
    /* the two-channel float image the launch names: of the depth's size when the layer knows this frame's depth, and
       otherwise only if it is the one such image the launch names */
    std::vector<VkImage> images;
    motionNamed(d, li, images);
    int twos = 0;
    for (VkImage i : images) {
      const auto it = d->imagenes.find(i);
      if (it == d->imagenes.end()) continue;
      const Imagen &im = it->second;
      if (!(im.formato == VK_FORMAT_R16G16_SFLOAT || im.formato == VK_FORMAT_R32G32_SFLOAT) || im.muestras != VK_SAMPLE_COUNT_1_BIT || im.w < 64) continue;
      twos++;
      if (depth == VK_NULL_HANDLE || (im.w == depthIm.w && im.h == depthIm.h)) pick = i, flags = SH_MOTION_FROM_LAUNCH;
    }
    if (depth == VK_NULL_HANDLE && twos > 1) pick = VK_NULL_HANDLE;
  }
  if (pick == VK_NULL_HANDLE) {
    d->motion->noSource++;
    return;
  }
  const auto it = d->imagenes.find(pick);
  if (it == d->imagenes.end()) return;
  const Imagen im = it->second;
  if (!(im.uso & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) || im.w < 16 || im.h < 16) {
    if (d->motion->told != pick) {
      anota("[motion] the vectors %ux%u %s were made without TRANSFER_SRC (created before the layer added it): not copied", im.w, im.h, formato(im.formato).c_str());
      d->motion->told = pick;
    }
    return;
  }
  if (!motionOpen(d)) return;
  MotionExport *m = d->motion;
  if (!motionReader(m)) return;   /* made now: the viewer finds it and says it reads it */
  if (!m->readerSeen) anota("[motion] Weft reads the motion vectors: one field per game frame");
  m->readerSeen = true;
  /* Smoke: with the depth copy (feature_guard.h) */
  if (guardActive() && d->guard.hold(fguard::kDepthCopy)) return;
  if (guardActive() && d->guard.reduced(fguard::kDepthCopy)) {
    const double t = ahora();
    if (t < m->nextReduced) return;
    m->nextReduced = t + 1.0 / fguard::kReducedPerSecond;
  }
  if (m->told != pick) {
    uint32_t fw = 1, fh = 1;
    shMotionField(im.w, im.h, &fw, &fh);
    anota("[motion] the motion vectors: %p %ux%u %s (%s), sent as %ux%u", (void *)pick, im.w, im.h, formato(im.formato).c_str(),
          flags == SH_MOTION_FROM_NEURAL ? "the neural hook's identification" : "the two-channel float image the launch names", fw, fh);
    m->told = pick;
  }
  m->lastPresents = d->presentes;
  motionRecord(d, cb, pick, im, flags, d->shm ? d->seq : 0);
  d->guard.worked(fguard::kDepthCopy);
}
