// CPU-only check of the viewer's frame source for Neural Forge's finished frames (src/forge_sink_source.h): a fake importer
// stands in for the card and an in-process fake producer talks protocol v1 to the listener on a temporary socket, with memfds
// in place of the image and timeline fds. No Vulkan device, no GPU.
//   c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_source.cpp src/forge_sink_source.cpp src/forge_sink_socket.cpp src/forge_sink_wire.cpp src/json_mini.cpp -o /tmp/test_forge_sink_source && /tmp/test_forge_sink_source
// The viewer always answers SYNC with READY at once, so a RETIRE that overtakes READY (skipReady) cannot be made from here:
// tools/test_forge_sink_handshake.cpp covers it.
// Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
// code is used.
#include "../src/forge_sink_path.h"
#include "../src/forge_sink_source.h"

#include <dirent.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using namespace forgesink;

namespace {
int checks = 0;
void require(bool ok, const std::string &message) {
  checks++;
  if (!ok) throw std::runtime_error(message);
}

int openFds() {
  int n = 0;
  DIR *d = opendir("/proc/self/fd");
  while (dirent *e = readdir(d))
    if (e->d_name[0] != '.') n++;
  closedir(d);
  return n - 1;
}

// everything fn prints on stdout (the [forge-sink] lines), instead of printing it
template <class Fn> std::string captureStdout(Fn fn) {
  std::fflush(stdout);
  char name[] = "/tmp/fssrc-out.XXXXXX";
  const int file = mkstemp(name), saved = dup(1);
  require(file >= 0 && saved >= 0, "capture stdout");
  unlink(name);
  dup2(file, 1);
  fn();
  std::fflush(stdout);
  dup2(saved, 1);
  close(saved);
  std::string out;
  char buf[4096];
  lseek(file, 0, SEEK_SET);
  for (ssize_t n; (n = read(file, buf, sizeof buf)) > 0;) out.append(buf, (size_t)n);
  close(file);
  std::fwrite(out.data(), 1, out.size(), stdout);  // still shown, after the fact
  return out;
}

const std::string kDev = "0123456789abcdef0123456789abcdef";
const std::string kDrv = "fedcba9876543210fedcba9876543210";

// what the fake card was asked, in order
struct FakeImporter : Importer {
  std::vector<std::string> calls;
  uint64_t ready = 0;
  bool failImport = false, busy = false;
  // (G13) holdCopies: each copy queued from now on keeps running (its owner in inFlight) until the test clears inFlight
  bool holdCopies = false;
  std::set<uint64_t> inFlight;
  // a poll (finish with no timeout) that finds a copy running counts this down; at 0 every running copy is done
  int doneAfterPolls = -1;
  // a wait (finish with a timeout) on a running copy sees it end
  bool doneOnWait = false;
  std::vector<uint64_t> finishTimeouts;  // every finish()'s timeout, in ns
  std::vector<uint64_t> copies, hostReleases;
  std::map<uint64_t, uint64_t> bytesOf;
  std::map<uint64_t, std::vector<UniqueFd>> kept;  // imported descriptors per pool, as the driver would keep them
  std::string deviceUuid() const override { return kDev; }
  std::string driverUuid() const override { return kDrv; }
  std::string cardName() const override { return "a fake card"; }
  bool begin(uint64_t owner, Ids, const Config &c, ErrorCode &code, std::string &why) override {
    calls.push_back("begin");
    if (c.deviceUuid != kDev || c.driverUuid != kDrv) {
      code = ErrorCode::Mismatch, why = "another card";
      return false;
    }
    bytesOf[owner] = 0;
    return true;
  }
  bool importImage(uint64_t owner, const ImageInfo &image, UniqueFd fd, std::string &why) override {
    calls.push_back("image");
    if (failImport) {
      why = "import refused (fake)";
      return false;  // the fd closes here
    }
    if (!bytesOf.count(owner)) {
      why = "no pool for that generation";  // as VkImporter says it
      return false;
    }
    bytesOf[owner] += image.allocationSize;
    kept[owner].push_back(std::move(fd));
    return true;
  }
  bool importSync(uint64_t owner, UniqueFd a, UniqueFd b, std::string &) override {
    calls.push_back("sync");
    kept[owner].push_back(std::move(a)), kept[owner].push_back(std::move(b));
    return true;
  }
  bool readyCounter(uint64_t, uint64_t &value, std::string &) override {
    value = ready;
    return true;
  }
  Copy copy(uint64_t owner, const FrameInfo &f, std::string &) override {
    if (busy) return Copy::Busy;
    calls.push_back("copy");
    copies.push_back(f.releaseValue);
    if (holdCopies) inFlight.insert(owner);
    return Copy::Queued;
  }
  bool hostRelease(uint64_t, uint64_t v, std::string &) override {
    calls.push_back("hostRelease");
    hostReleases.push_back(v);
    return true;
  }
  // like vkWaitForFences: a copy still running makes it wait the whole timeout (here at most 200 ms) and say false
  bool finish(uint64_t owner, uint64_t timeoutNs) override {
    calls.push_back("finish");
    finishTimeouts.push_back(timeoutNs);
    if (!inFlight.count(owner)) return true;
    if (!timeoutNs && doneAfterPolls > 0 && --doneAfterPolls == 0) {
      inFlight.clear();
      return true;
    }
    if (timeoutNs && doneOnWait) {
      inFlight.erase(owner);
      return true;
    }
    if (timeoutNs) usleep((useconds_t)std::min<uint64_t>(timeoutNs / 1000, 200000));
    return false;
  }
  void destroy(uint64_t owner) override {
    calls.push_back("destroy");
    bytesOf.erase(owner);
    kept.erase(owner);
  }
  void leak(uint64_t owner) override {
    calls.push_back("leak");
    bytesOf.erase(owner);
    kept.erase(owner);
  }
  uint64_t bytes(uint64_t owner) const override {
    const auto it = bytesOf.find(owner);
    return it == bytesOf.end() ? 0 : it->second;
  }
  bool called(const std::string &what) const {
    for (const auto &c : calls)
      if (c == what) return true;
    return false;
  }
};

struct Rig {
  FakeImporter imp;
  Source src{imp};
  double now = 100.0;
  void pump(int turns = 1) {
    for (int k = 0; k < turns; k++) src.pump(now += 0.001);
  }
};

struct Producer {
  UniqueFd fd;
  bool connect(const std::string &path) {
    fd.reset(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::strcpy(a.sun_path, path.c_str());
    return ::connect(fd.get(), (sockaddr *)&a, sizeof a) == 0;
  }
  void send(const Packet &p, int fds = 0) {
    std::vector<int> made;
    for (int k = 0; k < fds; k++) made.push_back(memfd_create("fake", MFD_CLOEXEC));
    std::string why;
    require(sendPacketFds(fd.get(), encode(p), made.data(), made.size(), why) == Send::Sent, "producer send: " + why);
    for (int f : made) close(f);
  }
  void sendRaw(const std::string &bytes) {
    std::string why;
    require(sendPacket(fd.get(), bytes, why) == Send::Sent, "producer raw send");
  }
  // the next packet from the viewer, pumping it meanwhile; false on EOF
  bool next(Rig &rig, Packet &out) {
    for (int k = 0; k < 200; k++) {
      Received r;
      std::string why;
      const Recv got = receive(fd.get(), r, why);
      if (got == Recv::Packet) {
        require(parse(r.bytes.data(), r.bytes.size(), r.fds.size(), out, why), "the viewer's packet parses: " + why);
        return true;
      }
      if (got == Recv::Closed || got == Recv::Error) return false;
      rig.pump();
    }
    throw std::runtime_error("no packet from the viewer");
  }
  Packet expect(Rig &rig, Type t, const std::string &what) {
    Packet p;
    require(next(rig, p), what + ": the viewer closed the connection");
    require(p.type == t, what + ": got " + typeName(p.type) + (p.type == Type::Error ? " " + p.reason : std::string()));
    return p;
  }
  // nothing from the viewer is waiting to be read
  bool quiet() {
    Received r;
    std::string why;
    return receive(fd.get(), r, why) == Recv::Again;
  }
  bool closedBy(Rig &rig) {
    Packet p;
    for (int k = 0; k < 20; k++) {
      if (!next(rig, p)) return true;
    }
    return false;
  }
};

Packet config(uint64_t s, uint64_t g, const std::string &dev = kDev, uint32_t w = 1920, uint32_t h = 1080) {
  Packet p;
  p.type = Type::Config, p.ids = {s, g};
  p.config = {dev, kDrv, w, h, kUsageProduction, kFormatBgra8, 0};
  return p;
}
Packet image(uint64_t s, uint64_t g, uint32_t i, uint64_t size = 8u << 20) {
  Packet p;
  p.type = Type::Image, p.ids = {s, g}, p.image = {i, size, 1};
  return p;
}
Packet bare(Type t, uint64_t s, uint64_t g) {
  Packet p;
  p.type = t, p.ids = {s, g};
  return p;
}
Packet frame(uint64_t s, uint64_t g, uint32_t index, uint64_t seq, uint64_t present) {
  Packet p;
  p.type = Type::Frame, p.ids = {s, g}, p.frame = {index, present, seq, seq, seq};
  return p;
}
Packet retire(uint64_t s, uint64_t g, uint64_t last) {
  Packet p;
  p.type = Type::Retire, p.ids = {s, g}, p.lastSequence = last;
  return p;
}

// HELLO read and checked, a whole generation set up, READY read
void setup(Rig &rig, Producer &prod, uint64_t s, uint64_t g, uint64_t imageSize = 8u << 20) {
  prod.send(config(s, g));
  for (uint32_t i = 0; i < 3; i++) prod.send(image(s, g, i, imageSize), 1);
  prod.send(bare(Type::Sync, s, g), 2);
  const Packet r = prod.expect(rig, Type::Ready, "READY");
  require(r.ids == Ids{s, g}, "READY echoes the generation");
}
Producer connect(Rig &rig, const std::string &path) {
  Producer prod;
  require(prod.connect(path), "the producer connects");
  const Packet h = prod.expect(rig, Type::Hello, "HELLO");
  require(h.helloDevice == kDev && h.helloDriver == kDrv && h.formats == std::vector<int32_t>({44, 37}) &&
              h.colorSpaces == std::vector<int32_t>({0}) && h.ids == Ids{},
          "HELLO carries the card, both formats and sRGB, with ids 0/0");
  return prod;
}
}  // namespace

int main() {
  char dirTemplate[] = "/tmp/fssrc.XXXXXX";
  require(mkdtemp(dirTemplate) != nullptr, "mkdtemp");
  const std::string dir = dirTemplate, path = dir + "/sock/viewer.sock";
  setenv(kSocketOverrideEnv, path.c_str(), 1);
  try {
    const int baseline = openFds();
    {
      Rig rig;
      rig.src.want(true, getpid(), rig.now);
      require(rig.src.listening() && rig.src.stateLine() == "listening", "listening: " + rig.src.stateLine());
      // (3.6.2) the viewer's sleep (loop_wait.h): the listener wakes it while nobody is connected
      const int listenerFd = rig.src.wakeFd();
      require(listenerFd >= 0 && !rig.src.offered() && !rig.src.owesTurn(), "listening: the listener is the wakeup, nothing offered");

      // happy path
      Producer prod = connect(rig, path);
      setup(rig, prod, 1, 2);
      require(rig.src.stateLine() == "on 1920x1080 B8G8R8A8_UNORM session 1 generation 2", "state line: " + rig.src.stateLine());
      // (3.6.2) connected: the connection wakes the sleep (a second peer would wait in the listener's backlog unread)
      pollfd wake{rig.src.wakeFd(), POLLIN, 0};
      require(wake.fd >= 0 && wake.fd != listenerFd, "connected: the connection is the wakeup");
      require(poll(&wake, 1, 0) == 0, "connected, nothing sent: the sleep is not ended");
      prod.send(frame(1, 2, 0, 1, 11));
      require(poll(&wake, 1, 1000) == 1 && (wake.revents & POLLIN), "a FRAME ends the sleep");
      prod.send(frame(1, 2, 1, 2, 12));
      prod.send(frame(1, 2, 2, 3, 13));
      rig.pump(3);
      wake.revents = 0;
      require(poll(&wake, 1, 0) == 0, "everything read: the sleep can start again");
      Taken t;
      std::string err;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::None, "nothing ready yet");
      require(rig.src.offered(), "offered, its ready value not reached: looked at again soon (nothing signals it)");
      rig.imp.ready = 2;
      require(rig.src.take(false, t, err, rig.now) == Source::Take::None, "not allowed: nothing taken");
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued && t.sequence == 1 && t.sourcePresent == 11 && t.generation == 2 &&
                  t.w == 1920 && t.format == kFormatBgra8,
              "(3.6.2) two ready: the older one (1) is copied, not dropped for the newer one");
      require(rig.src.flowing(rig.now), "flowing");
      require(rig.src.offered(), "frame 2, ready, waits for the next turn: looked at again soon");
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued && t.sequence == 2 && t.sourcePresent == 12, "then frame 2");
      prod.send(frame(1, 2, 0, 4, 14));  // image 0 is free again: release 1 covers frame 1
      rig.pump(2);
      require(rig.src.take(true, t, err, rig.now) == Source::Take::None, "frame 3 and 4 not ready");
      rig.imp.ready = 4;
      rig.imp.busy = true;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Busy, "a busy upload keeps everything");
      rig.imp.busy = false;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued && t.sequence == 3, "then frame 3");
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued && t.sequence == 4, "then frame 4");
      require(rig.imp.copies == std::vector<uint64_t>({1, 2, 3, 4}), "release values 1 to 4: every frame, rising");
      require(rig.src.take(true, t, err, rig.now) == Source::Take::None, "nothing left");
      require(!rig.src.offered(), "nothing left: nothing offered");

      // RETIRE(4), and the next CONFIG before the viewer's RETIRED is read
      prod.send(retire(1, 2, 4));
      prod.send(config(1, 3));
      for (uint32_t i = 0; i < 3; i++) prod.send(image(1, 3, i), 1);
      prod.send(bare(Type::Sync, 1, 3), 2);
      const Packet rd = prod.expect(rig, Type::Retired, "RETIRED");
      require(rd.ids == Ids{1, 2} && rd.lastSequence == 4, "RETIRED(2, 4)");
      require(rig.imp.hostReleases.empty(), "everything was copied: no host release");
      require(prod.expect(rig, Type::Ready, "READY of generation 3").ids == Ids{1, 3}, "generation 3 ready");

      // a frame never released, then RETIRE: host release before RETIRED
      rig.imp.calls.clear();
      prod.send(frame(1, 3, 0, 1, 20));
      rig.pump(2);
      prod.send(retire(1, 3, 1));
      const Packet rd2 = prod.expect(rig, Type::Retired, "RETIRED of generation 3");
      require(rd2.lastSequence == 1 && rig.imp.hostReleases == std::vector<uint64_t>({1}), "host release 1 before RETIRED(1)");
      require(rig.imp.calls == std::vector<std::string>({"finish", "hostRelease", "destroy"}), "finish, release, destroy");

      // RETIRE right after SYNC: READY, then RETIRED(0)
      prod.send(config(1, 4));
      for (uint32_t i = 0; i < 3; i++) prod.send(image(1, 4, i), 1);
      prod.send(bare(Type::Sync, 1, 4), 2);
      prod.send(retire(1, 4, 0));
      prod.expect(rig, Type::Ready, "READY of generation 4");
      require(prod.expect(rig, Type::Retired, "RETIRED(0)").lastSequence == 0, "RETIRED(0)");

      // paused: no copy and no release; RETIRE is still answered
      setup(rig, prod, 1, 5);
      rig.src.pause(true);
      prod.send(frame(1, 5, 0, 1, 30));
      rig.pump(2);
      rig.imp.ready = 99;
      const size_t copiesBefore = rig.imp.copies.size();
      require(rig.src.take(true, t, err, rig.now) == Source::Take::None && rig.imp.copies.size() == copiesBefore, "paused: nothing taken");
      require(!rig.src.offered(), "paused: its frames do not keep the viewer awake");
      rig.now += 5.0;
      require(rig.src.flowing(rig.now), "a paused source with offered frames still counts as flowing, so it is taken up again");
      require(rig.src.stateLine().find("paused") != std::string::npos, "the state says paused");
      prod.send(retire(1, 5, 1));
      require(prod.expect(rig, Type::Retired, "RETIRED while paused").lastSequence == 1, "RETIRE answered while paused");
      rig.src.pause(false);

      // a pending frame whose image another unreleased frame holds: ERROR 1
      setup(rig, prod, 1, 6);
      prod.send(frame(1, 6, 1, 1, 40));
      prod.send(frame(1, 6, 1, 2, 41));
      const Packet e1 = prod.expect(rig, Type::Error, "a frame on a held image");
      require(e1.code == 1 && e1.ids == Ids{1, 6}, "ERROR 1 with the latest CONFIG's ids");
      require(prod.closedBy(rig), "then the connection closes");
      require(!rig.src.connected() && rig.src.listening(), "listening again");
    }
    require(openFds() == baseline, "no descriptor leaked (first rig)");

    {
      Rig rig;
      rig.src.want(true, getpid(), rig.now);
      // a bad packet: ERROR 1, before any CONFIG with ids 0/0
      Producer a = connect(rig, path);
      a.sendRaw("{\"version\":1,\"type\":\"CONFIG\"}");
      const Packet e = a.expect(rig, Type::Error, "a bad packet");
      require(e.code == 1 && e.ids == Ids{}, "ERROR 1 with 0/0");
      require(a.closedBy(rig), "closed after the error");
      // UUID mismatch: ERROR 2
      Producer b = connect(rig, path);
      b.send(config(1, 2, "00000000000000000000000000000000"));
      require(b.expect(rig, Type::Error, "another card").code == 2, "ERROR 2");
      // import failure: ERROR 4
      Producer c = connect(rig, path);
      rig.imp.failImport = true;
      c.send(config(1, 2));
      c.send(image(1, 2, 0), 1);
      require(c.expect(rig, Type::Error, "import failure").code == 4, "ERROR 4");
      rig.imp.failImport = false;
      // over the budget: ERROR 5
      Producer d = connect(rig, path);
      d.send(config(1, 2));
      d.send(image(1, 2, 0, 300ull << 20), 1);
      d.send(image(1, 2, 1, 300ull << 20), 1);
      d.send(image(1, 2, 2, 300ull << 20), 1);
      require(d.expect(rig, Type::Error, "budget").code == 5, "ERROR 5 above 640 MiB");
      // an IMAGE size that would wrap the total: ERROR 5, and the importer never sees it
      Producer w = connect(rig, path);
      rig.imp.calls.clear();
      w.send(config(1, 2));
      w.send(image(1, 2, 0, 33177600), 1);
      w.send(image(1, 2, 1, UINT64_MAX - (10ull << 20)), 1);
      const Packet wrapped = w.expect(rig, Type::Error, "a wrapping size");
      require(wrapped.code == 5 && wrapped.reason.find("above the viewer's") != std::string::npos, "ERROR 5 for a size that wraps");
      require(w.closedBy(rig), "closed after the error");
      require(std::count(rig.imp.calls.begin(), rig.imp.calls.end(), std::string("image")) == 1, "only IMAGE 0 reached the importer");
      // END with any ids: teardown, and listening again
      Producer f = connect(rig, path);
      setup(rig, f, 7, 9);
      Packet end;
      end.type = Type::End, end.ids = {7, 10}, end.reason = "the game ended";
      f.send(end);
      require(f.closedBy(rig), "END closes the connection");
      require(rig.imp.called("destroy"), "the live pool is destroyed");
      Producer g = connect(rig, path);
      Packet error;
      error.type = Type::Error, error.ids = {0, 0}, error.code = 3, error.reason = "no v1 pair";
      g.send(error);
      require(g.closedBy(rig), "ERROR closes the connection");
      // a peer of another pid: closed before HELLO
      rig.src.want(true, getpid() + 100000, rig.now);
      Producer h;
      require(h.connect(path), "connects");
      require(h.closedBy(rig), "closed without HELLO");
      rig.src.want(true, getpid(), rig.now);
      // the setup must finish within 2 s
      Producer i = connect(rig, path);
      i.send(config(1, 2));
      i.send(image(1, 2, 0), 1);
      rig.pump(2);
      rig.now += 2.5;
      require(i.expect(rig, Type::Error, "setup timeout").reason == "setup incomplete", "setup incomplete after 2 s");
      // a ready timeline that does not advance in 5 s: ERROR 4
      rig.imp.ready = 0;
      Producer j = connect(rig, path);
      setup(rig, j, 1, 2);
      j.send(frame(1, 2, 0, 1, 50));
      rig.pump(2);
      rig.now += 6.0;
      const Packet stall = j.expect(rig, Type::Error, "ready stall");
      require(stall.code == 4 && stall.reason.find("did not advance") != std::string::npos, "ERROR 4 for a stalled ready");
      // (G13) a copy still running 1 s after RETIRE: the pool is leaked, RETIRED still goes, nothing released on the host
      Producer k = connect(rig, path);
      setup(rig, k, 1, 2);
      k.send(frame(1, 2, 0, 1, 60));
      k.send(frame(1, 2, 1, 2, 61));
      rig.pump(2);
      Taken t;
      std::string err;
      rig.imp.ready = 1, rig.imp.holdCopies = true;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued && t.sequence == 1, "frame 1 copied, the copy keeps running");
      rig.imp.hostReleases.clear(), rig.imp.calls.clear();
      k.send(retire(1, 2, 2));
      rig.pump(50);
      require(k.quiet() && rig.src.retiring() == 1 && !rig.imp.called("leak"), "no RETIRED while the copy runs within the second");
      rig.now += 1.1;
      require(k.expect(rig, Type::Retired, "RETIRED with a leaked pool").lastSequence == 2 && rig.imp.called("leak"), "leaked, RETIRED");
      require(rig.imp.hostReleases.empty() && !rig.imp.called("destroy") && rig.src.retiring() == 0,
              "a leaked pool gets no host release and is not destroyed (its copy may still read it and signal)");
      rig.imp.inFlight.clear(), rig.imp.holdCopies = false;
      // the viewer closes: END
      rig.src.shutdown();
      const Packet bye = k.expect(rig, Type::End, "END at the viewer's exit");
      require(bye.reason == "the viewer is closing", "END says why");
      struct stat st {};
      require(stat(path.c_str(), &st) != 0, "the socket is unlinked");
      require(rig.src.stateLine() == "-", "not wanted any more");
    }
    require(openFds() == baseline, "no descriptor leaked (second rig)");

    {
      // (G13) a resize while the viewer's copy of the old generation still runs: RETIRE never holds the loop
      using Clock = std::chrono::steady_clock;
      Rig rig;
      rig.src.want(true, getpid(), rig.now);
      Producer prod = connect(rig, path);
      setup(rig, prod, 1, 2);
      prod.send(frame(1, 2, 0, 1, 11));
      prod.send(frame(1, 2, 1, 2, 12));
      prod.send(frame(1, 2, 2, 3, 13));
      rig.pump(3);
      Taken t;
      std::string err;
      rig.imp.ready = 3, rig.imp.holdCopies = true;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued && t.sequence == 2,
              "all three ready: frame 2 copied (frame 1 skipped, frame 3 left waiting), its copy keeps running");
      rig.imp.holdCopies = false, rig.imp.calls.clear(), rig.imp.finishTimeouts.clear();
      // RETIRE(3) and the next generation right behind it, as Neural Forge sends them
      const Clock::time_point t0 = Clock::now();
      prod.send(retire(1, 2, 3));
      prod.send(config(1, 3, kDev, 1280, 720));
      for (uint32_t i = 0; i < 3; i++) prod.send(image(1, 3, i), 1);
      prod.send(bare(Type::Sync, 1, 3), 2);
      require(prod.expect(rig, Type::Ready, "READY of generation 3 while generation 2 retires").ids == Ids{1, 3},
              "the next CONFIG is imported while the old pool waits aside");
      rig.pump(20);
      const double heldMs = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
      require(heldMs < 100.0, "RETIRE held the loop for " + std::to_string(heldMs) + " ms");
      require(!rig.imp.finishTimeouts.empty() &&
                  std::all_of(rig.imp.finishTimeouts.begin(), rig.imp.finishTimeouts.end(), [](uint64_t ns) { return ns == 0; }),
              "the old pool's copies are only polled, never waited on");
      require(prod.quiet() && rig.src.retiring() == 1, "no RETIRED while the copy runs");
      require(!rig.imp.called("hostRelease") && !rig.imp.called("destroy"),
              "nothing released on the host or freed while the copy runs (a host signal of 3 before the copy's 2 would go backwards)");
      // the viewer keeps taking frames: generation 3's first one, while generation 2 is still aside
      prod.send(frame(1, 3, 0, 1, 21));
      rig.pump(2);
      rig.imp.ready = 1;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued && t.generation == 3 && t.sequence == 1 && t.w == 1280,
              "generation 3's frame is taken while generation 2 retires");
      require(rig.src.stateLine() == "on 1280x720 B8G8R8A8_UNORM session 1 generation 3", "state line: " + rig.src.stateLine());
      // the copy finishes: frame 3 (never copied) released on the host, the pool destroyed, then RETIRED(2, 3)
      rig.imp.inFlight.clear();
      const Packet rd = prod.expect(rig, Type::Retired, "RETIRED once the copy is done");
      require(rd.ids == Ids{1, 2} && rd.lastSequence == 3, "RETIRED(2, 3)");
      require(rig.imp.hostReleases == std::vector<uint64_t>({3}), "frame 3, never copied, released on the host");
      const auto release = std::find(rig.imp.calls.begin(), rig.imp.calls.end(), std::string("hostRelease"));
      require(release != rig.imp.calls.begin() && release + 1 != rig.imp.calls.end() && *(release - 1) == "finish" && *(release + 1) == "destroy",
              "a poll that says done, the host release, then destroy");
      require(rig.src.retiring() == 0 && !rig.imp.called("leak"), "nothing aside, nothing leaked");

      // a pool aside counts against the budget: 24 MiB aside and 16 MiB live leave no room for another 8 MiB under 40 MiB
      rig.src.budgetBytes = 40ull << 20;
      prod.send(frame(1, 3, 1, 2, 22));
      rig.pump(2);
      rig.imp.ready = 2, rig.imp.holdCopies = true;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued && t.sequence == 2, "frame 2 of generation 3 copied, still running");
      rig.imp.holdCopies = false, rig.imp.finishTimeouts.clear(), rig.imp.calls.clear();
      prod.send(retire(1, 3, 2));
      prod.send(config(1, 4));
      for (uint32_t i = 0; i < 3; i++) prod.send(image(1, 4, i), 1);
      const Packet over = prod.expect(rig, Type::Error, "over the budget with a pool aside");
      require(over.code == 5 && over.ids == Ids{1, 4}, "ERROR 5 with the pool aside counted");
      {
        std::vector<uint64_t> waits;
        for (uint64_t ns : rig.imp.finishTimeouts)
          if (ns) waits.push_back(ns);
        require(waits.size() == 1 && waits[0] <= 50000000ull && waits[0] > 40000000ull,
                "only the pool aside in the way: one wait of at most 50 ms on its copy before ERROR 5");
      }
      require(prod.closedBy(rig), "closed after the error");
      rig.imp.finishTimeouts.clear();
      // the connection is gone: generation 4 (no copy) is freed at once, generation 3 waits aside without RETIRED, polled
      // while the viewer no longer wants the game
      for (int k = 0; k < 10; k++) rig.src.want(false, 0, rig.now += 0.01);
      require(rig.src.retiring() == 1 && std::count(rig.imp.calls.begin(), rig.imp.calls.end(), std::string("destroy")) == 1,
              "generation 4 freed, generation 3 still aside");
      rig.imp.inFlight.clear();
      rig.src.want(false, 0, rig.now += 0.01);
      require(rig.src.retiring() == 0 && std::count(rig.imp.calls.begin(), rig.imp.calls.end(), std::string("destroy")) == 2 &&
                  !rig.imp.called("hostRelease"),
              "then generation 3 freed, with no host release (its connection is gone)");
      require(std::all_of(rig.imp.finishTimeouts.begin(), rig.imp.finishTimeouts.end(), [](uint64_t ns) { return ns == 0; }),
              "a closed connection never waits either");
      rig.src.budgetBytes = 640ull << 20;

      // a pool still aside when the viewer closes: shutdown() is the only call that waits for it (finishTimeout, 1 s)
      rig.now += 2.5;  // the listener is tried again at most every 2 s
      rig.src.want(true, getpid(), rig.now);
      Producer q = connect(rig, path);
      setup(rig, q, 2, 1);
      q.send(frame(2, 1, 0, 1, 31));
      rig.pump(2);
      rig.imp.ready = 1, rig.imp.holdCopies = true;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued, "copied, still running");
      q.send(retire(2, 1, 1));
      rig.pump(5);
      require(rig.src.retiring() == 1 && q.quiet(), "aside, no RETIRED yet");
      rig.imp.inFlight.clear(), rig.imp.holdCopies = false, rig.imp.finishTimeouts.clear();
      rig.src.shutdown();
      require(rig.imp.finishTimeouts == std::vector<uint64_t>({1000000000ull}) && rig.src.retiring() == 0,
              "shutdown waits up to 1 s for the pool aside, then frees it");
      require(q.expect(rig, Type::End, "END at the viewer's exit").reason == "the viewer is closing", "END, not RETIRED, at the exit");
    }

    {
      // frames so large that the old and new pools do not fit together (40 MiB here, like two 8K pools under 640 MiB): the
      // IMAGE that only the pool aside keeps out waits briefly for its copy, which ends, and the resize goes on
      Rig rig;
      rig.now += 5.0;
      rig.src.budgetBytes = 40ull << 20;
      rig.src.want(true, getpid(), rig.now);
      Producer prod = connect(rig, path);
      setup(rig, prod, 1, 2);
      prod.send(frame(1, 2, 0, 1, 11));
      rig.pump(2);
      Taken t;
      std::string err;
      rig.imp.ready = 1, rig.imp.holdCopies = true;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued, "frame 1 copied, its copy keeps running");
      rig.imp.holdCopies = false, rig.imp.doneOnWait = true, rig.imp.finishTimeouts.clear();
      prod.send(retire(1, 2, 1));
      prod.send(config(1, 3));
      for (uint32_t i = 0; i < 3; i++) prod.send(image(1, 3, i), 1);
      prod.send(bare(Type::Sync, 1, 3), 2);
      const Packet rd = prod.expect(rig, Type::Retired, "RETIRED once the wait saw the copy end");
      require(rd.ids == Ids{1, 2} && rd.lastSequence == 1, "RETIRED(2, 1)");
      require(prod.expect(rig, Type::Ready, "READY of generation 3 after the wait").ids == Ids{1, 3}, "generation 3 imported within the budget");
      require(std::count_if(rig.imp.finishTimeouts.begin(), rig.imp.finishTimeouts.end(), [](uint64_t ns) { return ns != 0; }) == 1,
              "one wait, at the third IMAGE");
      require(rig.src.retiring() == 0 && !rig.imp.called("leak"), "the old pool freed");
      rig.src.shutdown();
    }
    require(openFds() == baseline, "no descriptor leaked (oversized resize)");

    {
      // a deferred RETIRED that cannot go out because Neural Forge is gone, sent from the next generation's IMAGE: the
      // connection is torn down there and the IMAGE goes no further (no import into a generation that no longer exists)
      Rig rig;
      rig.now += 10.0;
      rig.src.want(true, getpid(), rig.now);
      Producer prod = connect(rig, path);
      setup(rig, prod, 1, 2);
      prod.send(frame(1, 2, 0, 1, 11));
      rig.pump(2);
      Taken t;
      std::string err;
      rig.imp.ready = 1, rig.imp.holdCopies = true;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued, "frame 1 copied, its copy keeps running");
      rig.imp.holdCopies = false, rig.imp.calls.clear();
      prod.send(retire(1, 2, 1));
      prod.send(config(1, 3));
      for (uint32_t i = 0; i < 3; i++) prod.send(image(1, 3, i), 1);
      prod.fd.reset();  // the producer dies with all of it already buffered
      rig.imp.doneAfterPolls = 2;  // RETIRE's own poll finds the copy running, the first IMAGE's finds it done
      const std::string out = captureStdout([&] { rig.pump(); });
      require(rig.imp.doneAfterPolls == 0 && rig.imp.called("begin"), "the copy finished at the first IMAGE");
      require(!rig.imp.called("image"), "no IMAGE imported after the connection was torn down");
      require(out.find("sent error") == std::string::npos && out.find("retired") == std::string::npos,
              "no error and no RETIRED claimed as sent: " + out);
      require(rig.src.stateLine() == "listening (Neural Forge closed the connection)", "state line: " + rig.src.stateLine());
      rig.pump(2);
      require(rig.src.retiring() == 0 && !rig.imp.called("leak"), "both pools freed");
      rig.src.shutdown();
    }
    require(openFds() == baseline, "no descriptor leaked (deferred RETIRED at an IMAGE)");

    {
      // two pools aside answered in the same turn, Neural Forge gone: the first RETIRED fails and tears the connection down,
      // and neither is said to be retired
      Rig rig;
      rig.now += 20.0;
      rig.src.want(true, getpid(), rig.now);
      Producer prod = connect(rig, path);
      setup(rig, prod, 1, 2);
      prod.send(frame(1, 2, 0, 1, 11));
      rig.pump(2);
      Taken t;
      std::string err;
      rig.imp.ready = 1, rig.imp.holdCopies = true;
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued, "generation 2's copy keeps running");
      prod.send(retire(1, 2, 1));
      prod.send(config(1, 3));
      for (uint32_t i = 0; i < 3; i++) prod.send(image(1, 3, i), 1);
      prod.send(bare(Type::Sync, 1, 3), 2);
      require(prod.expect(rig, Type::Ready, "READY of generation 3").ids == Ids{1, 3}, "generation 3 imported");
      prod.send(frame(1, 3, 0, 1, 21));
      rig.pump(2);
      require(rig.src.take(true, t, err, rig.now) == Source::Take::Queued && t.generation == 3, "generation 3's copy keeps running");
      rig.imp.holdCopies = false;
      prod.send(retire(1, 3, 1));
      rig.pump(3);
      require(rig.src.retiring() == 2 && prod.quiet(), "two pools aside, no RETIRED yet");
      prod.fd.reset();
      rig.imp.doneAfterPolls = 1;
      const std::string out = captureStdout([&] { rig.pump(); });
      require(out.find("retired") == std::string::npos, "no RETIRED claimed as sent: " + out);
      require(rig.src.stateLine() == "listening (Neural Forge closed the connection)", "state line: " + rig.src.stateLine());
      require(rig.src.retiring() == 0 && !rig.imp.called("leak"), "both pools freed");
      rig.src.shutdown();
    }
    require(openFds() == baseline, "no descriptor leaked over the whole run");
    std::string cmd = "rm -rf '" + dir + "'";
    if (std::system(cmd.c_str()) != 0) std::fprintf(stderr, "could not remove %s\n", dir.c_str());
    std::printf("PASS forge sink source (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    std::string cmd = "rm -rf '" + dir + "'";
    if (std::system(cmd.c_str()) != 0) std::fprintf(stderr, "could not remove %s\n", dir.c_str());
    return 1;
  }
}
