/* test_direct_frames.cpp — (3.2.34) the direct frames' protocol (capa/direct_share.h), the viewer's reader (src/direct_frames.h)
   against a writer of its own that does what the game's card does, and when the launcher arms it (src/direct_arm.h). (4.0) And
   the layer the path lives in: what the launcher finds installed (src/layer_bridge.h) and what the viewer says of an armed game
   with no region. No Vulkan, no game: tools/test_direct_frames.sh builds and runs it; tools/test_direct_present.sh is the one
   with a card and a window. */
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include <sys/wait.h>
#include <cstddef>

#include "../src/direct_arm.h"
#include "../src/direct_frames.h"
#include "../src/layer_bridge.h"

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                              \
  do {                                                                        \
    g_checks++;                                                               \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

namespace {

/* the four writes of direct_share.h, as the card does them; `upTo` stops after that step (1..4) to leave a frame half written */
void writeFrame(ShDirectHeader *h, uint8_t *slots, uint64_t seq, uint32_t w, uint32_t hgt, uint32_t format, uint8_t fill, int upTo = 4) {
  uint8_t *s = slots + shDirectSlotOf(seq) * h->slotSize;
  ShDirectSlot head{};
  head.seqBefore = seq, head.presentNs = 1000 + seq, head.width = w, head.height = hgt, head.stride = w * 4, head.format = format;
  head.generation = h->generation;
  std::memcpy(s, &head, sizeof head);
  if (upTo < 2) return;
  std::memset(s + SH_DIRECT_DATA, fill, (size_t)w * hgt * 4);
  if (upTo < 3) return;
  std::memcpy(s + h->slotSize - 8, &seq, 8);
  if (upTo < 4) return;
  __atomic_store_n(&h->lastSeq, seq, __ATOMIC_RELEASE);
}

void sizes() {
  const uint64_t s4k = shDirectSlotSize(3840, 2160, 4096);
  CHECK(s4k % 4096 == 0);
  CHECK(s4k >= SH_DIRECT_DATA + 3840ull * 2160 * 4 + 8);
  CHECK(s4k < SH_DIRECT_DATA + 3840ull * 2160 * 4 + 8 + 4096);
  CHECK(shDirectSlotSize(64, 64, 65536) % 65536 == 0);   /* a card that wants a bigger alignment */
  CHECK(shDirectSlotSize(64, 64, 0) % 4096 == 0);
  CHECK(shDirectTotal(s4k, 4096) == SH_DIRECT_HEADER + 3 * s4k);
  CHECK(shDirectSlotOffset(s4k, 0) == SH_DIRECT_HEADER && shDirectSlotOffset(s4k, 2) == SH_DIRECT_HEADER + 2 * s4k);
  CHECK(shDirectSlotOf(1) == 1 && shDirectSlotOf(3) == 0 && shDirectSlotOf(4) == 1);
  /* what the card writes with vkCmdUpdateBuffer and vkCmdCopyImageToBuffer must start on a multiple of four */
  CHECK(sizeof(ShDirectSlot) % 4 == 0 && sizeof(ShDirectSlot) <= SH_DIRECT_DATA);
  CHECK(offsetof(ShDirectHeader, lastSeq) % 4 == 0);
  CHECK(sizeof(ShDirectHeader) <= SH_DIRECT_HEADER);
}

void readerOn() {
  ShDirectHeader h{};
  const uint64_t now = 100ull * 1000000000ull;
  CHECK(!shDirectReaderOn(&h, now));               /* nobody ever */
  h.readerWants = 1, h.readerBeat = now - 500000000ull;
  CHECK(shDirectReaderOn(&h, now));
  h.readerBeat = now + 3000000ull;                 /* written after the layer looked at the clock */
  CHECK(shDirectReaderOn(&h, now));
  h.readerBeat = now - SH_DIRECT_STALE_NS - 1;     /* the viewer died */
  CHECK(!shDirectReaderOn(&h, now));
  h.readerBeat = now + 60ull * 1000000000ull;      /* another clock, a stale file */
  CHECK(!shDirectReaderOn(&h, now));
  h.readerBeat = now, h.readerWants = 0;           /* alive, and not asking (handed the screen over) */
  CHECK(!shDirectReaderOn(&h, now));
}

void protocol() {
  const uint32_t w = 320, hgt = 200;
  ShDirectHeader h{};
  h.magic = SH_DIRECT_MAGIC, h.version = SH_DIRECT_VERSION, h.slots = SH_DIRECT_SLOTS;
  h.generation = 1, h.slotSize = shDirectSlotSize(w, hgt, 4096), h.total = shDirectTotal(h.slotSize, 4096);
  std::vector<uint8_t> slots(SH_DIRECT_SLOTS * h.slotSize, 0);
  ShDirectFrame f{};
  CHECK(!shDirectLatest(&h, slots.data(), slots.size(), 0, &f));   /* nothing yet */
  writeFrame(&h, slots.data(), 1, w, hgt, SH_DIRECT_BGRA8, 0x11);
  CHECK(shDirectLatest(&h, slots.data(), slots.size(), 0, &f));
  CHECK(f.seq == 1 && f.width == w && f.height == hgt && f.stride == w * 4 && f.format == SH_DIRECT_BGRA8 && f.presentNs == 1001);
  CHECK(f.pixels[0] == 0x11 && f.pixels[(size_t)w * hgt * 4 - 1] == 0x11);
  CHECK(shDirectStill(slots.data(), h.slotSize, &f));
  CHECK(!shDirectLatest(&h, slots.data(), slots.size(), 1, &f));   /* not newer than the one taken */
  /* the next frame, step by step: until the card has written lastSeq the reader still has frame 1, whole */
  for (int step = 1; step <= 3; step++) {
    writeFrame(&h, slots.data(), 2, w, hgt, SH_DIRECT_RGBA8, 0x22, step);
    CHECK(!shDirectLatest(&h, slots.data(), slots.size(), 1, &f));
    CHECK(shDirectLatest(&h, slots.data(), slots.size(), 0, &f) && f.seq == 1 && f.pixels[0] == 0x11);
  }
  writeFrame(&h, slots.data(), 2, w, hgt, SH_DIRECT_RGBA8, 0x22);
  CHECK(shDirectLatest(&h, slots.data(), slots.size(), 1, &f) && f.seq == 2 && f.format == SH_DIRECT_RGBA8 && f.pixels[5] == 0x22);
  /* the card starts on the slot the reader is copying (frame 5 goes where 2 is): the copy is thrown away */
  ShDirectFrame taken = f;
  writeFrame(&h, slots.data(), 3, w, hgt, SH_DIRECT_BGRA8, 0x33);
  writeFrame(&h, slots.data(), 4, w, hgt, SH_DIRECT_BGRA8, 0x44);
  CHECK(shDirectStill(slots.data(), h.slotSize, &taken));
  writeFrame(&h, slots.data(), 5, w, hgt, SH_DIRECT_BGRA8, 0x55, 1);
  CHECK(!shDirectStill(slots.data(), h.slotSize, &taken));
  /* and with lastSeq still at 4, the newest whole one is 4 */
  CHECK(shDirectLatest(&h, slots.data(), slots.size(), 2, &f) && f.seq == 4 && f.pixels[0] == 0x44);
  writeFrame(&h, slots.data(), 5, w, hgt, SH_DIRECT_BGRA8, 0x55);
  /* a slot whose closing seq is another frame's, or of another layout, is not a frame */
  uint8_t *s5 = slots.data() + shDirectSlotOf(5) * h.slotSize;
  const uint64_t other = 2;
  std::memcpy(s5 + h.slotSize - 8, &other, 8);
  CHECK(!shDirectLatest(&h, slots.data(), slots.size(), 4, &f));
  const uint64_t five = 5;
  std::memcpy(s5 + h.slotSize - 8, &five, 8);
  CHECK(shDirectLatest(&h, slots.data(), slots.size(), 4, &f));
  h.generation = 2;
  CHECK(!shDirectLatest(&h, slots.data(), slots.size(), 4, &f));
  h.generation = 1;
  /* a head that does not fit its slot, or a format nobody knows */
  ShDirectSlot head;
  std::memcpy(&head, s5, sizeof head);
  ShDirectSlot bad = head;
  bad.height = 100000;
  std::memcpy(s5, &bad, sizeof bad);
  CHECK(!shDirectLatest(&h, slots.data(), slots.size(), 4, &f));
  bad = head, bad.stride = w * 4 - 4;
  std::memcpy(s5, &bad, sizeof bad);
  CHECK(!shDirectLatest(&h, slots.data(), slots.size(), 4, &f));
  bad = head, bad.format = 77;
  std::memcpy(s5, &bad, sizeof bad);
  CHECK(!shDirectLatest(&h, slots.data(), slots.size(), 4, &f));
  std::memcpy(s5, &head, sizeof head);
  CHECK(shDirectLatest(&h, slots.data(), slots.size(), 4, &f));
  /* a reader that mapped the slots before the layout grew does not read past what it has */
  CHECK(!shDirectLatest(&h, slots.data(), h.slotSize, 4, &f));   /* frame 5 is in slot 2, and only slot 0 is mapped */
}

/* the layer's part of the region, by hand: header, then a layout for w x h */
struct Writer {
  std::string name;
  int fd = -1;
  ShDirectHeader *h = nullptr;
  uint8_t *base = nullptr;
  uint64_t mapped = 0;
  bool create(const std::string &n) {
    name = n;
    shm_unlink(name.c_str());
    fd = shm_open(name.c_str(), O_CREAT | O_RDWR, 0600);
    if (fd < 0 || ftruncate(fd, SH_DIRECT_HEADER) != 0) return false;
    return map(SH_DIRECT_HEADER);
  }
  bool map(uint64_t bytes) {
    if (base) munmap(base, mapped);
    void *m = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (m == MAP_FAILED) return false;
    base = (uint8_t *)m, mapped = bytes, h = (ShDirectHeader *)m;
    return true;
  }
  void announce() {
    std::memset(h, 0, SH_DIRECT_HEADER);
    h->version = SH_DIRECT_VERSION, h->pid = (int32_t)getpid(), h->slots = SH_DIRECT_SLOTS;
    h->state = SH_DIRECT_PASS, h->reason = SH_DIRECT_WHY_NO_READER;
    __atomic_store_n(&h->magic, SH_DIRECT_MAGIC, __ATOMIC_RELEASE);
  }
  bool layout(uint32_t w, uint32_t hgt) {
    const uint64_t slot = shDirectSlotSize(w, hgt, 4096), total = shDirectTotal(slot, 4096);
    __atomic_store_n(&h->lastSeq, 0, __ATOMIC_RELEASE);
    h->slotSize = 0;
    if (ftruncate(fd, (off_t)total) != 0 || !map(total)) return false;
    h->generation++, h->total = total, h->slotSize = slot;
    h->width = w, h->height = hgt;
    return true;
  }
  void close() {
    if (base) munmap(base, mapped);
    if (fd >= 0) ::close(fd);
    shm_unlink(name.c_str());
    base = nullptr, h = nullptr, fd = -1;
  }
};

void reader() {
  const std::string name = "/spatialhub-direct-test-" + std::to_string((long)getpid());
  setenv("SPATIALHUB_DIRECT_SHM", name.c_str(), 1);
  directframes::Reader rd;
  CHECK(!rd.open(4242));   /* the game has no region: not armed */
  Writer wr;
  CHECK(wr.create(name));
  usleep(520000);          /* the reader looks again twice a second */
  CHECK(!rd.open(4242));   /* a region the layer has not finished announcing */
  wr.announce();
  usleep(520000);
  CHECK(rd.open(4242));
  CHECK(rd.isOpen() && !rd.on() && rd.reason() == SH_DIRECT_WHY_NO_READER);
  /* the viewer asks */
  rd.beat(true, 164.98);
  CHECK(wr.h->readerWants == 1 && wr.h->readerRefreshMhz == 164980 && shDirectReaderOn(wr.h, directframes::nowNs()));
  ShDirectFrame f{};
  CHECK(!rd.latest(&f));   /* still on its window */
  /* the game makes its swapchain again: the layer lays the slots out and says so */
  CHECK(wr.layout(640, 360));
  wr.h->reason = SH_DIRECT_WHY_NONE, wr.h->surface = SH_DIRECT_SURFACE_X11, wr.h->presentMode = 3;
  __atomic_store_n(&wr.h->state, SH_DIRECT_ON, __ATOMIC_RELEASE);
  CHECK(rd.on() && rd.surface() == SH_DIRECT_SURFACE_X11 && rd.presentMode() == 2 && rd.width() == 640 && rd.height() == 360);
  CHECK(!rd.latest(&f));   /* no frame yet */
  uint8_t *slots = wr.base + SH_DIRECT_HEADER;
  writeFrame(wr.h, slots, 1, 640, 360, SH_DIRECT_BGRA8, 0x61);
  CHECK(rd.latest(&f) && f.seq == 1 && f.width == 640 && f.pixels[0] == 0x61 && f.pixels[640 * 360 * 4 - 1] == 0x61);
  /* No free upload slot, then a failed submit after staging: neither consumes the sequence. */
  CHECK(rd.taken() == 0 && rd.latest(&f) && f.seq == 1);
  CHECK(rd.validCopy(f) && rd.taken() == 0 && rd.latest(&f) && f.seq == 1);
  CHECK(rd.done(f) && rd.taken() == 1 && rd.torn() == 0);
  CHECK(!rd.latest(&f));   /* the same one is not given twice */
  /* three frames while the viewer was busy: it gets the newest, and knows two went by */
  for (uint64_t s = 2; s <= 4; s++) writeFrame(wr.h, slots, s, 640, 360, SH_DIRECT_BGRA8, (uint8_t)(0x60 + s));
  CHECK(rd.latest(&f) && f.seq == 4 && f.pixels[0] == 0x64);
  CHECK(rd.done(f) && rd.taken() == 2 && rd.skipped() == 2);
  /* the card starts on the slot while the viewer copies it: counted, and not taken as shown */
  writeFrame(wr.h, slots, 5, 640, 360, SH_DIRECT_BGRA8, 0x65);
  CHECK(rd.latest(&f) && f.seq == 5);
  writeFrame(wr.h, slots, 6, 640, 360, SH_DIRECT_BGRA8, 0x66);
  writeFrame(wr.h, slots, 7, 640, 360, SH_DIRECT_BGRA8, 0x67);
  writeFrame(wr.h, slots, 8, 640, 360, SH_DIRECT_BGRA8, 0x68, 1);
  CHECK(!rd.validCopy(f) && rd.torn() == 1 && rd.taken() == 2);
  CHECK(rd.latest(&f) && f.seq == 7 && rd.taken() == 2);   /* retry busy: neither candidate was submitted */
  CHECK(rd.latest(&f) && f.seq == 7);
  std::vector<uint8_t> staged(f.pixels, f.pixels + (size_t)f.height * f.stride);
  CHECK(rd.validCopy(f));
  writeFrame(wr.h, slots, 10, 640, 360, SH_DIRECT_BGRA8, 0x6a);   /* reuses slot 7 after the validation */
  rd.accept(f);
  CHECK(staged.front() == 0x67 && staged.back() == 0x67 && rd.taken() == 3 && rd.torn() == 1 && rd.skipped() == 4);
  CHECK(rd.latest(&f) && f.seq == 10);   /* 7 was accepted, not the sequence now occupying its slot */
  /* the game changes its resolution: another layout, which the reader maps again */
  CHECK(wr.layout(1920, 1080));
  CHECK(!rd.latest(&f));
  slots = wr.base + SH_DIRECT_HEADER;
  writeFrame(wr.h, slots, 11, 1920, 1080, SH_DIRECT_RGBA8, 0x79);
  CHECK(rd.latest(&f) && f.seq == 11 && f.width == 1920 && f.height == 1080 && f.format == SH_DIRECT_RGBA8);
  CHECK(f.pixels[(size_t)1920 * 1080 * 4 - 1] == 0x79 && rd.done(f));
  /* back on its window: no frames from here, whatever the slots still hold */
  __atomic_store_n(&wr.h->state, SH_DIRECT_PASS, __ATOMIC_RELEASE);
  writeFrame(wr.h, slots, 12, 1920, 1080, SH_DIRECT_RGBA8, 0x7a);
  CHECK(!rd.on() && !rd.latest(&f));
  /* the viewer hands the screen over: it stops asking, and the layer sees it at once */
  rd.beat(false, 164.98);
  CHECK(wr.h->readerWants == 0 && !shDirectReaderOn(wr.h, directframes::nowNs()));
  rd.beat(true, 0.0);
  CHECK(wr.h->readerWants == 1 && wr.h->readerRefreshMhz == 0);
  /* the game liveness the viewer can ask about */
  CHECK(!rd.gameAlive(directframes::nowNs()));
  wr.h->layerBeat = directframes::nowNs();
  CHECK(rd.gameAlive(directframes::nowNs()));
  /* the game closes and another starts under the same name: the reader lets go of the old region and takes the new one */
  ShDirectHeader *const old = wr.h;
  (void)old;
  wr.close();
  Writer wr2;
  CHECK(wr2.create(name));
  wr2.announce();
  usleep(1100000);
  CHECK(rd.open(4242));
  rd.beat(true, 60.0);
  CHECK(wr2.h->readerWants == 1 && wr2.h->readerRefreshMhz == 60000);
  CHECK(rd.taken() == 4);   /* the counts are the reader's, not the region's */
  /* closing stops asking */
  rd.close();
  CHECK(wr2.h->readerWants == 0 && !rd.isOpen());
  /* another process's region under the game's own name is not taken for the game's */
  unsetenv("SPATIALHUB_DIRECT_SHM");
  const long me = (long)getpid();
  Writer wr3;
  const std::string mine = directframes::regionName(me);
  CHECK(mine == "/spatialhub-direct-" + std::to_string(me));
  CHECK(wr3.create(mine));
  wr3.announce();
  wr3.h->pid = (int32_t)getppid();   /* its header names another live process */
  directframes::Reader rd2;
  CHECK(!rd2.open(me));
  wr3.h->pid = (int32_t)me;
  usleep(520000);
  CHECK(rd2.open(me));
  /* a header that claims another number of slots is not this protocol's */
  rd2.close();
  wr3.h->slots = 7;
  usleep(520000);
  CHECK(!rd2.open(me));
  wr3.close();
  wr2.close();
  /* a game that was killed leaves its region: the reader takes it away (95 MiB at 3840x2160 otherwise) */
  const long dead = 4190000;
  if (kill((pid_t)dead, 0) != 0 && errno == ESRCH) {
    Writer wr4;
    CHECK(wr4.create(directframes::regionName(dead)));
    wr4.announce();
    wr4.h->pid = (int32_t)dead;
    directframes::Reader rd3;
    CHECK(!rd3.open(dead));
    const int gone = shm_open(directframes::regionName(dead).c_str(), O_RDONLY, 0);
    CHECK(gone < 0);
    if (gone >= 0) close(gone);
    wr4.close();
  }
  /* sizes a header cannot be believed about: a slot larger than any frame, a frame wider than any screen */
  {
    ShDirectHeader bad{};
    bad.generation = 1, bad.slotSize = ~0ull / 2, bad.lastSeq = 1;
    std::vector<uint8_t> mem(4096, 0);
    ShDirectFrame f{};
    CHECK(!shDirectLatest(&bad, mem.data(), mem.size(), 0, &f));
    bad.slotSize = 4096;
    ShDirectSlot head{};
    head.seqBefore = 1, head.width = 70000, head.height = 1, head.stride = 280000, head.format = SH_DIRECT_BGRA8, head.generation = 1;
    std::vector<uint8_t> three(3 * 4096, 0);
    std::memcpy(three.data() + 4096, &head, sizeof head);
    const uint64_t one = 1;
    std::memcpy(three.data() + 2 * 4096 - 8, &one, 8);
    CHECK(!shDirectLatest(&bad, three.data(), three.size(), 0, &f));
  }
}

// A delayed completion, a resized producer and a killed reader all use real shared inodes.
void mailbox() {
  using namespace directupload;
  static_assert(offsetof(ShDirectHeader, lastSeq) == 40);
  static_assert(offsetof(ShDirectHeader, readerBeat) == 104);
  const std::string name = "/spatialhub-direct-mailbox-test-" + std::to_string((long)getpid());
  const auto file = name + ".upload";
  setenv("SPATIALHUB_DIRECT_HOST_UPLOAD", "1", 1);
  setenv("SPATIALHUB_DIRECT_SHM", name.c_str(), 1);
  Writer wr;
  CHECK(wr.create(name));
  wr.announce();
  CHECK(wr.layout(64, 32));
  wr.h->state = SH_DIRECT_ON;
  directframes::Reader reader;
  CHECK(reader.open(getpid()));
  reader.beat(true, 60);
  CHECK(!wr.h->hostRequest && !reader.hostRegion()); // v1 layer.
  wr.h->hostVersion = Version;
  wr.h->hostSlotLimit = MaxSlots;
  reader.beat(true, 60);
  const uint64_t owner = wr.h->hostRequest;
  CHECK(owner && !reader.hostRegion());
  CHECK(reader.hostSlots() == 1 && !wr.h->hostSecondRequest && !reader.hostRegion(1));
  auto old = create(file, owner, 64, 32, SH_DIRECT_BGRA8);
  CHECK(old);
  if (!old) { wr.close(); return; }
  wr.h->hostInode = old->inode;
  CHECK(!directupload::open(file, old->inode + 1, owner, getpid()));
  CHECK(!directupload::open(file, old->inode, owner ^ 1, getpid()));
  CHECK(!directupload::open(file, old->inode, owner, getpid() + 1));
  auto pinned = reader.hostRegion();
  CHECK(pinned && pinned->inode == old->inode && pinned->pixelsSize() == 8192);
  if (!pinned) { shm_unlink(file.c_str()); wr.close(); return; }
  ShDirectFrame frame{};
  CHECK(!transition(old->head, Wanted, Writing)); // A reader without a successful import leaves v1 active.
  CHECK(transition(pinned->head, Empty, Wanted) && transition(old->head, Wanted, Writing));
  old->head->seq = 8; old->head->presentNs = 17;
  old->pages[0] = 29;
  CHECK(!pinned->peek(frame)); // Writer fence delayed.
  CHECK(transition(old->head, Writing, Ready) && pinned->peek(frame));
  CHECK(frame.seq == 8 && frame.presentNs == 17 && frame.format == SH_DIRECT_BGRA8);
  CHECK(transition(pinned->head, Ready, Held));
  reader.accept(frame);
  for (uint64_t seq = 9; seq <= 14; ++seq) {
    CHECK(!transition(old->head, Wanted, Writing)); // Viewer fence delayed. Every present can still use v1.
    writeFrame(wr.h, wr.base + SH_DIRECT_HEADER, seq, 64, 32, SH_DIRECT_RGBA8, (uint8_t)seq);
    CHECK(reader.latest(&frame) && frame.seq == seq && reader.done(frame));
  }
  retire(old->head);
  shm_unlink(file.c_str());
  auto fresh = create(file, owner, 17, 9, SH_DIRECT_RGBA8);
  CHECK(fresh && fresh->inode != old->inode);
  if (fresh) {
    wr.h->hostInode = fresh->inode;
    auto replacement = reader.hostRegion();
    CHECK(replacement && replacement->width == 17 && replacement->height == 9);
    old.reset();
    CHECK(pinned->pages[0] == 29 && pinned->head->phase == Held);
    CHECK(fresh->head->phase == Empty && !fresh->pages[0]); // Late GPU activity has separate storage.
    reader.close();
    CHECK(!wr.h->hostRequest && retired(fresh->head));
  }
  shm_unlink(file.c_str());

  // Reader death neither hands back its held bytes nor blocks new v1 frames.
  const uint64_t nextOwner = token();
  auto orphan = create(file, nextOwner, 8, 8, SH_DIRECT_BGRA8);
  CHECK(orphan);
  if (orphan) {
    orphan->pages[0] = 0xa5;
    transition(orphan->head, Empty, Wanted); transition(orphan->head, Wanted, Writing);
    transition(orphan->head, Writing, Ready);
    const pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
      auto other = directupload::open(file, orphan->inode, nextOwner, getppid());
      _exit(other && transition(other->head, Ready, Held) ? 0 : 1); // No reader cleanup.
    }
    if (child > 0) {
      int status = 0;
      CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
      CHECK(!transition(orphan->head, Wanted, Writing) && orphan->head->phase == Held);
      retire(orphan->head);
      shm_unlink(file.c_str());
      auto afterDeath = create(file, token(), 8, 8, SH_DIRECT_RGBA8);
      CHECK(afterDeath && afterDeath->inode != orphan->inode && afterDeath->head->phase == Empty);
      if (afterDeath) afterDeath->pages[0] = 42;
      CHECK(orphan->pages[0] == 0xa5 && orphan->head->phase == Held);
    }
  }
  shm_unlink(file.c_str());
  reader.close(); wr.close();
  unsetenv("SPATIALHUB_DIRECT_SHM");
}

void twoSlotReader() {
  using namespace directupload;
  const std::string name = "/spatialhub-direct-two-test-" + std::to_string((long)getpid());
  setenv("SPATIALHUB_DIRECT_SHM", name.c_str(), 1);
  Writer wr;
  CHECK(wr.create(name));
  wr.announce();
  CHECK(wr.layout(16, 8));
  wr.h->state = SH_DIRECT_ON;
  wr.h->hostVersion = Version;
  directframes::Reader reader;
  CHECK(reader.open(getpid()));
  reader.beat(true, 60);
  CHECK(reader.hostSlots() == 1 && !wr.h->hostSecondRequest); // An older or one-slot producer.
  wr.h->hostSlotLimit = MaxSlots;
  reader.beat(true, 60);
  const uint64_t owner = wr.h->hostRequest;
  CHECK(owner && wr.h->hostSecondRequest == owner && reader.hostSlots() == 2);
  Regions regions;
  for (unsigned i = 0; i < regions.size(); ++i) {
    const auto file = slotName(name, i);
    auto writer = create(file, owner, 16, 8, SH_DIRECT_BGRA8);
    CHECK(writer);
    if (!writer) return;
    offeredInode(*wr.h, i) = writer->inode;
    regions[i] = reader.hostRegion(i);
    shm_unlink(file.c_str()); // Both existing mappings survive unlink.
    CHECK(regions[i] && transition(regions[i]->head, Empty, Wanted));
  }
  const auto publish = [&](unsigned i, uint64_t seq) {
    auto *head = regions[i]->head;
    CHECK(transition(head, Wanted, Writing));
    head->seq = seq;
    CHECK(transition(head, Writing, Ready));
  };
  // A completion older than the last accepted frame must never rewind the viewer.
  publish(1, 12);
  ShDirectFrame frame{};
  CHECK(newest(regions, 0, frame) == regions[1].get() && frame.seq == 12);
  CHECK(transition(regions[1]->head, Ready, Held));
  reader.accept(frame);
  publish(0, 11);
  frame = {};
  CHECK(!newest(regions, reader.lastAccepted(), frame) && regions[0]->head->phase == Wanted);
  CHECK(transition(regions[1]->head, Held, Wanted));
  // Two Ready slots, with the newest in either position.
  for (unsigned winner : {0u, 1u}) {
    publish(winner, 16 + winner * 2);
    publish(1 - winner, 15 + winner * 2);
    frame = {};
    CHECK(newest(regions, reader.lastAccepted(), frame) == regions[winner].get());
    CHECK(frame.seq == 16 + winner * 2 && regions[1 - winner]->head->phase == Wanted);
    CHECK(transition(regions[winner]->head, Ready, Held));
    reader.accept(frame);
    CHECK(transition(regions[winner]->head, Held, Wanted));
  }
  // The legacy ring competes on the same sequence clock.
  publish(0, 19);
  publish(1, 20);
  writeFrame(wr.h, wr.base + SH_DIRECT_HEADER, 21, 16, 8, SH_DIRECT_BGRA8, 21);
  CHECK(reader.latest(&frame));
  CHECK(!newest(regions, reader.lastAccepted(), frame) && frame.seq == 21 && reader.done(frame));
  CHECK(regions[0]->head->phase == Wanted && regions[1]->head->phase == Wanted);
  publish(0, 22); publish(1, 23);
  const pid_t child = fork();
  CHECK(child >= 0);
  if (!child) _exit(transition(regions[0]->head, Ready, Held) && transition(regions[1]->head, Ready, Held) ? 0 : 1);
  if (child > 0) {
    int status = 0;
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    for (const auto &region : regions)
      CHECK(region->head->phase == Held && !transition(region->head, Wanted, Writing));
  }
  reader.close();
  CHECK(retired(regions[0]->head) && retired(regions[1]->head) && !wr.h->hostRequest);
  wr.close();
  unsetenv("SPATIALHUB_DIRECT_SHM");
}

void ageWindow() {
  directframes::AgeWindow window;
  CHECK(window.p99() == "n/a");
  for (int i = 0; i < 98; ++i) window.add(1);
  window.add(2000000); window.add(129000000);
  CHECK(window.p99() == "2.0 ms");
  window.add(129000000);
  CHECK(window.p99() == ">128.0 ms");
  window = {};
  window.add(500001);
  CHECK(window.p99() == "1.0 ms" && window.meanMs() > 0.5 && window.samples == 1);
}

void arm() {
  using directarm::decide;
  using directarm::In;
  using directarm::Why;
  In in;
  in.cards = 2, in.desktopCard = "0000:03:00.0", in.gameCard = "0000:01:00.0";
  CHECK(decide(in).arm && decide(in).why == Why::Arm);   /* Rodolfo's computer on 12 Dec 2026 */
  In same = in;
  same.gameCard = "0000:03:00.0";
  CHECK(!decide(same).arm && decide(same).why == Why::SameCard);
  In unknown = in;
  unknown.gameCard.clear();   /* the layer sees which card the game opens, and stands aside on the desktop's */
  CHECK(decide(unknown).arm);
  In one = in;
  one.cards = 1;
  CHECK(!decide(one).arm && decide(one).why == Why::OneCard);
  In gs = in;
  gs.insideGamescope = true;
  CHECK(!decide(gs).arm && decide(gs).why == Why::InsideGamescope);
  In gen = in;
  gen.generatesInGame = true;
  CHECK(!decide(gen).arm && decide(gen).why == Why::GeneratorInGame);
  In noDesktop = in;
  noDesktop.desktopCard.clear();
  CHECK(!decide(noDesktop).arm && decide(noDesktop).why == Why::NoDesktopCard);
  /* the game's line rules, either way */
  In off = in;
  off.userSaid = "0";
  CHECK(!decide(off).arm && decide(off).why == Why::UserSaid);
  In on = gs;
  on.userSaid = "1";
  CHECK(decide(on).arm && decide(on).why == Why::UserSaid);
  In empty = in;
  empty.userSaid = "";
  CHECK(decide(empty).arm && decide(empty).why == Why::Arm);
  CHECK(*directarm::text(Why::Arm) && *directarm::text(Why::SameCard) && !*directarm::text(Why::OneCard));
  /* (4.0) the layer the path lives in. With the game's line loading it, as before */
  using directarm::Layer;
  CHECK(in.layer == Layer::On && !decide(in).bridgeOnly);
  /* Clash: Artifacts of Chaos on 23 Dec 2026: the layer off for the game, on the other card. Armed, with the layer for the frames alone */
  In bridge = in;
  bridge.layer = Layer::Bridge;
  CHECK(decide(bridge).arm && decide(bridge).bridgeOnly && decide(bridge).why == Why::Arm);
  /* the layer is only loaded for a path that is wanted: never on one card, on the desktop's card, in gamescope or under a generator */
  for (In no : {one, same, gs, gen, noDesktop, off}) {
    no.layer = Layer::Bridge;
    CHECK(!decide(no).arm && !decide(no).bridgeOnly);
  }
  In askedBridge = on;   /* asked for in the game's line, with the layer off */
  askedBridge.layer = Layer::Bridge;
  CHECK(decide(askedBridge).arm && decide(askedBridge).bridgeOnly && decide(askedBridge).why == Why::UserSaid);
  /* where the layer cannot go in nothing is armed, and the reason is the layer's */
  const struct {
    Layer layer;
    Why why;
  } kOut[] = {{Layer::Shielded, Why::Shielded}, {Layer::Disabled, Why::LayerDisabled}, {Layer::Missing, Why::LayerMissing}, {Layer::Outdated, Why::LayerOutdated}};
  for (const auto &k : kOut) {
    In out = in;
    out.layer = k.layer;
    CHECK(!decide(out).arm && !decide(out).bridgeOnly && decide(out).why == k.why);
    CHECK(directarm::layerKeepsItOut(decide(out).why) && *directarm::text(k.why));
    In asked = on;   /* not even when its line asks: the path is not there, and saying so is the point */
    asked.layer = k.layer;
    CHECK(!decide(asked).arm && decide(asked).why == k.why);
    In elsewhere = same;   /* a path that was not wanted keeps its own reason */
    elsewhere.layer = k.layer;
    CHECK(!decide(elsewhere).arm && decide(elsewhere).why == Why::SameCard && !directarm::layerKeepsItOut(decide(elsewhere).why));
  }
  CHECK(!directarm::layerKeepsItOut(Why::Arm) && !directarm::layerKeepsItOut(Why::UserSaid) && !directarm::layerKeepsItOut(Why::OneCard));
  CHECK(directarm::wanted(bridge).arm && !directarm::wanted(same).arm);
}

/* (4.0) what a running game's environment says (direct_arm.h, inGame), as /proc/PID/environ gives it */
std::string environment(std::initializer_list<const char *> vars) {
  std::string e;
  for (const char *v : vars) e += v, e += '\0';
  return e;
}

void inGame() {
  using directarm::inGame;
  using directarm::withoutRegion;
  /* the game of 23 Dec 2026: armed by the launcher, its line without the layer */
  const directarm::InGame clash = inGame(environment({"SteamAppId=1430680", "SPATIALHUB_DIRECT_FRAMES=1", "SPATIALHUB_DIRECT_BY_LAUNCHER=1",
                                                       "SPATIALHUB_DIRECT_DESKTOP_PCI=0000:03:00.0"}));
  CHECK(clash.armed && !clash.layerAsked && !clash.bridgeOnly);
  CHECK(std::string(withoutRegion(clash, false)) == "window: armed, but SpatialHub's layer is not in the game");
  const directarm::InGame whole = inGame(environment({"ODYSSEYVK=1", "SPATIALHUB_DIRECT_FRAMES=1"}));
  CHECK(whole.armed && whole.layerAsked && !whole.bridgeOnly);
  CHECK(std::string(withoutRegion(whole, false)) == "window: armed, but SpatialHub's layer did not load into the game");
  CHECK(std::string(withoutRegion(whole, true)).rfind("window: the layer has no region", 0) == 0);
  const directarm::InGame bridged = inGame(environment({"ODYSSEYVK=1", SH_DIRECT_BRIDGE_ENV "=1", "SPATIALHUB_DIRECT_FRAMES=1"}));
  CHECK(bridged.armed && bridged.layerAsked && bridged.bridgeOnly);
  const directarm::InGame disabled = inGame(environment({"ODYSSEYVK=1", "ODYSSEYVK_DISABLE=1", SH_DIRECT_BRIDGE_ENV "=1", "SPATIALHUB_DIRECT_FRAMES=1"}));
  CHECK(disabled.armed && !disabled.layerAsked && !disabled.bridgeOnly);
  /* a value that only starts like it, a name that only starts like it, and nobody armed */
  CHECK(!inGame(environment({"SPATIALHUB_DIRECT_FRAMES=10", "ODYSSEYVK=11"})).armed && !inGame(environment({"ODYSSEYVK=11"})).layerAsked);
  CHECK(!inGame(environment({"SPATIALHUB_DIRECT_FRAMES_X=1"})).armed && !inGame(std::string()).armed);
  CHECK(!*withoutRegion(inGame(environment({"ODYSSEYVK=1"})), true) && !*withoutRegion(directarm::InGame{}, false));
}

/* (4.0) the layer the launcher finds installed (layer_bridge.h): manifests and libraries of this test's own, in a folder of its own */
struct Scratch {
  std::filesystem::path root;
  Scratch() {
    char name[] = "/tmp/direct-layer-XXXXXX";
    root = ::mkdtemp(name) ? name : "";
  }
  ~Scratch() {
    std::error_code ec;
    if (!root.empty()) std::filesystem::remove_all(root, ec);
  }
  void write(const std::string &file, const std::string &text) const {
    std::filesystem::create_directories((root / file).parent_path());
    std::ofstream(root / file, std::ios::binary) << text;
  }
  std::string at(const std::string &file) const { return (root / file).string(); }
};

std::string library(int bits, bool bridge) {
  std::string f = "\x7f" "ELF";
  f += (char)(bits == 32 ? 1 : 2);
  f += std::string(60, '\0') + "ODYSSEYVK_FPS";
  f += '\0';
  if (bridge) f += SH_DIRECT_BRIDGE_ENV, f += '\0';
  return f + std::string(32, '\0');
}
std::string manifest(const std::string &libraryPath, const char *variable = "ODYSSEYVK", const char *name = "VK_LAYER_odysseyvk_profundidad") {
  return std::string("{ \"file_format_version\": \"1.2.0\", \"layer\": { \"name\": \"") + name + "\", \"library_path\": \"" + libraryPath +
         "\", \"instance_extensions\": [ { \"name\": \"VK_EXT_debug_utils\" } ], \"enable_environment\": { \"" + variable + "\": \"1\" } } }";
}
const char *const kName32 = "VK_LAYER_odysseyvk_profundidad32";

void installedLayer() {
  using directarm::Layer;
  using layerbridge::libraries;
  using layerbridge::offState;
  Scratch s;
  CHECK(!s.root.empty());
  if (s.root.empty()) return;
  CHECK(layerbridge::libraryPathOf(manifest("/usr/lib/odysseyvk/VkLayer_odysseyvk_capa.so")) == "/usr/lib/odysseyvk/VkLayer_odysseyvk_capa.so");
  CHECK(layerbridge::libraryPathOf("{ \"library_path\" : \"\\/opt\\/a b\\/l.so\" }") == "/opt/a b/l.so");
  CHECK(layerbridge::libraryPathOf("{ \"layer\": {} }").empty());
  CHECK(layerbridge::layerNameOf(manifest("/l.so")) == "VK_LAYER_odysseyvk_profundidad" && layerbridge::layerNameOf(manifest("/l.so", "ODYSSEYVK", kName32)) == kName32);
  CHECK(layerbridge::elfBits(library(64, true)) == 64 && layerbridge::elfBits(library(32, false)) == 32 && layerbridge::elfBits("MZ") == 0);
  /* nothing installed */
  CHECK(libraries({s.at("none")}).empty() && offState({}, 64) == Layer::Missing && offState({}, 0) == Layer::Missing);
  /* this build: both libraries know the mode. The counter's manifest and another program's are not this layer */
  s.write("new/lib/capa.so", library(64, true));
  s.write("new/lib/capa32.so", library(32, true));
  s.write("new/layers/VkLayer_odysseyvk_capa.json", manifest(s.at("new/lib/capa.so")));
  s.write("new/layers/VkLayer_odysseyvk_capa32.json", manifest("../lib/capa32.so", "ODYSSEYVK", kName32));   /* relative to the manifest's folder */
  s.write("new/layers/VkLayer_odysseyvk_contador.json", manifest(s.at("new/lib/capa.so"), "ODYSSEYVK_CONTAR_MAKO"));
  s.write("new/layers/mangohud.json", manifest(s.at("new/lib/capa.so"), "MANGOHUD"));
  s.write("new/layers/notes.txt", manifest(s.at("new/lib/capa.so")));
  const auto fresh = libraries({s.at("new/layers"), s.at("none")});
  CHECK(fresh.size() == 2);
  for (const auto &l : fresh) CHECK(l.knowsBridge && !l.shadowed && (l.bits == 32 || l.bits == 64));
  CHECK(offState(fresh, 64) == Layer::Bridge && offState(fresh, 32) == Layer::Bridge && offState(fresh, 0) == Layer::Bridge);
  /* a layer of before the mode: it would load whole, against the game's switch */
  s.write("old/lib/capa.so", library(64, false));
  s.write("old/layers/VkLayer_odysseyvk_capa.json", manifest(s.at("old/lib/capa.so")));
  const auto old = libraries({s.at("old/layers")});
  CHECK(old.size() == 1 && old[0].bits == 64 && !old[0].knowsBridge);
  CHECK(offState(old, 64) == Layer::Outdated && offState(old, 0) == Layer::Outdated);
  CHECK(offState(old, 32) == Layer::Missing);   /* a 32-bit game finds no layer it can load */
  /* an old one in an earlier folder than the new one, both of one name: the loader keeps the first it finds, the old one.
     The 32-bit layer has another name, and nothing hides it */
  const auto oldFirst = libraries({s.at("old/layers"), s.at("new/layers")});
  CHECK(oldFirst.size() == 3 && offState(oldFirst, 64) == Layer::Outdated && offState(oldFirst, 32) == Layer::Bridge && offState(oldFirst, 0) == Layer::Outdated);
  /* MEASURED on 23 Dec 2026, the other way round: this build in the user's folder and a package of before under the system's,
     of the same name. The loader never reaches the old one, so it does not count */
  const auto newFirst = libraries({s.at("new/layers"), s.at("old/layers")});
  CHECK(newFirst.size() == 3);
  int hidden = 0;
  for (const auto &l : newFirst) {
    hidden += l.shadowed ? 1 : 0;
    CHECK(l.shadowed == !l.knowsBridge);
  }
  CHECK(hidden == 1);
  CHECK(offState(newFirst, 64) == Layer::Bridge && offState(newFirst, 32) == Layer::Bridge && offState(newFirst, 0) == Layer::Bridge);
  /* the game's line moves the loader's folders: these are not known to be the ones it reads, so every library counts */
  const auto moved = layerbridge::librariesFor({s.at("new/layers"), s.at("old/layers")}, true);
  CHECK(moved.size() == 3 && offState(moved, 64) == Layer::Outdated && offState(moved, 32) == Layer::Bridge);
  CHECK(offState(layerbridge::librariesFor({s.at("new/layers"), s.at("old/layers")}, false), 64) == Layer::Bridge);
  /* two of one name in the same folder: which the loader reads first is not known, so both count */
  s.write("same/layers/a.json", manifest(s.at("new/lib/capa.so")));
  s.write("same/layers/b.json", manifest(s.at("old/lib/capa.so")));
  const auto same = libraries({s.at("same/layers")});
  CHECK(same.size() == 2 && !same[0].shadowed && !same[1].shadowed && offState(same, 64) == Layer::Outdated);
  /* a manifest whose library is gone from the disk cannot load: it does not count, and hides nothing (Steam's container
     leaves it out and goes on to the next of that name) */
  s.write("gone/layers/a.json", manifest(s.at("gone/lib/capa.so")));
  CHECK(libraries({s.at("gone/layers")}).empty() && offState(libraries({s.at("gone/layers")}), 64) == Layer::Missing);
  CHECK(offState(libraries({s.at("gone/layers"), s.at("new/layers")}), 64) == Layer::Bridge);
  CHECK(offState(libraries({s.at("gone/layers"), s.at("old/layers")}), 64) == Layer::Outdated);
  /* a library named without a path is not followed here: it may load, and nothing says it has the mode */
  s.write("bare/layers/b.json", manifest("libVkLayer_odysseyvk_capa.so", "ODYSSEYVK", "VK_LAYER_odysseyvk_other"));
  const auto bare = libraries({s.at("bare/layers")});
  CHECK(bare.size() == 1 && bare[0].bits == 0 && bare[0].path.empty() && offState(bare, 64) == Layer::Outdated);
  CHECK(offState(libraries({s.at("bare/layers"), s.at("new/layers")}), 64) == Layer::Outdated);
  CHECK(offState(libraries({s.at("new/layers"), s.at("bare/layers")}), 0) == Layer::Outdated);
  /* of the name of an earlier one that can be read, it is hidden like any other */
  s.write("bare2/layers/b.json", manifest("libVkLayer_odysseyvk_capa.so"));
  CHECK(offState(libraries({s.at("new/layers"), s.at("bare2/layers")}), 64) == Layer::Bridge);
  CHECK(offState(libraries({s.at("bare2/layers"), s.at("new/layers")}), 64) == Layer::Outdated);
}

/* (4.0) the viewer's word on an armed game with no region (direct_frames.h, NoRegion), against a /proc of this test's own */
void noRegion() {
  Scratch s;
  if (s.root.empty()) return;
  const std::string proc = s.root.string();
  s.write("100/environ", environment({"SteamAppId=1430680", "SPATIALHUB_DIRECT_FRAMES=1", "SPATIALHUB_DIRECT_BY_LAUNCHER=1"}));
  s.write("100/maps", "7f00-7f01 r-xp 00000000 00:00 0 /usr/lib/libVkLayer_steam_fossilize.so\n");
  s.write("200/environ", environment({"SteamAppId=1091500", "ODYSSEYVK=1"}));
  s.write("200/maps", "7f00-7f01 r-xp 00000000 00:00 0 /usr/local/lib/odysseyvk/VkLayer_odysseyvk_capa.so\n");
  s.write("300/environ", environment({"ODYSSEYVK=1", "SPATIALHUB_DIRECT_FRAMES=1", "SPATIALHUB_DIRECT_DESKTOP_PCI=0000:03:00.0"}));
  s.write("300/maps", "7f00-7f01 r-xp 00000000 00:00 0 /usr/local/lib/odysseyvk/VkLayer_odysseyvk_capa.so\n");
  CHECK(!directframes::layerMappedIn(100, proc) && directframes::layerMappedIn(200, proc) && !directframes::layerMappedIn(999, proc));
  directframes::NoRegion n;
  /* too soon: a game makes its device a while after its first window */
  CHECK(!n.step(100, 10.0, proc) && n.state.empty());
  CHECK(!n.step(100, 10.0 + directframes::NoRegion::kGrace - 0.5, proc) && n.state.empty());
  /* then said, once */
  CHECK(n.step(100, 10.0 + directframes::NoRegion::kGrace, proc));
  CHECK(n.state == "window: armed, but SpatialHub's layer is not in the game");
  CHECK(!n.step(100, 10.0 + directframes::NoRegion::kGrace + 1.0, proc) && !n.state.empty());
  CHECK(!n.step(100, 10.0 + directframes::NoRegion::kGrace + directframes::NoRegion::kAgain + 1.0, proc) && !n.state.empty());
  /* a game nobody armed: nothing to say, however long */
  CHECK(!n.step(200, 100.0, proc) && n.state.empty());
  CHECK(!n.step(200, 200.0, proc) && n.state.empty());
  /* armed with the layer in, on the desktop's own card: the layer stood aside */
  CHECK(!n.step(300, 300.0, proc));
  CHECK(n.step(300, 300.0 + directframes::NoRegion::kGrace, proc) && n.state.rfind("window: the layer has no region", 0) == 0);
  /* no game, and a process that is gone */
  CHECK(!n.step(0, 400.0, proc) && n.state.empty());
  CHECK(!n.step(999, 500.0, proc) && !n.step(999, 600.0, proc) && n.state.empty());
}

}  // namespace

int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--two-slots") {
    CHECK(directupload::configuredSlots() == 2);
    twoSlotReader();
  } else {
    sizes();
    readerOn();
    protocol();
    reader();
    mailbox();
    arm();
    inGame();
    installedLayer();
    noRegion();
  }
  ageWindow();
  std::printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "PASS", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
