#pragma once
/* guesthouse_link.h — the viewer's link to a Guesthouse machine's mirror (src/guesthouse_mirror.h): which frame to take, how it
   reaches the monitor's card, and when its slot goes back.

   Rodolfo: «recuerda que rendirá mal si no lo enlazamos a nuestro viewer». The VM draws on the RTX 4090 (GPU-PV), the monitors
   are on the RTX 5080, and Guesthouse's own screen window, captured by the viewer through KWin and PipeWire, crosses the cards
   again. With the link the viewer reads the daemon's frames straight from its ring.

   ONE FRAME AT A TIME. A mirror holds one slot at most, and gets the newest frame only once it gives that slot back. A frame
   copied with no CPU step (`Copier::copy` with `direct`) is read by the card from its slot, so the slot stays the viewer's
   until `Copier::done` says the copy is over; only then is it released. A frame taken through a CPU copy goes back as soon as
   that copy is made. The viewer turns every 1.5 ms while nothing is new, so a finished copy is seen at once. Closing the
   socket gives the slot back too (the daemon writes it again at once while Guesthouse's window is open), so a link that stops
   with a copy still reading its slot takes no more frames, and closes the socket only once that copy is over. A daemon that
   has gone is not waited for.

   RINGS AND DAEMONS. Each new ring is imported once (`Copier::importRing`); when the card cannot take its slots, or a direct
   copy fails, that ring's frames take one CPU copy each. A copy in flight keeps the slot it reads alive through a new ring or
   a daemon that went away (the frame holds its mapping, the copier its buffers). Its slot goes back with its own generation
   when the copy is over, new ring or not, as the new ring can be the same memory; a frame of an older ring that was never
   copied goes back unread. A daemon that goes is tried again every second, as a machine started again listens on the same
   path. A connection that ends within a second of opening (a daemon of another protocol, or a second client on the same
   mirror.sock, as each new one replaces the last) also waits a second before the next: every connection has the daemon make
   its machine's ring again, which must not happen on every viewer turn. The same reason for such an end is said once.

   THE POINTER. While Guesthouse's window is open it draws the guest's cursor itself, so the guest leaves it out of the frames
   and the mirror hears of it as a shape and a place (Source::cursor). While it is shown, each frame goes through a CPU copy
   with the cursor drawn over it (drawCursor), and the copier keeps that frame without it, so a pointer that moves, changes or
   hides over a still picture is drawn again on it (`Copier::redraw`): the guest sends no frame for that. Where it cannot be
   drawn (a frame in a buffer of the card, which has no pixels here, or a still picture of a copy-free frame) the link counts
   as off and the captured window, which shows the pointer, is read until the next frame can carry it.

   THE OUTPUT (`setOutput`). The weave samples the source over the whole output, so a picture of another shape than the output
   is copied into a canvas of the output's shape, centred, with black bars (fitCanvas), and each pair of sizes is said once. A
   resize of the output remakes the viewer's source (VkWeave::resize), and a still guest sends no frame: the last frame goes
   in again (`sourceLost`, Copier::again), from its staging buffer or its slot. The output's refresh rate goes in the hello;
   a new rate that holds for two seconds is sent by connecting again, at most every ten, and only while none of Guesthouse's
   windows shows the machine, as the daemon then tells the guest the window's rate (`followRate`).

   ON THE VM'S OWN CARD (`setSlotRule`): when the presenting card is the VM's, as Guesthouse's files say it (machine.json's
   amd_gpu, else setup.json's card.pci), or GUESTHOUSE_MEMORY_FRAMES=0 asks so, the hello asks for no memory and offers the
   card's tiled layouts, and the slots come as the card's own buffers (dmabufs), copied on it with no trip through memory.
   Those have no CPU copy to fall back on: if the card cannot take one, the link connects again asking for memory. On another
   card, or with GUESTHOUSE_MEMORY_FRAMES=1, the slots come in memory.

   THE LOG, tagged [guesthouse]: one line when the link starts and one when it stops, a line when the frames fall back to CPU
   copies, and every 10 s the frames taken of those the guest drew, the way they took ("dmabuf zero-copy" on one card,
   "udmabuf import", "host-memory import" or "CPU copy") and how long after they came.

   No Vulkan here: src/guesthouse_mirror_vk.h is the viewer's copier, tools/test_guesthouse_frames.cpp has one of its own. */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "guesthouse_mirror.h"

namespace ghmirror {

/* How a frame reaches the viewer's source: the VM card's own buffer copied on that same card, a slot in memory imported as a
   udmabuf or by its address (VK_EXT_external_memory_host), or a CPU copy into a staging buffer */
enum class Path { DmabufZeroCopy, Udmabuf, HostMemory, Cpu };
constexpr int PathCount = 4;
inline const char *pathName(Path p) {
  switch (p) {
    case Path::DmabufZeroCopy: return "dmabuf zero-copy";
    case Path::Udmabuf: return "udmabuf import";
    case Path::HostMemory: return "host-memory import";
    case Path::Cpu: return "CPU copy";
  }
  return "";
}

/* The ways frames took in a stretch of time, for the log: the only one by its name, or each with its count, the most used
   first ("udmabuf import 590, CPU copy 10"). "" when no frame was taken */
inline std::string describePaths(const uint64_t (&counts)[PathCount]) {
  int order[PathCount] = {0, 1, 2, 3}, used = 0;
  std::stable_sort(order, order + PathCount, [&](int a, int b) { return counts[a] > counts[b]; });
  for (int i : order) used += counts[i] > 0;
  std::string text;
  for (int i : order) {
    if (!counts[i]) continue;
    if (!text.empty()) text += ", ";
    text += pathName(Path(i));
    if (used > 1) text += " " + std::to_string(counts[i]);
  }
  return text;
}

/* The viewer's output, in pixels: what the weave covers with the source. 0 x 0 = not known */
struct Size {
  uint32_t w = 0, h = 0;
  bool operator==(const Size &o) const { return w == o.w && h == o.h; }
  bool operator!=(const Size &o) const { return !(*this == o); }
};

/* Where a `w` x `h` picture goes in the viewer's source so that an output of another shape shows it whole and unstretched
   (the weave samples the source over the whole output, src/vkweave.cpp): a canvas of the output's shape, the picture centred
   on it at its own size and black around it. The canvas is the picture when their shapes match (to the pixel), when the
   output is not known, or when the canvas would be larger than any image */
struct Fit {
  uint32_t canvasW = 0, canvasH = 0, x = 0, y = 0;
};
inline Fit fitCanvas(uint32_t w, uint32_t h, Size out) {
  Fit f{w, h, 0, 0};
  if (!w || !h || !out.w || !out.h) return f;
  const uint64_t across = uint64_t(w) * out.h, down = uint64_t(h) * out.w;
  if (across > down) {   /* wider than the output: bars above and below */
    const uint64_t tall = (across + out.w / 2) / out.w;
    if (tall > h && tall <= 16384) f.canvasH = uint32_t(tall), f.y = (f.canvasH - h) / 2;
  } else if (across < down) {   /* narrower: bars left and right */
    const uint64_t wide = (down + out.h / 2) / out.h;
    if (wide > w && wide <= 16384) f.canvasW = uint32_t(wide), f.x = (f.canvasW - w) / 2;
  }
  return f;
}
/* Where that picture lands on the output, in the output's pixels: the bars are the rest */
inline Rect fitRect(uint32_t w, uint32_t h, Size out) {
  if (!w || !h || !out.w || !out.h) return {0, 0, out.w, out.h};
  const uint64_t across = uint64_t(w) * out.h, down = uint64_t(h) * out.w;
  if (across > down) {
    const uint32_t rh = uint32_t((uint64_t(h) * out.w + w / 2) / w);
    return {0, (out.h - rh) / 2, out.w, rh};
  }
  if (across < down) {
    const uint32_t rw = uint32_t((uint64_t(w) * out.h + h / 2) / h);
    return {(out.w - rw) / 2, 0, rw, out.h};
  }
  return {0, 0, out.w, out.h};
}
/* The log's line for a picture whose size is not the output's: "" when it is */
inline std::string fitLine(uint32_t w, uint32_t h, Size out) {
  if (!out.w || !out.h || (w == out.w && h == out.h)) return "";
  const auto size = [](uint32_t a, uint32_t b) { return std::to_string(a) + "x" + std::to_string(b); };
  const Fit fit = fitCanvas(w, h, out);
  const Rect r = fitRect(w, h, out);
  std::string line = "the VM's picture is " + size(w, h) + " and the output " + size(out.w, out.h);
  if (fit.canvasW != w || fit.canvasH != h)
    line += ": shown whole at " + size(r.w, r.h) + " from (" + std::to_string(r.x) + ", " + std::to_string(r.y) +
            ") with black bars, not stretched";
  else
    line += ": scaled to fill it, as it has the output's shape";
  return line + "; for pixel-exact 3D, make Guesthouse's window fullscreen on this output";
}

/* What puts a frame into the viewer's source on the monitor's card */
class Copier {
 public:
  enum class Result { Queued, Busy, Failed };
  virtual ~Copier() = default;
  /* Makes the source's current ring readable by the card where it is, trying the ways in order: udmabuf, then host memory.
     True with the way taken in `path`, and in `why` the reasons the ways before it were passed over (empty if none was).
     False with every reason in `why`: its frames take a CPU copy */
  virtual bool importRing(const Source &source, Path *path, std::string *why) = 0;
  /* The ring is no longer the source's; copies in flight keep what they read */
  virtual void dropRing() = 0;
  /* Copies `f` into the viewer's source. `direct`: from its slot, which must stay the viewer's until `done(*ticket)`; otherwise
     the pixels are copied out here, and the slot can go back as soon as this returns. `pointer` (only without `direct`): the
     guest's cursor, drawn over the copy, which then keeps the frame without it for `redraw`. `output`: the picture is fitted to
     its shape (fitCanvas). Busy: no room now, try next turn */
  virtual Result copy(const Frame &f, bool direct, const Cursor *pointer, Size output, uint64_t *ticket, std::string *why) = 0;
  /* The frame kept by the last copy with a pointer, into the viewer's source again with `pointer` over it, or with none (null).
     Failed when no frame is kept: the last one was copied without a pointer */
  virtual Result redraw(const Cursor *pointer, Size output, uint64_t *ticket, std::string *why) = 0;
  /* The last frame into the viewer's source again, fitted to `output` now, once the viewer has lost its source (a resize of the
     output remakes it: VkWeave::resize). With `pointer`, drawn over the frame kept for it. Taken from what the last copy read:
     its staging buffer, or its slot of the ring imported now, which went back to the daemon and holds that picture until the
     guest draws again (and then a newer frame is on its way). Failed when nothing is kept, or when `pointer` is given and the
     last copy kept no frame to draw it over (it was not a CPU copy with the pointer) */
  virtual Result again(const Cursor *pointer, Size output, uint64_t *ticket, std::string *why) = 0;
  /* The copy is over, or will never read its frame again */
  virtual bool done(uint64_t ticket) = 0;
  /* Waits up to `timeoutNs` for every copy in flight. False if one may still be reading */
  virtual bool finish(uint64_t timeoutNs) = 0;
};

/* What a turn did, for the viewer */
struct Turn {
  bool on = false;     /* the VM's frames come from its mirror (from its first frame on): the captured window is not read meanwhile */
  bool took = false;   /* a frame went into the viewer's source, or the last one again with the pointer moved */
  uint64_t sequence = 0, arrivedNs = 0;
};

class Link {
 public:
  using Say = std::function<void(const std::string &)>;
  Link(Copier &copier, Say say) : copier_(copier), say_(std::move(say)) {}
  Link(const Link &) = delete;
  Link &operator=(const Link &) = delete;

  /* Which slots to ask for: memory, or the VM card's own buffers when the viewer is on that card (slotRule, with the machine's
     name and the daemon's process); and the tiled layouts the viewer's card imports. Without a rule, memory */
  void setSlotRule(std::function<SlotChoice(const std::string &machine, long daemonPid)> rule, std::vector<uint64_t> modifiers) {
    rule_ = std::move(rule), modifiers_ = std::move(modifiers);
  }

  /* One turn of the viewer, without waiting. `socket`: the mirror to read ("" none: chooseSocket); `machine`: whose screen the
     viewer shows, for the log; `mayTake`: the viewer can take a frame now; `now` in seconds */
  Turn turn(const std::string &socket, const std::string &machine, bool mayTake, double now, const Options &options) {
    Turn t;
    settle();
    if (socket != path_) {
      if (source_.isOpen() && !closing_)
        stopped(socket.empty() ? "the viewer no longer shows that machine's screen" : "another mirror was chosen", false);
      path_ = socket, triedAt_ = -1e9, said_.clear(), memoryOnly_ = false, stopSaid_.clear(), quietLink_ = false;
      rateRelink_ = false;   /* another mirror's link is said */
    }
    if (!machine.empty() && socket.empty() && machine != hinted_)
      say("the captured window is the screen of Guesthouse machine " + machine + ", whose daemon serves no mirror.sock " +
          "(Guesthouse started with GUESTHOUSE_MIRROR=1): the window itself is captured");
    hinted_ = socket.empty() ? machine : std::string();
    if (closing_ || path_.empty()) return t;   /* a stopped link's socket waits for its copy (settle), then the next is opened */
    if (!source_.isOpen()) {
      if (now - triedAt_ < 1.0 && now >= triedAt_) return t;
      triedAt_ = now;
      std::string why;
      Options asked = options;
      const std::string named = machine.empty() ? machineOfSocket(path_) : machine;   /* a socket chosen by hand may be a slot's */
      choice_ = memoryOnly_ ? SlotChoice{true, "the viewer's card could not take the VM card's own buffers"} : SlotChoice{};
      if (rule_ && !memoryOnly_)
        asked.beforeHello = [this, named](long daemonPid, Options *o) {
          choice_ = rule_(named, daemonPid);
          if (choice_.memory) return;
          o->wantsMemory = false, o->acceptDmabuf = true, o->modifiers = modifiers_;
        };
      if (!source_.open(path_, asked, &why)) {
        if (why != said_) say("the mirror cannot be read: " + why), said_ = why;
        rateRelink_ = false;   /* the link that comes back later is said: only a rate's connection made at once is not */
        return t;
      }
      connection_++, ringsSeen_ = source_.rings(), direct_ = false, lastSequence_ = 0, said_.clear();
      drawn_ = {}, windowPointer_ = false, again_ = false, lost_ = false;
      windowAt_ = now, takenAll_ = 0, window_ = {}, openedAt_ = now;
      if (!quietLink_ && !rateRelink_) sayLinked(machine);   /* after a brief connection whose end went unsaid, once this one lasts */
      rateRelink_ = false, named_ = named, rateWanted_ = 0;
    }
    if (!source_.pump()) {
      stopped(source_.lastError(), brief(now));
      return t;
    }
    if (!stopSaid_.empty() && !brief(now) && source_.isOpen() && !closing_) {
      if (quietLink_) sayLinked(machine);
      stopSaid_.clear(), quietLink_ = false;
    }
    if (source_.rings() != ringsSeen_) ringsSeen_ = source_.rings(), onRing();
    take(mayTake, &t);
    if (t.took) again_ = false;   /* a new frame replaced the lost one */
    if (!t.took && mayTake && !inflight_.active && !closing_ && source_.isOpen() && again_) showAgain(&t);
    if (!t.took && mayTake && !inflight_.active && !closing_ && source_.isOpen() && pointerMoved()) redrawPointer(&t);
    /* until the first frame the window goes on: a guest that draws nothing new sends nothing, and its screen would stand still */
    t.on = source_.isOpen() && !closing_ && takenAll_ > 0 && !windowPointer_ && !lost_;
    if (source_.isOpen() && !closing_ && !brief(now)) followRate(options.refreshMillihertz, now);
    if (now - windowAt_ >= 10.0 || now < windowAt_) report(now);
    return t;
  }

  /* The viewer closes: the copies in flight first (at most `timeoutNs`), then the socket. False if a copy may still read */
  bool shutdown(uint64_t timeoutNs) {
    const bool finished = copier_.finish(timeoutNs);
    settle();
    if (source_.isOpen() && !closing_) stopped("the viewer closes", false);
    path_.clear();
    return finished && !inflight_.active;
  }

  /* How to tell whether one of Guesthouse's windows shows machine `machine` (windowShows): the daemon then tells the guest
     that window's refresh rate, not the mirror's, and a new rate is not worth a new connection */
  void setWindowTest(std::function<bool(const std::string &machine)> test) { windowShows_ = std::move(test); }

  /* The viewer's output now: frames of another shape are fitted to it, and a new size is said once */
  void setOutput(uint32_t w, uint32_t h) { output_ = {w, h}; }

  /* The viewer's source has gone while the VM's frames were shown: a resize of the output (the swapchain, HDR, a restored
     window) remakes it, and a guest that draws nothing sends no frame. The last frame goes in again on the next turn that may
     take one; where none is kept, the captured window is read until the guest draws. Not while the captured window is read
     for the pointer: the capture path asks for its own frame */
  void sourceLost() {
    if (takenAll_ > 0 && source_.isOpen() && !closing_ && !lost_ && !windowPointer_) again_ = true;
  }

  bool on() const { return source_.isOpen() && !closing_; }
  bool direct() const { return direct_; }
  bool holding() const { return inflight_.active; }
  const Source &source() const { return source_; }

  /* (3.6.2) For the viewer's sleep (loop_wait.h), read after turn() in the same turn. The socket a turn that took nothing may
     sleep on, which a frame, a ring or the pointer wakes; -1 while there is none or the link is closing (its socket is no
     longer read then, so waiting on it would never end the wait) */
  int wakeFd() const { return closing_ ? -1 : source_.fd(); }
  /* A frame in hand not taken yet (every copy slot busy, or the viewer could not take one this turn), or the last frame owed
     again or with the pointer moved: nothing signals that, so the viewer looks again soon. While a copy reads its slot
     (holding), the daemon sends nothing until it goes back, and that copy's end is only seen by looking either */
  bool offered() const {
    if (closing_ || inflight_.active || !source_.isOpen()) return false;
    Frame f;
    return source_.latest(&f) || again_ || pointerMoved();
  }

 private:
  struct InFlight {
    bool active = false;
    uint64_t ticket = 0, connection = 0;
    Frame frame;   /* holds its slot's mapping until the copy is over */
  };
  struct Window {
    uint64_t taken = 0, drawn = 0, busy = 0, failed = 0, pointer = 0, again = 0;
    uint64_t byPath[PathCount] = {};   /* the frames taken each way */
    uint64_t queuedNs = 0, doneNs = 0, doneCount = 0, worstNs = 0;
  };

  void say(const std::string &line) {
    if (say_) say_(line);
  }

  /* A direct copy that is over: its slot goes back, unless it was a daemon's that has gone. A link stopped meanwhile closes its
     socket now */
  void settle() {
    if (inflight_.active && copier_.done(inflight_.ticket)) {
      if (inflight_.connection == connection_ && source_.isOpen()) source_.release(inflight_.frame);
      const uint64_t t = nowNs(), arrived = inflight_.frame.arrivedNs;
      if (t > arrived) window_.doneNs += t - arrived, window_.doneCount++, window_.worstNs = std::max(window_.worstNs, t - arrived);
      inflight_ = {};
    }
    if (closing_ && !inflight_.active) closing_ = false, source_.close();
  }

  /* Ends this connection. Its socket goes at once, unless a copy still reads the slot in hand: closing would give that slot
     back to the daemon, which writes it again at once. Then it goes in `settle`, once the copy is over, and no frame is taken
     meanwhile. A socket already closed (the daemon has gone) is not waited on */
  void closeSource() {
    copier_.dropRing();   /* a copy in flight keeps the buffers it reads */
    settle();
    if (source_.isOpen() && inflight_.active && inflight_.connection == connection_)
      closing_ = true;
    else
      source_.close();
  }

  void onRing() {
    if (source_.slots().empty()) {   /* not mappable: its frames are refused and given back unread (Source::onFrame) */
      direct_ = false;
      copier_.dropRing();
      return;
    }
    std::string why;
    Path path = Path::Cpu;
    const bool direct = copier_.importRing(source_, &path, &why);
    if (!direct && source_.dmabufRing()) return toMemory(why);
    if (!direct && why != fallbackSaid_)
      say("the card cannot take ring " + std::to_string(source_.generation()) + "'s slots where they are (" + why +
          "): each frame takes one CPU copy");
    if (direct && !why.empty() && why != fallbackSaid_)   /* a faster way was passed over, such as udmabuf without access */
      say("ring " + std::to_string(source_.generation()) + "'s slots reach the card by " + pathName(path) + " (" + why + ")");
    fallbackSaid_ = why;
    direct_ = direct;
    ringPath_ = direct ? path : Path::Cpu;
  }

  void take(bool mayTake, Turn *t) {
    if (inflight_.active || closing_) return;   /* the slot in hand is still being read; the daemon sends nothing meanwhile */
    Frame f;
    if (!source_.latest(&f)) return;
    if (f.generation != source_.generation()) {   /* of a ring that is not imported now: back unread, and the newest comes */
      source_.release(f);
      return;
    }
    if (!mayTake) return;
    const Cursor *shown = pointer();
    if (shown && f.dmabuf()) {   /* no pixels here to draw the pointer over: the window, which shows it, is read meanwhile */
      source_.release(f);
      windowPointer_ = true;
      return;
    }
    bool direct = !shown && (f.dmabuf() || (direct_ && f.offset % 4 == 0 && f.stride % 4 == 0));
    const Size picture{f.width, f.height};
    if (picture != output_ && (picture != fitSaid_.picture || output_ != fitSaid_.output) && output_.w && output_.h) {
      fitSaid_ = {picture, output_};   /* once a pair of sizes */
      say(fitLine(f.width, f.height, output_));
    }
    uint64_t ticket = 0;
    std::string why;
    Copier::Result r = copier_.copy(f, direct, shown, output_, &ticket, &why);
    if (r == Copier::Result::Failed && f.dmabuf()) {   /* a buffer of the card has no CPU copy to fall back on */
      source_.release(f);
      return toMemory(why);
    }
    if (r == Copier::Result::Failed && direct) {
      direct_ = false;
      say("a copy from the slot failed (" + why + "): this ring's frames take one CPU copy each");
      direct = false;
      r = copier_.copy(f, false, shown, output_, &ticket, &why);
    }
    if (r == Copier::Result::Busy) {
      window_.busy++;   /* the frame stays in hand for the next turn */
      return;
    }
    if (r == Copier::Result::Failed) {
      source_.release(f);
      window_.failed++;
      if (why != copySaid_) say("a frame could not be copied: " + why), copySaid_ = why;
      return;
    }
    const uint64_t t1 = nowNs();
    if (direct)
      inflight_ = {true, ticket, connection_, f};
    else
      source_.release(f);
    drew(shown);
    /* the guest's frames by their numbers: those between two taken ones were drawn and missed */
    window_.drawn += f.sequence > lastSequence_ && lastSequence_ != 0 && f.generation == lastGeneration_ ? f.sequence - lastSequence_ : 1;
    lastSequence_ = f.sequence, lastGeneration_ = f.generation;
    window_.taken++, takenAll_++;
    window_.byPath[int(f.dmabuf() ? Path::DmabufZeroCopy : direct ? ringPath_ : Path::Cpu)]++;
    if (t1 > f.arrivedNs) window_.queuedNs += t1 - f.arrivedNs;
    if (!direct && t1 > f.arrivedNs) window_.doneCount++, window_.doneNs += t1 - f.arrivedNs, window_.worstNs = std::max(window_.worstNs, t1 - f.arrivedNs);
    t->took = true, t->sequence = f.sequence, t->arrivedNs = f.arrivedNs;
  }

  /* The guest's cursor to draw over the frames: one that is shown, while Guesthouse's window draws it itself */
  const Cursor *pointer() const {
    const Cursor &c = source_.cursor();
    return c.hasShape && c.visible ? &c : nullptr;
  }

  /* The viewer's source has the pointer as it is now, or none */
  void drew(const Cursor *shown) {
    const Cursor &c = source_.cursor();
    drawn_ = {true, shown != nullptr, c.shapes, c.moves};
    windowPointer_ = false, lost_ = false;
  }

  /* The last frame into the viewer's source again, after it was lost (sourceLost) */
  void showAgain(Turn *t) {
    const Cursor *shown = pointer();
    uint64_t ticket = 0;
    std::string why;
    const Copier::Result r = copier_.again(shown, output_, &ticket, &why);
    if (r == Copier::Result::Busy) return;
    again_ = false;
    if (r == Copier::Result::Failed) {
      lost_ = true;
      if (why != againSaid_)
        say("the viewer's source was remade and the last frame cannot go in again (" + why +
            "): the captured window is read until the guest draws"),
            againSaid_ = why;
      return;
    }
    drew(shown);
    window_.again++;
    t->took = true, t->sequence = lastSequence_, t->arrivedNs = nowNs();
  }

  /* The pointer moved, changed, came or went since the viewer's source was drawn */
  bool pointerMoved() const {
    const Cursor *shown = pointer();
    if (!drawn_.valid) return false;
    if ((shown != nullptr) != drawn_.pointer) return true;
    return shown && (shown->shapes != drawn_.shapes || shown->moves != drawn_.moves);
  }

  /* The last frame again, with the pointer where it is now. The guest sends no frame for a pointer that moves over a still
     picture. With no frame kept to draw it over, the window shows the pointer until the next frame */
  void redrawPointer(Turn *t) {
    const Cursor *shown = pointer();
    uint64_t ticket = 0;
    std::string why;
    const Copier::Result r = copier_.redraw(shown, output_, &ticket, &why);
    if (r == Copier::Result::Busy) return;
    if (r == Copier::Result::Failed) {
      drew(shown);
      windowPointer_ = shown != nullptr;
      return;
    }
    drew(shown);
    window_.pointer++;
    t->took = true, t->sequence = lastSequence_, t->arrivedNs = nowNs();
  }

  void report(double now) {
    const double dt = now - windowAt_;
    if (dt > 0.0 && window_.taken + window_.busy + window_.failed > 0) {
      const Window &w = window_;
      const std::string how = w.taken ? describePaths(w.byPath) : std::string("no frame copied");
      char line[480];
      std::snprintf(line, sizeof line,
                    "%.1f frames a second taken of %.1f the guest drew · %s · %.2f ms from the daemon's "
                    "frame to its copy, %.2f ms to the copy's end (worst %.2f) · %llu busy turns, %llu failed · %llu pointer redraws"
                    " · %llu shown again",
                    double(w.taken) / dt, double(w.drawn) / dt, how.c_str(),
                    w.taken ? double(w.queuedNs) / double(w.taken) / 1e6 : 0.0,
                    w.doneCount ? double(w.doneNs) / double(w.doneCount) / 1e6 : 0.0, double(w.worstNs) / 1e6,
                    (unsigned long long)w.busy, (unsigned long long)w.failed, (unsigned long long)w.pointer,
                    (unsigned long long)w.again);
      say(line);
    }
    windowAt_ = now, window_ = {};
  }

  /* The card's own buffers cannot be taken here: connect again at once, asking for the slots in memory */
  void toMemory(const std::string &why) {
    say("the viewer's card cannot take the VM card's own buffers (" + why + "): connecting again, asking for the slots in memory");
    memoryOnly_ = true;
    closeSource();
    direct_ = false, triedAt_ = -1e9;
  }

  void sayLinked(const std::string &machine) {
    say("linked to " + (machine.empty() ? path_ : "machine " + machine + " (" + path_ + ")") +
        ": the VM's frames come from its daemon, and the captured window is no longer read" +
        (source_.options().acceptDmabuf ? "; its own buffers are asked for" : "; its frames are asked for in memory") +
        (choice_.why.empty() ? std::string() : ": " + choice_.why));
  }

  /* The output's refresh rate (`wanted`) reaches the daemon only in a hello, and a second hello ends a connection there: a rate
     that has moved by more than 1 Hz and stayed so for RateSettle seconds goes by connecting again, at most every RateEvery
     seconds, so a mode change that passes through other rates makes one connection, not one a rate. Not while one of
     Guesthouse's windows shows the machine: the daemon tells the guest that window's rate, and a connection would only make it
     renew the machine's ring */
  static constexpr double RateSettle = 2.0, RateEvery = 10.0;
  void followRate(uint32_t wanted, double now) {
    const uint32_t told = source_.options().refreshMillihertz;
    const auto near = [](uint32_t a, uint32_t b) { return (a > b ? a - b : b - a) <= 1000u; };
    if (wanted == 0 || near(wanted, told)) {
      rateWanted_ = 0;
      return;
    }
    if (rateWanted_ == 0 || !near(wanted, rateWanted_)) {
      rateWanted_ = wanted, rateSince_ = now;
      return;
    }
    if (now - rateSince_ < RateSettle || (now - rateLookedAt_ < RateEvery && now >= rateLookedAt_)) return;
    rateLookedAt_ = now;
    char rates[96];
    std::snprintf(rates, sizeof rates, "from %.1f Hz to %.1f Hz", told / 1000.0, wanted / 1000.0);
    if (windowShows_ && windowShows_(named_)) {
      if (!near(rateKeptSaid_, wanted))
        say(std::string("the output's refresh rate went ") + rates + ", but Guesthouse's window of machine " + named_ +
            " is open, and the daemon tells the guest that window's rate: the mirror's is not sent"),
            rateKeptSaid_ = wanted;
      return;
    }
    say(std::string("the output's refresh rate went ") + rates + ": connecting again, as the daemon reads it only in the hello " +
        "(and tells the guest only while no window of Guesthouse's shows the machine)");
    rateRelink_ = true, rateKeptSaid_ = 0;
    closeSource();   /* a copy in flight keeps the socket until it is over */
    direct_ = false, triedAt_ = -1e9;
  }

  /* The connection opened less than a second ago */
  bool brief(double now) const { return now - openedAt_ < 1.0 && now >= openedAt_; }

  /* `brief`: the connection ended within a second of opening. Then the next waits for the second since the last attempt, and
     the same reason as the last end is not said again (nor the next "linked to" line, until a connection lasts). Otherwise it is
     tried again at once, then every second */
  void stopped(const std::string &why, bool brief) {
    closeSource();   /* a copy in flight keeps its frame's mapping and the copier's buffers */
    direct_ = false;
    quietLink_ = brief && why == stopSaid_;
    if (!quietLink_) {
      char line[160];
      std::snprintf(line, sizeof line, " · %llu frames taken", (unsigned long long)takenAll_);
      say("the link to " + path_ + " stopped: " + why + line + "; the captured window is read again");
    }
    said_ = why, stopSaid_ = why;
    if (!brief) triedAt_ = -1e9;
  }

  Copier &copier_;
  Say say_;
  Source source_;
  std::string path_, said_, hinted_, fallbackSaid_, copySaid_;
  std::string stopSaid_;   /* why the last connection ended, until one lasts a second */
  bool quietLink_ = false;   /* that end went unsaid, as it repeated the one before: so does the next "linked to" line */
  double triedAt_ = -1e9, windowAt_ = 0.0, openedAt_ = -1e9;
  uint64_t connection_ = 0, ringsSeen_ = 0, lastSequence_ = 0, takenAll_ = 0;
  uint32_t lastGeneration_ = 0;
  bool direct_ = false, memoryOnly_ = false;
  Path ringPath_ = Path::Cpu;   /* how the imported ring's frames reach the card, while `direct_` */
  bool closing_ = false;   /* stopped, with the socket open until the copy in flight is over */
  struct Drawn {
    bool valid = false, pointer = false;
    uint64_t shapes = 0, moves = 0;
  } drawn_;   /* the cursor as the viewer's source has it: `valid` once a frame went in */
  bool windowPointer_ = false;   /* the pointer cannot be drawn over the VM's frames now: the captured window is read */
  std::function<bool(const std::string &)> windowShows_ = [](const std::string &machine) { return windowShows(machine); };
  std::string named_;   /* the machine of this connection: whose screen the viewer shows, or whose slot the socket is */
  uint32_t rateWanted_ = 0, rateKeptSaid_ = 0;   /* a rate not yet sent, since rateSince_; one said not worth sending */
  double rateSince_ = 0.0, rateLookedAt_ = -1e9;
  bool rateRelink_ = false;   /* connecting again for the rate, to this socket and at once: the "linked to" line is not said again */
  bool again_ = false;   /* the viewer lost its source: the last frame goes in again (showAgain) */
  bool lost_ = false;    /* and it could not: the captured window is read until the next frame */
  std::string againSaid_;
  std::function<SlotChoice(const std::string &, long)> rule_;
  SlotChoice choice_;   /* what this connection's hello asked for, and why */
  std::vector<uint64_t> modifiers_;
  InFlight inflight_;
  Window window_;
  Size output_;
  struct {
    Size picture, output;
  } fitSaid_;   /* the sizes of the last picture said not to be the output's */
};

}  // namespace ghmirror
