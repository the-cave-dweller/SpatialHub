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
               itself and draws the slot due by the clock; a turn that comes late skips to the newest slot instead of
               queueing the old ones. (2.7.21) Each slot of a batch is presented when it comes due (mailboxMay), past the
               refresh where the multiplier asks for it: real frames x N a second. Anything else (the head, the mouse)
               is drawn once per refresh at most (nextTurn). (3.0.22) Over the refresh, the batch's frames go on the
               refresh's own grid (locked, below), so that the one the screen takes is always as old as its refresh.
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
                         (about a refresh less the turn's work and a margin). It is the one that was added: JustInTime,
                         below. The refresh's moment comes from VK_KHR_present_wait (the loop waits for its last picture
                         to be on screen, as VkWeave::acquireDesktopImage waits for the swapchain image before sampling the
                         desktop); the budget of a turn is measured, and the margin grows by itself when a refresh is
                         missed. It was written without the screens in front: its margin is to be tuned on them
                         (ODYSSEYVK_WEFT_JIT_MARGIN_MS, ODYSSEYVK_WEFT_JIT_LOG). */
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "weft_limit.h"
#if defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace fgpacing {

/* (2.7.5) Weft's highest multiplier (x5 and x6 since 2.7.5; MAKO FG's host stays at x4) */
inline constexpr int kWeftMost = 6;

enum class Present { Fifo, Mailbox };

struct Slot {
  double due = 0.0;   /* from when it is the one to show */
  int frame = -1;     /* which generated one of the batch (0 = the first); -1 = the real frame that closed the batch */
  bool before = false;   /* (2.7.21) of the batch before, carried until this one starts (carry) */
  float at = -1.0f;      /* (3.0.22) a locked plan's (locked()): the moment to generate, 0 to 1 between the real frames */
  long point = -1;       /* (3.0.22) and its point on the refresh's grid (gridIndex) */
};

/* Weft Latency: a FIFO game can receive its next original one refresh
   earlier than the fitted period. At e.g. 6.8 refreshes per x6 batch,
   rounding the last slot to refresh 6 means it loses to the new batch
   whenever that batch arrives on refresh 6. Fit the slots into the six
   expected turns, holding the real image for any spare turn. This only
   changes presentation deadlines. Motion samples stay at k / multiplier.
   Leave sparse and oversubscribed batches to their normal scheduler. */
inline double latencyInterval(double interval, int count, double hz) {
  const double slots = double(count) + 1.0;
  if (count >= 1 && count < kWeftMost && hz > 30.0 && interval >= slots / hz && interval < (slots + 1.0) / hz)
    return slots / hz;
  return interval;
}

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
   out of step with it: there the bare clock is right, and half a refresh ahead would jump over a batch's first frame.
   (2.7.5) A little more than half: 0.6. With x6 at 25 real frames on 165 Hz each frame is 1.1 refreshes from the one before,
   so the real one closing a batch falls at 5.5 refreshes, on the tie between two; half a refresh rounded it to the later
   one, which is the next batch's first turn whenever the real frames' arrival is taken a turn late, and it was never shown.
   SIMULATED (weft_test pacing): 19 real frames lost in 20 s with half a refresh, none with 0.6, and every other case the
   same picture for picture */
inline double lookAt(Present present, double now, double refreshHz, bool nearest) {
  return present == Present::Fifo && nearest && refreshHz > 30.0 ? now + 0.6 / refreshHz : now;
}

/* ShaderBeam by itself (FgVideo::vistaEn): no clock, each refresh of the group of a real frame has its slot by its place.
   On a CRT a frame out of its refresh is judder, so the group is counted in refreshes and nothing else */
inline size_t slotOfPlace(const std::vector<Slot> &slots, size_t place) { return std::min(place, slots.size() - 1); }

/* Mailbox: when the loop should turn again after drawing at `drawn`. Never before a refresh has passed (a picture drawn
   sooner would only replace one nobody saw), and never after the next slot is due plus that refresh */
inline double nextTurn(double drawn, double refreshHz) { return drawn + 1.0 / std::max(30.0, refreshHz); }

/* (2.7.21) Mailbox: whether a turn at `now` may present. Rodolfo: «Mailbox no debería ser sobre la cantidad normal de cuadros
   sin framegen?», «justo, creo que lo toparon». It was capped: nextTurn held every turn to one picture per refresh, so x6 at
   60 real frames presented 165 pictures a second on the Odyssey, not 360, and which slots made it depended on when each
   refresh fell. Mailbox is Weft's real frames times the multiplier, whatever the refresh: a slot of the batch that has just
   come due (`newFrame`) is presented at once, and the swapchain keeps the newest for the screen. Anything else waits for a
   refresh since the last picture, as before */
inline bool mailboxMay(double now, double drawn, double refreshHz, bool newFrame) {
  return drawn <= 0.0 || newFrame || now >= nextTurn(drawn, refreshHz);
}
/* (2.7.21) the next slot to come due after `at` (-1 = none): how long a Mailbox turn that drew nothing may nap, so that each
   slot is presented on its moment and the pictures keep their even spacing */
inline double nextDue(const std::vector<Slot> &slots, double at) {
  for (const Slot &slot : slots)
    if (slot.due > at) return slot.due;
  return -1.0;
}

// Absolute indices refer to six actual images per accepted pair, never
// a count of refreshes. A ring view can be recycled or replaced by a
// copy of the same original, so the view address is not a cursor.
struct SixPresentation {
  static constexpr int width = 6;
  long last = -1, pending = -1;
  double clock = -1, sampled = -1, queuedAt = -1, proposal = -1;
  double pitch = 0, candidatePitch = 0, next = -1;
  bool ready = false;
  double arrived = -1.0;
  int uneven = 0;

  void submitted() {
    if (!ready || pending < 0) return;
    last = pending;
    clock = proposal;
    pitch = candidatePitch;
    queuedAt = sampled;
    pending = -1;
  }

  // A new pair can be accepted just before an older pair's last turn.
  // Keep its unconsumed tail, bounded by one refresh of extra delay.
  // The two batches have separate storage. Never retain a third.
  std::vector<Slot> begin(const std::vector<Slot> &old, long batch, double now, double start, double interval, double hz) {
    const double period = 1.0 / hz;
    const long base = width * batch;
    // Keep the normal evenly spaced skips at a steady frame rate.
    // Only reserve intermediates if bursts exceed sampling jitter.
    const double gap = now - arrived;
    if (arrived < 0 || gap <= 0.0 || gap > .25) uneven = 0;
    else if (std::abs(gap-interval) > period+0.18*interval) uneven = 8;
    else if (uneven) --uneven;
    arrived = now;
    std::vector<Slot> fresh = plan(start, interval, width - 1);
    if (ready && last >= base-2*width && last < base-1 && old.size() >= width &&
        now >= queuedAt && now-queuedAt < 0.25) {
      const double step = interval / width;
      const int keep = int(std::min<long>(base-1-last, width));
      // Preserve the end time only if it hasn't already expired.
      for (int i = 1; i <= keep; ++i) {
        auto s = old[old.size()-i];
        s.due = start - i*step;
        if (s.before || s.due < now - period) break;
        s.before = true;
        fresh.insert(fresh.begin(), s);
      }
    }
    ready = true;
    pending = -1;
    return fresh;
  }

  size_t choose(const std::vector<Slot> &slots, long batch, double now, double hz,
                double interval, bool mailbox, bool variable) {
    const double period = 1.0 / hz;
    // At a matched cadence, ulps around one must not alternate between
    // repeating a slot and allowing a two-slot advance.
    const double raw = width * period / interval;
    const double nearest = std::round(raw);
    const double step = std::abs(raw - nearest) < 1e-8 ? nearest : raw;
    const long end = width * (batch + 1) - 1;
    const long first = end + 1 - long(slots.size());
    const bool live = queuedAt >= 0 && now >= queuedAt && now - queuedAt < 0.25;
    sampled = now;
    proposal = now;
    if (live && !mailbox && !variable && std::abs(period - pitch) <= period * 0.001) {
      // A long capture and a short following draw normally fill two
      // separate FIFO turns. Keep them apart without running ahead
      // during swapchain startup. A missed refresh resyncs immediately.
      const double expected = clock + period;
      if (std::abs(now - expected) < 1.1 * period)
        proposal = std::clamp(expected + 0.12*(now-expected), now-period*0.65, now+period*0.65);
    }
    candidatePitch = period;
    const double lead = std::min(0.5*period, (variable ? 0.2 : 0.5)*interval/width);
    const double look = proposal + lead;
    const long due = first + long(slotAt(slots, look));
    long want = due;
    if (live) {
      want = std::max(want, last);
      // FIFO and JIT have one turn per submission. Mailbox may poll
      // repeatedly before a refresh and must never consume a slot for it.
      const bool turn = !mailbox || now-queuedAt >= 0.65*period;
      if (turn && step >= 1.0) want = std::max(want, last+1);
      if (now-queuedAt < 1.8*period && due-last <= 1+std::ceil(step))
        want = std::min(want, last+long(std::ceil(step)));
    }
    // If the next capture is late, walk the remaining images in
    // order instead of exhausting them halfway through the gap.
    // A new pair can still catch up at once. Never slow Mailbox.
    if (uneven && live && !mailbox && !variable && step > 1.0 &&
        last > end-width && now-queuedAt < 1.85*period)
      want = std::min(want, last+1);
    // When there are more slots than turns, keep enough of this batch
    // for the expected remaining turns. Never move the cursor backwards.
    if (live && !mailbox && !variable && step > 1.0 && now >= arrived && now-arrived < interval) {
      const long remaining = std::clamp(long(std::ceil((interval - (now-arrived))*hz - 1e-7))-1L, 0L, long(width-1));
      want = std::min(want, std::max(last+1, end-remaining));
    }
    pending = std::clamp(want, first, end);
    const size_t i = size_t(pending-first);
    next = i+1 < slots.size() ? std::max(now, slots[i+1].due-lead) : -1.0;
    return i;
  }
};

/* ---- (3.0.22) Mailbox locked to the refresh ----
   Rodolfo: «en Mailbox se siente menos fluidez al mover cámara en NINJA GAIDEN que en FIFO», «en las columnas». FIFO and just in
   time can also generate beyond the display rate, so each refresh shows a frame made for its own
   moment. Mailbox presented the batch's frames on their own grid, interval / N apart (60 x6: every 2.78 ms), and the screen
   took the newest at each of ITS refreshes (every 6.06 ms): the frame on screen was 0 to 2.78 ms older than its refresh, by an
   amount that changed from one refresh to the next, so the steps between the pictures shown were 2 or 3 of the batch's (5.6 or
   8.3 ms of motion) where the refresh is 6.06. Columns sweeping across the screen show it as uneven steps.
   SIMULATED (weft_test smooth: bars panning at constant speed, the compositor latching the newest picture 2 ms before each
   refresh, the worst of eight phases): 60 x6 judder 0.20 and a step's deviation of 1.8 px at 9.1 px a refresh, against 0.03
   and 0.25 px filling in FIFO. The figures of each case are in the test's table.
   Locked: the batch's frames are put on a grid of the REFRESH, `classes` points to each refresh (pitch = refresh / classes),
   each generated for the moment of its own point. The grid has the refresh's period, so the point the compositor latches is of
   the same class at every refresh (the last class to land before its latch): the picture on screen is always the same time
   older than its refresh and the steps are all one refresh long, wherever the latch is. And it is still Mailbox: nothing waits
   for the screen and the newest picture replaces the one waiting. Real × N stays: `classes` is what the multiplier asks for
   rounded UP (60 x6 on 165 Hz: 2.18 → 3, a point every 2.02 ms), every point of the latched class is presented, and of the
   others as many as the batch has room for (N a real frame), so 360 pictures a second still go out. The latched class is
   learnt (LockWatch) from VK_KHR_present_wait; until then, and on a card that cannot say, the class kept is 0, which is right
   one time in `classes`, and the batches are still as even as the old ones at worst.
   The price is the frame at the end of the batch: a point does not fall on the real frame, so the picture runs a whole interval
   behind its real frame instead of interval × (N − 1) / N, and each batch starts on the source's beat (Cadence, smooth), which
   is what keeps the points' moments even when the game's frames are taken a turn late. SIMULATED: some 4 ms more than the old
   Mailbox at 60 x6, and still 5 ms under just in time and 8 under FIFO (filling runs 1.28 intervals behind, and FIFO queues). */
/* how many classes of points a refresh gets for `realFps` x `most` on a screen of `refreshHz` (0 = do not lock: real × N is
   under the refresh, a batch has fewer frames than refreshes, and there is nothing to keep even). `before`, the last answer: a
   rate near a whole number of refreshes keeps it, so that a source going round 82.5 x2 does not switch every batch. `drawMs`:
   what a picture takes the loop, the slow turns that take a real frame included (0 = not known): points closer than that would
   be drawn late, one after another, and the kept one with them (SIMULATED: 3.5 ms a present with three points a refresh, judder 0.48, worse than no lock), so there are never
   more classes than fit, even if real × N is then not reached (it was not before either: the loop cannot present faster) */
inline int lockedClasses(double realFps, int most, double refreshHz, int before = 0, double drawMs = 0.0) {
  if (realFps <= 1.0 || refreshHz <= 1.0 || most < 2) return 0;
  const double asked = realFps * (double)most / refreshHz;   /* pictures per refresh the multiplier asks for */
  if (asked < (before > 0 ? 1.0 : 1.03)) return 0;
  int classes = std::max(1, (int)std::ceil(asked - 0.05));
  if (before > 0 && std::abs(before - classes) == 1 && std::fabs(asked - std::round(asked)) < 0.1) classes = before;
  if (drawMs > 0.0) classes = std::min(classes, std::max(1, (int)std::floor(1000.0 / refreshHz / drawMs)));
  return std::min(classes, kWeftMost);
}
/* the point's number on the grid (origin + k × pitch) and its class (k mod classes) */
inline long gridIndex(double due, double pitch, double origin) { return std::lround((due - origin) / pitch); }
inline int gridClass(long index, int classes) { return classes > 0 ? (int)(((index % classes) + classes) % classes) : 0; }

/* The batch of a real frame taken at `start`, its source `interval` apart, on the grid origin + k × pitch: the points from `start`
   to `start + interval`, each with the moment it stands for, (point − start) / interval (0 = the real frame before, 1 = this
   one). A point within `snap` of 1 is the real frame itself, and the batch ends there. Every point of class `keep` is kept; of
   the others, as many as `room` (the pictures a batch may hold: the multiplier) allows, spread over the batch, the ones just
   before a kept point last (the loop would still be drawing them when the kept one is due). Generated frames are numbered in
   order; the real frame is -1 */
inline std::vector<Slot> locked(double start, double interval, int room, double pitch, double origin = 0.0, int classes = 1, int keep = 0,
                                double snap = 0.06) {
  std::vector<Slot> all;
  if (interval <= 0.0 || pitch <= 0.0 || room < 1) return all;
  classes = std::max(1, classes);
  std::vector<bool> must;
  for (long k = (long)std::ceil((start - origin) / pitch - 1e-9);; k++) {
    const double g = origin + (double)k * pitch;
    if (g > start + interval + 1e-9) break;
    const double at = std::max(0.0, (g - start) / interval);
    const bool real = at >= 1.0 - snap;
    all.push_back({g, real ? -1 : 0, false, real ? 1.0f : (float)at, k});
    must.push_back(gridClass(k, classes) == keep);
    if (real) break;
  }
  /* the others by priority: the class right after the kept one first, the one right before it last */
  std::vector<bool> chosen = must;
  int count = 0;
  for (bool m : must) count += m ? 1 : 0;
  for (int rank = 1; rank < classes && count < room; rank++) {
    std::vector<size_t> these;
    for (size_t i = 0; i < all.size(); i++)
      if (!chosen[i] && gridClass(all[i].point, classes) == (keep + rank) % classes) these.push_back(i);
    const int take = std::min((int)these.size(), room - count);
    /* spread: `take` of `these`, evenly */
    for (int j = 0; j < take; j++) chosen[these[(size_t)((double)(j + 0.5) * (double)these.size() / (double)take)]] = true;
    count += take;
  }
  std::vector<Slot> slots;
  for (size_t i = 0; i < all.size(); i++)
    if (chosen[i]) slots.push_back(all[i]);
  /* more kept points than room (a source slower than the rate it was locked for): the earliest go */
  while ((int)slots.size() > room) slots.erase(slots.begin());
  int i = 0;
  for (Slot &slot : slots)
    if (slot.frame >= 0) slot.frame = i++;
  return slots;
}
/* A locked plan starts at its first point, not at the real frame's beat: until then the batch before goes on (carry(old, now,
   lockedStart(...), plan)). Showing the first point at once, as slotAt does before a batch's first slot, would present it off
   the grid */
inline double lockedStart(const std::vector<Slot> &slots, double start) { return slots.empty() ? start : std::max(start, slots.front().due); }

/* Which class the compositor latches, and where the grid should sit against the latch. VK_KHR_present_wait says which pictures
   are done (shown, or replaced by a later one). Two refreshes are a whole refresh apart, so what is done between two looks less
   than a refresh apart is one refresh's, and the newest of it is the one shown. The latched class is the one that is shown
   EVERY time it was presented in the refresh (a later class shows only when it was presented and the latched one was not).
   A point of the kept class that lands on the latch itself makes it at some refreshes and misses it at others: a refresh
   with two of them, then one with none (SIMULATED: one phase in eight of the screen against the loop's clock gave judder 0.7,
   worse than no lock). The turn that takes a real frame does more than the others and presents its point later, so the
   phases clear of the latch can be a narrow band (MEASURED in NINJA GAIDEN 2: a present 3.3 ms, a turn with a real frame
   some 3 ms more; SIMULATED: three phases in eight bad). So the grid looks for its place: each kSeen refreshes counts the
   ones that went wrong, and while that is over kGood it tries the next of eight places (half a pitch, then quarters,
   eighths); after all eight it stays on the one that went best. Once settled, it looks again only when its count gets much
   worse (the screen or the loop changed) */
struct LockWatch {
  static constexpr int kIds = 256, kSeen = 64, kPlaces = 8;
  static constexpr double kSure = 0.92, kKeep = 0.97, kGood = 0.03, kWorse = 0.08;
  static constexpr int kWorseTimes = 1;

  /* the grid's place, as a fraction of the pitch: origin = offset × pitch */
  double offset() const { return kOffsets[place]; }
  /* the class kept in every batch: the latched one once it is known, 0 before */
  int keep() const { return latched; }
  bool known() const { return sure; }
  bool settled() const { return settledNow; }
  double badShare() const { return lastBad; }
  /* a picture was presented with this number; `index`: its point on the grid (-1: a redraw for the head or the menu) */
  void presented(uint64_t id, long index) {
    if (id != 0) ids[id % kIds] = {id, index};
  }
  /* a look found every picture up to `id` done, `gap` seconds after the look before, with the grid in `classes` classes.
     True: the grid moved (the next batches go on the new one) */
  bool done(uint64_t id, double gap, double period, int classes) {
    if (classes != lastClasses) restart(), forget(), lastClasses = classes;
    if (id <= last) return false;
    const bool counted = last != 0 && classes > 0 && gap > 0.0 && gap < 0.9 * period && id - last < (uint64_t)kIds;
    int in[kWeftMost] = {};
    long newest = -1;
    for (uint64_t i = last + 1; i <= id && counted; i++) {
      const Id &x = ids[i % kIds];
      if (x.id != i || x.index < 0) continue;
      in[gridClass(x.index, classes)]++, newest = x.index;
    }
    last = id;
    if (newest < 0) return false;
    const int shown = gridClass(newest, classes);
    for (int c = 0; c < classes; c++) {
      had[c] *= kKeep, won[c] *= kKeep;
      if (in[c]) had[c] += 1.0, won[c] += c == shown ? 1.0 : 0.0;
    }
    /* the kept class is presented at every refresh: one of its points to each refresh, or they straddle the latch (two in one
       refresh, then none). None alone is a point the batch had no room for, or a late frame: not the grid's fault. And once the
       latched class is known, a later class shown over it is the next class straddling the latch */
    bad += in[latched] >= 2 || (sure && in[latched] == 1 && shown != latched) ? 1 : 0;
    int best = latched;
    for (int c = 0; c < classes; c++)
      if (share(c) > share(best) + 0.02) best = c;
    if (best != latched) latched = best, groups = 0, bad = 0;   /* the edge is judged again for the new class */
    sure = share(latched) >= kSure;
    if (++groups < kSeen) return false;
    lastBad = (double)bad / (double)kSeen;
    groups = 0, bad = 0;
    if (settledNow) {
      /* much worse than when it settled: the screen or the loop changed, look again. (MEASURED in NINJA GAIDEN 2 with a loop
         whose turns take 3 to 7 ms: no place is clean there, and the grid kept moving; SIMULATED, holding a place longer did
         not help that case and hurt others) */
      worse = lastBad > std::max(2.0 * kGood, rates[place] + kWorse) ? worse + 1 : 0;
      if (worse < kWorseTimes) return false;
      forget();
    }
    rates[place] = lastBad;
    if (lastBad <= kGood) {
      settledNow = true;
      return false;
    }
    int next = -1;
    for (int i = 1; i <= kPlaces && next < 0; i++)
      if (rates[(place + i) % kPlaces] < 0.0) next = (place + i) % kPlaces;
    if (next < 0) {   /* all tried: the best */
      next = 0;
      for (int i = 1; i < kPlaces; i++)
        if (rates[i] < rates[next]) next = i;
      settledNow = true;
    }
    if (next == place) return false;
    place = next, moves++, restart();
    return true;
  }
  double share(int c) const { return had[c] >= 3.0 ? won[c] / had[c] : 0.0; }
  long moves = 0;

private:
  void restart() {
    for (int c = 0; c < kWeftMost; c++) had[c] = won[c] = 0.0;
    groups = 0, bad = 0, sure = false, latched = 0;
  }
  void forget() {
    for (double &r : rates) r = -1.0;
    settledNow = false, worse = 0;
  }
  /* in the order they are tried: each one as far as can be from those tried before it */
  static constexpr double kOffsets[kPlaces] = {0.0, 0.5, 0.25, 0.75, 0.125, 0.625, 0.375, 0.875};
  struct Id {
    uint64_t id = 0;
    long index = -1;
  } ids[kIds] = {};
  uint64_t last = 0;
  double had[kWeftMost] = {}, won[kWeftMost] = {};
  double rates[kPlaces] = {-1.0, -1.0, -1.0, -1.0, -1.0, -1.0, -1.0, -1.0};
  double lastBad = 0.0;
  int groups = 0, bad = 0, place = 0, latched = 0, lastClasses = 0, worse = 0;
  bool sure = false, settledNow = false;
};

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
      // Re-lock on a sustained change of source cadence. At 24 fps the
      // 32-frame average plus its low-pass filter can otherwise keep
      // predicting the previous 60 fps for several seconds. Two adjoining
      // windows must agree, so one late capture does not reset the clock.
      constexpr int span = 8;
      if (count == kRaw && interval > 0.0) {
        const double mid = raw[(head + kRaw - 1 - span) % kRaw];
        const double past = raw[(head + kRaw - 1 - 2 * span) % kRaw];
        const double recent = (now - mid) / span, previous = (mid - past) / span;
        const double changed = 0.14 * interval;
        if (std::abs(recent - previous) <= 0.12 * std::min(recent, previous) &&
            ((recent > interval + changed && previous > interval + changed) ||
             (recent < interval - changed && previous < interval - changed))) {
          count = span + 1;
          beat = false;
          nudge = 0;
        }
      }
      const double measured = (now - raw[(head + kRaw - count) % kRaw]) / (double)(count - 1);
      // A smaller rate shift (25 -> 24, for example) also needs to
      // settle before the accumulated phase error reaches an endpoint.
      // Keep smoothing individual display ticks and capture jitter.
      const double error = measured - interval;
      const bool shifted = std::abs(error) > std::max(0.012 * interval, 1.5 * refresh / (kRaw - 1));
      interval = count < kRaw || interval <= 0.0 ? measured : interval + (shifted ? 0.25 : 0.03) * error;
      const double predicted = arrival + interval, off = now - predicted;
      // Correct sustained drift smoothly. A single late sample on a
      // steady source must not visibly stretch the next display step.
      double correction = (count < kRaw ? 0.1 : 0.02) * off;
      if (count == kRaw && refresh > 0) {
        const double drift = std::abs(off) - (0.06 * interval + 0.75 * refresh);
        if (drift > 0) correction += std::copysign(std::min(0.10 * refresh, 0.3 * drift), off);
      }
      arrival = beat && std::fabs(off) < 0.75 * interval ? predicted + correction : now;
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
  // Only the FIFO viewer calls this after a successful submission.
  // A second poll without a present must not advance the video.
  void submitted() { queued = true; }
  // turn() rounds to the nearest refresh. Mailbox can wake at the
  // midpoint instead of rendering another copy while waiting for it.
  double nextFillDue() const {
    return started && tick >= 0 ? origin + (double(tick) + 0.5) * refresh : -1.0;
  }

  Turn turn(double now, double refreshHz, int every = 1, int ceiling = 0, bool mailbox = false, double targetHz = 0) {
    Turn r;
    const double period = 1.0 / std::max(1.0, refreshHz);
    every = std::max(1, every);
    if (!started || std::fabs(period - refresh) > 1e-9) started = true, refresh = period, origin = now, tick = -1;
    /* the refresh this turn draws: the turns come a refresh apart, give or take, and the frame is made for the refresh, not for
       the moment the turn happened to start at */
    long k = std::lround((now - origin) / refresh);
    if (!queued && tick >= 0 && now == lastPollAt) return r;
    lastPollAt = now;
    if (queued && tick >= 0) {
      // Capture and Neural finish at different offsets on alternate
      // turns. Consecutive FIFO submissions still have distinct slots.
      // Keep the next slot through sub-refresh jitter and re-lock on a
      // real gap. Never let queue startup run far ahead of wall time.
      const double error = (now - origin) / refresh - (tick + 1);
      if (error < 1.15) {
        k = tick + 1;
        if (error < -1.0) origin = now - (k - 1) * refresh;
      }
    }
    queued = false;
    // Early polls of an already selected slot must not move the grid.
    if (k <= tick) return r;
    // A nonblocking Mailbox poll intentionally aims at the start of
    // its window. Following that early poll would speed up the clock.
    if (!mailbox) origin += 0.05 * (now - (double)k * refresh - origin);
    if (held < 1 || interval <= 0.0) return r;
    // A held picture also occupies one FIFO turn. Count that turn
    // without generating anything until the next selected refresh.
    const long previousTick = tick;
    tick = k;
    if (k % every != 0) return r;
    // Spend only one output slot per target interval. Use the real refresh
    // grid for FIFO holds, even for fractional ratios like 120 on 164.975.
    const bool limited = every == 1 && targetHz >= 1 && targetHz < refreshHz;
    if (limited && previousTick >= 0 &&
        std::floor(previousTick * targetHz / refreshHz) == std::floor(k * targetHz / refreshHz)) return r;
    r.fresh = true, r.refresh = k;
    const double at = origin + (double)k * refresh;
    const double step = (limited ? 1.0/targetHz : double(every)*refresh) / interval;
    if (limited && step >= 1.0) {
      // At or above the requested rate sample the latest original. The
      // source keeps running and no interpolation is needed.
      if (pending >= 0) r.promote = true, held = pending, pending = -1;
      placed = true;
      place = r.place = double(held);
      r.kind = Newer;
      r.t = 1.f;
      return r;
    }
    /* half a frame behind, or less where the source is slow against the screen: the room starts at half a step (see above), and a
       tenth of a frame over that is kept. It is delay taken off a CRT, which is why a CRT was not given FIFO before */
    const double behind = std::min(0.5, 0.5 * step + 0.1);
    double wanted = (double)(newest - 1) - behind + nudge + (at - arrival) / interval;
    // For a slow source respect the selected ceiling. An exact fraction
    // (e.g. 1/2 for 60 x2) repeats until its next slot. Above that rate
    // interpolate directly at display time (60 -> 165 needs 2.75x).
    if (ceiling >= 2 && step * ceiling < 1.0)
      wanted = std::round(wanted * ceiling) / ceiling;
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
      const double most = 0.8 * std::max(0.0, behind - 0.5 * step);
      nudge = std::max(-most, std::min(most, nudge - 0.1 * off));
    }
    // Do not snap several refreshes onto one endpoint at 240-540 Hz.
    const double snap = std::min(kSnap, 0.48 * step);
    r.kind = within < snap ? Older : within > 1.0 - snap ? Newer : Between;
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
  bool beat = false, started = false, placed = false, queued = false;
  double arrival = 0.0, interval = 0.0;   /* the newest frame's arrival, smoothed, and the source's interval */
  double origin = 0.0, refresh = 0.0;     /* the screen's refreshes: origin + k * refresh */
  long tick = -1;                         /* last occupied refresh, including holds */
  double lastPollAt = -1.0;
  double place = 0.0, nudge = 0.0;
};

// At an endpoint the ring receives a copy, even when the clock's continuous
// position differs slightly from the integer. Both sides of a promotion agree.
inline double fillPicture(const Filler::Turn &turn, long held) {
  return turn.kind == Filler::Older ? double(held - 1) : turn.kind == Filler::Newer ? double(held) : turn.place;
}


/* ---- just in time, over FIFO ----
   Each turn of the loop: the last picture presented is waited for (its refresh has just happened: `shown`), then the turn
   sleeps (`wait`) so that its work ends a margin before the next refresh, and only then takes the real frame, the head and
   the slot. The work of a turn is measured from `begin` to `end` (taking the frame, Weft, the weave and the present call):
   the budget is the larger of its running mean and the 95th percentile of the last 64 turns. A picture aimed at a refresh
   that shows up later than it missed it: the screen repeated the one before, and the margin grows by half; while nothing
   is missed it comes down very slowly to its floor. A margin given by hand stays where it was put.

   (2.6.31) When the work does not fit. Rodolfo: «el generador de cuadros nativo al tomar foco perdía el rendimiento», «no
   solo just in time iba lento». MEASURED in his log of 6 Dec 2026 (Weft x2 over a game at 35 frames, 165 Hz): the turns that
   took a real frame lasted 8 to 12 ms, more than the 6.06 ms of a refresh, so the budget (their 95th percentile) was 8.6 ms
   and the margin, grown by the misses, stood at its cap of one refresh. With that lead of 14.7 ms the turn aimed three
   refreshes ahead and slept towards it, EVERY turn, the light ones too: the viewer showed 40 pictures a second on a
   165 Hz screen, 5406 of 8297 of them counted as late, and each one was logged.
   A turn is only worth holding back while its work fits in one refresh. So now:
     - the refresh aimed at is the first one the WORK can reach, and the margin only moves the start earlier, down to «at
       once». Before, a margin that did not fit before that refresh sent the turn to the one after: a single long turn
       (the margin grows by half) left a 165 Hz screen at 82 pictures a second for some ten seconds, until it came down;
     - when the work alone takes the refresh, the turn goes at once and aims at nothing. If that lasts (kOver turns in a
       row), or the pictures are late even when started at once, it has stood down, said once (changed): the caller then
       stops waiting for each picture to be on screen before the next turn, which is plain FIFO (pictures queue in the
       swapchain, so a slow picture does not hold the turn after it), and gives `end` the turn's work without the present
       call, which waits for room there. That wait was the worst of it: with the card full, a picture took over a refresh
       to get to the screen after the turn ended, each turn waited for it, and by then every turn had a real frame to
       take: one picture every FOUR refreshes (24.2 ms between the log's lines), all of them late.
       It comes back when the work has taken less than kBack of a refresh for `hold` seconds, with the margin it starts
       with, and `hold` doubles each time it has to stand down again soon after.

   (2.7.x) The compositor's own refresh. Rodolfo: «no noto diferencia alguna presionando entre Mailbox, FIFO, las 3 opciones».
   MEASURED on 6 Dec 2026 (Raji, Weft x2 to x4, 165 Hz, KWin): just in time stood down within a second, every time, «its
   pictures reach the screen a refresh late even when the turn starts at once», 51 of 53 refreshes counted as missed. Under a
   compositor VK_KHR_present_wait says a picture is on screen a whole refresh after the one it was latched for (KWin composes
   it at one refresh and scans it out at the next), always. That is not a miss: no refresh is repeated. So the delay the
   screen always adds is learned (`lag`, in whole refreshes: the least of the last kLagSeen pictures' delays once the lowest
   quarter of them is left out, so at least three in four took that long or longer; MEASURED, mostly two refreshes with
   some at one, and the least of them flapped between both and stood it down), a picture is missed only when it comes later
   than that, and the caller waits for the picture `lag` presents back (behind()) instead of the last one, which held every
   turn a refresh more and gave one picture every two refreshes. Each picture's aim is kept by its present number (end), so
   the one waited for is judged against its own.
   (3.6.30) Why a low place and not what most pictures come within. A delay is measured against the turn's aim, and a `lag`
   one refresh too long makes the caller wait for an older picture, so one more picture queues and every picture then comes
   a refresh later than its aim: the longer delay measures itself and never comes down. A `lag` too short mends itself (the
   turns are held a refresh more, their pictures all measure the true delay, and the place moves up). MEASURED in
   `weft_test pacing` with the place moved by hand to three quarters of the way up: with every picture one refresh late on
   75 Hz it settled at two (the inputs 31.1 ms old on screen, against 18.8 ms), with every picture two late at three (44.5
   against 33.7 ms), and on 165 Hz with one picture in ten at one refresh and the rest at two, at 2.7 (21.9 against 17.7 ms).
   What the low place costs is in the same test: when the screen's delay goes between one and two in runs of a dozen
   pictures and more than a quarter are at one, the ones at two count as misses and it stands down (two or three times in
   32 s, a fifth to four fifths of that time in plain FIFO). */
struct JustInTime {
  static constexpr int kTurns = 64;
  static constexpr double kFloor = 0.0008;   /* the least margin, in seconds */
  static constexpr int kOver = 16;           /* so many turns in a row that do not fit: it stands down */
  static constexpr double kBack = 0.7;       /* it comes back when the work takes less than this of a refresh */
  static constexpr double kHold = 2.0;       /* for this long, in seconds; doubled (up to kHoldMost) when it stands down again within kSoon */
  static constexpr double kHoldMost = 64.0, kSoon = 30.0;

  void reset() { *this = JustInTime(); }
  /* a margin by hand, in seconds (negative = by itself again) */
  void force(double seconds) { forced = seconds; }

  /* the picture with present number `id` reached the screen at `at`, on a screen of this period. True = it missed the refresh it
     was aimed at (later than the delay this screen always adds). Without an id (0), the last turn's aim */
  bool shown(double at, double period, uint64_t id = 0) {
    unknowns = 0;
    bool missed = false;
    if (id != 0) {
      const Aim &a = aims[id % kAims];
      target = a.id == id ? a.target : 0.0;
    }
    if (target > 0.0) {   /* the whole refreshes it came after its aim; what most of the last ones came by is the screen's own delay */
      const int late = (int)std::max(0.0, std::floor((at - target) / period + 0.5));
      seen[seenHead] = std::min(late, kMostLag), seenHead = (seenHead + 1) % kLagSeen, seenCount = std::min(seenCount + 1, kLagSeen);
      int sorted[kLagSeen] = {};   /* zeroed: GCC cannot see seenCount >= 1 here */
      std::copy(seen, seen + seenCount, sorted);
      std::sort(sorted, sorted + seenCount);
      lag = sorted[seenCount / 4];   /* the lowest quarter left out: see above for why not a higher place */
    }
    if (target > 0.0 && at > target + lag * period + 0.5 * period) {
      missed = true, misses++;
      if (forced < 0.0) margin = std::min(period, margin * 1.5 + 0.0003);
      lateRow = lastWait <= 0.0 ? lateRow + 1 : 0;   /* (2.6.31) late without having been held back: no margin can mend that */
    } else if (target > 0.0) {
      if (forced < 0.0) margin = std::max(kFloor, margin - 0.0005 * (margin - kFloor));
      lateRow = 0;
    }
    /* the refreshes: `origin` plus whole periods. The moment comes a little late and never early, so it is followed gently */
    if (!phased || std::fabs(period - lastPeriod) > 1e-9) origin = at, phased = true, lastPeriod = period;
    else {
      const double off = at - origin - std::round((at - origin) / period) * period;
      origin += std::round((at - origin) / period) * period + 0.1 * off;
    }
    target = 0.0, aimed++;
    return missed;
  }
  /* the wait for the last picture gave nothing (no such extension at work, or it timed out) */
  void unknown() { unknowns++, target = 0.0; }
  /* (3.6.30) a picture was waited for and came, without being judged (the trial's wait while stood down: vkview.cpp) */
  void known() { unknowns = 0; }
  /* so many in a row: this screen does not say when it shows a picture, and the pace goes back to plain FIFO */
  bool failed() const { return unknowns >= 40; }

  /* how long to sleep now, at the top of the turn, before its work */
  double wait(double now, double period) {
    if (margin <= 0.0) margin = startMargin(period);
    target = 0.0;
    if (!phased || count < 8) return lastWait = 0.0;   /* nothing is held back until the screen's beat and the turn's work are known */
    const double work = budget();
    if (down) {
      if (work + kFloor >= kBack * period) calmSince = now;
      if (now - calmSince < hold) return lastWait = 0.0;
      /* back: this turn still goes at once, and the screen's beat is taken again from the next picture shown */
      down = false, change = -1, over = 0, lateRow = 0, upSince = now, phased = false;
      if (forced < 0.0) margin = startMargin(period);
      return lastWait = 0.0;
    }
    if (work + kFloor >= period || lateRow >= kOver) {
      /* the work alone takes the refresh (or its pictures are late even started at once): this turn goes now and aims at
         nothing. If it goes on, it has stood down */
      if (++over >= kOver || lateRow >= kOver) {
        hold = now - upSince < kSoon ? std::min(kHoldMost, hold * 2.0) : kHold;
        down = true, change = +1, calmSince = now, stoodDown++, late = lateRow >= kOver;
      }
      return lastWait = 0.0;
    }
    over = 0;
    /* the first refresh this turn's work can reach, and the latest start that still leaves the margin before it. A margin
       that does not fit there is a turn that starts at once: it never lets a refresh go by to have its margin */
    const double refresh = origin + std::ceil((now + work + kFloor - origin) / period) * period;
    target = refresh;
    lastWait = std::max(0.0, std::min(period, refresh - work - (forced >= 0.0 ? forced : margin) - now));
    return lastWait;
  }
  /* (2.6.31) the work does not fit in a refresh and the turns go as in plain FIFO, until it fits again */
  bool standingDown() const { return down; }
  /* once per turn: +1 it has just stood down · -1 it is back · 0 neither */
  int changed() {
    const int c = change;
    change = 0;
    return c;
  }
  double holdNow() const { return hold; }
  /* why it stood down: its pictures were late though the work fitted (the way to the screen takes the refresh), or the work did not fit */
  bool downForLate() const { return late; }
  void begin(double now) { started = now; }
  /* `id`: the present number of the picture this turn presented (0 = none), whose aim is kept for when it is shown. (2.7.5)
     `real`: the turn took a real frame, to say apart what those turns take (highOf) */
  void end(double now, uint64_t id = 0, bool real = false) {
    if (id != 0 && id != lastAim) aims[id % kAims] = {id, target}, lastAim = id;   /* a turn that presented nothing keeps the aim before */
    if (started <= 0.0) return;
    const double took = std::max(0.0, now - started);
    started = 0.0;
    mean = count == 0 ? took : mean + 0.1 * (took - mean);
    recent[head] = took, head = (head + 1) % kTurns, count = std::min(count + 1, kTurns);
    Kind &k = kinds[real ? 1 : 0];
    k.recent[k.head] = took, k.head = (k.head + 1) % kTurns, k.count = std::min(k.count + 1, kTurns);
  }
  /* (2.7.5) the 95th percentile of the last turns that took a real frame (true) or did not. MEASURED over a video on 6 Dec 2026
     (Weft x4, neural pass and effects, 165 Hz): it stood down with a turn of 5.3 to 9.1 ms, and came back with 1.2 to 2.2 ms;
     a real frame comes in one turn of four to seven, so the 95th percentile of all of them is those turns' */
  double highOf(bool real) const {
    const Kind &k = kinds[real ? 1 : 0];
    if (k.count == 0) return 0.0;
    double sorted[kTurns];
    std::copy(k.recent, k.recent + k.count, sorted);
    std::sort(sorted, sorted + k.count);
    return sorted[std::min(k.count - 1, (k.count * 95) / 100)];
  }
  double high() const {   /* the 95th percentile of the turns remembered */
    if (count == 0) return 0.0;
    double sorted[kTurns];
    std::copy(recent, recent + count, sorted);
    std::sort(sorted, sorted + count);
    return sorted[std::min(count - 1, (count * 95) / 100)];
  }
  double budget() const { return std::max(mean, high()); }
  /* how many presents back the caller waits for: the screen's own delay, in whole refreshes */
  int behind() const { return lag; }
  double marginNow() const { return forced >= 0.0 ? forced : margin; }

  double mean = 0.0, margin = 0.0, forced = -1.0, lastWait = 0.0;
  long misses = 0, aimed = 0, stoodDown = 0;

private:
  static double startMargin(double period) { return std::max(0.0025, 0.3 * period); }
  static constexpr int kLagSeen = 32, kMostLag = 3, kAims = 8;
  struct Aim {
    uint64_t id = 0;
    double target = 0.0;
  };
  Aim aims[kAims] = {};
  uint64_t lastAim = 0;
  int seen[kLagSeen] = {}, seenHead = 0, seenCount = 0, lag = 0;   /* the delays seen, in refreshes, and the screen's own */
  double recent[kTurns] = {};
  int head = 0, count = 0, unknowns = 0, over = 0, lateRow = 0, change = 0;
  struct Kind {
    double recent[kTurns] = {};
    int head = 0, count = 0;
  } kinds[2];
  bool phased = false, down = false, late = false;
  double origin = 0.0, lastPeriod = 0.0, target = 0.0, started = 0.0;
  double hold = kHold, calmSince = 0.0, upSince = -1e9;
};

/* ---- (2.6.31) the pictures shown, for the FPS box's «En pantalla» ----
   Rodolfo: «32+32 no suman 96 fps, está mal el counter». A picture is counted when what is given to draw is another one than
   before: a generated frame, or the real one that closes its batch (no view, with a new source). The frame HELD while a
   batch's flow comes from the other card (fgvideo.h) is not another picture: it is the real frame already on screen, given
   again, and counting it made three of every real frame's two (96 for 32 real and 32 generated).
   (2.7.x) But only when that real frame WAS on screen. Rodolfo: «el cuadro de arriba otra vez anda mal, es como la mitad de lo
   que debía». MEASURED in Raji on 6 Dec 2026 (72 real frames, Weft x3 with its flow on the RTX 5080, 5.1 ms away): each batch
   waits for its flow, the turns meanwhile show the held frame, and the next real frame comes before the batch reaches its own
   real one at the end. So the held frame is the ONLY time each real frame is seen, and not counting it left «llegan 86–89»
   where 72 real and some 76 generated reached the screen. The held frame is the real one before: it is counted as that
   real frame, once, when what was on screen before it was a generated one */
struct ShownCount {
  long shown = 0;
  long generated = 0;   /* (2.7.x) of them, the generated ones */
  /* one turn's picture: `view` what is drawn (null = the real frame), `newSource` a real frame was taken in this turn, `held`
     the view is the held frame (the real frame before, given again while a flow comes) */
  void turn(const void *view, bool newSource, bool held, bool copiedOriginal = false) {
    identified = false;
    const void *picture = held ? nullptr : view;
    if (picture != before || (newSource && !picture && !held)) shown++, generated += picture != nullptr && !copiedOriginal;
    before = picture;
  }

  // A held view can be reused for several real frames. Compare
  // capture and interpolation IDs instead of Vulkan handles when known.
  bool selected(uint64_t sequence, uint64_t batch, unsigned position, bool made) {
    if (made ? !batch : !sequence) return false;
    if (!identified || sequence != lastSource || batch != lastBatch || position != lastPosition || made != lastMade) {
      ++shown;
      generated += made;
    }
    identified = true;
    lastSource = sequence; lastBatch = batch; lastPosition = position; lastMade = made;
    return true;
  }

private:
  uint64_t lastSource = 0, lastBatch = 0;
  unsigned lastPosition = 0;
  bool lastMade = false, identified = false;
  const void *before = nullptr;
};

/* ---- (2.7.5) over a video, a real frame that is the same picture as the one before ----
   Rodolfo: «just in time frames sometimes have slight cuts; it's also being miscalculated». MEASURED in his log of 6 Dec 2026
   (a YouTube video at 3840x2160 in the browser, Weft x4, 165 Hz, just in time): the capture takes as new every buffer with
   damage, and those came at 24 to 131 a second from a video whose 5 s counts in batches sat on 24.0 (the browser, the cursor
   and the player's controls draw over the same picture). So x4 at «39 real frames» was 156 pictures and was capped to fill the
   refresh, the next look found 24 and went back to batches: in 25 minutes Weft was closed and opened again 161 times for it,
   each time a turn of 35 to 65 ms («[vuelta] a turn of 41.3 ms: 41.2 of them in taking the frame and the generated ones»), and
   just in time measured those turns and stood down. A repeated picture taken as real is also a stretch (a batch, or a pair to
   fill between) where nothing moves, and then one that moves twice as far: uneven steps.
   So over a video FgVideo reads back a sample of each frame's rows and compares them with the frame before (samePicture); a
   frame that is the same picture is not a real frame: not counted, not given to Weft. It is the same when almost none of the
   sampled pixels changed: the cursor crossing a sampled row changes a few dozen of them, a video frame where only a mouth
   moves changes hundreds. `tolerance` is per channel, out of 255; `share` the part of the pixels that may change */
inline bool samePicture(const uint8_t *a, const uint8_t *b, size_t pixels, int tolerance = 3, double share = 1.0 / 2000.0) {
  if (!a || !b || pixels == 0) return false;
  const size_t most = (size_t)((double)pixels * share);
  size_t changed = 0;
#if defined(__SSE2__)
  // Probed rows are often identical except for a cursor. Count changed
  // RGB pixels in small blocks, keeping the early exit on moving video.
  // Saturating subtraction in both directions gives the unsigned distance
  // per byte. After removing the tolerance and alpha, a positive word
  // corresponds to exactly one changed pixel, regardless of channel order.
  if (tolerance >= 0 && tolerance <= 255) {
    const __m128i limit = _mm_set1_epi8(static_cast<char>(tolerance));
    const __m128i rgb = _mm_set1_epi32(0x00ffffff);
    constexpr size_t block = 64;
    for (; pixels >= block; pixels -= block, a += 4 * block, b += 4 * block) {
      if (std::memcmp(a, b, 4 * block) == 0) continue;
      __m128i count = _mm_setzero_si128();
      for (size_t j = 0; j < 4 * block; j += 16) {
        const auto x = _mm_loadu_si128(reinterpret_cast<const __m128i *>(a + j));
        const auto y = _mm_loadu_si128(reinterpret_cast<const __m128i *>(b + j));
        const auto delta = _mm_or_si128(_mm_subs_epu8(x, y), _mm_subs_epu8(y, x));
        const auto excess = _mm_and_si128(_mm_subs_epu8(delta, limit), rgb);
        count = _mm_sub_epi32(count, _mm_cmpgt_epi32(excess, _mm_setzero_si128()));
      }
      count = _mm_add_epi32(count, _mm_srli_si128(count, 8));
      count = _mm_add_epi32(count, _mm_srli_si128(count, 4));
      changed += _mm_cvtsi128_si32(count);
      if (changed > most) return false;
    }
  }
#endif
  for (size_t i = 0; i < pixels; i++, a += 4, b += 4)
    if (std::abs((int)a[0] - (int)b[0]) > tolerance || std::abs((int)a[1] - (int)b[1]) > tolerance || std::abs((int)a[2] - (int)b[2]) > tolerance)
      if (++changed > most) return false;
  return true;
}

/* ---- (2.7.21) the source's pace, and when each batch starts ----
   (2.7.5) took the MEDIAN of the last nine intervals between distinct frames, so that a picture that stood still did not
   stretch the batches. Rodolfo's log of 6 Dec 2026 (a 24 fps YouTube video in Firefox, captured as a window, Weft x6 on
   165 Hz): «25.8 real frames came (of 35.4 that arrived; 9.8 were the same picture again)». The window's buffers come at
   about 35 a second, so each of the video's frames is seen 1 or 2 buffers after the one before: 28.6 ms or 57.1 ms, and
   more than half of them are the short one. The median was 1/35 s, the batches were planned for 28.6 ms, and each real
   frame then stood still until the next came: judder, not ghosting. And even with the right interval, a batch that starts
   when its frame is TAKEN starts up to one buffer (28.6 ms, four of x6's steps) early or late, so the batch before is cut
   short or its real frame held.
   Now, over the distinct frames:
     - the interval is the slope of the last kN frames' moments against their numbers (least squares, a second or so),
       which is the source's own rate however its frames fall on the capture's buffers; a pause (kPause) starts it again,
       and when the last kRecent alone give a slope kChange away from it the rate changed, and only they are kept (a video
       that goes from 24 to 60, a game that drops to 40);
     - each batch starts on a beat of that interval (`taken` returns when): the batch before plus one interval, pulled a
       little (kPull) towards the frame's arrival so the delay does not grow, never before the frame is taken and never more
       than kLead of an interval after it. A frame that comes later than its beat starts its batch at once, and the beat
       goes on from there. So the batches follow one another an interval apart and their frames are evenly spaced, the
       capture's beat is taken out, and the picture runs as far behind as the latest buffers;
     - a frame that comes more than half an interval past its beat, once the beat is steady, is a frame the source dropped
       (or several): it is numbered as so many frames later, so a drop does not stretch the estimate.
   `smooth` off (a game, ShaderBeam's moments): the beat is not used and each batch starts when its frame is taken, as
   before; the interval is measured the same */
struct Cadence {
  bool smooth = true;
  bool inferMissed = true;

  /* a distinct frame taken at `now`: learnt from, and the moment its batch starts (`now` or later) */
  double taken(double now) {
    if (count == 0 || now - at[(head + kN - 1) % kN] >= kPause || now <= at[(head + kN - 1) % kN]) {
      count = 0, steady = 0, beat = now, index = 0.0;
      push(now);
      return now;
    }
    const double before = interval(0.0);
    int frames = 1;
    if (inferMissed && before > 0.0 && steady >= kSteady && now - (beat + before) > 0.5 * before)
      frames = (int)std::max(1L, std::min((long)kMostMissed, std::lround((now - beat) / before)));
    missed += frames - 1, index += (double)frames;
    push(now);
    if (count > kRecent + 2) {   /* the rate changed: only the latest are kept */
      const double recent = slope(kRecent), all = slope(count);
      if (recent > 0.0 && all > 0.0 && std::fabs(recent - all) > kChange * all) count = kRecent, changes++;
    }
    const double interval = this->interval(0.0);
    if (!smooth || interval <= 0.0 || now < beat) {   /* not known yet, or the batch before had not even started: from now */
      steady = 0, beat = now;
      return now;
    }
    const double due = beat + (double)frames * interval;
    if (now >= due) beat = now, steady = frames > 1 ? 0 : steady + 1;
    else beat = std::min(due - kPull * (due - now), now + kLead * interval), steady++;
    return beat;
  }
  double interval(double fallback) const {
    const double s = count >= kLock ? slope(count) : 0.0;
    return s > 0.0 ? s : fallback;
  }
  void reset() {
    const bool keep = smooth;
    *this = Cadence();
    smooth = keep;
  }
  long missed = 0, changes = 0;   /* frames the source dropped, and changes of rate (for the test) */

  static constexpr int kN = 32, kRecent = 8, kLock = 3, kSteady = 4, kMostMissed = 6;
  static constexpr double kPause = 0.25, kPull = 0.05, kLead = 0.75, kChange = 0.15;

private:
  void push(double now) { at[head] = now, number[head] = index, head = (head + 1) % kN, count = std::min(count + 1, kN); }
  /* the least-squares interval over the last `n` frames: their moments against their numbers. The ends' own jitter weighs
     less than in (last - first) / n, and a dropped frame keeps its number */
  double slope(int n) const {
    n = std::min(n, count);
    if (n < 2) return 0.0;
    double sx = 0.0, sy = 0.0;
    for (int i = 0; i < n; i++) {
      const int k = (head + kN - 1 - i) % kN;
      sx += number[k], sy += at[k] - at[(head + kN - 1) % kN];
    }
    const double mx = sx / n, my = sy / n;
    double sxy = 0.0, sxx = 0.0;
    for (int i = 0; i < n; i++) {
      const int k = (head + kN - 1 - i) % kN;
      const double dx = number[k] - mx;
      sxy += dx * (at[k] - at[(head + kN - 1) % kN] - my), sxx += dx * dx;
    }
    return sxx > 0.0 ? sxy / sxx : 0.0;
  }
  double at[kN] = {}, number[kN] = {};
  int head = 0, count = 0, steady = 0;
  double index = 0.0, beat = -1.0;
};

/* (2.7.21) The new batch starts at `start`, later than `now`: until then the batch before goes on. Its slots from the one on
   screen at `now` to `start` are kept in front of the new ones, marked `before` (FgVideo shows them from the batch before's
   images: its generated frames, still in the ring, and its real frame, copied aside). Slots that were already the batch
   before's are not carried twice */
inline std::vector<Slot> carry(const std::vector<Slot> &old, double now, double start, std::vector<Slot> fresh) {
  if (start <= now || old.empty() || fresh.empty()) return fresh;
  std::vector<Slot> kept;
  for (size_t i = slotAt(old, now); i < old.size(); i++)
    if (!old[i].before && old[i].due < start) kept.push_back(old[i]), kept.back().before = true;
  kept.insert(kept.end(), fresh.begin(), fresh.end());
  return kept;
}

/* ---- (3.0.12) ADAPTIVE: the multiplier picked per moment to reach a target rate ----
   Rodolfo asked to learn from lsfg-vk-experimental's adaptive scheduler (eugeniosegala/lsfg-vk-experimental, commit 93323a4,
   «refactor: extract deterministic adaptive scheduler»). Only its ideas were taken (it is GPL-3.0): docs/WEFT-ADAPTIVE.md says
   which and why. The «Adaptativo» output target: the user's multiplier is the ceiling, the target is the screen's refresh (or
   a rate given), and each real frame's batch gets as many generated frames as that moment needs. A pure policy: every moment
   comes in through taken(), nothing reads a clock, so a recorded trace replays the same decisions (weft_test adaptive).
     - Warm-up: after opening and after a long discontinuity (kPause: a menu, a focus change, a loading screen) the first
       kWarm real frames are shown as they are. Weft keeps analysing them, so its history is whole again before anything is
       generated from it, and the rate is learnt anew (the old one belongs to another scene). After a discontinuity the
       multiplier starts again from real frames and ramps up: the conservative recovery.
     - The rate: the mean of the last kN intervals that look like the source's own. An interval under kBurst of it is a
       fast-present burst (frames the game had queued, a capture catching up): not a rate, and nothing is generated between
       two frames a millisecond apart. One over kHitch of it and under kPause is a hitch: the frame after it is shown real
       (generating across 150 ms of motion makes mostly wrong pictures), the multiplier is kept and the next frame resumes
       it: the short recovery. kRelearn such intervals in a row are not hitches but a new rate, which is learnt again.
     - The multiplier: real frames only when the source already reaches the target (with a hysteresis band); in FIFO and just
       in time, when the refresh is near a whole multiple of the source (kSmooth), that multiple («smooth cadence»: every
       frame its own refresh, the real ones shown as real); otherwise the least that reaches the target, never more pictures
       than the refresh holds and never over the ceiling. In Mailbox (real × N, uncapped) the least that reaches the target.
       A new choice is validated over kValidateUp (going up, one step at a time: a ramp) or kValidateDown frames.
     - Load probes: a step up costs GPU time, and on the game's own card it can take real frames away from it. If within
       kProbe seconds of a step up the source fell by more than kProbeDrop, the step is undone and no step up is tried for
       kCooldown seconds. */
struct Adaptive {
  static constexpr int kN = 16, kWarm = 3, kRelearn = 4, kValidateUp = 8, kValidateDown = 4, kShare = 1024;
  static constexpr double kPause = 0.25, kHitch = 2.5, kBurst = 0.35, kAbove = 0.97, kBelow = 0.92, kSmooth = 0.06;
  static constexpr double kProbe = 1.0, kProbeDrop = 0.08, kCooldown = 10.0, kShareSeconds = 2.0;

  /* everything learnt is forgotten; what configure() said stays */
  void reset() {
    const double t = target, r = refresh;
    const int c = ceiling;
    const Present p = present;
    *this = Adaptive();
    target = t, refresh = r, ceiling = c, present = p;
  }
  /* the target rate (the refresh if 0), the user's multiplier as the ceiling, how the viewer presents, the screen's refresh */
  void configure(double targetHz, int ceilingMult, Present how, double refreshHz) {
    refresh = refreshHz > 1.0 ? refreshHz : 60.0;
    target = targetHz > 1.0 ? targetHz : refresh;
    ceiling = std::max(1, std::min(kWeftMost, ceilingMult));
    present = how;
    if (validated > ceiling) validated = ceiling;
  }

  /* a distinct real frame at `now`: how many frames to generate in the batch it closes (0 = shown real) */
  int taken(double now) {
    const int n = std::max(0, std::min(ceiling - 1, decide(now)));
    shares[shareHead] = {now, n}, shareHead = (shareHead + 1) % kShare, shareCount = std::min(shareCount + 1, kShare);
    return n;
  }
  /* the generated frames' share of what was decided over the last kShareSeconds (0..1) */
  double share() const {
    if (shareCount == 0) return 0.0;
    const double newest = shares[(shareHead + kShare - 1) % kShare].at;
    long made = 0, real = 0;
    for (int i = 0; i < shareCount; i++) {
      const Decision &d = shares[(shareHead + kShare - 1 - i) % kShare];
      if (newest - d.at > kShareSeconds) break;
      made += d.count, real++;
    }
    return made + real > 0 ? (double)made / (double)(made + real) : 0.0;
  }
  int multiplier() const { return validated; }
  double nativeRate() const { return estimate > 0.0 ? 1.0 / estimate : 0.0; }
  const char *why() const { return reason; }

  long switches = 0, hitches = 0, warmups = 0, rejectedProbes = 0, bursts = 0;

private:
  struct Decision {
    double at = 0.0;
    int count = 0;
  };
  int decide(double now) {
    const double dt = last >= 0.0 ? now - last : -1.0;
    last = now;
    if (dt < 0.0 || dt >= kPause) {   /* opened, or a long discontinuity: warm up again and learn the rate anew */
      count = head = 0, estimate = 0.0, warm = kWarm - 1, faster = odd = oddKind = cand = candFrames = 0, probeUntil = -1.0, count2 = head2 = 0, checking = false;
      validated = 1;
      warmups++;
      reason = dt < 0.0 ? "warm-up (opened)" : "warm-up (after a pause)";
      return 0;
    }
    /* The source may start generating its own frames. Four consistent
       intervals at a much higher rate are enough to lower our multiplier.
       Keeping the old 16-frame average would queue redundant work. A
       quicker source must never bypass the normal tests for stepping up. */
    if (validated > 1 && count >= kRelearn && dt > 0.0 && dt <= 0.70 * estimate) {
      if (faster && std::fabs(dt - fastSum / faster) > kSmooth * fastSum / faster) faster = 0;
      fastSum = faster ? fastSum + dt : dt;
      if (++faster == kRelearn) {
        faster = 0;
        const int fit = wanted(kRelearn / fastSum);
        if (fit < validated) {
          estimate = fastSum / kRelearn;
          std::fill_n(ring, kRelearn, estimate);
          count = head = kRelearn;
          cand = candFrames = odd = oddKind = head2 = count2 = 0;
          probeUntil = -1.0, checking = false;
          validated = fit;
          switches++;
          reason = "source cadence increased";
          return validated - 1;
        }
      }
    } else {
      faster = 0;
    }
    /* a hitch or a burst, against the rate known */
    if (estimate > 0.0 && (dt > kHitch * estimate || dt < kBurst * estimate)) {
      const int kind = dt > kHitch * estimate ? 1 : 2;
      odd = kind == oddKind ? odd + 1 : 1, oddKind = kind;
      if (odd < kRelearn) {
        if (kind == 1) hitches++, reason = "hitch: shown real, multiplier kept";
        else bursts++, reason = "fast-present burst: shown real, not a rate";
        return 0;
      }
      count = head = 0, estimate = 0.0, odd = oddKind = 0;   /* not odd any more: the source changed its rate */
    } else {
      odd = oddKind = 0;
    }
    push(dt);
    if (warm > 0) {
      warm--;
      reason = "warm-up";
      return 0;
    }
    if (count < 2) {
      reason = "learning the rate";
      return validated > 1 ? validated - 1 : 0;
    }
    const double native = 1.0 / estimate;
    /* a step up being probed: did it cost the source its frames? */
    if (probeUntil > 0.0 && !checking) {
      if (count2 >= 6 && recentRate() < probeRate * (1.0 - kProbeDrop)) {
        validated = probeFrom, rejectedProbes++, switches++, cooldownUntil = now + kCooldown, cand = candFrames = 0;
        checking = true, probeUntil = now + kProbe, head2 = count2 = 0;
        reason = "load probe rejected: the source lost frames to the step up";
        return validated - 1;
      }
      if (now >= probeUntil) probeUntil = -1.0;
    } else if (probeUntil > 0.0) {
      /* back on the step before: if the source does not come back up there, it was the scene that slowed, not the step, and the
         cool-down is lifted (a game whose rate falls by itself must not be held under its target for kCooldown seconds) */
      if (count2 >= 6) {
        if (recentRate() < probeRate * (1.0 - 0.5 * kProbeDrop)) cooldownUntil = -1.0, rejectedProbes--, reason = "probe cleared: the scene slowed, not the step";
        probeUntil = -1.0, checking = false;
      } else if (now >= probeUntil) {
        probeUntil = -1.0, checking = false;
      }
    }
    const int want = wanted(native);
    if (want == validated) {
      cand = candFrames = 0;
      reason = validated == 1 ? "real only: the source reaches the target" : "steady";
      return validated - 1;
    }
    candFrames = want == cand ? candFrames + 1 : 1, cand = want;
    const bool up = want > validated;
    if (up && now < cooldownUntil) {
      reason = "step up held: cooling down after a rejected probe";
      return validated - 1;
    }
    if (candFrames < (up ? kValidateUp : kValidateDown)) {
      reason = up ? "validating a step up" : "validating a step down";
      return validated - 1;
    }
    const int from = validated;
    validated = up ? validated + 1 : want;   /* up one step at a time: a ramp */
    switches++, cand = candFrames = 0;
    if (up) probeFrom = from, probeRate = native, probeUntil = now + kProbe, head2 = count2 = 0;
    reason = up ? "stepped up" : "stepped down";
    return validated - 1;
  }
  /* the multiplier this rate asks for, with the hysteresis of the one now */
  int wanted(double native) const {
    if (native >= target * (validated == 1 ? kBelow : kAbove)) return 1;
    const bool fifo = present == Present::Fifo;
    if (fifo) {   /* smooth cadence: a whole multiple of the source on the refresh */
      const double ratio = refresh / native;
      const int k = (int)std::lround(ratio);
      if (k >= 2 && k <= ceiling && std::fabs(ratio - (double)k) <= kSmooth * (double)k) return k;
    }
    int m = (int)std::ceil(target / native - 0.02);
    return std::max(1, std::min(ceiling, m));
  }
  void push(double dt) {
    ring[head] = dt, head = (head + 1) % kN, count = std::min(count + 1, kN);
    double sum = 0.0;
    for (int i = 0; i < count; i++) sum += ring[i];
    estimate = sum / (double)count;
    if (probeUntil > 0.0) recent[head2] = dt, head2 = (head2 + 1) % 8, count2 = std::min(count2 + 1, 8);
  }
  /* the rate over the intervals since the step up being probed */
  double recentRate() const {
    double sum = 0.0;
    for (int i = 0; i < count2; i++) sum += recent[i];
    return sum > 0.0 ? (double)count2 / sum : probeRate;
  }
  double target = 60.0, refresh = 60.0;
  int ceiling = 2;
  Present present = Present::Fifo;
  int faster = 0;
  double fastSum = 0.0;
  double ring[kN] = {}, recent[8] = {};
  int head = 0, count = 0, head2 = 0, count2 = 0, warm = 0, odd = 0, oddKind = 0, cand = 0, candFrames = 0, validated = 1, probeFrom = 1;
  bool checking = false;   /* a probe was undone and the source is being watched on the step before */
  double last = -1.0, estimate = 0.0, probeRate = 0.0, probeUntil = -1.0, cooldownUntil = -1.0;
  Decision shares[kShare] = {};
  int shareHead = 0, shareCount = 0;
  const char *reason = "not started";
};

/* ---- (2.6.17) what the viewer's own generation does over what is under it: the one decision the viewer follows every 2 s ----
   Over a video, the videos' settings (serve.conf: `fg_video_activo`, `fg_video`, `fg_video_modelo`, `fg_video_presentacion`,
   `fg_video_objetivo`), unless Movie Mode is on; over a game, only Weft, and only if it is that game's model and is on there
   (weft_profile.h). A CRT is filled to its refresh whatever was chosen; ShaderBeam keeps its own places for each frame.
   NOTHING here asks where the depth comes from: the network, the game's own buffer or the image estimator of performance mode
   (`exp_sin_red`). Weft works on the captured colour alone, and its frames are drawn with the depth map the weave holds, the
   last real frame's, whatever made it: the same in every depth mode */
struct RouteChoice {
  bool on = false;
  int multiplier = 2;
  bool weft = false;        /* the engine: Weft, or MAKO FG's host (videos only) */
  bool mailbox = false, justInTime = false;
  int target = 0;           /* 0 the multiplier · 1 the screen's refresh · 2 half of it · 3 (3.0.12) adaptive (Adaptive) */
  /* (3.0.12) the way of presenting came from the defaults (just in time, the first time: fg_defaults.h), not from a choice. Where
     just in time does not apply by default (a CRT, filled to its refresh, and ShaderBeam, with its own rule) it is plain FIFO */
  bool presentByDefault = false;
  int adaptiveFps = 0;
};
/* An output-synchronous beam does not reserve any extra refresh. Keep adaptive
   generation and the presentation choice available there. */
inline bool beamReservesRefreshes(bool enabled, double refreshes) {
  return enabled && refreshes > 1.05;
}
struct RouteInput {
  bool overGame = false;    /* a game is under the viewer */
  bool notGame = false;     /* and what is under it is known not to be one (the videos' generation waits for that) */
  bool movie = false;       /* Movie Mode: the video at its own pace, nothing generated */
  bool crt = false;         /* fillsToRefresh() */
  bool beam = false;        /* ShaderBeam reserves multiple refreshes */
  RouteChoice video, game;
  double realFps = 0.0, hz = 0.0;
};
struct Route {
  double limitHz = 0;       // Custom adaptive output rate, zero for the native clock.
  int multiplier = 0;       /* 0 = nothing is generated */
  bool weft = false, overGame = false;
  bool fill = false;        /* a frame for each refresh (or for one in `every`) instead of so many per real one */
  int every = 1;
  int present = 0;          /* how the viewer presents Weft's frames: 0 FIFO · 1 Mailbox · 2 FIFO just in time */
  bool adaptive = false;    /* (3.0.12) the multiplier is the ceiling, and each batch's count is Adaptive's */
};

// Manual batches are independent of the display clock. Full x6 produces
// five intermediate images per pair and selects the visible subset later.
inline bool manualGameSix(const RouteInput &in) {
  return in.overGame && !in.crt && !in.beam && in.game.weft && in.game.on &&
         in.game.target == 0 && in.game.multiplier == 6;
}
inline bool manualVideoSix(const RouteInput &in) {
  return in.notGame && !in.overGame && !in.movie && !in.crt && !in.beam &&
         in.hz > 1.0 && in.video.weft && in.video.on && in.video.target == 0 &&
         in.video.multiplier == 6;
}
inline Route route(const RouteInput &in) {
  Route r;
  bool mailbox = in.video.mailbox, justInTime = in.video.justInTime;
  int target = in.video.target;
  r.weft = in.video.weft;
  r.multiplier = in.video.on && in.notGame && !in.movie ? in.video.multiplier : 0;
  if (in.overGame) {
    r.multiplier = 0, target = 0;
    if (in.game.weft && in.game.on)
      r.multiplier = in.game.multiplier, r.weft = true, mailbox = in.game.mailbox, justInTime = in.game.justInTime, target = in.game.target, r.overGame = true;
  }
  /* (3.0.12) adaptive: batches whose count Adaptive picks; on a CRT it fills to the refresh like any other target */
  r.adaptive = r.weft && r.multiplier && target == 3 && !in.crt && !in.beam;
  r.fill = r.weft && (in.crt || (target != 0 && target != 3)) && !in.beam;
  r.every = !in.crt && target == 2 ? 2 : 1;
  if ((in.overGame ? in.game.presentByDefault : in.video.presentByDefault) && (in.crt || in.beam)) justInTime = false, mailbox = false;
  // A manual multiplier belongs only to the manual target. Games
  // use the engine's supported batch range and its load probes. Video
  // needs just one output at a time, even for 24 -> 540 Hz.
  if (r.adaptive) {
    r.limitHz = weftlimit::custom(in.overGame ? in.game.adaptiveFps : in.video.adaptiveFps, in.hz);
    if (r.limitHz > 0 || (!r.overGame && in.hz > 1.0)) r.fill = true;
    r.multiplier = r.fill ? 2 : kWeftMost;
  }
  /* a CRT and ShaderBeam, in FIFO (a frame out of its refresh is judder), plain or just in time: Mailbox is not for them */
  r.present = !r.multiplier || !r.weft ? 0 : justInTime ? 2 : mailbox && (!r.fill || r.adaptive) ? 1 : 0;
  return r;
}

// Sample once per complete input window. Only reduce interpolation
// after sustained input loss AND display pressure. Validate the loss:
// if easing Weft does not help the source, learn the new scene rate
// and restore the display cadence. A physical CRT reacts sooner.
struct BasePriority {
  double base = 0, low = 0, until = 0, last = -1;
  int slow = 0, stable = 0;
  bool testing = false, limited = false;
  void clear() { *this = {}; }
  bool sample(double now, double fps, double panel, double delivered, bool crt) {
    if (now < last || now - last > 3.0 || !std::isfinite(fps) || fps < 9 || panel < 30) clear();
    if (!std::isfinite(fps) || fps < 9 || panel < 30) return false;
    if (last >= 0 && now - last < 0.8) return limited;
    last = now;
    if (!base) base = fps;
    if (testing) {
      if (now < until) return true;
      testing = false;
      limited = fps >= low * 1.06 && fps >= base * (crt ? 0.94 : 0.88);
      until = now + (limited ? 5.0 : 3.0);
      base = fps;
      return limited;
    }
    if (now < until) return limited;
    limited = false;
    const bool pressure = delivered > 0 && delivered < panel * (crt ? 0.975 : 0.93);
    if (pressure && stable >= 3 && fps < base * (crt ? 0.93 : 0.87)) {
      if (++slow >= (crt ? 1 : 2)) {
        slow = 0; low = fps; until = now + 2.0;
        testing = limited = true;
      }
    } else {
      slow = 0;
      stable = std::min(3, stable + 1);
      base += (fps > base ? 0.2 : 0.10) * (fps - base);
    }
    return limited;
  }
  // Never throttle capture, original endpoints or the panel clock.
  bool spare(const Filler::Turn &r) const {
    return limited && r.kind == Filler::Between && r.refresh % 4 == 0;
  }
};

// The work queue and the compositor have independent counters. Only
// consume a command buffer after its fence signals. A poll followed by
// the ordinary fence wait on reuse must never count its results twice.
struct Production {
  struct Batch { int input = 0, generated = 0; };
  Batch pending[8]{};
  long inputs = 0, generated = 0;
  double since = -1;
  float base = -1, made = -1;
  float total() const { return base < 0 ? -1 : base + made; }
  void submitted(size_t k, int real, int count) {
    if (k < 8) pending[k] = {real, count};
  }
  bool waiting(size_t k) const {
    return k < 8 && (pending[k].input || pending[k].generated);
  }
  void completed(size_t k) {
    if (!waiting(k)) return;
    inputs += pending[k].input;
    generated += pending[k].generated;
    pending[k] = {};
  }
  bool due(double now) const {
    return since < 0 || now < since || now - since >= 1.0;
  }
  void sample(double now) {
    if (!due(now)) return;
    if (since >= 0 && now > since && now - since <= 3.0) {
      base = float(inputs / (now - since));
      made = float(generated / (now - since));
    } else base = made = -1;
    since = now;
    inputs = generated = 0;
  }
};

// In automatic video generation, the helper GPU has from capture to the first
// intermediate picture to deliver motion. If most flows miss that deadline,
// stop sending extra work for a while, keeping the engine and its history.
// Count actual attempts instead of requiring a consecutive losing streak.
class VideoFlowBudget {
 public:
  void reset() { *this = {}; }
  bool probe(double now) const { return now >= retry_; }
  bool record(double now, bool arrived) {
    if (!probe(now)) return false;
    if (!arrived) ++misses_;
    if (++attempts_ < 96) return false;
    const bool late = 2 * misses_ >= attempts_;
    attempts_ = misses_ = 0;
    if (!late) { cooldown_ = 0; return false; }
    // Repeated failures otherwise spend another full window sending
    // unusable flows to the other GPU every fifteen seconds.
    cooldown_ = cooldown_ > 0 ? std::min(60, 2 * cooldown_) : 15;
    retry_ = now + cooldown_;
    return true;
  }
  int cooldownSeconds() const { return cooldown_; }
 private:
  int attempts_ = 0, misses_ = 0, cooldown_ = 0;
  double retry_ = -1.0;
};

}  // namespace fgpacing
