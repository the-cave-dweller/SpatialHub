#pragma once
/* forge_sink_source.h — (3.5.6) Neural Forge's finished frames as a frame source of the viewer, for a game drawn on another
   card than the monitor's (Neural Forge 4.8, NEURAL_FORGE_SECOND_GPU_SINK).

   The viewer listens (forge_sink_socket.h) only while it shows a game the launcher armed for this route, and only that game
   may connect: SO_PEERCRED's uid must be ours and its pid the shown game's. Then it says HELLO with its card's UUIDs and the
   two formats v1 carries, imports each generation Neural Forge sets up (forge_sink_vk.h, through an Importer), says READY,
   and keeps the FRAMEs offered (three at most, each on its own image). take() copies the oldest one whose ready value the
   timeline has reached (pickOffer: the middle one when all three are), and its release value releases any older one it
   skips; nothing imported is ever held for redisplay
   (the viewer repeats its private copy). RETIRE never holds the viewer's loop, also while paused: the generation stops being
   used at once and its pool waits aside while the viewer's own copies of it still run (their fences are polled each turn,
   never waited on), so the next CONFIG is imported and its frames are taken meanwhile. When the copies are done, a frame
   never copied is released on the host, the pool is destroyed and RETIRED goes out; if they still run 1 s after RETIRE the
   pool is leaked and RETIRED goes out anyway. END, ERROR, EOF or a broken order tear the connection down and the viewer
   listens again; the pools of that connection wait aside the same way, without RETIRED; the last private copy stays on
   screen. Pools waiting aside count against the budget; when only they keep the next generation's IMAGE out of it (frames
   near 8K, where two pools do not fit), the viewer waits for their copies at most asideWait before it refuses.

   pause(true) stops taking and releasing (the panel, a screen hand-over): Neural Forge then drops frames at its own pool,
   before any upload or model work, without reconnecting.

   Everything runs on the viewer's main thread, like g_direct. Logs carry [forge-sink]; a reason repeats at most every 30 s,
   because each refusal doubles Neural Forge's reconnect backoff up to 5 s.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used.

   Test (CPU, a fake importer and an in-process fake producer):
     c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_source.cpp src/forge_sink_source.cpp src/forge_sink_socket.cpp \
       src/forge_sink_wire.cpp src/json_mini.cpp -o /tmp/test_forge_sink_source && /tmp/test_forge_sink_source */
#include <sys/types.h>

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "forge_sink_handshake.h"
#include "forge_sink_socket.h"
#include "forge_sink_vk.h"
#include "forge_sink_wire.h"

class VkDev;
class VkWeave;

namespace forgesink {

// What Source asks of the card, one pool per `owner` (a key unique per connection and generation). VkImporter wraps Pool and
// VkWeave::sourceFromExternal; the tests use a fake.
class Importer {
 public:
  virtual ~Importer() = default;
  virtual std::string deviceUuid() const = 0;  // 32 lowercase hex digits
  virtual std::string driverUuid() const = 0;
  virtual std::string cardName() const = 0;
  virtual bool begin(uint64_t owner, Ids ids, const Config &c, ErrorCode &code, std::string &why) = 0;
  virtual bool importImage(uint64_t owner, const ImageInfo &image, UniqueFd fd, std::string &why) = 0;
  virtual bool importSync(uint64_t owner, UniqueFd ready, UniqueFd released, std::string &why) = 0;
  virtual bool readyCounter(uint64_t owner, uint64_t &value, std::string &why) = 0;
  enum class Copy { Queued, Busy, Failed };
  virtual Copy copy(uint64_t owner, const FrameInfo &frame, std::string &why) = 0;
  virtual bool hostRelease(uint64_t owner, uint64_t value, std::string &why) = 0;
  // Waits for the viewer's own copies of that pool; false on a timeout (the pool is then leaked, never destroyed). A timeout
  // of 0 only polls their fences, which is all Source does outside shutdown().
  virtual bool finish(uint64_t owner, uint64_t timeoutNs) = 0;
  virtual void destroy(uint64_t owner) = 0;
  virtual void leak(uint64_t owner) = 0;
  virtual uint64_t bytes(uint64_t owner) const = 0;
};

std::unique_ptr<Importer> makeVkImporter(VkDev &dev, VkWeave &weave);

struct Taken {
  uint64_t sourcePresent = 0, sequence = 0, generation = 0;
  int32_t format = 0;  // VkFormat
  int w = 0, h = 0;
  double receivedAt = 0.0;  // when its FRAME arrived (the caller's clock)
};

class Source {
 public:
  explicit Source(Importer &importer) : imp_(importer) {}
  ~Source() { shutdown(); }
  Source(const Source &) = delete;
  Source &operator=(const Source &) = delete;

  // Bind (or keep) the listener for the game with that pid, or let it go. Also polls the pools waiting aside.
  void want(bool wanted, long gamePid, double now);
  // Accept, read up to 32 packets, answer them, send what is queued, run the timers. Never blocks on the peer.
  void pump(double now);
  enum class Take { None, Queued, Busy, Failed };
  Take take(bool allowed, Taken &out, std::string &err, double now);
  void pause(bool paused) { paused_ = paused; }
  bool paused() const { return paused_; }
  // A generation is imported and a frame was taken in the last second, or offered frames wait for the viewer.
  bool flowing(double now) const;
  bool connected() const { return conn_.valid(); }
  bool listening() const { return listener_.listening(); }
  // Pools that wait for the viewer's copies before they are freed (retired generations, or those of a closed connection).
  size_t retiring() const { return retiring_.size(); }
  std::string stateLine() const;
  // (3.6.2) For the viewer's sleep (loop_wait.h), read after pump() in the same turn. The descriptor a turn that took nothing
  // may sleep on: the connection's while there is one (a second peer waits unread in the backlog), else the listener's; -1
  // when neither is open.
  int wakeFd() const { return conn_.valid() ? conn_.get() : listener_.fd(); }
  // A frame offered and not taken yet (its ready value not reached, every copy slot busy, or ready behind the one just
  // taken): nothing signals that here, so the viewer looks again soon instead of sleeping.
  bool offered() const { return conn_.valid() && gen_.imported && !paused_ && !gen_.pending.empty(); }
  // Work no descriptor signals: pools aside whose copies are polled each turn, or packets the socket could not take yet.
  bool owesTurn() const { return !retiring_.empty() || outbox_.size() > 0; }
  // END ("the viewer is closing") when connected, then everything closed and the socket unlinked. It waits for each pool
  // still aside, its copies, at most finishTimeout (the only other wait is asideWait, on an oversized resize).
  void shutdown();

  // What the viewer measured of the frames it took, for the 10-second line.
  void noteDelivery(double msAfterPresent);
  void noteDepth(uint64_t paired, uint64_t total) { depthPaired_ = paired, depthTotal_ = total; }

  // Limits (the tests shorten them). finishTimeout: how long a pool aside waits for the viewer's copies before it is leaked.
  // asideWait: the only wait on the loop outside shutdown(), for pools aside that alone keep an IMAGE over budgetBytes.
  double setupTimeout = 2.0, readyTimeout = 5.0, configWait = 10.0, finishTimeout = 1.0, asideWait = 0.05;
  uint64_t budgetBytes = 640ull << 20;

 private:
  struct Pending {
    FrameInfo frame;
    double receivedAt = 0.0;
  };
  struct Gen {
    bool on = false;
    uint64_t owner = 0;
    Ids ids;
    Config config;
    double configAt = 0.0;
    ReleaseLedger ledger;
    std::deque<Pending> pending;
    bool imported = false;
  };
  // A pool no longer used, waiting for the viewer's copies of it.
  struct Aside {
    uint64_t owner = 0;
    Ids ids;
    uint64_t last = 0;  // RETIRE's last sequence
    ReleaseLedger ledger;
    double since = 0.0;  // when RETIRE came, or the connection went
    bool owesRetired = true;  // false once its connection is gone: nothing goes on the wire for it
  };

  void accept(double now);
  void handle(const Packet &p, Received &r, double now);
  void onFrame(const Packet &p, double now);
  void onRetire(const Packet &p, bool skipReady, double now);
  void fail(ErrorCode code, const std::string &why, double now);
  void teardown(const std::string &why, double now);
  // The live generation, if any, goes aside without RETIRED (its connection is gone).
  void dropGeneration(double now);
  // Polls each pool aside (never waits): done ones are released on the host if needed, destroyed and answered with RETIRED;
  // those past finishTimeout are leaked and answered too.
  void settle(double now);
  uint64_t asideBytes() const;
  // Waits for the copies of the pools aside, at most asideWait in all, then settles them.
  void waitAside(double now);
  void queue(const std::string &bytes, double now);
  void timers(double now);
  void say(const std::string &key, const std::string &text, double now, bool always = false);
  void stats(double now);

  Importer &imp_;
  Listener listener_;
  bool wanted_ = false;
  long gamePid_ = 0;
  double listenTriedAt_ = -100.0;
  std::string listenWhy_;
  UniqueFd conn_;
  pid_t peerPid_ = 0;
  Handshake hs_;
  Outbox outbox_;
  double helloAt_ = 0.0;
  bool configMissingSaid_ = false;
  Gen gen_;
  std::vector<Aside> retiring_;
  uint64_t ownerSerial_ = 0;
  uint64_t leakedBytes_ = 0;
  bool paused_ = false;
  std::string waiting_;
  std::map<std::string, double> said_;
  // the 10-second line
  double lastTakenAt_ = -100.0, statsAt_ = 0.0;
  uint64_t offered_ = 0, taken_ = 0, notDelivered_ = 0, waitingReady_ = 0, busyTurns_ = 0, lastTakenPresent_ = 0;
  uint64_t skipped_ = 0;  // offered frames released uncopied because a newer one was taken (pickOffer)
  uint64_t lastTakenGeneration_ = 0;
  double deliveryMsSum_ = 0.0;
  uint64_t deliveries_ = 0, depthPaired_ = 0, depthTotal_ = 0, depthPaired0_ = 0, depthTotal0_ = 0;
};

}  // namespace forgesink
