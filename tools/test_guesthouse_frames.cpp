/* test_guesthouse_frames.cpp — the messages of Guesthouse's frame socket (src/guesthouse_frames.h) against bytes Guesthouse's
   own encoder wrote, the mirror's reader (src/guesthouse_mirror.h) against a daemon of its own on a real socket, with sealed
   memfds for slots, how the viewer finds a machine's mirror from its screen window, and the viewer's link
   (src/guesthouse_link.h) with a copier of the test's own standing for the card. No Vulkan, no VM:
   tools/test_guesthouse_frames.sh builds and runs it.

   `test_guesthouse_frames --live SOCKET [FRAMES]` reads a running daemon's mirror instead, first with the reader alone and then
   through the link, each copy from a slot taking 2 ms of a pretend card: Guesthouse's stand-in
   (`cargo run -p guesthouse-daemon --example fake_frames -- FOLDER`), whose pretend slots are cards' buffers in plain memfds. */
#include <linux/udmabuf.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../src/guesthouse_link.h"
#include "../src/guesthouse_mirror.h"

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

namespace {

std::vector<uint8_t> unhex(const char *text) {
  std::vector<uint8_t> out;
  for (size_t i = 0; text[i] && text[i + 1]; i += 2) out.push_back((uint8_t)std::stoul(std::string(text + i, 2), nullptr, 16));
  return out;
}

/* What Guesthouse's Message::encode wrote (shared/frames, version 2), for the same values as below */
const char *const kHello = "47484652020001008884020000000000020058523234000000000000000041523234000000000000000001";
const char *const kRing = "4748465202000200070000000600000000007f0000000000";
const char *const kFrame =
    "4748465202000300070000000200000009000000000000008007000038040000001e00000000000000000000585232340000000000000000010d0001";
const char *const kRelease = "47484652020004000700000002000000";
const char *const kLight = "47484652020005000700000002000000cb0000000101000200030004000500060007000800e803010084039001";
const char *const kCursorWanted = "4748465202000600";
const char *const kCursorShape = "474846520200070003000000200000002000000080000000010000000200000000100000";
const char *const kCursorMove = "4748465202000800fcffffff5a00000001f0000000";

void sameBytesAsGuesthouse() {
  ghframes::Hello hello;
  hello.formats = {{ghframes::XR24, 0}, {ghframes::AR24, 0}};
  hello.refreshMillihertz = 165000, hello.wantsMemory = true;
  CHECK(ghframes::encodeHello(hello) == unhex(kHello));
  CHECK(ghframes::encodeRelease({7, 2}) == unhex(kRelease));
  CHECK(ghframes::encodeCursorWanted() == unhex(kCursorWanted));
  CHECK(ghframes::encodeRing({7, 6, 0x7f0000}) == unhex(kRing));
  ghframes::Frame frame;
  frame.generation = 7, frame.slot = 2, frame.sequence = 9;
  frame.descriptor = {1920, 1080, 7680, 0, {ghframes::XR24, 0}, {1, 13, 0, true}};
  CHECK(ghframes::encodeFrame(frame) == unhex(kFrame));
  CHECK(ghframes::encodeCursorShape({3, 32, 32, 128, 1, 2, 4096}) == unhex(kCursorShape));
  CHECK(ghframes::encodeCursorMove({-4, 90, true, 240}) == unhex(kCursorMove));

  ghframes::Message m;
  auto bytes = unhex(kFrame);
  CHECK(ghframes::decode(bytes.data(), bytes.size(), &m) == ghframes::Error::None);
  CHECK(m.kind == ghframes::KindFrame && m.frame.generation == 7 && m.frame.slot == 2 && m.frame.sequence == 9);
  CHECK(m.frame.descriptor.width == 1920 && m.frame.descriptor.stride == 7680 && m.frame.descriptor.format.fourcc == ghframes::XR24);
  CHECK(m.frame.descriptor.colour.transfer == 13 && m.frame.descriptor.colour.fullRange);
  bytes = unhex(kLight);
  CHECK(ghframes::decode(bytes.data(), bytes.size(), &m) == ghframes::Error::None);
  CHECK(m.kind == ghframes::KindLight && m.light.sdrWhiteNits == 203 && m.light.hasMastering);
  CHECK(m.light.mastering.chromaticity[7] == 8 && m.light.mastering.maxNits == 1000 && m.light.mastering.maxFrameAverageNits == 400);
  bytes = unhex(kHello);
  CHECK(ghframes::decode(bytes.data(), bytes.size(), &m) == ghframes::Error::None);
  CHECK(m.hello.formats.size() == 2 && m.hello.wantsMemory && m.hello.refreshMillihertz == 165000);
  bytes = unhex(kCursorMove);
  CHECK(ghframes::decode(bytes.data(), bytes.size(), &m) == ghframes::Error::None);
  CHECK(m.cursorMove.x == -4 && m.cursorMove.y == 90 && m.cursorMove.visible && m.cursorMove.sdrWhiteNits == 240);
}

void refusals() {
  ghframes::Message m;
  CHECK(ghframes::decode((const uint8_t *)"nope and more", 13, &m) == ghframes::Error::NotOurs);
  CHECK(ghframes::decode(nullptr, 0, &m) == ghframes::Error::NotOurs);
  for (const char *hex : {kHello, kRing, kFrame, kRelease, kLight, kCursorWanted, kCursorShape, kCursorMove}) {
    auto bytes = unhex(hex);
    auto shorter = bytes;
    shorter.pop_back();
    CHECK(ghframes::decode(shorter.data(), shorter.size(), &m) == ghframes::Error::Malformed);
    auto longer = bytes;
    longer.push_back(0);
    CHECK(ghframes::decode(longer.data(), longer.size(), &m) == ghframes::Error::Malformed);
    auto other = bytes;
    other[4] = 9;
    CHECK(ghframes::decode(other.data(), other.size(), &m) == ghframes::Error::OtherVersion && m.version == 9);
  }
  for (uint32_t slots : {0u, ghframes::MaxSlots + 1}) {
    auto bytes = ghframes::encodeRing({1, slots, 1});
    CHECK(ghframes::decode(bytes.data(), bytes.size(), &m) == ghframes::Error::Malformed);
  }
  auto unknown = ghframes::encodeCursorWanted();
  unknown[6] = 99;
  CHECK(ghframes::decode(unknown.data(), unknown.size(), &m) == ghframes::Error::UnknownKind);
}

void pictureMustLieInsideItsSlot() {
  const ghframes::Descriptor picture{1920, 1080, 7680, 0, {ghframes::XR24, 0}, {}};
  const uint64_t exact = 7680ull * 1080;
  CHECK(picture.fits(exact));
  CHECK(!picture.fits(exact - 1));
  ghframes::Descriptor d = picture;
  d.offset = 1;
  CHECK(!d.fits(exact));
  d = picture, d.width = 0;
  CHECK(!d.fits(exact));
  d = picture, d.offset = UINT64_MAX;
  CHECK(!d.fits(UINT64_MAX));   /* sums must not wrap */
  d = picture, d.stride = UINT32_MAX, d.height = UINT32_MAX;
  CHECK(!d.fits(1ull << 40));
  d = picture, d.width = 7680 / 4 + 1;
  CHECK(!d.fits(1ull << 40));   /* wider than its rows */
  d = picture, d.width = 1u << 31, d.stride = UINT32_MAX;
  CHECK(!d.fits(UINT64_MAX));
}

/* A daemon of the test's own: Guesthouse's half of the socket, one message a packet */
struct Daemon {
  std::string folder, path;
  int listener = -1, peer = -1;

  Daemon() {
    char tmpl[] = "/tmp/guesthouse-frames-XXXXXX";
    folder = mkdtemp(tmpl);
    path = folder + "/mirror.sock";
    listenAgain();
  }
  ~Daemon() {
    stop();
    rmdir(folder.c_str());
  }
  /* The daemon goes: its socket with it */
  void stop() {
    if (peer >= 0) close(peer), peer = -1;
    if (listener >= 0) close(listener), listener = -1;
    unlink(path.c_str());
  }
  /* It starts again, on the same path */
  void listenAgain() {
    listener = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strcpy(addr.sun_path, path.c_str());
    bind(listener, (const sockaddr *)&addr, sizeof addr);
    listen(listener, 1);
  }
  void accept() { peer = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC); }
  void hangUp() {
    close(peer);
    peer = -1;
  }

  void send(const std::vector<uint8_t> &bytes, const std::vector<int> &fds = {}) {
    iovec iov{(void *)bytes.data(), bytes.size()};
    msghdr msg{};
    msg.msg_iov = &iov, msg.msg_iovlen = 1;
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int) * ghframes::MaxSlots)];
    if (!fds.empty()) {
      msg.msg_control = control, msg.msg_controllen = CMSG_SPACE(sizeof(int) * fds.size());
      cmsghdr *c = CMSG_FIRSTHDR(&msg);
      c->cmsg_level = SOL_SOCKET, c->cmsg_type = SCM_RIGHTS, c->cmsg_len = CMSG_LEN(sizeof(int) * fds.size());
      std::memcpy(CMSG_DATA(c), fds.data(), sizeof(int) * fds.size());
    }
    CHECK(sendmsg(peer, &msg, MSG_NOSIGNAL) == ssize_t(bytes.size()));
  }

  /* What the viewer sent, in order */
  std::vector<ghframes::Message> heard() {
    std::vector<ghframes::Message> out;
    uint8_t bytes[ghframes::MaxPacket];
    for (;;) {
      const ssize_t n = recv(peer, bytes, sizeof bytes, MSG_DONTWAIT);
      if (n <= 0) break;
      ghframes::Message m;
      CHECK(ghframes::decode(bytes, size_t(n), &m) == ghframes::Error::None);
      out.push_back(m);
    }
    return out;
  }
};

/* A slot as Guesthouse makes it (frame-socket's sized_buffer): a memfd of `size` bytes, sealed so that its length never
   changes, filled with `fill`. `writeSealed`: sealed against writing too, as Guesthouse's slots are not */
int slotFile(uint64_t size, uint8_t fill, bool sealed = true, bool writeSealed = false) {
  const int fd = memfd_create("guesthouse-slot", MFD_CLOEXEC | MFD_ALLOW_SEALING);
  if (ftruncate(fd, off_t(size)) != 0) return -1;
  std::vector<uint8_t> bytes(size, fill);
  if (pwrite(fd, bytes.data(), bytes.size(), 0) != ssize_t(bytes.size())) return -1;
  if (sealed) fcntl(fd, F_ADD_SEALS, F_SEAL_GROW | F_SEAL_SHRINK | (writeSealed ? F_SEAL_WRITE : 0) | F_SEAL_SEAL);
  return fd;
}

constexpr uint32_t W = 64, H = 32, Stride = 256;
constexpr uint64_t SlotBytes = 64u << 10;

ghframes::Frame frameIn(uint32_t generation, uint32_t slot, uint64_t sequence) {
  ghframes::Frame f;
  f.generation = generation, f.slot = slot, f.sequence = sequence;
  f.descriptor = {W, H, Stride, 0, {ghframes::XR24, 0}, {1, 13, 0, true}};
  return f;
}

/* Sends a ring of `count` slots, slot i filled with 0x10 + i. Closes this side's descriptors, as the daemon keeps its own */
void sendRing(Daemon &d, uint32_t generation, uint32_t count, bool sealed = true, bool writeSealed = false) {
  std::vector<int> fds;
  for (uint32_t i = 0; i < count; ++i) fds.push_back(slotFile(SlotBytes, uint8_t(0x10 + i), sealed, writeSealed));
  d.send(ghframes::encodeRing({generation, count, SlotBytes}), fds);
  for (int fd : fds) close(fd);
}

void readerAgainstADaemonOfItsOwn() {
  Daemon d;
  ghmirror::Source src;
  std::string err;
  ghmirror::Options opts;
  opts.refreshMillihertz = 165000;
  CHECK(src.open(d.path, opts, &err));
  d.accept();
  auto said = d.heard();
  CHECK(said.size() == 2);
  CHECK(said.size() >= 1 && said[0].kind == ghframes::KindHello && said[0].hello.wantsMemory && said[0].hello.refreshMillihertz == 165000);
  CHECK(said.size() >= 1 && said[0].hello.formats.size() == 2 && said[0].hello.formats[0].fourcc == ghframes::XR24);
  CHECK(said.size() == 2 && said[1].kind == ghframes::KindCursorWanted);

  ghmirror::Frame f;
  CHECK(src.pump() && !src.latest(&f));   /* nothing yet, and it never waits */
  sendRing(d, 1, 6);
  d.send(ghframes::encodeFrame(frameIn(1, 2, 1)));
  CHECK(src.pump());
  CHECK(src.slots().size() == 6 && src.generation() == 1);
  CHECK(src.latest(&f));
  CHECK(f.slot == 2 && f.sequence == 1 && f.width == W && f.height == H && f.stride == Stride && f.fourcc == ghframes::XR24);
  CHECK(f.pixels && f.pixels[0] == 0x12 && f.pixels[Stride * H - 1] == 0x12);   /* slot 2's own memory */
  CHECK(f.map && uintptr_t(f.map->base) % 4096 == 0 && f.map->bytes % 4096 == 0);   /* what the card can import */
  CHECK(f.map && f.map->writable);   /* and pin: Guesthouse's slots are not sealed against writing */
  CHECK(d.heard().empty());   /* held until the viewer is done */
  src.release(f);
  said = d.heard();
  CHECK(said.size() == 1 && said[0].kind == ghframes::KindRelease && said[0].release.generation == 1 && said[0].release.slot == 2);
  src.release(f);
  CHECK(d.heard().empty());   /* once */

  /* a new ring: the frame in hand stays held, with its mapping, until its release with its own generation, as the new ring
     may be the same memory */
  d.send(ghframes::encodeFrame(frameIn(1, 3, 2)));
  CHECK(src.pump() && src.latest(&f) && f.sequence == 2);
  ghmirror::Frame kept = f;
  sendRing(d, 2, 6);
  CHECK(src.pump());
  CHECK(src.latest(&f) && f.generation == 1 && f.sequence == 2 && src.generation() == 2);
  CHECK(kept.pixels[0] == 0x13 && d.heard().empty());
  src.release(kept);
  said = d.heard();
  CHECK(said.size() == 1 && said[0].kind == ghframes::KindRelease && said[0].release.generation == 1 && said[0].release.slot == 3);
  CHECK(!src.latest(&f));
  d.send(ghframes::encodeFrame(frameIn(1, 4, 3)));   /* sent before the daemon made the new ring: back unread */
  CHECK(src.pump() && !src.latest(&f));
  said = d.heard();
  CHECK(said.size() == 1 && said[0].kind == ghframes::KindRelease && said[0].release.generation == 1 && said[0].release.slot == 4);
  d.send(ghframes::encodeFrame(frameIn(2, 0, 4)));
  CHECK(src.pump() && src.latest(&f) && f.generation == 2 && f.pixels[0] == 0x10);
  src.release(f);
  d.heard();

  /* a frame that does not lie in its slot is given back unread */
  ghframes::Frame big = frameIn(2, 1, 5);
  big.descriptor.height = uint32_t(SlotBytes / Stride) + 1;
  d.send(ghframes::encodeFrame(big));
  ghframes::Frame past = frameIn(2, 9, 6);
  d.send(ghframes::encodeFrame(past));
  CHECK(src.pump() && !src.latest(&f));
  said = d.heard();
  CHECK(said.size() == 2 && src.refused() == 2);

  /* the cursor, from its sealed file */
  const ghframes::CursorShape shape{1, 4, 4, 16, 1, 2, 64};
  const int cursorFile = slotFile(64, 0xab);
  d.send(ghframes::encodeCursorShape(shape), {cursorFile});
  close(cursorFile);
  d.send(ghframes::encodeCursorMove({10, -3, true, 80}));
  CHECK(src.pump());
  const ghmirror::Cursor &c = src.cursor();
  CHECK(c.hasShape && c.width == 4 && c.hotY == 2 && c.bgra.size() == 64 && c.bgra[63] == 0xab);
  CHECK(c.visible && c.x == 10 && c.y == -3 && c.shapes == 1 && c.moves == 1);

  /* the daemon going is the end of this source, and it can be opened again */
  d.hangUp();
  CHECK(!src.pump() && !src.isOpen());
  CHECK(src.open(d.path, opts, &err));
  d.accept();
  CHECK(d.heard().size() == 2);
}

void slotsThatCouldShrinkAreRefused() {
  Daemon d;
  ghmirror::Source src;
  std::string err;
  CHECK(src.open(d.path, {}, &err));
  d.accept();
  d.heard();
  sendRing(d, 1, 6, false);
  d.send(ghframes::encodeFrame(frameIn(1, 0, 1)));
  ghmirror::Frame f;
  CHECK(src.pump() && !src.latest(&f) && src.slots().empty());
  auto said = d.heard();
  CHECK(said.size() == 1 && said[0].kind == ghframes::KindRelease);   /* not left with the daemon waiting */
  ghmirror::Options test;
  test.acceptUnsealed = true;
  CHECK(src.open(d.path, test, &err));
  d.accept();
  d.heard();
  sendRing(d, 1, 6, false);
  d.send(ghframes::encodeFrame(frameIn(1, 0, 1)));
  CHECK(src.pump() && src.latest(&f) && f.pixels[0] == 0x10);
  src.release(f);
  /* sealed against writing: mapped to be read only */
  sendRing(d, 2, 2, true, true);
  d.send(ghframes::encodeFrame(frameIn(2, 1, 2)));
  CHECK(src.pump() && src.latest(&f) && f.pixels[0] == 0x11 && f.map && !f.map->writable);
}

void aRingWithoutItsBuffersOrOfAnotherVersionEndsWell() {
  Daemon d;
  ghmirror::Source src;
  std::string err;
  CHECK(src.open(d.path, {}, &err));
  d.accept();
  d.heard();
  d.send(ghframes::encodeRing({1, 6, SlotBytes}));   /* no descriptors */
  d.send(ghframes::encodeFrame(frameIn(1, 0, 1)));
  ghmirror::Frame f;
  CHECK(src.pump() && !src.latest(&f) && src.slots().empty());
  auto newer = ghframes::encodeRing({2, 6, SlotBytes});
  newer[4] = 3;
  d.send(newer);
  CHECK(!src.pump());
  CHECK(src.lastError().find("protocol 3") != std::string::npos);
  CHECK(!src.open("/nonexistent/mirror.sock", {}, &err) && !err.empty());
}

void whereTheSocketsAre() {
  setenv("XDG_RUNTIME_DIR", "/run/user/1000", 1);
  CHECK(ghmirror::socketPath(0) == "/run/user/1000/guesthouse/run/mirror.sock");
  CHECK(ghmirror::socketPath(2) == "/run/user/1000/guesthouse/run-2/mirror.sock");
}

/* A command line as /proc has it, NULs included */
template <size_t N>
std::string words(const char (&text)[N]) {
  return std::string(text, N - 1);
}

/* Which machine a screen's command line shows */
void theScreensCommandLine() {
  CHECK(ghmirror::machineOfScreenCommand(words("/home/u/.local/lib/guesthouse/current/guesthouse-screen\0w11\0")) == "w11");
  CHECK(ghmirror::machineOfScreenCommand(words("guesthouse-screen\0w11")) == "w11");
  CHECK(ghmirror::machineOfScreenCommand(words("guesthouse-screen\0--app-windows\0w11\0")).empty());   /* the app windows' viewer */
  CHECK(ghmirror::machineOfScreenCommand(words("guesthouse-screen\0--probe-hdr\0")).empty());
  CHECK(ghmirror::machineOfScreenCommand(words("guesthouse\0w11\0")).empty());   /* the app itself */
  CHECK(ghmirror::machineOfScreenCommand(words("not-guesthouse-screen\0w11\0")).empty());
  CHECK(ghmirror::machineOfScreenCommand(words("guesthouse-screen\0")).empty());
  CHECK(ghmirror::machineOfScreenCommand(words("guesthouse-screen\0../w11\0")).empty());
  CHECK(ghmirror::machineOfScreenCommand("").empty());
}

/* A listening socket at `path`, as a daemon's mirror.sock */
int listenAt(const std::string &path) {
  const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  std::strcpy(addr.sun_path, path.c_str());
  CHECK(bind(fd, (const sockaddr *)&addr, sizeof addr) == 0 && listen(fd, 1) == 0);
  return fd;
}

void writeNote(const std::string &path, const char *text) {
  FILE *f = std::fopen(path.c_str(), "w");
  CHECK(f != nullptr);
  if (f) std::fputs(text, f), std::fclose(f);
}

/* From a window to its machine's mirror: a runtime folder of the test's own, with Guesthouse's run folders and notes, and a
   process that looks like a machine's screen */
void fromTheWindowToItsMirror() {
  char tmpl[] = "/tmp/guesthouse-runtime-XXXXXX";
  const std::string runtime = mkdtemp(tmpl);
  setenv("XDG_RUNTIME_DIR", runtime.c_str(), 1);
  const std::string base = runtime + "/guesthouse";
  for (const char *folder : {"", "/run", "/run-notes", "/run-1", "/run-1-notes", "/run-2-notes"}) mkdir((base + folder).c_str(), 0700);
  writeNote(base + "/run-notes/run-machine", "w11");
  writeNote(base + "/run-1-notes/run-machine", "30\n");
  writeNote(base + "/run-2-notes/run-machine", "linux");   /* a stopped slot's old note: no run folder, no socket */
  CHECK(ghmirror::socketOfMachine("w11").empty());   /* its daemon serves no mirror */
  const int mirror0 = listenAt(base + "/run/mirror.sock"), mirror1 = listenAt(base + "/run-1/mirror.sock");
  CHECK(ghmirror::socketOfMachine("w11") == base + "/run/mirror.sock");
  CHECK(ghmirror::socketOfMachine("30") == base + "/run-1/mirror.sock");
  CHECK(ghmirror::socketOfMachine("linux").empty() && ghmirror::socketOfMachine("w1").empty() && ghmirror::socketOfMachine("").empty());

  /* a process whose command line is a screen's: `guesthouse-screen 30` (sleep, named so) */
  const pid_t screen = fork();
  if (screen == 0) {
    execl("/bin/sleep", "/opt/guesthouse/guesthouse-screen", "30", (char *)nullptr);
    _exit(127);
  }
  for (int i = 0; i < 200 && ghmirror::machineOfScreen(screen) != "30"; ++i) usleep(5000);   /* until it has exec'd */
  std::string machine;
  CHECK(ghmirror::machineOfScreen(screen) == "30");
  CHECK(ghmirror::chooseSocket(nullptr, ghmirror::ScreenAppId, screen, &machine) == base + "/run-1/mirror.sock" && machine == "30");
  CHECK(ghmirror::chooseSocket("", "", screen, &machine) == base + "/run-1/mirror.sock");   /* X11: no app id, the command decides */
  CHECK(ghmirror::chooseSocket(nullptr, "org.kde.konsole", screen, &machine).empty() && machine.empty());
  CHECK(ghmirror::chooseSocket(nullptr, ghmirror::ScreenAppId, getpid(), &machine).empty() && machine.empty());   /* not a screen */
  CHECK(ghmirror::chooseSocket(nullptr, ghmirror::ScreenAppId, 0, &machine).empty());
  CHECK(ghmirror::chooseSocket("0", ghmirror::ScreenAppId, screen, &machine).empty());   /* turned off by hand */
  CHECK(ghmirror::chooseSocket("/tmp/elsewhere/mirror.sock", "org.kde.konsole", 0, &machine) == "/tmp/elsewhere/mirror.sock");
  unlink((base + "/run-1/mirror.sock").c_str());
  CHECK(ghmirror::chooseSocket(nullptr, ghmirror::ScreenAppId, screen, &machine).empty() && machine == "30");   /* named, no mirror */
  kill(screen, SIGKILL);
  waitpid(screen, nullptr, 0);
  close(mirror0), close(mirror1);
  unlink((base + "/run/mirror.sock").c_str());
  for (const char *note : {"/run-notes/run-machine", "/run-1-notes/run-machine", "/run-2-notes/run-machine"}) unlink((base + note).c_str());
  for (const char *folder : {"/run-2-notes", "/run-1-notes", "/run-1", "/run-notes", "/run", ""}) rmdir((base + folder).c_str());
  rmdir(runtime.c_str());
}

/* The card, as the link sees it: imports a ring or not, copies from the slot or through the CPU, and ends a copy when told */
struct FakeCopier : ghmirror::Copier {
  bool importable = true, refuseDirect = false;
  ghmirror::Path path = ghmirror::Path::Udmabuf;   /* how an imported ring in memory reaches the card */
  std::string passedOver, refusal = "the test's card imports nothing";   /* why the faster ways, or every way, were not taken */
  Result answer = Result::Queued;
  int imports = 0, drops = 0, finishes = 0;
  uint64_t tickets = 0;
  std::map<uint64_t, bool> over;
  struct Copy {
    bool direct;
    uint64_t sequence;
    uint8_t firstByte;
    bool pointer = false, redraw = false, again = false;
    int32_t x = 0, y = 0;
  };
  std::vector<Copy> copies;
  bool kept = false;   /* the last copy kept its frame, for a redraw of the pointer */
  bool keepsLast = true, againBusy = false;   /* the last frame can go in again; or not now */
  ghmirror::Size lastOutput, lastSize;   /* the output the last copy fitted its picture to, and that picture's size */

  bool importRing(const ghmirror::Source &source, ghmirror::Path *way, std::string *why) override {
    imports++;
    if (!importable || source.slots().empty()) return *why = refusal, false;
    *way = source.dmabufRing() ? ghmirror::Path::DmabufZeroCopy : path;
    *why = source.dmabufRing() ? std::string() : passedOver;
    return true;
  }
  void dropRing() override { drops++; }
  Result copy(const ghmirror::Frame &f, bool direct, const ghmirror::Cursor *pointer, ghmirror::Size output, uint64_t *ticket,
              std::string *why) override {
    if (answer == Result::Busy) return Result::Busy;
    lastOutput = output, lastSize = {f.width, f.height};
    if (answer == Result::Failed || (direct && refuseDirect)) return *why = "the test's card refuses", Result::Failed;
    CHECK(!pointer || (!direct && f.pixels));   /* drawn only over a CPU copy */
    copies.push_back({direct, f.sequence, f.pixels ? f.pixels[0] : uint8_t(0)});   /* a card's buffer is not mapped */
    if (pointer) copies.back().pointer = true, copies.back().x = pointer->x, copies.back().y = pointer->y;
    kept = pointer != nullptr;
    *ticket = ++tickets;
    over[*ticket] = !direct;   /* a CPU copy is over once made; a copy from the slot when the test says */
    return Result::Queued;
  }
  Result redraw(const ghmirror::Cursor *pointer, ghmirror::Size output, uint64_t *ticket, std::string *why) override {
    if (answer == Result::Busy) return Result::Busy;
    lastOutput = output;
    if (!kept) return *why = "no frame kept", Result::Failed;
    copies.push_back({false, 0, 0});
    copies.back().redraw = true, copies.back().pointer = pointer != nullptr;
    if (pointer) copies.back().x = pointer->x, copies.back().y = pointer->y;
    *ticket = ++tickets;
    over[*ticket] = true;
    return Result::Queued;
  }
  Result again(const ghmirror::Cursor *pointer, ghmirror::Size output, uint64_t *ticket, std::string *why) override {
    if (answer == Result::Busy || againBusy) return Result::Busy;
    if (copies.empty() || !keepsLast) return *why = "the test's card kept nothing", Result::Failed;
    if (pointer && !kept) return *why = "the pointer is drawn only over a CPU copy", Result::Failed;   /* as VkCopier */
    copies.push_back(copies.back());
    copies.back().again = true, copies.back().pointer = pointer != nullptr;
    lastOutput = output;
    *ticket = ++tickets;
    over[*ticket] = true;
    return Result::Queued;
  }
  bool done(uint64_t ticket) override { return over.count(ticket) == 0 || over[ticket]; }
  bool finish(uint64_t) override {
    finishes++;
    for (auto &copy : over) copy.second = true;
    return true;
  }
  void endAll() {
    for (auto &copy : over) copy.second = true;
  }
};

struct Heard {
  std::vector<std::string> lines;
  ghmirror::Link::Say say() {
    return [this](const std::string &line) { lines.push_back(line); };
  }
  bool any(const char *part) const {
    for (const auto &line : lines)
      if (line.find(part) != std::string::npos) return true;
    return false;
  }
};

std::vector<ghframes::Message> releases(Daemon &d) {
  std::vector<ghframes::Message> out;
  for (const auto &m : d.heard())
    if (m.kind == ghframes::KindRelease) out.push_back(m);
  return out;
}

/* A frame read from its slot goes back only once the card is done with it; through the CPU, at once */
void theLinkReleasesAfterTheCopy() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  double now = 100.0;
  ghmirror::Turn t = link.turn(d.path, "w11", true, now, {});
  d.accept();
  CHECK(!t.on && link.on() && log.any("linked to machine w11"));
  CHECK(d.heard().size() == 2);   /* hello and cursor wanted */
  /* (3.6.2) the viewer's sleep (loop_wait.h) waits on the mirror's socket, which a ring or a frame wakes */
  pollfd wake{link.wakeFd(), POLLIN, 0};
  CHECK(wake.fd >= 0 && !link.offered() && poll(&wake, 1, 0) == 0);

  sendRing(d, 1, 6);
  d.send(ghframes::encodeFrame(frameIn(1, 2, 10)));
  CHECK(poll(&wake, 1, 1000) == 1 && (wake.revents & POLLIN));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.on && t.took && t.sequence == 10 && card.imports == 1 && link.direct());
  CHECK(card.copies.size() == 1 && card.copies[0].direct && card.copies[0].firstByte == 0x12);
  CHECK(link.holding() && releases(d).empty());   /* the card is still reading slot 2 */
  wake.revents = 0;
  CHECK(!link.offered() && poll(&wake, 1, 0) == 0);   /* holding: the viewer looks again for the copy's end (unsignalled) */
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.on && !t.took && releases(d).empty() && card.copies.size() == 1);   /* not copied twice */
  card.endAll();
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  auto said = releases(d);
  CHECK(said.size() == 1 && said[0].release.generation == 1 && said[0].release.slot == 2 && !link.holding());

  /* busy: the frame stays in hand for the next turn */
  d.send(ghframes::encodeFrame(frameIn(1, 3, 12)));
  card.answer = ghmirror::Copier::Result::Busy;
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && releases(d).empty());
  CHECK(link.offered());   /* (3.6.2) a frame in hand: looked at again soon, as nothing signals a free copy slot */
  /* nor while the viewer cannot take one */
  card.answer = ghmirror::Copier::Result::Queued;
  t = link.turn(d.path, "w11", false, now += 0.002, {});
  CHECK(!t.took && t.on && releases(d).empty() && link.offered());
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.sequence == 12 && card.copies.back().firstByte == 0x13 && !link.offered());

  /* a new ring with that copy still in flight: the frame's slot lives on and the ring is imported again. The slot goes back
     with its own generation once the copy is over, as the new ring may be the same memory, and only then does the daemon
     send a frame of the new ring */
  sendRing(d, 2, 4);
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(card.imports == 2 && !t.took && link.holding() && releases(d).empty());   /* the card still reads slot 3 */
  card.endAll();
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  said = releases(d);
  CHECK(said.size() == 1 && said[0].release.generation == 1 && said[0].release.slot == 3 && !link.holding());
  d.send(ghframes::encodeFrame(frameIn(2, 1, 13)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.sequence == 13 && card.copies.back().firstByte == 0x11);
  card.endAll();
  link.turn(d.path, "w11", true, now += 0.002, {});
  said = releases(d);
  CHECK(said.size() == 1 && said[0].release.generation == 2 && said[0].release.slot == 1);

  /* a frame of the old ring that was never copied, as the viewer could not take it then, goes back unread */
  d.send(ghframes::encodeFrame(frameIn(2, 2, 14)));
  t = link.turn(d.path, "w11", false, now += 0.002, {});
  CHECK(!t.took && releases(d).empty());
  sendRing(d, 5, 4);
  const size_t copied = card.copies.size();
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  said = releases(d);
  CHECK(!t.took && card.copies.size() == copied && said.size() == 1 && said[0].release.generation == 2 && said[0].release.slot == 2);

  /* the card cannot import a ring: one CPU copy each, and the slot goes back at once */
  card.importable = false;
  sendRing(d, 3, 4);
  d.send(ghframes::encodeFrame(frameIn(3, 0, 20)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && !link.direct() && !card.copies.back().direct && log.any("each frame takes one CPU copy"));
  said = releases(d);
  CHECK(said.size() == 1 && said[0].release.generation == 3 && said[0].release.slot == 0 && !link.holding());

  /* a copy from the slot that fails: that frame and the rest of its ring through the CPU */
  card.importable = true, card.refuseDirect = true;
  sendRing(d, 4, 4);
  d.send(ghframes::encodeFrame(frameIn(4, 2, 30)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && !link.direct() && !card.copies.back().direct && log.any("a copy from the slot failed"));
  CHECK(releases(d).size() == 1);
  card.refuseDirect = false;

  /* a frame that cannot be copied at all goes back, and is said once */
  card.answer = ghmirror::Copier::Result::Failed;
  d.send(ghframes::encodeFrame(frameIn(4, 3, 31)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && releases(d).size() == 1 && log.any("a frame could not be copied"));
  card.answer = ghmirror::Copier::Result::Queued;

  /* every ten seconds, a line of what was taken */
  link.turn(d.path, "w11", true, now += 10.0, {});
  CHECK(log.any("frames a second taken of"));

  /* the viewer looks at another window: the link stops */
  link.turn("", "", true, now += 0.002, {});
  CHECK(!link.on() && log.any("stopped: the viewer no longer shows that machine's screen"));
}

/* The daemon goes with a copy in flight: the frame keeps its slot's pages, nothing is released on a dead socket, and the link
   comes back once a daemon listens there again */
void theDaemonGoesAndComesBack() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  double now = 50.0;
  link.turn(d.path, "", true, now, {});
  d.accept();
  d.heard();
  sendRing(d, 1, 2);
  d.send(ghframes::encodeFrame(frameIn(1, 1, 5)));
  ghmirror::Turn t = link.turn(d.path, "", true, now += 0.002, {});
  CHECK(t.took && link.holding() && log.any("linked to /tmp/"));
  link.turn(d.path, "", true, now += 1.0, {});   /* the connection lasted */
  d.hangUp();
  t = link.turn(d.path, "", true, now += 0.002, {});
  CHECK(!t.on && !link.on() && link.holding() && log.any("stopped: the daemon has gone") && card.drops >= 1);
  card.endAll();
  t = link.turn(d.path, "", true, now += 0.002, {});   /* tried again at once: the listener is still there */
  CHECK(!link.holding());
  d.accept();
  CHECK(link.on() && d.heard().size() == 2);
  const size_t linked = std::count_if(log.lines.begin(), log.lines.end(), [](const std::string &l) { return l.find("linked to") == 0; });
  CHECK(linked == 2);
  sendRing(d, 1, 2);   /* a new daemon starts its generations again: the old in-flight frame cannot be mistaken for its own */
  d.send(ghframes::encodeFrame(frameIn(1, 1, 5)));
  t = link.turn(d.path, "", true, now += 0.002, {});
  CHECK(t.took && card.imports == 2 && releases(d).empty());
  CHECK(link.shutdown(1000000) && card.finishes == 1 && !link.on());
  CHECK(releases(d).size() == 1 && log.any("stopped: the viewer closes"));
}

/* A client has connected to the daemon's socket and waits to be accepted */
bool connecting(Daemon &d) {
  pollfd p{d.listener, POLLIN, 0};
  return poll(&p, 1, 0) == 1 && (p.revents & POLLIN);
}

size_t linesWith(const Heard &log, const char *part) {
  return size_t(std::count_if(log.lines.begin(), log.lines.end(), [&](const std::string &l) { return l.find(part) != std::string::npos; }));
}

/* A connection that ends at once (a daemon of another protocol, or a second client on the same mirror.sock taking it over)
   waits a second before the next, as each makes the daemon renew its machine's ring; the same end is said once */
void aLinkThatEndsAtOnceWaitsASecond() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  auto newer = ghframes::encodeRing({1, 6, SlotBytes});
  newer[4] = 3;
  double now = 200.0;
  int connections = 0;
  for (int round = 0; round < 3; ++round) {
    link.turn(d.path, "w11", true, now, {});
    CHECK(connecting(d));
    d.accept();
    connections++;
    d.heard();
    d.send(newer);
    link.turn(d.path, "w11", true, now += 0.002, {});
    CHECK(!link.on());
    d.hangUp();
    const double opened = now - 0.002;
    while ((now += 0.0015) < opened + 0.999) link.turn(d.path, "w11", true, now, {});
    CHECK(!connecting(d));   /* about 650 viewer turns, and no connection */
    now = opened + 1.0;
  }
  CHECK(connections == 3 && linesWith(log, "stopped: ") == 1 && linesWith(log, "protocol 3") == 1);
  CHECK(linesWith(log, "linked to") == 2);   /* the third connection's line waits until one lasts */

  link.turn(d.path, "w11", true, now, {});
  d.accept();
  d.heard();
  sendRing(d, 1, 6);
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(link.on() && linesWith(log, "linked to") == 2);
  link.turn(d.path, "w11", true, now += 1.0, {});
  CHECK(link.on() && linesWith(log, "linked to") == 3);   /* it lasted */
  d.hangUp();
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!link.on() && linesWith(log, "stopped: ") == 2);
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(connecting(d));   /* a connection that lasted is tried again at once */
  d.accept();
  link.shutdown(1000000);
}

/* The viewer closed its end of the daemon's socket */
bool viewerHungUp(Daemon &d) {
  char byte;
  return recv(d.peer, &byte, 1, MSG_PEEK | MSG_DONTWAIT) == 0;
}

/* Closing the socket gives the slot in hand back, and the daemon writes it again at once while Guesthouse's window is open: a
   link that stops with a copy still reading its slot takes nothing more, and closes the socket once the copy is over */
void aLinkThatStopsWaitsForItsCopy() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  double now = 20.0;
  link.turn(d.path, "w11", true, now, {});
  d.accept();
  d.heard();
  sendRing(d, 1, 6);
  d.send(ghframes::encodeFrame(frameIn(1, 2, 10)));
  ghmirror::Turn t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && link.holding());

  t = link.turn("", "", true, now += 0.002, {});   /* the viewer looks at another window */
  CHECK(!t.on && !link.on() && link.holding() && log.any("stopped: the viewer no longer shows that machine's screen"));
  CHECK(releases(d).empty() && !viewerHungUp(d));   /* the card still reads slot 2 */
  CHECK(link.wakeFd() < 0 && !link.offered());   /* (3.6.2) a closing socket is no longer read: the sleep does not wait on it */
  t = link.turn(d.path, "w11", true, now += 0.002, {});   /* and back, before the copy is over */
  CHECK(!t.on && !t.took && card.copies.size() == 1 && card.drops >= 1 && !viewerHungUp(d));
  card.endAll();
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  auto said = releases(d);
  CHECK(said.size() == 1 && said[0].release.generation == 1 && said[0].release.slot == 2 && !link.holding());
  CHECK(viewerHungUp(d));   /* only now */
  link.turn(d.path, "w11", true, now += 0.002, {});   /* and connected again */
  d.hangUp();
  d.accept();
  CHECK(link.on() && d.heard().size() == 2);
}

/* The guest's cursor, straight alpha, over a frame's rows where it lies and nowhere else */
void theCursorIsDrawnWhereItLies() {
  constexpr uint32_t width = 4, height = 3, stride = 20;   /* a row padded past its four pixels */
  ghmirror::Cursor c;
  c.hasShape = c.visible = true;
  c.width = 2, c.height = 2, c.pitch = 8;
  c.bgra = {0, 0, 255, 255, 255, 0, 0, 128, 0, 255, 0, 0, 10, 20, 30, 255};   /* red, half blue, clear, opaque */
  const auto at = [&](const std::vector<uint8_t> &rows, uint32_t x, uint32_t y) { return rows.data() + y * stride + x * 4; };
  const auto same = [](const uint8_t *p, uint8_t b, uint8_t g, uint8_t r, uint8_t a) { return p[0] == b && p[1] == g && p[2] == r && p[3] == a; };
  std::vector<uint8_t> rows(stride * height, 100);
  c.x = 2, c.y = 1;
  ghmirror::drawCursor(c, rows.data(), stride, width, height);
  CHECK(same(at(rows, 2, 1), 0, 0, 255, 255));
  CHECK(same(at(rows, 3, 1), 178, 50, 50, 178));   /* (255 * 128 + 100 * 127) / 255 and (100 * 127) / 255, rounded */
  CHECK(same(at(rows, 2, 2), 100, 100, 100, 100));   /* clear: left as it was */
  CHECK(same(at(rows, 3, 2), 10, 20, 30, 255));
  CHECK(same(at(rows, 1, 1), 100, 100, 100, 100) && rows[16] == 100 && rows[stride + 16] == 100);   /* nor the padding */

  std::vector<uint8_t> clipped(stride * height, 100);
  c.x = -1, c.y = 2;   /* only its top right pixel is on the frame */
  ghmirror::drawCursor(c, clipped.data(), stride, width, height);
  CHECK(same(at(clipped, 0, 2), 178, 50, 50, 178));
  size_t changed = 0;
  for (uint8_t byte : clipped) changed += byte != 100;
  CHECK(changed == 4);

  std::vector<uint8_t> off(stride * height, 100);
  c.x = 4, c.y = 0;
  ghmirror::Rect r;
  CHECK(!ghmirror::cursorRect(c, width, height, &r));
  ghmirror::drawCursor(c, off.data(), stride, width, height);
  CHECK(std::all_of(off.begin(), off.end(), [](uint8_t byte) { return byte == 100; }));
  c.bgra.resize(15);   /* shorter than its numbers say */
  c.x = 0;
  CHECK(!ghmirror::cursorRect(c, width, height, &r));
}

/* While Guesthouse's window draws the cursor, the guest leaves it out of the frames and the mirror hears of it as a shape and a
   place: it is drawn over each frame through a CPU copy, and again over the kept frame when it moves with no frame */
void thePointerIsDrawnOverTheFrames() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  double now = 30.0;
  link.turn(d.path, "w11", true, now, {});
  d.accept();
  d.heard();
  sendRing(d, 1, 6);
  d.send(ghframes::encodeFrame(frameIn(1, 0, 1)));
  ghmirror::Turn t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on && card.copies.back().direct && !card.copies.back().pointer);   /* no cursor: copy-free */
  card.endAll();
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(releases(d).size() == 1);

  /* the window draws the cursor: its shape and place come, and no frame */
  const ghframes::CursorShape shape{1, 4, 4, 16, 1, 1, 64};
  const int cursorFile = slotFile(64, 0xff);
  d.send(ghframes::encodeCursorShape(shape), {cursorFile});
  close(cursorFile);
  d.send(ghframes::encodeCursorMove({10, 5, true, 80}));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && !t.on);   /* the copy-free frame was not kept: the window, which shows the pointer, is read meanwhile */

  /* the next frame carries it, through a CPU copy, and its slot goes back at once */
  d.send(ghframes::encodeFrame(frameIn(1, 1, 2)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  const auto &copied = card.copies.back();
  CHECK(t.took && t.on && !copied.direct && copied.pointer && copied.x == 10 && copied.y == 5 && copied.firstByte == 0x11);
  CHECK(releases(d).size() == 1 && !link.holding());

  /* it moves over the still picture: the kept frame is drawn again with it, once, when the viewer can take it */
  d.send(ghframes::encodeCursorMove({20, 7, true, 80}));
  t = link.turn(d.path, "w11", false, now += 0.002, {});
  CHECK(!t.took && t.on);
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on && t.sequence == 2 && card.copies.back().redraw && card.copies.back().pointer);
  CHECK(card.copies.back().x == 20 && card.copies.back().y == 7);
  const size_t drawn = card.copies.size();
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && card.copies.size() == drawn);

  /* it hides: drawn again without it; and the next frame is copy-free again */
  d.send(ghframes::encodeCursorMove({20, 7, false, 80}));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on && card.copies.back().redraw && !card.copies.back().pointer);
  d.send(ghframes::encodeFrame(frameIn(1, 2, 3)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && card.copies.back().direct && !card.copies.back().pointer);
  card.endAll();
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(releases(d).size() == 1);
}

/* A screen with no mirror is said once, and nothing is opened */
void aScreenWithoutAMirrorIsSaidOnce() {
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  for (int i = 0; i < 3; ++i) CHECK(!link.turn("", "w11", true, 1.0 + i, {}).on);
  CHECK(log.lines.size() == 1 && log.any("machine w11, whose daemon serves no mirror.sock"));
  CHECK(!link.turn("/nonexistent/mirror.sock", "w11", true, 5.0, {}).on && log.any("the mirror cannot be read"));
  const size_t before = log.lines.size();
  link.turn("/nonexistent/mirror.sock", "w11", true, 5.5, {});
  link.turn("/nonexistent/mirror.sock", "w11", true, 6.5, {});
  CHECK(log.lines.size() == before);   /* the same reason, not again */
}

void makeDirs(const std::string &path) {
  for (size_t at = 1; at != std::string::npos; at = path.find('/', at + 1)) mkdir(path.substr(0, at).c_str(), 0700);
  mkdir(path.c_str(), 0700);
}

/* The cards a daemon holds, from a /proc and /sys of the test's own. Rodolfo's daemon holds the VM's card (nvidia0, the RTX
   4090) and the monitors' (renderD129, the RTX 5080): that is two, and the slots come in memory */
void theCardsADaemonHolds() {
  char tmpl[] = "/tmp/guesthouse-cards-XXXXXX";
  const std::string root = mkdtemp(tmpl);
  const auto fd = [&](long pid, int n, const char *node) {
    makeDirs(root + "/proc/" + std::to_string(pid) + "/fd");
    CHECK(symlink(node, (root + "/proc/" + std::to_string(pid) + "/fd/" + std::to_string(n)).c_str()) == 0);
  };
  fd(42, 3, "/dev/nvidia0"), fd(42, 4, "/dev/nvidiactl"), fd(42, 5, "/dev/dri/renderD129"), fd(42, 6, "/dev/null");
  fd(43, 3, "/dev/nvidia1"), fd(43, 4, "/dev/nvidia-uvm"), fd(43, 5, "/dev/nvidia-caps/nvidia-cap2");
  fd(44, 3, "/dev/dri/renderD128"), fd(44, 4, "/dev/dri/card1");
  fd(45, 3, "/dev/null");
  for (const char *node : {"renderD128", "card1", "renderD129"}) makeDirs(root + "/sys/class/drm/" + node);
  CHECK(symlink("../../../0000:01:00.0", (root + "/sys/class/drm/renderD128/device").c_str()) == 0);
  CHECK(symlink("../../../0000:01:00.0", (root + "/sys/class/drm/card1/device").c_str()) == 0);
  CHECK(symlink("../../../0000:03:00.0", (root + "/sys/class/drm/renderD129/device").c_str()) == 0);
  makeDirs(root + "/proc/driver/nvidia/gpus/0000:01:00.0"), makeDirs(root + "/proc/driver/nvidia/gpus/0000:03:00.0");
  writeNote(root + "/proc/driver/nvidia/gpus/0000:01:00.0/information", "Model: \t\t NVIDIA GeForce RTX 4090\nDevice Minor: \t 0\n");
  writeNote(root + "/proc/driver/nvidia/gpus/0000:03:00.0/information", "Model: \t\t NVIDIA GeForce RTX 5080\nDevice Minor: \t 1\n");

  CHECK((ghmirror::cardsOfProcess(42, root) == std::set<std::string>{"0000:01:00.0", "0000:03:00.0"}));
  CHECK(!ghmirror::oneCard(42, "0000:03:00.0", root) && !ghmirror::oneCard(42, "0000:01:00.0", root));
  CHECK((ghmirror::cardsOfProcess(43, root) == std::set<std::string>{"0000:03:00.0"}));
  CHECK(ghmirror::oneCard(43, "0000:03:00.0", root) && !ghmirror::oneCard(43, "0000:01:00.0", root));
  CHECK(ghmirror::oneCard(44, "0000:01:00.0", root));   /* a render node and a card node of one card */
  CHECK(ghmirror::cardsOfProcess(45, root).empty() && !ghmirror::oneCard(45, "0000:01:00.0", root));
  CHECK(!ghmirror::oneCard(43, "", root) && !ghmirror::oneCard(0, "0000:03:00.0", root) && !ghmirror::oneCard(99, "0000:03:00.0", root));
  CHECK(std::system(("rm -rf -- '" + root + "'").c_str()) == 0);
}

/* The environment of a test, given back as it was when it ends */
struct KeptEnvironment {
  std::map<std::string, std::string> set;
  std::vector<std::string> unset;
  explicit KeptEnvironment(std::initializer_list<const char *> names) {
    for (const char *name : names) {
      if (const char *v = std::getenv(name)) set[name] = v;
      else unset.push_back(name);
    }
  }
  ~KeptEnvironment() {
    for (const auto &kv : set) setenv(kv.first.c_str(), kv.second.c_str(), 1);
    for (const auto &name : unset) unsetenv(name.c_str());
  }
};

/* The VM's card, from Guesthouse's own files as its screen reads them, and the slots asked for on Rodolfo's two cards and on
   one: memory only when the presenting card is not the VM's; GUESTHOUSE_MEMORY_FRAMES chooses by hand */
void theVmsCardFromGuesthousesFiles() {
  KeptEnvironment kept{"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "GUESTHOUSE_STORE", "GUESTHOUSE_MACHINES", "GUESTHOUSE_MEMORY_FRAMES"};
  char tmpl[] = "/tmp/guesthouse-store-XXXXXX";
  const std::string root = mkdtemp(tmpl);
  setenv("HOME", (root + "/home").c_str(), 1);
  for (const char *name : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "GUESTHOUSE_STORE", "GUESTHOUSE_MACHINES", "GUESTHOUSE_MEMORY_FRAMES"}) unsetenv(name);
  const std::string store = root + "/home/.local/share/guesthouse";
  CHECK(ghmirror::guesthouseStore() == store);
  makeDirs(store + "/machines/w11"), makeDirs(store + "/machines/amd"), makeDirs(store + "/setup");
  writeNote(store + "/machines/w11/machine.json", "{\"kind\": \"windows\", \"name\": \"Windows 11\", \"vram_gib\": 8}");
  writeNote(store + "/machines/amd/machine.json", "{\"kind\": \"windows\", \"amd_gpu\": \"0000:7C:00.0\"}");
  writeNote(store + "/setup/setup.json", "{\"card\": {\"name\": \"NVIDIA GeForce RTX 4090\", \"pci\": \"0000:01:00.0\", \"support\": \"tested\"}}");
  std::string from;
  CHECK(ghmirror::vmCard("w11", &from) == "0000:01:00.0" && from == "setup.json card.pci");
  CHECK(ghmirror::vmCard("amd", &from) == "0000:7c:00.0" && from == "machine.json amd_gpu");
  CHECK(ghmirror::vmCard("../amd", &from) == "0000:01:00.0");   /* not a machine's folder: setup's card */

  /* Rodolfo's PC: the VM on the 4090, the monitors on the 5080 */
  ghmirror::SlotChoice c = ghmirror::slotRule("w11", 0, "0000:03:00.0");
  CHECK(c.memory && c.why == "the VM runs on 0000:01:00.0 (setup.json card.pci) and the viewer on 0000:03:00.0");
  c = ghmirror::slotRule("w11", 0, "0000:01:00.0");   /* the viewer on the VM's card */
  CHECK(!c.memory && c.why == "the VM runs on this card, 0000:01:00.0 (setup.json card.pci)");
  CHECK(ghmirror::slotRule("amd", 0, "0000:01:00.0").memory && !ghmirror::slotRule("amd", 0, "0000:7c:00.0").memory);
  CHECK(ghmirror::slotRule("w11", 0, "").memory);   /* a card that does not say its address */
  setenv("GUESTHOUSE_MEMORY_FRAMES", "1", 1);
  c = ghmirror::slotRule("w11", 0, "0000:01:00.0");
  CHECK(c.memory && c.why.find("GUESTHOUSE_MEMORY_FRAMES=1") != std::string::npos);
  setenv("GUESTHOUSE_MEMORY_FRAMES", "0", 1);
  c = ghmirror::slotRule("w11", 0, "0000:03:00.0");
  CHECK(!c.memory && c.why.find("GUESTHOUSE_MEMORY_FRAMES=0") != std::string::npos);
  setenv("GUESTHOUSE_MEMORY_FRAMES", "yes", 1);   /* anything else leaves it to the cards */
  CHECK(ghmirror::slotRule("w11", 0, "0000:03:00.0").memory && !ghmirror::slotRule("w11", 0, "0000:01:00.0").memory);
  unsetenv("GUESTHOUSE_MEMORY_FRAMES");

  /* a store elsewhere, named in Guesthouse's pointer file; GUESTHOUSE_STORE and GUESTHOUSE_MACHINES first */
  makeDirs(root + "/home/.config/guesthouse");
  writeNote(root + "/home/.config/guesthouse/store", "~/vms\n");
  CHECK(ghmirror::guesthouseStore() == root + "/home/vms");
  setenv("GUESTHOUSE_STORE", store.c_str(), 1);
  CHECK(ghmirror::guesthouseStore() == store && ghmirror::vmCard("amd", &from) == "0000:7c:00.0");
  setenv("GUESTHOUSE_MACHINES", (root + "/none").c_str(), 1);
  CHECK(ghmirror::vmCard("amd", &from) == "0000:01:00.0" && from == "setup.json card.pci");
  unsetenv("GUESTHOUSE_MACHINES");

  /* a setup with no address: the only NVIDIA card, from a /sys of the test's own */
  writeNote(store + "/setup/setup.json", "{\"card\": {\"name\": \"NVIDIA GeForce RTX 4090\"}}");
  const auto device = [&](const char *address, const char *vendor, const char *kind) {
    const std::string folder = root + "/sys/bus/pci/devices/" + address;
    makeDirs(folder);
    writeNote(folder + "/vendor", vendor), writeNote(folder + "/class", kind);
  };
  device("0000:01:00.0", "0x10de\n", "0x030000\n"), device("0000:01:00.1", "0x10de\n", "0x040300\n"), device("0000:00:14.0", "0x8086\n", "0x0c0330\n");
  CHECK(ghmirror::vmCard("w11", &from, root) == "0000:01:00.0" && from == "the only NVIDIA card");
  device("0000:03:00.0", "0x10de\n", "0x030000\n");   /* two NVIDIA cards and no address written down: not known */
  CHECK(ghmirror::vmCard("w11", &from, root).empty() && from.empty());

  /* not known: the daemon's cards decide (oneCard), and memory when in doubt */
  CHECK(!ghmirror::chooseSlots(ghmirror::Forced::No, "0000:03:00.0", "", "", true).memory);
  c = ghmirror::chooseSlots(ghmirror::Forced::No, "0000:03:00.0", "", "", false);
  CHECK(c.memory && c.why.find("does not say the VM's card") != std::string::npos);
  CHECK(ghmirror::memoryFramesVariable(nullptr) == ghmirror::Forced::No && ghmirror::memoryFramesVariable("") == ghmirror::Forced::No);
  /* trimmed first, as Guesthouse's chosen() does: a value from an environment file asks the same in both */
  CHECK(ghmirror::memoryFramesVariable("1 ") == ghmirror::Forced::Memory && ghmirror::memoryFramesVariable(" 0") == ghmirror::Forced::Card);
  CHECK(ghmirror::memoryFramesVariable("0\n") == ghmirror::Forced::Card && ghmirror::memoryFramesVariable("\t1\r\n") == ghmirror::Forced::Memory);
  CHECK(ghmirror::memoryFramesVariable(" ") == ghmirror::Forced::No && ghmirror::memoryFramesVariable("1 0") == ghmirror::Forced::No);
  CHECK(ghmirror::normalPci("01:00.0") == "0000:01:00.0" && ghmirror::normalPci(" 0:7C:00.0\n") == "0000:7c:00.0");
  CHECK(ghmirror::normalPci("0000:03:00.0") == "0000:03:00.0" && ghmirror::normalPci("").empty());
  CHECK(std::system(("rm -rf -- '" + root + "'").c_str()) == 0);
}

/* The link asks for what the rule says, with the machine whose screen the viewer shows, and says why when it links */
void theLinkAsksWhatTheRuleSays() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  std::string askedMachine;
  link.setSlotRule(
      [&](const std::string &machine, long) {
        askedMachine = machine;
        return ghmirror::SlotChoice{true, "the VM runs on 0000:01:00.0 (setup.json card.pci) and the viewer on 0000:03:00.0"};
      },
      {0x0300000000606014ull});
  link.turn(d.path, "w11", true, 40.0, {});
  d.accept();
  const auto said = d.heard();
  CHECK(askedMachine == "w11" && said.size() == 2 && said[0].hello.wantsMemory && said[0].hello.formats.size() == 2);
  CHECK(log.any("its frames are asked for in memory: the VM runs on 0000:01:00.0 (setup.json card.pci) and the viewer on 0000:03:00.0"));
  link.shutdown(1000000);
}

/* A buffer of a card, as the kernel hands one out: a udmabuf over a sealed memfd. -1 where /dev/udmabuf cannot be opened */
int cardBuffer(uint64_t size, uint8_t fill) {
  const int device = ::open("/dev/udmabuf", O_RDWR | O_CLOEXEC);
  if (device < 0) return -1;
  const int memory = slotFile(size, fill);
  udmabuf_create create{};
  create.memfd = uint32_t(memory), create.flags = UDMABUF_FLAGS_CLOEXEC, create.offset = 0, create.size = size;
  const int buffer = ioctl(device, UDMABUF_CREATE, &create);
  close(memory), close(device);
  return buffer;
}

/* On the VM's own card: the hello asks for no memory and offers the card's tiled layouts first; the card's buffers are kept
   unmapped and copied from their slot; one the card cannot take sends the link back to memory */
void onTheVmsOwnCard() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  long asked = 0;
  std::string askedMachine;
  const uint64_t tiled = 0x0300000000606014ull;   /* an NVIDIA block-linear layout */
  link.setSlotRule(
      [&](const std::string &machine, long pid) {
        asked = pid, askedMachine = machine;
        return ghmirror::SlotChoice{false, "the VM runs on this card"};
      },
      {tiled, 0});
  double now = 10.0;
  link.turn(d.path, "w11", true, now, {});
  d.accept();
  auto said = d.heard();
  CHECK(asked == getpid() && askedMachine == "w11");   /* the daemon here is this process */
  CHECK(log.any("its own buffers are asked for: the VM runs on this card"));
  CHECK(said.size() == 2 && !said[0].hello.wantsMemory && said[0].hello.formats.size() == 4);
  CHECK(said.size() == 2 && said[0].hello.formats[0].fourcc == ghframes::XR24 && said[0].hello.formats[0].modifier == tiled);
  CHECK(said.size() == 2 && said[0].hello.formats[1].fourcc == ghframes::AR24 && said[0].hello.formats[1].modifier == tiled);
  CHECK(said.size() == 2 && said[0].hello.formats[2].modifier == ghframes::Linear && said[0].hello.formats[3].modifier == ghframes::Linear);
  CHECK(log.any("its own buffers are asked for"));

  /* the daemon's card, the same as the viewer's, hands out its buffers */
  std::vector<int> buffers;
  for (uint8_t i = 0; i < 2; ++i) buffers.push_back(cardBuffer(SlotBytes, uint8_t(0x30 + i)));
  if (buffers[0] < 0 || buffers[1] < 0) {
    std::printf("note: /dev/udmabuf cannot be opened here: the card's buffers are not tried\n");
    for (int fd : buffers)
      if (fd >= 0) close(fd);
    return;
  }
  d.send(ghframes::encodeRing({1, 2, SlotBytes}), buffers);
  for (int fd : buffers) close(fd);
  ghframes::Frame tiledFrame = frameIn(1, 1, 7);
  tiledFrame.descriptor.format.modifier = tiled;
  d.send(ghframes::encodeFrame(tiledFrame));
  ghmirror::Turn t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on && link.source().dmabufRing() && card.copies.size() == 1 && card.copies[0].direct);
  CHECK(link.holding() && releases(d).empty());
  card.endAll();
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(releases(d).size() == 1 && !link.holding());

  /* a pointer shown while its frames are the card's buffers, which have no pixels here to draw it over: each frame goes back
     unread, and the captured window, which shows it, is read until it hides */
  const ghframes::CursorShape shape{1, 4, 4, 16, 1, 1, 64};
  const int cursorFile = slotFile(64, 0xff);
  d.send(ghframes::encodeCursorShape(shape), {cursorFile});
  close(cursorFile);
  d.send(ghframes::encodeCursorMove({3, 3, true, 80}));
  tiledFrame = frameIn(1, 0, 9);
  tiledFrame.descriptor.format.modifier = tiled;
  d.send(ghframes::encodeFrame(tiledFrame));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && !t.on && card.copies.size() == 1 && releases(d).size() == 1);
  d.send(ghframes::encodeCursorMove({3, 3, false, 80}));
  tiledFrame = frameIn(1, 1, 10);
  tiledFrame.descriptor.format.modifier = tiled;
  d.send(ghframes::encodeFrame(tiledFrame));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on && card.copies.size() == 2 && card.copies.back().direct && !card.copies.back().pointer);
  card.endAll();
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(releases(d).size() == 1 && !link.holding());

  /* one the card cannot take: no CPU copy of a card's buffer, so the link asks again for memory */
  card.refuseDirect = true;
  d.send(ghframes::encodeFrame(frameIn(1, 0, 8)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && !t.on && log.any("connecting again, asking for the slots in memory"));
  CHECK(releases(d).size() == 1);   /* given back before going */
  link.turn(d.path, "w11", true, now += 0.002, {});   /* again at once */
  d.hangUp();
  d.accept();
  said = d.heard();
  CHECK(said.size() == 2 && said[0].hello.wantsMemory && said[0].hello.formats.size() == 2);
  card.refuseDirect = false;

  /* a reader that does not take the card's buffers refuses them */
  Daemon other;
  ghmirror::Source plain;
  std::string err;
  CHECK(plain.open(other.path, {}, &err));
  other.accept();
  other.heard();
  const int buffer = cardBuffer(SlotBytes, 0x40);
  other.send(ghframes::encodeRing({1, 1, SlotBytes}), {buffer});
  close(buffer);
  CHECK(plain.pump() && plain.slots().empty() && plain.lastError().find("buffer of the VM's card") != std::string::npos);
}

/* udmabuf's request, laid out as the kernel's header says, and why the device or a request is refused */
void theUdmabufRequest() {
  namespace u = ghmirror::udmabuf;
  CHECK(u::CreateList == (unsigned long)UDMABUF_CREATE_LIST);
  CHECK(u::ItemBytes == sizeof(udmabuf_create_item) && offsetof(udmabuf_create_item, offset) == 8 && offsetof(udmabuf_create_item, size) == 16);
  const std::vector<uint8_t> r = u::createListRequest(7, 0x3000, 0x2000);
  CHECK(r.size() == 8 + 24);
  CHECK((std::vector<uint8_t>(r.begin(), r.begin() + 8) == std::vector<uint8_t>{UDMABUF_FLAGS_CLOEXEC, 0, 0, 0, 1, 0, 0, 0}));
  CHECK((std::vector<uint8_t>(r.begin() + 8, r.begin() + 16) == std::vector<uint8_t>{7, 0, 0, 0, 0, 0, 0, 0}));   /* the file, then padding */
  uint64_t offset = 0, length = 0;
  std::memcpy(&offset, r.data() + 16, 8), std::memcpy(&length, r.data() + 24, 8);
  CHECK(offset == 0x3000 && length == 0x2000);
  const std::string denied = u::openRefusal(EACCES);
  CHECK(denied.rfind("/dev/udmabuf cannot be opened (", 0) == 0 && denied.find("which takes the kvm group or an ACL on it") != std::string::npos);
  CHECK(u::openRefusal(ENOENT).find("the udmabuf module is not loaded") != std::string::npos);
  CHECK(u::createRefusal(1ull << 30, E2BIG).find("more than its size_limit_mb lets it make") != std::string::npos);
}

/* A slot in memory keeps its sealed file, and a udmabuf made of it reads what the slot holds now: the card's way in */
void aSlotKeepsItsFileForAUdmabuf() {
  Daemon d;
  ghmirror::Source src;
  std::string err;
  CHECK(src.open(d.path, {}, &err));
  d.accept();
  d.heard();
  sendRing(d, 1, 2);
  d.send(ghframes::encodeFrame(frameIn(1, 1, 1)));
  ghmirror::Frame f;
  CHECK(src.pump() && src.latest(&f) && f.map);
  if (!f.map) return;
  struct stat sb {};
  CHECK(f.map->file >= 0 && fstat(f.map->file, &sb) == 0 && uint64_t(sb.st_size) == SlotBytes);
  CHECK(f.map->file >= 0 && (fcntl(f.map->file, F_GET_SEALS) & F_SEAL_SHRINK));
  CHECK(f.map->bytes % 4096 == 0);
  std::string why;
  const int device = ghmirror::udmabuf::open(&why);
  if (device < 0) {
    std::printf("note: %s: no udmabuf is made here\n", why.c_str());
    CHECK(why.rfind("/dev/udmabuf cannot be opened", 0) == 0);
    return;
  }
  const int buffer = ghmirror::udmabuf::create(device, f.map->file, f.map->bytes, &why);
  CHECK(buffer >= 0 && (fcntl(buffer, F_GETFD) & FD_CLOEXEC));
  void *seen = buffer >= 0 ? mmap(nullptr, f.map->bytes, PROT_READ, MAP_SHARED, buffer, 0) : MAP_FAILED;
  CHECK(seen != MAP_FAILED);
  if (seen != MAP_FAILED) {
    CHECK(((const uint8_t *)seen)[0] == 0x11 && ((const uint8_t *)seen)[Stride * H - 1] == 0x11);
    const_cast<uint8_t *>(f.map->base)[0] = 0x77;   /* the guest draws into the same slot: the udmabuf has the same pages */
    CHECK(((const uint8_t *)seen)[0] == 0x77);
    munmap(seen, f.map->bytes);
  }
  CHECK(ghmirror::udmabuf::create(device, f.map->file, 100, &why) < 0 && why.find("refused 100 bytes") != std::string::npos);
  if (buffer >= 0) close(buffer);
  close(device);
}

/* How a ring reaches the card is said when a faster way was passed over, and when every way was: once for the same reason */
void theWayARingReachesTheCardIsSaid() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  double now = 70.0;
  link.turn(d.path, "w11", true, now, {});
  d.accept();
  d.heard();
  sendRing(d, 1, 2);   /* udmabuf, nothing passed over: nothing said */
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(link.direct() && !log.any("reach the card by"));
  const std::string noAccess = ghmirror::udmabuf::openRefusal(EACCES);
  card.path = ghmirror::Path::HostMemory, card.passedOver = "udmabuf: " + noAccess;
  sendRing(d, 2, 2);
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(link.direct() && log.any("ring 2's slots reach the card by host-memory import (udmabuf: /dev/udmabuf cannot be opened"));
  sendRing(d, 3, 2);
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(linesWith(log, "reach the card by") == 1);   /* the same reason, once */
  card.importable = false, card.refusal = "udmabuf: " + noAccess + "; host memory: vkAllocateMemory -2";
  sendRing(d, 4, 2);
  link.turn(d.path, "w11", true, now += 0.002, {});
  sendRing(d, 5, 2);
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!link.direct() && linesWith(log, "each frame takes one CPU copy") == 1 && linesWith(log, "kvm group or an ACL") == 2);
  link.shutdown(1000000);
}

/* Every ten seconds the log names the way the frames took */
void theTenSecondLineNamesThePath() {
  uint64_t counts[ghmirror::PathCount] = {};
  CHECK(ghmirror::describePaths(counts).empty());
  counts[int(ghmirror::Path::DmabufZeroCopy)] = 600;
  CHECK(ghmirror::describePaths(counts) == "dmabuf zero-copy");
  counts[int(ghmirror::Path::DmabufZeroCopy)] = 0, counts[int(ghmirror::Path::Cpu)] = 10, counts[int(ghmirror::Path::Udmabuf)] = 590;
  CHECK(ghmirror::describePaths(counts) == "udmabuf import 590, CPU copy 10");

  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  double now = 300.0;
  link.turn(d.path, "w11", true, now, {});
  d.accept();
  d.heard();
  const auto oneFrame = [&](uint32_t generation, uint64_t sequence) {
    sendRing(d, generation, 2);
    d.send(ghframes::encodeFrame(frameIn(generation, 0, sequence)));
    link.turn(d.path, "w11", true, now += 0.002, {});
    card.endAll();
    link.turn(d.path, "w11", true, now += 0.002, {});
    link.turn(d.path, "w11", true, now += 10.0, {});
    return log.lines.back();
  };
  CHECK(oneFrame(1, 1).find("the guest drew · udmabuf import · ") != std::string::npos);
  card.path = ghmirror::Path::HostMemory;
  CHECK(oneFrame(2, 2).find("the guest drew · host-memory import · ") != std::string::npos);
  card.importable = false;
  CHECK(oneFrame(3, 3).find("the guest drew · CPU copy · ") != std::string::npos);
  link.shutdown(1000000);
}

/* A ring of `count` slots of `bytes` each, sealed, of zeroes: for pictures as large as a screen */
void sendLargeRing(Daemon &d, uint32_t generation, uint32_t count, uint64_t bytes) {
  std::vector<int> fds;
  for (uint32_t i = 0; i < count; ++i) {
    const int fd = memfd_create("guesthouse-slot", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    CHECK(ftruncate(fd, off_t(bytes)) == 0);
    fcntl(fd, F_ADD_SEALS, F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL);
    fds.push_back(fd);
  }
  d.send(ghframes::encodeRing({generation, count, bytes}), fds);
  for (int fd : fds) close(fd);
}

ghframes::Frame pictureIn(uint32_t generation, uint32_t slot, uint64_t sequence, uint32_t width, uint32_t height) {
  ghframes::Frame f = frameIn(generation, slot, sequence);
  f.descriptor.width = width, f.descriptor.height = height, f.descriptor.stride = width * 4;
  return f;
}

/* G10: a picture of another shape than the output goes whole into a canvas of the output's shape, with black bars, instead of
   being stretched over it; each new pair of sizes is said once */
void aPictureOfAnotherShapeIsFitted() {
  using ghmirror::fitCanvas;
  using ghmirror::fitRect;
  const ghmirror::Size odyssey{3840, 2160}, crt{1600, 1200};
  ghmirror::Rect r = fitRect(1600, 1200, odyssey);
  CHECK(r.x == 480 && r.y == 0 && r.w == 2880 && r.h == 2160);   /* a 4:3 game on the Odyssey: bars left and right */
  r = fitRect(3840, 2160, crt);
  CHECK(r.x == 0 && r.y == 150 && r.w == 1600 && r.h == 900);    /* the 4K desktop on the CRT: bars above and below */
  r = fitRect(3072, 1728, odyssey);
  CHECK(r.x == 0 && r.y == 0 && r.w == 3840 && r.h == 2160);     /* the same shape fills it */
  ghmirror::Fit f = fitCanvas(1600, 1200, odyssey);
  CHECK(f.canvasW == 2133 && f.canvasH == 1200 && f.x == 266 && f.y == 0);
  f = fitCanvas(3840, 2160, crt);
  CHECK(f.canvasW == 3840 && f.canvasH == 2880 && f.x == 0 && f.y == 360);
  f = fitCanvas(3840, 2108, odyssey);   /* Show Screen's window a little short of the screen */
  CHECK(f.canvasW == 3840 && f.canvasH == 2160 && f.y == 26);
  f = fitCanvas(3072, 1728, odyssey);
  CHECK(f.canvasW == 3072 && f.canvasH == 1728 && f.x == 0 && f.y == 0);
  f = fitCanvas(1366, 768, {1920, 1080});   /* within a pixel of the output's shape: left as it is */
  CHECK(f.canvasW == 1366 && f.canvasH == 768);
  f = fitCanvas(1600, 1200, {});   /* the output not known */
  CHECK(f.canvasW == 1600 && f.canvasH == 1200);
  f = fitCanvas(30000, 1000, odyssey);   /* a canvas larger than any image: stretched rather than lost */
  CHECK(f.canvasW == 30000 && f.canvasH == 1000);
  CHECK(ghmirror::fitLine(3840, 2160, odyssey).empty());

  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  link.setOutput(3840, 2160);
  double now = 400.0;
  link.turn(d.path, "w11", true, now, {});
  d.accept();
  d.heard();
  const uint64_t slot = 3840ull * 2160 * 4;
  uint64_t sequence = 0;
  const auto show = [&](uint32_t generation, uint32_t width, uint32_t height) {
    sequence++;
    d.send(ghframes::encodeFrame(pictureIn(generation, uint32_t(sequence % 2), sequence, width, height)));
    const ghmirror::Turn t = link.turn(d.path, "w11", true, now += 0.002, {});
    card.endAll();
    link.turn(d.path, "w11", true, now += 0.002, {});
    return t.took && card.lastSize == ghmirror::Size{width, height};
  };
  sendLargeRing(d, 1, 2, slot);
  CHECK(show(1, 3840, 2160) && card.lastOutput == odyssey && !log.any("the VM's picture is"));
  sendLargeRing(d, 2, 2, slot);   /* Show Screen's window at 3072x1728: taken at its own size, and said once */
  CHECK(show(2, 3072, 1728) && card.lastOutput == odyssey);
  CHECK(log.any("the VM's picture is 3072x1728 and the output 3840x2160: scaled to fill it, as it has the output's shape"));
  CHECK(show(2, 3072, 1728) && linesWith(log, "the VM's picture is") == 1);
  CHECK(show(2, 1600, 1200));   /* a 4:3 game mode */
  CHECK(log.any("the VM's picture is 1600x1200 and the output 3840x2160: shown whole at 2880x2160 from (480, 0) with black bars, not stretched"));
  CHECK(log.any("make Guesthouse's window fullscreen on this output"));
  link.setOutput(1600, 1200);   /* the viewer moves to the CRT */
  CHECK(show(2, 1600, 1200) && card.lastOutput == crt && linesWith(log, "the VM's picture is") == 2);
  CHECK(show(2, 3840, 2160));
  CHECK(log.any("the VM's picture is 3840x2160 and the output 1600x1200: shown whole at 1600x900 from (0, 150)"));
  link.shutdown(1000000);
}

/* G11: a resize of the output remakes the viewer's source, and a still guest sends no frame: the last one goes in again, once,
   fitted to the new output; where none is kept the captured window is read until the guest draws */
void theLastFrameComesBackAfterAResize() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  link.setOutput(3840, 2160);
  double now = 500.0;
  link.sourceLost();   /* nothing taken yet: nothing to show again */
  link.turn(d.path, "w11", true, now, {});
  d.accept();
  d.heard();
  sendRing(d, 1, 2);
  d.send(ghframes::encodeFrame(frameIn(1, 0, 1)));
  ghmirror::Turn t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on && card.copies.size() == 1);
  card.endAll();
  link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(releases(d).size() == 1 && !link.holding());

  /* the Odyssey's swapchain is remade at another size, and the guest is still */
  link.setOutput(1600, 1200);
  link.sourceLost();
  t = link.turn(d.path, "w11", false, now += 0.002, {});   /* not while the viewer cannot take a frame */
  CHECK(!t.took && t.on && card.copies.size() == 1);
  link.sourceLost(), link.sourceLost();   /* the viewer says so on every turn until the source is back */
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on && t.sequence == 1 && card.copies.size() == 2 && card.copies.back().again);
  CHECK(card.lastOutput == (ghmirror::Size{1600, 1200}) && releases(d).empty());   /* fitted to the new output; no slot was held */
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && card.copies.size() == 2);   /* once */

  /* busy: tried again on the next turn */
  link.sourceLost();
  card.againBusy = true;
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && card.copies.size() == 2);
  card.againBusy = false;
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && card.copies.size() == 3 && card.copies.back().again);

  /* a new frame on the same turn takes its place */
  link.sourceLost();
  d.send(ghframes::encodeFrame(frameIn(1, 1, 2)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.sequence == 2 && card.copies.size() == 4 && !card.copies.back().again);
  card.endAll();
  link.turn(d.path, "w11", true, now += 0.002, {});
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && card.copies.size() == 4);

  /* nothing kept: the captured window is read until the guest draws, and that is said once */
  card.keepsLast = false;
  link.sourceLost();
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && !t.on && log.any("the viewer's source was remade and the last frame cannot go in again (the test's card kept nothing)"));
  link.sourceLost();
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.on && linesWith(log, "the viewer's source was remade") == 1);
  d.send(ghframes::encodeFrame(frameIn(1, 0, 3)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on);
  card.endAll();
  link.turn(d.path, "w11", true, now += 10.0, {});
  CHECK(log.any(" · 2 shown again"));

  /* while the captured window is read for the pointer (shown over a copy-free frame, which kept nothing to draw it over), the
     capture path brings its own frame back: nothing is shown again */
  card.keepsLast = true;
  const ghframes::CursorShape shape{1, 4, 4, 16, 1, 1, 64};
  const int cursorFile = slotFile(64, 0xff);
  d.send(ghframes::encodeCursorShape(shape), {cursorFile});
  close(cursorFile);
  d.send(ghframes::encodeCursorMove({5, 5, true, 80}));
  card.kept = false;
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.on);
  const size_t before = card.copies.size();
  link.sourceLost();
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && !t.on && card.copies.size() == before);
  link.shutdown(1000000);
}

/* The pointer appears on the turn the output is resized, after a copy-free frame drawn without it: that frame cannot go in again
   with the pointer over it (nothing kept to draw it on), so the captured window, which shows it, is read until the guest draws */
void aPointerThatAppearsAtAResizeIsShown() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  link.setOutput(3840, 2160);
  double now = 600.0;
  link.turn(d.path, "w11", true, now, {});
  d.accept();
  d.heard();
  sendRing(d, 1, 2);
  d.send(ghframes::encodeFrame(frameIn(1, 0, 1)));
  ghmirror::Turn t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on && card.copies.size() == 1 && card.copies.back().direct && !card.kept);
  card.endAll();
  link.turn(d.path, "w11", true, now += 0.002, {});

  const ghframes::CursorShape shape{1, 4, 4, 16, 1, 1, 64};
  const int cursorFile = slotFile(64, 0xff);
  d.send(ghframes::encodeCursorShape(shape), {cursorFile});
  close(cursorFile);
  d.send(ghframes::encodeCursorMove({5, 5, true, 80}));
  link.setOutput(1600, 1200);
  link.sourceLost();
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(!t.took && !t.on && card.copies.size() == 1);
  CHECK(log.any("the last frame cannot go in again (the pointer is drawn only over a CPU copy)"));
  t = link.turn(d.path, "w11", true, now += 0.002, {});   /* the still pointer stays the window's */
  CHECK(!t.took && !t.on);

  /* the guest draws: its frame goes through the CPU with the pointer over it, and the mirror is read again */
  d.send(ghframes::encodeFrame(frameIn(1, 1, 2)));
  t = link.turn(d.path, "w11", true, now += 0.002, {});
  CHECK(t.took && t.on && card.copies.back().pointer && !card.copies.back().direct);
  link.shutdown(1000000);
}

/* Which of Guesthouse's windows show a machine, from their command lines */
void theWindowsThatShowAMachine() {
  CHECK(ghmirror::showsMachine(words("/opt/guesthouse/guesthouse-screen\0w11\0"), "w11"));
  CHECK(ghmirror::showsMachine(words("guesthouse-screen\0--app-windows\0w11\0"), "w11"));
  CHECK(!ghmirror::showsMachine(words("guesthouse-screen\0w1\0"), "w11"));
  CHECK(!ghmirror::showsMachine(words("guesthouse\0w11\0"), "w11"));
  CHECK(!ghmirror::showsMachine(words("guesthouse-screen\0--probe-hdr\0"), "--probe-hdr"));   /* not a machine's name */
  CHECK(!ghmirror::showsMachine(words("guesthouse-screen\0w11\0"), ""));
  char tmpl[] = "/tmp/guesthouse-proc-XXXXXX";
  const std::string root = mkdtemp(tmpl);
  makeDirs(root + "/proc/4242"), makeDirs(root + "/proc/self");
  { FILE *f = std::fopen((root + "/proc/4242/cmdline").c_str(), "w"); std::fwrite("guesthouse-screen\0w11\0", 1, 22, f); std::fclose(f); }
  CHECK(ghmirror::windowShows("w11", root) && !ghmirror::windowShows("macos", root) && !ghmirror::windowShows("", root));
  CHECK(std::system(("rm -rf -- '" + root + "'").c_str()) == 0);
}

/* G12: the output's refresh rate reaches the daemon only in a hello. A rate that moved and held for two seconds connects again
   with it, at most every ten seconds; a rate that flickers does not; and none goes while Guesthouse's window shows the machine */
void aNewRefreshRateReachesTheDaemon() {
  Daemon d;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  bool windowOpen = false;
  std::string askedMachine;
  link.setWindowTest([&](const std::string &machine) { return askedMachine = machine, windowOpen; });
  ghmirror::Options at165, at75;
  at165.refreshMillihertz = 165000, at75.refreshMillihertz = 75000;
  double now = 600.0;
  link.turn(d.path, "w11", true, now, at165);
  d.accept();
  auto said = d.heard();
  CHECK(!said.empty() && said[0].hello.refreshMillihertz == 165000);
  link.turn(d.path, "w11", true, now += 1.5, at165);   /* the connection lasted */
  CHECK(link.on());

  /* the viewer moves to the CRT, passing through other rates on the way: they flicker, and nothing is sent */
  for (int i = 0; i < 8; ++i) link.turn(d.path, "w11", true, now += 0.5, i % 2 ? at165 : at75);
  CHECK(!viewerHungUp(d) && !connecting(d) && !log.any("refresh rate"));
  link.turn(d.path, "w11", true, now += 0.002, ghmirror::Options{at165});
  ghmirror::Options at165b = at165;
  at165b.refreshMillihertz = 165500;   /* within 1 Hz of what the daemon was told: nothing to send */
  for (int i = 0; i < 5; ++i) link.turn(d.path, "w11", true, now += 1.0, at165b);
  CHECK(!viewerHungUp(d) && !log.any("refresh rate"));

  /* it settles at 75 Hz: one new connection, after two seconds, whose hello says so */
  link.turn(d.path, "w11", true, now += 0.002, at75);
  link.turn(d.path, "w11", true, now += 1.9, at75);
  CHECK(!viewerHungUp(d));
  link.turn(d.path, "w11", true, now += 0.2, at75);
  CHECK(viewerHungUp(d) && log.any("the output's refresh rate went from 165.0 Hz to 75.0 Hz: connecting again") && askedMachine == "w11");
  link.turn(d.path, "w11", true, now += 0.002, at75);
  CHECK(connecting(d));
  d.hangUp();
  d.accept();
  said = d.heard();
  CHECK(!said.empty() && said[0].hello.refreshMillihertz == 75000);
  CHECK(linesWith(log, "linked to") == 1);   /* the reconnection is said by its own line */
  for (int i = 0; i < 10; ++i) link.turn(d.path, "w11", true, now += 1.0, at75);
  CHECK(!viewerHungUp(d) && linesWith(log, "refresh rate") == 1);

  /* back to the Odyssey at once, then again: at most one connection every ten seconds */
  link.turn(d.path, "w11", true, now += 0.002, at165);
  link.turn(d.path, "w11", true, now += 2.5, at165);
  CHECK(viewerHungUp(d) && linesWith(log, "refresh rate") == 2);
  link.turn(d.path, "w11", true, now += 0.002, at165);
  d.hangUp();
  d.accept();
  d.heard();
  link.turn(d.path, "w11", true, now += 1.5, at75);
  link.turn(d.path, "w11", true, now += 2.5, at75);   /* settled, but only 4 s after the last */
  CHECK(!viewerHungUp(d) && linesWith(log, "refresh rate") == 2);
  link.turn(d.path, "w11", true, now += 6.0, at75);
  CHECK(viewerHungUp(d) && linesWith(log, "refresh rate") == 3);
  link.turn(d.path, "w11", true, now += 0.002, at75);
  d.hangUp();
  d.accept();
  d.heard();

  /* Guesthouse's window shows the machine: the daemon tells the guest its rate, so nothing is sent, and that is said once */
  windowOpen = true;
  link.turn(d.path, "w11", true, now += 1.5, at165);
  for (int i = 0; i < 25; ++i) link.turn(d.path, "w11", true, now += 1.0, at165);
  CHECK(!viewerHungUp(d) && linesWith(log, "Guesthouse's window of machine w11 is open") == 1);
  link.shutdown(1000000);
}

/* A connection for a new rate leaves the "linked to" line out only when it opens at once: one that fails (the daemon went as
   the viewer hung up), or another mirror chosen meanwhile, says the link that comes back */
void aRateConnectionThatFailsSaysTheLinkLater() {
  Daemon d, other;
  FakeCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  link.setWindowTest([](const std::string &) { return false; });
  ghmirror::Options at165, at75;
  at165.refreshMillihertz = 165000, at75.refreshMillihertz = 75000;
  double now = 700.0;
  link.turn(d.path, "w11", true, now, at165);
  d.accept();
  d.heard();
  link.turn(d.path, "w11", true, now += 1.5, at165);
  CHECK(link.on() && linesWith(log, "linked to") == 1);

  /* the rate moves, and the daemon goes just as the viewer connects again for it */
  link.turn(d.path, "w11", true, now += 0.002, at75);
  link.turn(d.path, "w11", true, now += 2.1, at75);
  CHECK(viewerHungUp(d) && log.any("connecting again"));
  d.stop();
  link.turn(d.path, "w11", true, now += 0.002, at75);
  CHECK(!link.on() && log.any("the mirror cannot be read"));
  d.listenAgain();   /* the daemon is back: its link is said */
  link.turn(d.path, "w11", true, now += 1.0, at75);
  CHECK(connecting(d));
  d.accept();
  d.heard();
  CHECK(linesWith(log, "linked to") == 2);
  link.turn(d.path, "w11", true, now += 1.5, at75);

  /* the rate moves again, and the viewer shows another machine's mirror before the connection for it is made */
  link.turn(d.path, "w11", true, now += 8.0, at165);
  link.turn(d.path, "w11", true, now += 2.5, at165);   /* settled, and ten seconds after the last */
  CHECK(viewerHungUp(d) && linesWith(log, "connecting again") == 2);
  link.turn(other.path, "macos", true, now += 0.002, at165);
  CHECK(connecting(other));
  other.accept();
  other.heard();
  CHECK(linesWith(log, "linked to") == 3 && log.any("linked to machine macos"));
  link.shutdown(1000000);
}

/* Against a running daemon: Guesthouse's stand-in (fake_frames), whose slots are plain memfds of a pretend card */
int live(const char *path, int wanted) {
  ghmirror::Source src;
  ghmirror::Options opts;
  opts.wantsMemory = false, opts.acceptUnsealed = true;
  std::string err;
  if (!src.open(path, opts, &err)) return std::printf("live: %s\n", err.c_str()), 1;
  int taken = 0;
  uint64_t last = 0;
  const uint64_t start = ghmirror::nowNs();
  while (taken < wanted && ghmirror::nowNs() - start < 10000000000ull) {
    if (!src.pump()) return std::printf("live: %s\n", src.lastError().c_str()), 1;
    ghmirror::Frame f;
    if (!src.latest(&f)) {
      usleep(1000);
      continue;
    }
    bool whole = true;   /* the stand-in's copies fill each row with one byte */
    for (uint32_t y = 0; y < f.height && whole; ++y)
      for (uint32_t x = 0; x < f.width * 4 && whole; ++x) whole = f.pixels[uint64_t(y) * f.stride + x] == f.pixels[uint64_t(y) * f.stride];
    CHECK(whole && f.sequence > last);
    std::printf("frame %llu ring %u slot %u %ux%u first byte %02x\n", (unsigned long long)f.sequence, f.generation, f.slot, f.width,
                f.height, f.pixels[0]);
    last = f.sequence;
    taken++;
    src.release(f);
  }
  std::printf("live: %d frames of %d, %llu rings, %llu refused, in %.2f s\n", taken, wanted, (unsigned long long)src.rings(),
              (unsigned long long)src.refused(), double(ghmirror::nowNs() - start) / 1e9);
  return taken == wanted && g_failed == 0 ? 0 : 1;
}

/* A pretend card for the live run: each copy from a slot is over 2 ms after it began, and reads the frame whole meanwhile */
struct TimedCopier : ghmirror::Copier {
  std::map<uint64_t, uint64_t> began;
  uint64_t tickets = 0, last = 0;
  int torn = 0, backwards = 0;
  bool importRing(const ghmirror::Source &source, ghmirror::Path *path, std::string *why) override {
    *path = ghmirror::Path::Udmabuf;
    return !source.slots().empty() || (*why = "empty", false);
  }
  void dropRing() override {}
  Result redraw(const ghmirror::Cursor *, ghmirror::Size, uint64_t *, std::string *why) override { return *why = "none kept", Result::Failed; }
  Result again(const ghmirror::Cursor *, ghmirror::Size, uint64_t *, std::string *why) override { return *why = "none kept", Result::Failed; }
  Result copy(const ghmirror::Frame &f, bool, const ghmirror::Cursor *, ghmirror::Size, uint64_t *ticket, std::string *) override {
    for (uint32_t y = 0; y < f.height; ++y)   /* the stand-in's copies fill each row with one byte */
      for (uint32_t x = 0; x < f.width * 4; ++x)
        if (f.pixels[uint64_t(y) * f.stride + x] != f.pixels[uint64_t(y) * f.stride]) {
          torn++;
          y = f.height;
          break;
        }
    if (f.sequence <= last) backwards++;
    last = f.sequence;
    *ticket = ++tickets;
    began[*ticket] = ghmirror::nowNs();
    return Result::Queued;
  }
  bool done(uint64_t ticket) override { return !began.count(ticket) || ghmirror::nowNs() - began[ticket] >= 2000000ull; }
  bool finish(uint64_t) override { return began.clear(), true; }
};

int liveLink(const char *path, int wanted) {
  TimedCopier card;
  Heard log;
  ghmirror::Link link(card, log.say());
  ghmirror::Options opts;
  opts.wantsMemory = false, opts.acceptUnsealed = true;
  int taken = 0;
  const uint64_t start = ghmirror::nowNs();
  while (taken < wanted && ghmirror::nowNs() - start < 15000000000ull) {   /* past the link's 10 s line */
    const ghmirror::Turn t = link.turn(path, "", true, double(ghmirror::nowNs()) / 1e9, opts);
    taken += t.took ? 1 : 0;
    usleep(1000);
  }
  link.shutdown(1000000000ull);
  for (const auto &line : log.lines) std::printf("live link: [guesthouse] %s\n", line.c_str());
  std::printf("live link: %d frames of %d through the link, %d torn, %d out of order, in %.2f s\n", taken, wanted, card.torn,
              card.backwards, double(ghmirror::nowNs() - start) / 1e9);
  CHECK(card.torn == 0 && card.backwards == 0 && link.source().refused() == 0);
  return taken == wanted && g_failed == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc >= 3 && std::strcmp(argv[1], "--live") == 0) {
    const int wanted = argc >= 4 ? std::atoi(argv[3]) : 30;
    const int alone = live(argv[2], wanted);
    return liveLink(argv[2], wanted) | alone;
  }
  sameBytesAsGuesthouse();
  refusals();
  pictureMustLieInsideItsSlot();
  readerAgainstADaemonOfItsOwn();
  slotsThatCouldShrinkAreRefused();
  aRingWithoutItsBuffersOrOfAnotherVersionEndsWell();
  whereTheSocketsAre();
  theScreensCommandLine();
  fromTheWindowToItsMirror();
  theLinkReleasesAfterTheCopy();
  theDaemonGoesAndComesBack();
  aLinkThatEndsAtOnceWaitsASecond();
  aLinkThatStopsWaitsForItsCopy();
  theCursorIsDrawnWhereItLies();
  thePointerIsDrawnOverTheFrames();
  aScreenWithoutAMirrorIsSaidOnce();
  theCardsADaemonHolds();
  onTheVmsOwnCard();
  theUdmabufRequest();
  aSlotKeepsItsFileForAUdmabuf();
  theWayARingReachesTheCardIsSaid();
  theVmsCardFromGuesthousesFiles();
  theLinkAsksWhatTheRuleSays();
  theTenSecondLineNamesThePath();
  aPictureOfAnotherShapeIsFitted();
  theLastFrameComesBackAfterAResize();
  aPointerThatAppearsAtAResizeIsShown();
  theWindowsThatShowAMachine();
  aNewRefreshRateReachesTheDaemon();
  aRateConnectionThatFailsSaysTheLinkLater();
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}
