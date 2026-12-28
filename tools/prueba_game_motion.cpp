/* prueba_game_motion.cpp — (3.1.4) the viewer's side of the game's motion vectors (src/game_motion.h), without a game or a card:
   the field's size, the half floats, learning the units from a flow, the prior, the guard and the reader against a region
   written the way the layer writes it (capa/motion_share.h).
     g++ -std=c++17 -O1 -Isrc tools/prueba_game_motion.cpp -o /tmp/prueba_game_motion && /tmp/prueba_game_motion */
#include "game_motion.h"

#include <cstdio>
#include <cstdlib>

using namespace gamemotion;
static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

static uint32_t seed = 12345;
static float jitter() {
  seed = seed * 1664525u + 1013904223u;
  return ((float)(seed >> 8) / 16777216.0f - 0.5f);
}

/* a game frame's field: the whole picture moves `uv` (UV, backward) except a box that moves `boxUv`; written in `r` */
static Field fieldOf(const Reading &r, float u, float v, float boxU, float boxV, uint32_t renderW = 853, uint32_t renderH = 480) {
  Field f;
  f.renderW = renderW, f.renderH = renderH;
  shMotionField(renderW, renderH, &f.w, &f.h);
  f.xy.resize((size_t)f.w * f.h * 2);
  const float cx = r.unit == 0 ? 1.0f / (float)renderW : r.unit == 1 ? 1.0f : 0.5f, cy = r.unit == 0 ? 1.0f / (float)renderH : r.unit == 1 ? 1.0f : 0.5f;
  for (uint32_t j = 0; j < f.h; j++)
    for (uint32_t i = 0; i < f.w; i++) {
      const bool box = i > f.w / 2 && i < f.w * 3 / 4 && j > f.h / 2 && j < f.h * 3 / 4;
      const float bu = box ? boxU : u, bv = box ? boxV : v;
      f.xy[((size_t)j * f.w + i) * 2] = (float)r.sx * bu / cx, f.xy[((size_t)j * f.w + i) * 2 + 1] = (float)r.sy * bv / cy;
    }
  return f;
}
/* Weft's coarse backward flow for the same motion (texels of a lw x lh level), with a still HUD strip and noise */
static std::vector<float> flowOf(int lw, int lh, float u, float v, float boxU, float boxV, float noise = 0.15f) {
  std::vector<float> fl((size_t)lw * lh * 4, 0.0f);
  for (int j = 0; j < lh; j++)
    for (int i = 0; i < lw; i++) {
      float *t = &fl[((size_t)j * lw + i) * 4];
      const bool hud = j < lh / 8;
      const bool box = i > lw / 2 && i < lw * 3 / 4 && j > lh / 2 && j < lh * 3 / 4;
      const float bu = hud ? 0.0f : box ? boxU : u, bv = hud ? 0.0f : box ? boxV : v;
      t[2] = bu * (float)lw + noise * jitter(), t[3] = bv * (float)lh + noise * jitter();
      t[0] = -t[2], t[1] = -t[3];
    }
  return fl;
}

int main() {
  /* the field's size, as the layer reduces it */
  {
    uint32_t w, h;
    shMotionField(853, 480, &w, &h);
    check(w == 426 && h == 240, "853x480 (Cyberpunk's DLSS render size) goes as 426x240");
    shMotionField(3840, 2160, &w, &h);
    check(w == 480 && h == 270, "3840x2160 goes as 480x270");
    shMotionField(1920, 1080, &w, &h);
    check(w == 480 && h == 270, "1920x1080 goes as 480x270");
    shMotionField(400, 200, &w, &h);
    check(w == 400 && h == 200, "a small one goes whole");
    check(shMotionSlotSize(4096) % 4096 == 0 && shMotionSlotSize(4096) >= SH_MOTION_DATA + SH_MOTION_MAX_W * SH_MOTION_MAX_H * 4 + 8, "a slot fits the largest field");
  }
  /* half floats both ways */
  {
    bool ok = true;
    for (float x : {0.0f, 1.0f, -1.0f, 0.5f, 13.25f, -213.5f, 0.0004f, 1e-6f, 6000.0f})
      ok = ok && std::fabs(halfToFloat(floatToHalf(x)) - x) <= (std::fabs(x) < 6.2e-5f ? std::fabs(x) : std::fabs(x) * 1e-3f);
    check(ok, "half floats round-trip within their precision (under the smallest normal, to zero)");
    check(floatToHalf(1e9f) == 0x7bff && halfToFloat(floatToHalf(-2.5f)) == -2.5f, "half floats: the largest past range, signs kept");
  }
  {
    bool identical = true;
    for (uint32_t bits = 0; bits < 65536; ++bits) {
      const int exponent = (bits >> 10) & 31, mantissa = bits & 1023;
      const float magnitude = exponent == 0 ? std::ldexp(float(mantissa), -24) :
                              exponent == 31 ? 0.0f : std::ldexp(float(mantissa + 1024), exponent - 25);
      const float expected = bits & 0x8000 ? -magnitude : magnitude;
      const float actual = halfToFloat(uint16_t(bits));
      if (std::memcmp(&expected, &actual, sizeof expected) != 0) identical = false;
    }
    check(identical, "all half patterns keep the reader's values including signed zero");
  }
  {
    bool identical = true;
    for (int h : {34, 68, 107}) {
      const int w = 61;
      std::vector<float> flow = flowOf(w, h, 0.06f, 0.035f, -0.025f, 0.01f);
      std::vector<uint16_t> half(flow.size());
      for (size_t i = 0; i < flow.size(); ++i) {
        half[i] = floatToHalf(flow[i]);
        flow[i] = halfToFloat(half[i]);
      }
      identical &= speedOfFlowHalf(half.data(), w, h, true) == speedOfFlow(flow.data(), w, h);
    }
    check(identical, "the local speed keeps every backward sample even above 34 rows");
  }
  /* the units: each of the twelve readings is learnt from a turn, after three pairs */
  {
    const int lw = 60, lh = 34;
    bool all = true, early = false;
    for (int k = 0; k < kReadings; k++) {
      const Reading truth = readingOf(k);
      Units units;
      for (int pair = 0; pair < 3; pair++) {
        const float u = 0.05f + 0.01f * pair, v = 0.03f;   /* turning and looking up */
        const Field f = fieldOf(truth, u, v, -0.02f, 0.01f);
        const std::vector<float> fl = flowOf(lw, lh, u, v, -0.02f, 0.01f);
        if (pair < 2 && units.known()) early = true;
        units.see(judge(f, 1.0f, fl.data(), lw, lh));
      }
      all = all && units.known() && units.reading() == truth;
    }
    check(all, "every reading (pixels, UV, clip space; either sign on each axis) is learnt from three turns, with a still HUD and noise");
    check(!early, "nothing is used before three pairs agree");
    /* a turn alone says nothing of the vertical sign: taken as the horizontal one's (clip space: flipped), learnt later */
    Units flat;
    for (int pair = 0; pair < 3; pair++) {
      const std::vector<float> fl = flowOf(lw, lh, 0.06f, 0.0f, 0.06f, 0.0f);
      flat.see(judge(fieldOf(Reading{2, -1, -1}, 0.06f, 0.0f, 0.06f, 0.0f), 1.0f, fl.data(), lw, lh));
    }
    check(flat.known() && !flat.verticalKnown() && flat.reading() == (Reading{2, -1, 1}), "a level turn: the horizontal reading, the vertical sign assumed");
    for (int pair = 0; pair < 3; pair++) {
      const std::vector<float> fl = flowOf(lw, lh, 0.0f, 0.05f, 0.0f, 0.05f);
      flat.see(judge(fieldOf(Reading{2, -1, -1}, 0.0f, 0.05f, 0.0f, 0.05f), 1.0f, fl.data(), lw, lh));
    }
    check(flat.verticalKnown() && flat.reading() == (Reading{2, -1, -1}), "then looking up and down teaches the vertical sign");
  }
  {
    // Learn x first, then y, lose agreement and learn both again.
    // Check every transition against the full search of all 12 readings.
    bool identical = true;
    for (int k = 0; k < kReadings; ++k) {
      Units full, live;
      for (int i = 0; i < 25; ++i) {
        const float u = 0.06f, v = i < 4 ? 0.f : 0.04f;
        const float observed = i >= 9 && i < 18 ? -u : u;
        const auto flow = flowOf(60, 34, observed, v, observed, v);
        const Field f = fieldOf(readingOf(k), u, v, u, v, 64, 36);
        const Verdict all = judge(f, 1.f, flow.data(), 60, 34);
        const char *a = nullptr, *b = nullptr;
        full.see(all, &a);
        const bool usable = live.compare(f, 1.f, flow.data(), 60, 34, &b);
        identical &= all.usable == usable && live.index() == full.index() && live.verticalKnown() == full.verticalKnown() &&
                     std::strcmp(a ? a : "", b ? b : "") == 0;
      }
    }
    check(identical, "checking learnt readings preserves the full search's decisions and timing");
  }
  /* no motion, nothing learnt; a skipped game frame counts twice */
  {
    Units units;
    const Reading truth{0, 1, 1};
    for (int pair = 0; pair < 6; pair++) {
      const std::vector<float> fl = flowOf(60, 34, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f);
      units.see(judge(fieldOf(truth, 0.0f, 0.0f, 0.0f, 0.0f), 1.0f, fl.data(), 60, 34));
    }
    check(!units.known(), "a still picture teaches nothing");
    for (int pair = 0; pair < 3; pair++) {
      const std::vector<float> fl = flowOf(60, 34, 0.08f, 0.0f, 0.08f, 0.0f);
      units.see(judge(fieldOf(truth, 0.04f, 0.0f, 0.04f, 0.0f), 2.0f, fl.data(), 60, 34));
    }
    check(units.known() && units.reading() == truth, "a field two game frames from the one before is scaled by two");
  }
  /* once learnt, a run of disagreement forgets it */
  {
    Units units;
    units.set(Reading{0, 1, 1});
    const char *said = nullptr;
    int forgotten = 0;
    for (int pair = 0; pair < 10; pair++) {
      const std::vector<float> fl = flowOf(60, 34, -0.06f, 0.0f, -0.06f, 0.0f);   /* the picture goes the other way */
      units.see(judge(fieldOf(Reading{0, 1, 1}, 0.06f, 0.0f, 0.06f, 0.0f), 1.0f, fl.data(), 60, 34), &said);
      forgotten += said != nullptr;
    }
    check(!units.known() && forgotten == 1, "vectors that stop agreeing with the picture are forgotten once, after ten pairs");
  }
  /* the prior: UV backward, in the reading learnt */
  {
    const Field f = fieldOf(Reading{2, 1, -1}, 0.05f, 0.01f, 0.0f, 0.0f);
    std::vector<uint16_t> p;
    prior(f, Reading{2, 1, -1}, 2.0f, 480, 272, p);
    const uint16_t *corner = &p[((size_t)10 * 480 + 10) * 4];
    check(std::fabs(halfToFloat(corner[0]) - 0.10f) < 1e-3f && std::fabs(halfToFloat(corner[1]) - 0.02f) < 1e-3f && halfToFloat(corner[2]) == 1.0f,
          "the prior is the field in UV, scaled by its game frames, with z = 1");
    check(std::fabs(speedOf(f, Reading{2, 1, -1}, 1.0f) - std::sqrt(0.05f * 0.05f + (0.01f * 480.0f / 853.0f) * (0.01f * 480.0f / 853.0f))) < 1e-3f,
          "the speed is the median motion in widths");
  }
  /* the guard */
  {
    Guard g;
    std::string said;
    int a = g.count(7, 0.02f, &said);
    check(a == 7 && said.empty(), "calm: the user's count");
    a = g.count(7, 0.12f, &said);
    const bool told = !said.empty();
    const int b = g.count(7, 0.12f, &said);
    const int c = g.count(7, 0.12f, &said);
    check(a == 5 && b == 3 && c == 2 && told, "a fast turn takes it down by two a real frame, to a quarter, and says so");
    check(g.count(7, 0.30f) == 2, "never under one, and not past a quarter of seven");
    int d = g.count(7, 0.06f);
    check(d == 2, "a slower turn that is not calm does not raise it");
    int back = 0;
    for (int i = 0; i < 12 && back < 7; i++) back = g.count(7, 0.01f, &said);
    check(back == 7 && !said.empty() && !g.capping(), "calm for four real frames, then back one a frame, and says so when whole");
    check(g.count(7, -1.0f) == 7, "an unknown speed changes nothing");
    g.enable(false);
    check(g.count(7, 0.5f) == 7, "off: the user's count whatever the speed");
    Guard pan;
    pan.count(5, 0.15f);
    check(pan.count(5, 0.15f) == 1, "x6 reaches x2 in a fast turn");
    for (int i = 0; i < 3; ++i) check(pan.count(5, 0.06f) == 1, "a brief easing does not raise the cap");
    check(pan.count(5, 0.06f) == 2 && pan.count(5, 0.06f) == 3 && pan.count(5, 0.06f) == 4,
          "continuous moderate motion recovers one step per frame");
    check(pan.count(5, 0.06f) == 4 && pan.capping(), "a sustained turn keeps its own cap");
    for (int i = 0; i < 3; ++i) pan.count(5, 0.035f);
    check(pan.count(5, -1.0f) == 4 && pan.count(5, 0.035f) == 4, "missing measurements cannot finish recovery");
    for (int i = 0; i < 3; ++i) back = pan.count(5, 0.035f);
    check(back == 5 && !pan.capping(), "a slow pan can restore x6 without a complete stop");
    for (int i = 0; i < 8; ++i) {
      pan.count(5, 0.15f);
      pan.count(5, 0.15f);
      check(pan.count(5, 0.035f) == 1, "repeated spikes prevent premature recovery");
    }
    pan.enable(false);
    pan.enable(true);
    check(pan.count(5, 0.035f) == 5, "turning the guard off clears its history");
    Guard one;
    check(one.count(1, 0.5f) == 1, "x2 (one generated frame) keeps its frame");
    /* (3.6.30) a cap whose speed stopped being measured */
    Guard lost;
    lost.count(5, 0.15f);
    check(lost.count(5, 0.15f) == 1 && lost.capping(), "capped by a fast turn");
    check(lost.count(5, -1.0f) == 1 && lost.count(5, -1.0f) == 1 && lost.count(5, -1.0f) == 1 && lost.capping(), "three real frames without a speed keep the cap");
    said.clear();
    check(lost.count(5, -1.0f, &said) == 5 && !lost.capping() && !said.empty(), "the fourth in a row ends it, and says so");
    check(lost.count(5, -1.0f) == 5 && lost.count(5, 0.02f) == 5, "and it stays ended");
    Guard gaps;
    gaps.count(5, 0.15f), gaps.count(5, 0.15f);
    for (int i = 0; i < 6; i++) {
      gaps.count(5, -1.0f), gaps.count(5, -1.0f), gaps.count(5, -1.0f);
      check(gaps.count(5, 0.15f) == 1 && gaps.capping(), "a speed between the gaps starts the count of missing ones again");
    }
  }
  /* the reader, against a region written as the layer does */
  {
    char name[64];
    std::snprintf(name, sizeof name, "/spatialhub-motion-test-%d", (int)getpid());
    ::setenv("SPATIALHUB_MOTION_SHM", name, 1);
    const uint64_t slotSize = shMotionSlotSize(4096), size = SH_MOTION_HEADER + SH_MOTION_SLOTS * slotSize;
    const int fd = shm_open(name, O_CREAT | O_RDWR, 0600);
    check(fd >= 0 && ftruncate(fd, (off_t)size) == 0, "the test region is made");
    uint8_t *m = (uint8_t *)mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    ShMotionHeader *h = (ShMotionHeader *)m;
    h->version = SH_MOTION_VERSION, h->slots = SH_MOTION_SLOTS, h->slotSize = slotSize, h->pid = getpid(), h->magic = SH_MOTION_MAGIC;
    auto write = [&](uint64_t seq, float x, bool torn) {
      uint8_t *slot = m + shMotionSlotOffset(h, seq % SH_MOTION_SLOTS);
      ShMotionSlot head{};
      head.seqBefore = torn ? seq + SH_MOTION_SLOTS : seq, head.renderW = 853, head.renderH = 480, head.fieldW = 426, head.fieldH = 240;
      std::memcpy(slot, &head, sizeof head);
      uint16_t *data = (uint16_t *)(slot + SH_MOTION_DATA);
      for (size_t i = 0; i < (size_t)426 * 240; i++) data[i * 2] = floatToHalf(x), data[i * 2 + 1] = floatToHalf(0.0f);
      std::memcpy(slot + slotSize - 8, &seq, 8);
      h->lastSeq = seq;
    };
    Reader r;
    r.poll(0.9, false);
    check(!r.opened(), "off: no mapping in a game that never enabled Weft");
    r.poll(1.0, true);
    check(r.opened() && h->readerWants == 1 && h->readerBeat > 0, "the reader finds it and says it reads");
    float steps = 0.0f;
    write(1, 4.0f, false), r.poll(1.010, true);
    const Field *f1 = r.take(1.020, 1.0 / 26, &steps);
    check(f1 == nullptr, "the first real frame has no frame before it: no prior");
    write(2, 5.0f, false), r.poll(1.048, true);
    const Field *f2 = r.take(1.058, 1.0 / 26, &steps);
    check(f2 && steps == 1.0f && f2->valid() && std::fabs(f2->xy[0] - 5.0f) < 1e-3f, "the next game frame's field, one step");
    write(3, 6.0f, false), r.poll(1.087, true);
    write(4, 6.0f, false), r.poll(1.125, true);
    const Field *f4 = r.take(1.130, 1.0 / 26, &steps);
    check(f4 && f4->seq == 4 && steps == 2.0f, "a game frame the capture skipped: two steps");
    const Field *again = r.take(1.160, 1.0 / 26, &steps);
    check(!again, "the same field again (the game's own generated frame, or a repeat): no prior");
    write(5, 7.0f, true), r.poll(1.170, true);
    check(r.seen() == 4, "a slot the card started over while it was read is not taken");
    write(6, 7.0f, false), r.poll(1.300, true);
    check(!r.take(1.500, 1.0 / 26, &steps), "a field older than one and a half intervals is not this frame's");
    r.poll(1.6, false);
    check(h->readerWants == 0, "off: the layer is told to stop");
    h->readerBeat = 0;
    write(7, 8.0f, false);
    r.poll(1.7, false);
    check(h->readerBeat == 0 && h->readerWants == 0 && r.seen() == 6, "off: no heartbeat or field read");
    r.poll(1.8, true);
    check(h->readerBeat > 0 && h->readerWants == 1 && r.seen() == 7, "on: the next poll resumes immediately");
    check(!r.take(1.810, 1.0 / 26, &steps), "on: never mix in a prior from before the pause");
    h->readerBeat += 1;
    r.pause();
    check(h->readerWants == 1, "closing one viewer does not silence a newer reader");
    munmap(m, size), close(fd), shm_unlink(name);
  }
  std::printf(bad ? "%d BAD\n" : "all ok\n", bad);
  return bad ? 1 : 0;
}
