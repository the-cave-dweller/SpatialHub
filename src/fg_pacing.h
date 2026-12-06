#pragma once
/* fg_pacing.h — when each frame of a generated batch is the one to show: the arithmetic of FgVideo (fgvideo.h), apart, so
   that tools/weft_test.cpp can run it against a simulated screen without a card.

   A real frame that arrives brings a batch: the frames generated between the previous real one and it, and then itself.
   They are shown spread over the source's interval, so the picture runs count / (count + 1) of an interval behind.

   How the viewer presents changes who keeps the pace, not the order:
     FIFO      the swapchain takes one picture per refresh and the present call waits for room, so the loop turns once per
               refresh and each turn draws the slot due by the clock (or, with ShaderBeam by itself, the slot of its place
               in the group of refreshes: FgVideo::vistaEn). Nothing is dropped by the swapchain.
     Mailbox   the present call never waits and the newest picture replaces the one still waiting, so the loop paces
               itself (nextTurn) and draws the slot due by the clock; a turn that comes late skips to the newest slot
               instead of queueing the old ones.
   In both the slot only moves forwards: a batch replaces the one before whole, and inside a batch the latest slot due wins.

   Filling to the refresh (Filler, below) is another thing, and what a CRT gets, always: no batch and no multiplier. A CRT
   shows every refresh, and a frame that stays for two of them, or a picture that moves by uneven steps, is judder
   (Rodolfo: «el CRT se ve pésimo al recortar el frame bajo el número de la pantalla»). So every refresh gets its own
   frame, made for that refresh's exact moment between the last two real ones: the real one itself when it falls on the
   refresh, a generated one when it does not, whatever the source's rate (30, 37.5, 45, 60 on 75 Hz). Only an engine that
   generates when asked and for any moment can do it: Weft.

   A third way of presenting was looked for and is not here. What this machine has (5 Dec 2026, read without a window):
   NVIDIA 620.85.02 lists VK_KHR/EXT_present_mode_fifo_latest_ready, VK_KHR_present_wait and present_wait2, VK_KHR_present_id
   and present_id2, VK_EXT_present_timing (revision 3) and VK_NV_low_latency2 on both cards; KWin 6.8.3 carries
   wp_presentation, wp_fifo_manager_v1, wp_commit_timing_manager_v1 and wp_tearing_control_manager_v1 (whether a given
   surface offers FIFO_LATEST_READY is only known with a swapchain's surface: not asked).
     FIFO_RELAXED        tears when a frame is late. A torn frame is two weaves in one picture: no. On this desktop, FIFO.
     FIFO_LATEST_READY   the screen takes the newest FINISHED picture at each refresh and drops the ones before. It only
                         differs from Mailbox when two pictures are presented inside one refresh; this loop draws one per
                         refresh in Mailbox (nextTurn), so there it is Mailbox under another name. Not added.
     Just in time        FIFO's pace, but each turn sleeps until the last moment that still makes its refresh and only then
                         takes the newest real frame, the head and the slot: FIFO's evenness with less delay than Mailbox
                         (about a refresh less the turn's work: 3 ms of 6 at 165 Hz, 9 of 13 at 75 Hz). It is the one worth
                         having. It needs the refresh's true moment (VK_EXT_present_timing or present_wait2, not the moment
                         the present call returns), a measured budget for the turn and a margin, and a miss is a refresh
                         repeated, which a CRT does not forgive: it has to be tuned in front of the screens, not blind.
                         VkWeave::acquireDesktopImage already does the first half of it for the desktop (it takes the
                         swapchain image first and samples the windows and the head after). */
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace fgpacing {

enum class Present { Fifo, Mailbox };

struct Slot {
  double due = 0.0;   /* from when it is the one to show */
  int frame = -1;     /* which generated one of the batch (0 = the first); -1 = the real frame that closed the batch */
};

/* The batch of a real frame taken at `now`, with `count` generated ones. Without `times`, evenly: one every
   interval / (count + 1), the first right away. With `times` (the moments between the previous real frame, 0, and this
   one, 1, that ShaderBeam asked for) each one keeps its distance to the first */
inline std::vector<Slot> plan(double now, double interval, int count, const std::vector<float> *times = nullptr) {
  std::vector<Slot> slots;
  if (count < 1) return slots;
  if (times && !times->empty()) {
    const int n = std::min(count, (int)times->size());
    for (int i = 0; i < n; i++) slots.push_back({now + interval * (double)((*times)[(size_t)i] - (*times)[0]), i});
    slots.push_back({now + interval * (double)(1.0f - (*times)[0]), -1});
    return slots;
  }
  const double step = interval / (double)(count + 1);
  for (int i = 0; i < count; i++) slots.push_back({now + step * (double)i, i});
  slots.push_back({now + step * (double)count, -1});
  return slots;
}

/* By the clock: the latest slot already due. Before the first one is due, the first one: the batch is dated a moment after
   the turn that brought it, and what was showing until then is the batch before's real frame, which goes BEFORE all of
   these. The plan must not be empty */
inline size_t slotAt(const std::vector<Slot> &slots, double at) {
  size_t found = 0;
  for (size_t i = 0; i < slots.size(); i++)
    if (slots[i].due <= at) found = i;
  return found;
}

/* The moment to look the plan up at for the picture drawn in a turn that starts at `now`. By the bare clock a slot is taken
   when it is already due, which rounds every frame down to a refresh: with as many frames as refreshes each one misses its
   own by the moment the batch is dated after its turn (v1.71), and on a screen that is not a multiple of the frames (75 Hz
   with 30 x2, 165 Hz with 60 x2) the batch's last frame, the real one, falls off the end. `nearest` looks half a refresh
   ahead instead, which rounds each frame to the refresh nearest to it: every frame lands on a whole refresh of its own
   whenever the screen has enough of them. Only in FIFO, where the turn that takes a real frame is also the one that draws,
   so the batch and the turns keep step. In Mailbox the loop takes the frame when it comes and draws when its refresh is up,
   out of step with it: there the bare clock is right, and half a refresh ahead would jump over a batch's first frame */
inline double lookAt(Present present, double now, double refreshHz, bool nearest) {
  return present == Present::Fifo && nearest && refreshHz > 30.0 ? now + 0.5 / refreshHz : now;
}

/* ShaderBeam by itself (FgVideo::vistaEn): no clock, each refresh of the group of a real frame has its slot by its place.
   On a CRT a frame out of its refresh is judder, so the group is counted in refreshes and nothing else */
inline size_t slotOfPlace(const std::vector<Slot> &slots, size_t place) { return std::min(place, slots.size() - 1); }

/* Mailbox: when the loop should turn again after drawing at `drawn`. Never before a refresh has passed (a picture drawn
   sooner would only replace one nobody saw), and never after the next slot is due plus that refresh */
inline double nextTurn(double drawn, double refreshHz) { return drawn + 1.0 / std::max(30.0, refreshHz); }

/* ---- filling to the refresh ---- */

/* the screens that get it: the ones under 100 Hz and the 4:3 ones (aspect::squarer), which is how a CRT is told here */
inline bool fillsToRefresh(int w, int h, double refreshHz) {
  return (refreshHz > 1.0 && refreshHz < 100.0) || (w > 0 && h > 0 && w >= h && w * 10 < h * 15);
}

/* The two clocks and the frames in hand. The source's frames are numbered as they arrive (0, 1, 2...). The engine holds a
   pair, (held - 1, held), with the flow between them; a frame that arrives while the picture is still inside that pair
   waits (`pending`) and is given to the engine (`promote`) when the picture reaches the pair's end. The picture's place is a
   number of source frames (4.25 = a quarter of the way from frame 4 to frame 5) that grows by refresh / interval at each
   refresh, and runs a frame and a half behind the newest arrival. Half a frame is the middle of the room there is: a real
   frame is only seen at a turn, up to a refresh after it came, so with less the picture would reach a frame that is not
   in hand yet (and stay on the last one: a refresh repeated), and with more the frame after next would come while one is
   still waiting. That room is half a frame less half a step each way, and it closes as the source nears the screen's
   rate: above 85 % of it there is nothing left, and the real frames are shown as they come (fills). Inside what is left
   of it, the picture is nudged so that a real frame falls ON a refresh whenever the two rates allow it (37.5 on 75: one
   real, one generated halfway; 60 on 75: one real in five). */
struct Filler {
  enum Kind { Nothing, Older, Newer, Between };
  struct Arrival {
    bool promote = false;   /* first, the pending frame to the engine: its place is needed */
    bool direct = false;    /* this frame goes straight to the engine (the first two); if not, it waits */
  };
  struct Turn {
    bool fresh = false;     /* this refresh had no frame yet: make it. False = show what there is */
    bool promote = false;   /* first, the pending frame to the engine */
    Kind kind = Nothing;    /* the pair's older frame as it is, the newer one as it is, or one generated at `t` */
    float t = 0.0f;
    double place = 0.0;     /* in source frames */
    long refresh = 0;       /* which refresh of the screen */
  };

  void reset() { *this = Filler(); }
  /* the source's rate is known and under the rate to fill to: there is something to fill */
  bool fills(double refreshHz) const { return newest >= 2 && interval > 1.0 / (kMostRate * std::max(1.0, refreshHz)); }
  double sourceInterval() const { return interval; }

  /* a real frame was taken at `now` */
  Arrival arrived(double now) {
    Arrival a;
    if (count > 0 && now - raw[(head + kRaw - 1) % kRaw] > 0.25) {   /* a pause: the beat starts again, the frames in hand stay */
      count = 0;
      beat = false;
    }
    raw[head] = now, head = (head + 1) % kRaw, count = std::min(count + 1, kRaw);
    if (count >= 2) {
      /* the interval, over all the arrivals remembered: each one is only seen at a turn, a refresh apart, and over thirty-two
         that error is a thirty-second; once they are all there, smoothed too, so that the picture's step does not tremble */
      const double measured = (now - raw[(head + kRaw - count) % kRaw]) / (double)(count - 1);
      interval = count < kRaw || interval <= 0.0 ? measured : interval + 0.03 * (measured - interval);
      const double predicted = arrival + interval, off = now - predicted;
      arrival = beat && std::fabs(off) < 0.75 * interval ? predicted + (count < kRaw ? 0.1 : 0.02) * off : now;
      beat = true;
    } else {
      arrival = now;
    }
    newest++;
    if (pending >= 0) a.promote = true, held = pending, pending = -1;
    if (held < 1) a.direct = true, held = newest;
    else pending = newest;
    return a;
  }

  /* a turn of the loop at `now`, on a screen of `refreshHz`. `every`: a frame for each refresh (1) or for one refresh in so
     many (2 = half the screen's rate, each frame staying two whole refreshes): the rates a fixed refresh can show evenly */
  Turn turn(double now, double refreshHz, int every = 1) {
    Turn r;
    const double period = 1.0 / std::max(1.0, refreshHz);
    every = std::max(1, every);
    if (!started || std::fabs(period - refresh) > 1e-9) started = true, refresh = period, origin = now, tick = -1;
    /* the refresh this turn draws: the turns come a refresh apart, give or take, and the frame is made for the refresh, not for
       the moment the turn happened to start at */
    const long k = std::lround((now - origin) / refresh);
    origin += 0.05 * (now - (double)k * refresh - origin);
    if (k <= tick || k % every != 0 || held < 1 || interval <= 0.0) return r;
    tick = k, r.fresh = true, r.refresh = k;
    const double at = origin + (double)k * refresh;
    const double step = (double)every * refresh / interval;
    const double wanted = (double)(newest - 1) - 0.5 + nudge + (at - arrival) / interval;
    /* forwards only; unless the two clocks came apart (the source stopped, or changed rate): then, where it should be */
    place = placed && wanted < place && place - wanted < 1.5 ? place : wanted;
    placed = true;
    if (pending >= 0 && place >= (double)held) r.promote = true, held = pending, pending = -1;
    /* inside the pair: before it, its older frame (the engine has nothing earlier); past it, its newer one (the next has not come) */
    const double within = std::max(0.0, std::min(1.0, place - (double)(held - 1)));
    place = (double)(held - 1) + within;
    r.place = place;
    /* the refresh nearest to a real frame, towards it: where the rates allow, it ends up on it */
    if (const double off = place - std::round(place); std::fabs(off) <= 0.5 * step) {
      const double most = 0.8 * std::max(0.0, 0.5 - 0.5 * step);
      nudge = std::max(-most, std::min(most, nudge - 0.1 * off));
    }
    r.kind = within < kSnap ? Older : within > 1.0 - kSnap ? Newer : Between;
    r.t = (float)within;
    return r;
  }

  long newest = -1;      /* the last frame that arrived */
  long held = -1;        /* the newer frame of the engine's pair */
  long pending = -1;     /* taken and not yet in the engine; -1 = none */

private:
  static constexpr int kRaw = 32;
  /* a real frame within this fraction of an interval of the refresh's moment is shown as it is: it is «the real one, due» */
  static constexpr double kSnap = 0.06;
  /* the fastest source that is filled, as a fraction of the screen's rate */
  static constexpr double kMostRate = 0.85;
  double raw[kRaw] = {};
  int head = 0, count = 0;
  bool beat = false, started = false, placed = false;
  double arrival = 0.0, interval = 0.0;   /* the newest frame's arrival, smoothed, and the source's interval */
  double origin = 0.0, refresh = 0.0;     /* the screen's refreshes: origin + k * refresh */
  long tick = -1;                         /* the last refresh a frame was made for */
  double place = 0.0, nudge = 0.0;
};

}  // namespace fgpacing
